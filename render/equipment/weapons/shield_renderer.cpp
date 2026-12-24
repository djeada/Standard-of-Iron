#include "render/equipment/weapons/shield_renderer.h"

#include <QMatrix4x4>
#include <QVector2D>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "render/creature/humanoid/asset/bind_skeleton.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/equipment/attachment_builder.h"
#include "render/equipment/equipment_archetype_helpers.h"
#include "render/equipment/equipment_submit.h"
#include "render/equipment/weapons/shield_anchor.h"
#include "render/equipment/weapons/shield_board.h"
#include "render/equipment/weapons/weapon_forge.h"
#include "render/frame/render_archetype.h"

namespace Render::GL {

auto create_shield_grip(float x, float depth, float slope) -> std::unique_ptr<Mesh> {
  // A leather-wrapped bar bends forward outside the knuckles. Flare
  // both ends against the back of the board in the same draw as the bar.
  struct Ring {
    QVector3D centre;
    float radius;
  };
  std::array<Ring, 8> const rings{{
      {{-x, 0.0F, depth}, 0.021F},
      {{-x + 0.014F * slope, 0.0F, depth - 0.014F}, 0.014F},
      {{-0.073F, 0.0F, 0.014F}, 0.012F},
      {{-0.055F, 0.0F, 0.0F}, 0.012F},
      {{0.055F, 0.0F, 0.0F}, 0.012F},
      {{0.073F, 0.0F, 0.014F}, 0.012F},
      {{x - 0.014F * slope, 0.0F, depth - 0.014F}, 0.014F},
      {{x, 0.0F, depth}, 0.021F},
  }};
  constexpr unsigned int sides = 8U;
  std::vector<Vertex> vertices;
  std::vector<unsigned int> indices;
  vertices.reserve(rings.size() * sides);
  indices.reserve((rings.size() - 1) * sides * 6);
  constexpr QVector3D up{0.0F, 1.0F, 0.0F};
  for (unsigned int i = 0; i < rings.size(); ++i) {
    auto const& prev = rings[i > 0 ? i - 1 : i];
    auto const& next = rings[i + 1 < rings.size() ? i + 1 : i];
    auto const side =
        QVector3D::crossProduct(next.centre - prev.centre, up).normalized();
    for (unsigned int j = 0; j < sides; ++j) {
      float const u = static_cast<float>(j) / sides;
      float const angle = 2.0F * std::numbers::pi_v<float> * u;
      auto const n = up * std::cos(angle) + side * std::sin(angle);
      auto const p = rings[i].centre + rings[i].radius * n;
      vertices.push_back({{p.x(), p.y(), p.z()},
                          {n.x(), n.y(), n.z()},
                          {u, static_cast<float>(i) / (rings.size() - 1)}});
      if (i > 0) {
        auto const a = (i - 1) * sides + j;
        auto const b = (i - 1) * sides + (j + 1) % sides;
        indices.insert(indices.end(), {a, b, a + sides, b, b + sides, a + sides});
      }
    }
  }
  return std::make_unique<Mesh>(vertices, indices);
}

namespace {

enum ShieldPaletteSlot : std::uint8_t {
  k_shield_slot = 0U,
  k_back_slot = 1U,
  k_trim_slot = 2U,
  k_inner_ring_slot = 3U,
  k_metal_slot = 4U,
  k_grip_slot = 5U,
};

constexpr float k_scale_factor = 3.2F;
constexpr float k_board_back = -0.005F;
constexpr QVector3D k_grip_centre{0.0F, -0.02F, -0.065F};
constexpr float k_pi = std::numbers::pi_v<float>;

// Four running curls of the La Tene kind, one in each quarter.
void paint_curls(ShieldInlay& paint, const QVector2D& half_size) {
  for (float const side : {-1.0F, 1.0F}) {
    for (float const end : {-1.0F, 1.0F}) {
      QVector2D const eye(side * 0.47F * half_size.x(), end * 0.46F * half_size.y());
      paint.strip(20, [&](float t) {
        float const angle = k_pi * (1.45F * t - 0.40F);
        float const reach = half_size.x() * std::lerp(0.42F, 0.10F, t);
        float const broad = half_size.x() * 0.125F * std::sin(k_pi * std::pow(t, 0.7F));
        QVector2D const ray(side * end * std::sin(angle), std::cos(angle));
        QVector2D const turned(ray.x(), ray.y() * end);
        return ShieldInlay::Edge{eye + turned * (reach - broad),
                                 eye + turned * (reach + broad)};
      });
    }
  }
}

// Eight broad rays that narrow towards the rim.
void paint_rays(ShieldInlay& paint, const QVector2D& half_size) {
  constexpr int k_rays = 8;
  for (int ray = 0; ray < k_rays; ++ray) {
    float const angle = 2.0F * k_pi * (static_cast<float>(ray) + 0.5F) / k_rays;
    QVector2D const along(std::cos(angle), std::sin(angle));
    QVector2D const across(-along.y(), along.x());
    paint.strip(5, [&](float t) {
      QVector2D const middle = along * std::lerp(0.30F, 0.84F, t);
      QVector2D const broad = across * (0.092F * (1.0F - t));
      return ShieldInlay::Edge{(middle - broad) * half_size,
                               (middle + broad) * half_size};
    });
  }
}

auto forged_shield(const ShieldRenderConfig& config) -> const ForgedWeapon& {
  auto const pattern = std::tuple(
      config.shield_radius, config.shield_aspect, config.dome_depth, config.has_spine);
  return forged_once(pattern, [&](const auto&) {
    float const width = config.shield_radius * k_scale_factor;
    QVector2D const half_size(width, width * config.shield_aspect);
    float const smaller = std::min(half_size.x(), half_size.y());
    float const dome = smaller * config.dome_depth;
    ShieldBoard const board(
        half_size,
        2.0F,
        [=](float x, float y) {
          float const u = x / half_size.x();
          float const v = y / half_size.y();
          return 0.006F + dome * std::max(0.0F, 1.0F - u * u - v * v);
        },
        [](float, float) { return k_board_back; });

    WeaponForge forge{{0.0F, 0.0F, 1.0F}};
    board.forge_planks(forge, k_shield_slot, k_back_slot);
    board.forge_rim(forge, k_trim_slot, 0.013F, 0.0F, 2.0F * k_pi);
    auto paint = board.paint();
    if (config.has_spine) {
      paint_curls(paint, half_size);
      board.forge_spine(forge, k_inner_ring_slot);
      board.forge_winged_boss(forge, k_metal_slot, {smaller * 0.50F, smaller * 0.30F});
    } else {
      paint_rays(paint, half_size);
      float const boss = smaller * 0.25F;
      forge.bead(
          k_metal_slot, board.face_point(0.0F, 0.0F), {boss, boss, boss * 0.80F});
      forge.bead(k_metal_slot,
                 board.face_point(0.0F, 0.0F, boss * 0.80F),
                 {boss * 0.26F, boss * 0.26F, boss * 0.40F});
    }
    forge.weld(k_trim_slot, *paint.mesh());
    forge.weld(k_grip_slot,
               *create_shield_grip(0.096F, k_board_back + 0.0025F - k_grip_centre.z()),
               k_grip_centre);
    return std::move(forge).finish("shield_" + std::to_string(config.shield_radius) +
                                   "_" + std::to_string(config.shield_aspect) + "_" +
                                   std::to_string(config.dome_depth) +
                                   (config.has_spine ? "_spined" : "_rayed"));
  });
}

auto shield_basis_transform(const QMatrix4x4& parent,
                            const AttachmentFrame& shield_frame) -> QMatrix4x4 {
  return parent * attachment_frame_transform(shield_frame);
}

auto shield_local_pose() -> QMatrix4x4 {
  return shield_pose_at_grip(k_grip_centre);
}

} // namespace

ShieldRenderer::ShieldRenderer(ShieldRenderConfig config)
    : m_base(config) {
}

void ShieldRenderer::render(const DrawContext& ctx,
                            const BodyFrames& frames,
                            const HumanoidPalette& palette,
                            const HumanoidAnimationContext& anim,
                            EquipmentBatch& batch) {
  submit(m_base, ctx, frames, palette, anim, batch);
}

void ShieldRenderer::submit(const ShieldRenderConfig& m_config,
                            const DrawContext& ctx,
                            const BodyFrames& frames,
                            const HumanoidPalette& palette,
                            const HumanoidAnimationContext&,
                            EquipmentBatch& batch) {
  std::array<QVector3D, k_shield_role_count> palette_slots{};
  (void)shield_fill_role_colors(
      palette, m_config, palette_slots.data(), palette_slots.size());
  AttachmentFrame const shield_frame = resolve_left_shield_frame(frames);
  QMatrix4x4 pose_adjustment;
  if (frames.shield_l.radius > 0.0F) {
    pose_adjustment = bind_left_shield_pose_calibration();
  }
  append_equipment_archetype(batch,
                             forged_shield(m_config).archetype,
                             shield_basis_transform(ctx.model, shield_frame) *
                                 pose_adjustment * shield_local_pose(),
                             palette_slots);
}

auto shield_fill_role_colors(const HumanoidPalette& palette,
                             const ShieldRenderConfig& config,
                             QVector3D* out,
                             std::size_t max) -> std::uint32_t {
  if (max < k_shield_role_count) {
    return 0;
  }
  out[k_shield_slot] = palette.team_cloth * 0.82F + config.shield_color * 0.18F;
  out[k_back_slot] = palette.leather * 0.8F;
  out[k_trim_slot] = config.trim_color * 0.95F;
  out[k_inner_ring_slot] = palette.leather * 0.90F;
  out[k_metal_slot] = config.metal_color;
  out[k_grip_slot] = palette.leather;
  return k_shield_role_count;
}

auto shield_make_static_attachment(const ShieldRenderConfig& config,
                                   std::uint8_t base_role_byte)
    -> Render::Creature::StaticAttachmentSpec {
  constexpr auto k_bone = Render::Humanoid::HumanoidBone::HandL;
  QMatrix4x4 const bind_bone =
      Render::Humanoid::humanoid_bind_palette()[static_cast<std::size_t>(k_bone)];
  auto const& bind_shield = Render::Humanoid::humanoid_bind_body_frames().shield_l;
  QMatrix4x4 const bind_socket = attachment_frame_transform(bind_shield);
  auto spec = Render::Equipment::build_socket_static_attachment({
      .archetype = &forged_shield(config).archetype,
      .socket_bone_index = static_cast<std::uint16_t>(k_bone),
      .bind_bone_transform = bind_bone,
      .bind_socket_transform = bind_socket,
      .mesh_from_socket = bind_left_shield_pose_calibration() * shield_local_pose(),
  });
  spec.grip = Render::Creature::AttachmentGrip::Crossbar;
  for (std::uint8_t slot = 0; slot < k_shield_role_count; ++slot) {
    spec.palette_role_remap[slot] = static_cast<std::uint8_t>(base_role_byte + slot);
  }
  polish_metal_slots(spec, {k_metal_slot});
  return spec;
}

} // namespace Render::GL
