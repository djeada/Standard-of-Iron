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
#include "render/frame/draw_resources.h"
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

struct Pen {
  FrameSubmitter* renderer;
  Mesh* cube;
  Mesh* cylinder;
  Mesh* sphere;
  Mesh* cone;
  float alpha;

  // A box from `from` to `to`, `half_width` across `across` and
  // `half_depth` through the third axis.
  void box(const QVector3D& from,
           const QVector3D& to,
           const QVector3D& across,
           float half_width,
           float half_depth,
           const QVector3D& color,
           int material = 3) const {
    const QVector3D along = to - from;
    const float length = along.length();
    if (length <= 1.0e-4F) {
      return;
    }
    const QVector3D axis = along / length;
    QVector3D side = across - axis * QVector3D::dotProduct(across, axis);
    if (side.lengthSquared() < 1.0e-6F) {
      side = QVector3D::crossProduct(axis, QVector3D(0.0F, 0.0F, 1.0F));
    }
    side.normalize();
    const QVector3D depth = QVector3D::crossProduct(axis, side).normalized();
    const QVector3D centre = (from + to) * 0.5F;
    QMatrix4x4 model;
    model.setColumn(0, QVector4D(side * half_width, 0.0F));
    model.setColumn(1, QVector4D(depth * half_depth, 0.0F));
    model.setColumn(2, QVector4D(axis * (length * 0.5F), 0.0F));
    model.setColumn(3, QVector4D(centre, 1.0F));
    renderer->mesh(cube, model, color, nullptr, alpha, material);
  }

  void rod(const QVector3D& from,
           const QVector3D& to,
           float radius,
           const QVector3D& color,
           int material = 0) const {
    renderer->mesh(cylinder,
                   Geom::cylinder_between(from, to, radius),
                   color,
                   nullptr,
                   alpha,
                   material);
  }

  void ball(const QVector3D& at, float radius, const QVector3D& color) const {
    renderer->mesh(sphere, Geom::sphere_at(at, radius), color, nullptr, alpha, 3);
  }

  void point(const QVector3D& base,
             const QVector3D& apex,
             float radius,
             const QVector3D& color) const {
    renderer->mesh(
        cone, Geom::cone_from_to(base, apex, radius), color, nullptr, alpha, 3);
  }
};

// The frame a weapon is drawn in: `up` along its length, `side` across its
// flat, both turning with the spin.
struct Frame {
  QVector3D base;
  QVector3D up;
  QVector3D side;
};

// A sword standing on its point: the blade below, swelling and narrowing in
// three lengths, the guard across, grip and pommel above.
void draw_sword(const Pen& pen,
                const CommanderWeaponShape& shape,
                const Frame& f,
                float s) {
  const float length = shape.length * s;
  const float half_width = shape.width * 0.5F * s;
  const QVector3D tip = f.base;
  const QVector3D guard = tip + f.up * length;
  const std::array<float, 4> stations{
      0.0F, 1.0F - 0.86F, 1.0F - shape.taper_bias, 1.0F};
  const std::array<float, 4> widths{
      std::max(0.08F, shape.tip_width_scale), 0.6F, shape.mid_width_scale, 1.0F};
  // A curved blade bows to one side along its length.
  const auto bow = [&](float t) {
    return f.side * (shape.curve * s * 4.0F * t * (1.0F - t));
  };
  for (std::size_t i = 0; i + 1 < stations.size(); ++i) {
    const float t0 = stations[i];
    const float t1 = stations[i + 1];
    const QVector3D a = tip + f.up * (length * t0) + bow(t0);
    const QVector3D b = tip + f.up * (length * t1) + bow(t1);
    const float w = half_width * 0.5F * (widths[i] + widths[i + 1]);
    pen.box(a, b, f.side, w, 0.009F * s, shape.primary);
  }
  const float guard_half = std::max(0.05F, shape.guard_half_width) * s;
  pen.box(guard - f.side * guard_half,
          guard + f.side * guard_half,
          f.up,
          0.018F * s,
          0.018F * s,
          shape.primary * 0.78F);
  const float grip = 0.13F * s;
  const QVector3D top = guard + f.up * grip;
  pen.rod(guard, top, 0.017F * s, shape.secondary);
  pen.ball(top + f.up * (0.012F * s),
           std::max(0.03F, shape.pommel_radius) * s,
           shape.primary * 0.82F);
}

// A spear upright on its butt: shaft, a collar where the head is set, and the
// head pointing at the sky.
void draw_spear(const Pen& pen,
                const CommanderWeaponShape& shape,
                const Frame& f,
                float s) {
  const float length = shape.length * s;
  const float head = shape.head_length * s;
  const float radius = std::max(0.012F, shape.width * 0.5F) * s;
  const QVector3D socket = f.base + f.up * (length - head);
  pen.rod(f.base, socket, radius, shape.secondary);
  pen.rod(socket - f.up * (0.03F * s),
          socket + f.up * (0.02F * s),
          radius * 1.35F,
          shape.primary * 0.7F,
          3);
  pen.point(socket, socket + f.up * head, radius * 2.4F, shape.primary);
}

