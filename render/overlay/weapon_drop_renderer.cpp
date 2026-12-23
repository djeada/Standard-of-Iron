#include "render/overlay/weapon_drop_renderer.h"

#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "game/map/render_visibility_rules.h"
#include "game/systems/render_effects_frame.h"
#include "render/equipment/weapons/commander_weapon_looks.h"
#include "render/frame/camera_visibility.h"
#include "render/frame/draw_commands.h"
#include "render/frame/frame_submitter.h"
#include "render/frame/local_lighting.h"
#include "render/geom/primitives.h"
#include "render/geom/transforms.h"

namespace Render::GL {
namespace {

// Weapons are drawn in a commander's body space; on the ground they keep his
// size, a little larger so they read from the battle camera.
constexpr float k_ground_scale = 1.15F;
constexpr float k_hover_height = 0.34F;
constexpr float k_bob_height = 0.07F;
constexpr float k_spin_radians_per_second = 1.1F;
constexpr float k_ring_radius = 0.78F;
constexpr float k_fade_in_seconds = 0.45F;
// The column of light over a weapon: how many motes climb it and how high.
constexpr int k_column_motes = 7;
constexpr float k_column_height = 2.6F;

// Tier colours, the same the equipment panel frames its cards with.
const std::array<QVector3D, 3> k_tier_colors{
    QVector3D(0.86F, 0.82F, 0.72F),
    QVector3D(0.38F, 0.66F, 1.0F),
    QVector3D(1.0F, 0.74F, 0.24F),
};

[[nodiscard]] auto drop_hash(std::uint32_t seed, std::uint32_t salt) -> float {
  std::uint32_t value = seed * 0x9e3779b9U ^ (salt * 0x85ebca6bU);
  value ^= value >> 15U;
  value *= 0x2c1b3c6dU;
  value ^= value >> 12U;
  return static_cast<float>(value & 0xffffU) / 65535.0F;
}

// How far a weapon reaches below and above the hand that would hold it.
struct Extent {
  float low = 0.0F;
  float high = 0.0F;
};

[[nodiscard]] auto extent_of(const CommanderWeaponLook& look) -> Extent {
  Extent extent;
  for (const auto* part : look.parts) {
    for (const auto& outline : part->outlines) {
      for (const auto& point : outline.points) {
        extent.low = std::min(extent.low, point.y());
        extent.high = std::max(extent.high, point.y());
      }
    }
  }
  return extent;
}

// Draws the weapon standing at `base`, `side` across its flat, and returns how
// tall it stands. A sword stands on its point.
auto draw_weapon(FrameSubmitter* renderer,
                 const CommanderWeaponLook& look,
                 const QVector3D& base,
                 const QVector3D& side,
                 float scale,
                 float alpha) -> float {
  const Extent extent = extent_of(look);
  const bool on_its_point = look.kind == CommanderWeaponLook::Kind::Sword;
  const float turn = on_its_point ? -1.0F : 1.0F;
  const QVector3D up(0.0F, scale * turn, 0.0F);
  const float below = on_its_point ? extent.high : -extent.low;
  // A bow is flat along its x axis, the other weapons along z.
  const bool bow = look.kind == CommanderWeaponLook::Kind::Bow;
  const QVector3D across = side * scale;
  const QVector3D through =
      QVector3D::crossProduct(side, QVector3D(0.0F, turn, 0.0F)) * scale;
  QMatrix4x4 model;
  model.setColumn(0, QVector4D(bow ? -through : across, 0.0F));
  model.setColumn(1, QVector4D(up, 0.0F));
  model.setColumn(2, QVector4D(bow ? across : through, 0.0F));
  model.setColumn(3, QVector4D(base + QVector3D(0.0F, below * scale, 0.0F), 1.0F));
  for (const auto* part : look.parts) {
    for (const auto& draw : part->archetype.lods[0].draws) {
      renderer->mesh(draw.mesh,
                     model * draw.local_model,
                     look.colors[draw.palette_slot],
                     nullptr,
                     alpha,
                     draw.material_id);
    }
  }
  return (extent.high - extent.low) * scale;
}

// Part of a pickup spent with the weapon in flight to the commander's hand;
// the burst of light follows as it arrives.
constexpr float k_pickup_flight = 0.45F;
constexpr float k_hand_height = 0.85F;

// The weapon rising off the ground and into the hand of the commander who
// took it: up in a short arc, spinning, shrinking as he closes his grip.
void draw_pickup_flight(FrameSubmitter* renderer,
                        const Game::Systems::WeaponPickupView& pickup,
                        float time) {
  const float u = std::clamp(pickup.progress / k_pickup_flight, 0.0F, 1.0F);
  if (u >= 1.0F) {
    return;
  }
  const auto look = commander_weapon_look(pickup.visual);
  if (!look.has_value()) {
    return;
  }
  const float ease = u * u * (3.0F - 2.0F * u);
  const QVector3D lift_from = pickup.from + QVector3D(0.0F, k_hover_height, 0.0F);
  const QVector3D hand = pickup.position + QVector3D(0.0F, k_hand_height, 0.0F);
  QVector3D at = lift_from + (hand - lift_from) * ease;
  at.setY(at.y() + 0.55F * std::sin(u * std::numbers::pi_v<float>));
  const float s = k_ground_scale * (1.0F - 0.7F * ease);
  const float spin = time * 9.0F + drop_hash(pickup.seed, 3U) * 6.2831F;
  const QVector3D side(std::cos(spin), 0.0F, std::sin(spin));
  const float alpha = 1.0F - std::clamp((u - 0.8F) / 0.2F, 0.0F, 1.0F);
  // Centred on its middle, so it turns about itself as it flies.
  const QVector3D base = at - QVector3D(0.0F, look->length * s * 0.5F, 0.0F);
  (void)draw_weapon(renderer, *look, base, side, s, alpha);
  renderer->metal_spark(at,
                        pickup.tint,
                        0.14F,
                        1.0F,
                        0.02F + std::fmod(time * 0.7F, 0.25F),
                        (hand - lift_from).normalized());
}

// The burst where a commander has just taken a weapon up: a ring running
// out over the ground and a flash of light that fades.
void draw_pickup(FrameSubmitter* renderer,
                 const Game::Systems::WeaponPickupView& pickup) {
  // The burst starts as the weapon reaches his hand.
  const float t = std::clamp((pickup.progress - k_pickup_flight * 0.8F) /
                                 (1.0F - k_pickup_flight * 0.8F),
                             0.0F,
                             1.0F);
  if (pickup.progress < k_pickup_flight * 0.8F) {
    return;
  }
  const float ease = 1.0F - (1.0F - t) * (1.0F - t);
  GroundMarkerCmd ring;
  ring.center = pickup.position + QVector3D(0.0F, 0.06F, 0.0F);
  ring.outer_radius = 0.3F + 1.3F * ease;
  ring.thickness = 0.12F * (1.0F - 0.6F * t);
  ring.color = pickup.tint;
  ring.alpha = 0.85F * (1.0F - t);
  ring.focused = true;
  renderer->ground_marker(ring);
  Render::LocalLight flash;
  flash.position = pickup.position + QVector3D(0.0F, 0.9F, 0.0F);
  flash.color = pickup.tint;
  flash.radius = 3.5F;
  flash.intensity = 0.95F * (1.0F - t);
  renderer->local_light(flash);
  renderer->metal_spark(pickup.position + QVector3D(0.0F, 0.6F + 0.5F * ease, 0.0F),
                        pickup.tint,
                        0.32F,
                        1.0F,
                        0.02F + std::min(0.25F, t * 0.28F),
                        QVector3D(0.0F, 1.0F, 0.0F));
}

} // namespace

void render_weapon_drops(FrameSubmitter* renderer,
                         const Game::Systems::RenderEffectsFrame& effects) {
  if (renderer == nullptr ||
      (effects.weapon_drops.empty() && effects.weapon_pickups.empty())) {
    return;
  }
  const float time = renderer->get_animation_time();
  const CameraVisibility camera_visibility{renderer->camera()};
  const auto& world_view = renderer->world_view();
  const auto fog =
      world_view.has_visibility() ? world_view.visibility()->snapshot_ptr() : nullptr;

  for (const auto& pickup : effects.weapon_pickups) {
    draw_pickup_flight(renderer, pickup, time);
    draw_pickup(renderer, pickup);
  }

  for (const auto& drop : effects.weapon_drops) {
    const QVector3D& at = drop.position;
    if (fog != nullptr &&
        !Game::Map::should_render_combat_effect(*fog, at.x(), at.z())) {
      continue;
    }
    if (!camera_visibility.is_entity_visible(at.x(), at.z(), 1.5F)) {
      continue;
    }
    const auto look = commander_weapon_look(drop.visual);
    const float appear = std::clamp(drop.age / k_fade_in_seconds, 0.0F, 1.0F);
    const QVector3D tier_color = k_tier_colors[std::min<std::size_t>(drop.tier, 2)];
    const float phase = drop_hash(drop.seed, 7U) * 6.2831F;
    const float pulse = 0.5F + 0.5F * std::sin(time * 2.6F + phase);

    GroundMarkerCmd ring;
    ring.center = at + QVector3D(0.0F, 0.06F, 0.0F);
    ring.outer_radius = k_ring_radius * (0.7F + 0.3F * appear);
    ring.thickness = drop.tier >= 2 ? 0.09F : 0.06F;
    ring.color = tier_color;
    ring.alpha = (0.42F + 0.28F * pulse) * appear;
    ring.phase = phase;
    ring.focused = drop.tier >= 2;
    renderer->ground_marker(ring);
    if (drop.enchanted) {
      GroundMarkerCmd inner = ring;
      inner.outer_radius = k_ring_radius * 0.55F * (0.85F + 0.15F * pulse);
      inner.thickness = 0.05F;
      inner.color = drop.tint;
      inner.alpha = (0.35F + 0.35F * pulse) * appear;
      inner.focused = false;
      renderer->ground_marker(inner);
    }

    // A steady light on it for as long as it lies there, in the colour of its
    // magic or its tier, so it can be found at night and through smoke.
    Render::LocalLight glow;
    glow.position = at + QVector3D(0.0F, 1.0F, 0.0F);
    glow.color = drop.enchanted ? drop.tint : tier_color;
    glow.radius = drop.tier >= 2 || drop.enchanted ? 5.5F : 4.5F;
    glow.intensity = (0.9F + 0.1F * pulse) * appear;
    renderer->local_light(glow);
    GroundMarkerCmd pool;
    pool.center = at + QVector3D(0.0F, 0.05F, 0.0F);
    pool.outer_radius = k_ring_radius * 0.8F;
    pool.thickness = pool.outer_radius;
    pool.color = glow.color;
    pool.alpha = (0.30F + 0.10F * pulse) * appear;
    renderer->ground_marker(pool);

    if (!look.has_value()) {
      continue;
    }
    // Upright, a hand's breadth off the ground, turning slowly about its own
    // length and breathing up and down, so it is seen from any side.
    const float spin =
        time * k_spin_radians_per_second + drop_hash(drop.seed, 3U) * 6.2831F;
    const QVector3D side(std::cos(spin), 0.0F, std::sin(spin));
    const float s = k_ground_scale * (0.85F + 0.15F * appear);
    const float bob = k_hover_height + k_bob_height * std::sin(time * 1.7F + phase);
    const QVector3D base = at + QVector3D(0.0F, bob * appear, 0.0F);
    const float height =
        draw_weapon(renderer, *look, base, side, s, std::max(0.2F, appear));
    const QVector3D rest = base + QVector3D(0.0F, height * 0.5F, 0.0F);

    // A thin column of light rising from it, well above the heads of any
    // crowd around it, so a weapon lying among soldiers is still found.
    for (int rise = 0; rise < k_column_motes; ++rise) {
      const float climb = std::fmod(time * 0.45F + phase * 0.16F +
                                        static_cast<float>(rise) / k_column_motes,
                                    1.0F);
      const float fade = std::sin(climb * std::numbers::pi_v<float>);
      renderer->metal_spark(
          base + QVector3D(0.0F, height + climb * k_column_height, 0.0F),
          glow.color,
          0.10F * (1.0F - 0.4F * climb),
          1.1F * fade * appear,
          0.02F + std::fmod(time + static_cast<float>(rise) * 0.04F, 0.25F),
          QVector3D(0.0F, 1.0F, 0.0F));
    }

    // Motes of its own light circle it, so it catches the eye between bodies.
    for (int mote = 0; mote < 3; ++mote) {
      const float turn = time * 1.6F + phase + static_cast<float>(mote) * 2.094F;
      const QVector3D around(std::cos(turn) * 0.32F,
                             height * (0.25F + 0.25F * static_cast<float>(mote)),
                             std::sin(turn) * 0.32F);
      renderer->metal_spark(
          base + around,
          glow.color,
          0.12F,
          0.85F * appear,
          0.02F +
              std::fmod(time + phase * 0.28F + static_cast<float>(mote) * 0.09F, 0.25F),
          QVector3D(0.0F, 1.0F, 0.0F));
    }

    if (!drop.enchanted) {
      continue;
    }
    // The magic shows on the weapon itself: fire burns along it, frost and
    // venom glint off it.
    const float reach = height * 0.32F;
    const QVector3D spot =
        rest + QVector3D(0.0F, reach * std::sin(time * 1.3F + phase), 0.0F);
    switch (look->glow) {
    case WeaponGlow::Fire:
      renderer->burning_flame(spot, drop.tint, 0.10F, 0.55F * appear, time + phase);
      break;
    case WeaponGlow::Ice:
    case WeaponGlow::Poison:
      renderer->metal_spark(spot,
                            drop.tint,
                            0.16F,
                            0.9F * appear,
                            0.02F + std::fmod(time + phase * 0.28F, 0.25F),
                            QVector3D(0.0F, 1.0F, 0.0F));
      break;
    case WeaponGlow::None:
      break;
    }
  }
}

} // namespace Render::GL