// A bow stood on one tip: the limbs a bent rod, recurved at the ends, and the
// string straight between them.
void draw_bow(const Pen& pen,
              const CommanderWeaponShape& shape,
              const Frame& f,
              float s) {
  const float half = std::clamp(shape.length, 0.6F, 1.8F) * 0.5F * s;
  const float depth = std::clamp(shape.curve, 0.1F, 0.45F) * s;
  const float recurve = std::clamp(shape.recurve - 1.0F, 0.0F, 0.8F);
  const float radius = std::max(0.014F, shape.width * 0.5F) * s;
  const QVector3D centre = f.base + f.up * half;
  constexpr int k_segments = 12;
  QVector3D previous;
  for (int i = 0; i <= k_segments; ++i) {
    const float t = -1.0F + 2.0F * static_cast<float>(i) / k_segments;
    float bend = depth * (1.0F - t * t);
    // Recurved tips turn back past the string.
    bend -= depth * recurve * std::pow(std::abs(t), 6.0F);
    const QVector3D point = centre + f.up * (t * half) + f.side * bend;
    if (i > 0) {
      pen.rod(previous, point, radius, shape.primary);
    }
    previous = point;
  }
  const QVector3D tip_a = centre - f.up * half - f.side * (depth * recurve);
  const QVector3D tip_b = centre + f.up * half - f.side * (depth * recurve);
  pen.rod(tip_a, tip_b, 0.006F * s, shape.secondary);
  pen.box(centre + f.side * (depth - 0.05F * s),
          centre + f.side * (depth + 0.02F * s),
          f.up,
          radius * 1.5F,
          radius * 1.2F,
          shape.primary * 0.6F,
          0);
}

// Draws the weapon in `f` and returns how tall it stands.
auto draw_weapon(const Pen& pen,
                 const CommanderWeaponShape& shape,
                 const Frame& f,
                 float s) -> float {
  switch (shape.kind) {
  case CommanderWeaponShape::Kind::Sword:
    draw_sword(pen, shape, f, s);
    return (shape.length + 0.2F) * s;
  case CommanderWeaponShape::Kind::Spear:
    draw_spear(pen, shape, f, s);
    return shape.length * s;
  case CommanderWeaponShape::Kind::Bow:
    draw_bow(pen, shape, f, s);
    return std::clamp(shape.length, 0.6F, 1.8F) * s;
  }
  return shape.length * s;
}

// Part of a pickup spent with the weapon in flight to the commander's hand;
// the burst of light follows as it arrives.
constexpr float k_pickup_flight = 0.45F;
constexpr float k_hand_height = 0.85F;

// The weapon rising off the ground and into the hand of the commander who
// took it: up in a short arc, spinning, shrinking as he closes his grip.
void draw_pickup_flight(const Pen& base_pen,
                        const Game::Systems::WeaponPickupView& pickup,
                        float time) {
  const float u = std::clamp(pickup.progress / k_pickup_flight, 0.0F, 1.0F);
  if (u >= 1.0F) {
    return;
  }
  const auto shape = commander_weapon_shape(pickup.visual);
  if (!shape.has_value()) {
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
  Pen pen = base_pen;
  pen.alpha = 1.0F - std::clamp((u - 0.8F) / 0.2F, 0.0F, 1.0F);
  // Centred on its middle, so it turns about itself as it flies.
  const float half = shape->length * s * 0.5F;
  const Frame frame{
      at - QVector3D(0.0F, half, 0.0F), QVector3D(0.0F, 1.0F, 0.0F), side};
  (void)draw_weapon(pen, *shape, frame, s);
  base_pen.renderer->metal_spark(at,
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
  const auto* resources = renderer->resources();
  Mesh* cube = resources != nullptr ? resources->unit() : nullptr;
  if (cube == nullptr) {
    cube = get_unit_cube();
  }
  Mesh* cylinder = get_unit_cylinder();
  Mesh* sphere = get_unit_sphere();
  Mesh* cone = get_unit_cone();

  const float time = renderer->get_animation_time();
  const CameraVisibility camera_visibility{renderer->camera()};
  const auto& world_view = renderer->world_view();
  const auto fog =
      world_view.has_visibility() ? world_view.visibility()->snapshot_ptr() : nullptr;

  for (const auto& pickup : effects.weapon_pickups) {
    draw_pickup_flight(Pen{renderer, cube, cylinder, sphere, cone, 1.0F}, pickup, time);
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
    const auto shape = commander_weapon_shape(drop.visual);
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

    if (!shape.has_value()) {
      continue;
    }
    // Upright, a hand's breadth off the ground, turning slowly about its own
    // length and breathing up and down, so it is seen from any side.
    const float spin =
        time * k_spin_radians_per_second + drop_hash(drop.seed, 3U) * 6.2831F;
    const QVector3D side(std::cos(spin), 0.0F, std::sin(spin));
    const float s = k_ground_scale * (0.85F + 0.15F * appear);
    const float bob = k_hover_height + k_bob_height * std::sin(time * 1.7F + phase);
    const Frame frame{
        at + QVector3D(0.0F, bob * appear, 0.0F), QVector3D(0.0F, 1.0F, 0.0F), side};
    const Pen pen{renderer, cube, cylinder, sphere, cone, std::max(0.2F, appear)};
    const float height = draw_weapon(pen, *shape, frame, s);
    const QVector3D rest = frame.base + QVector3D(0.0F, height * 0.5F, 0.0F);

    // A thin column of light rising from it, well above the heads of any
    // crowd around it, so a weapon lying among soldiers is still found.
    for (int rise = 0; rise < k_column_motes; ++rise) {
      const float climb = std::fmod(time * 0.45F + phase * 0.16F +
                                        static_cast<float>(rise) / k_column_motes,
                                    1.0F);
      const float fade = std::sin(climb * std::numbers::pi_v<float>);
      renderer->metal_spark(
          frame.base + QVector3D(0.0F, height + climb * k_column_height, 0.0F),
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
          frame.base + around,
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
    switch (shape->glow) {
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
