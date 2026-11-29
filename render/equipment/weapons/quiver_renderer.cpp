#include "render/equipment/weapons/quiver_renderer.h"

#include <array>
#include <cmath>
#include <deque>
#include <string>

#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/runtime/humanoid_math.h"
#include "render/equipment/attachment_builder.h"
#include "render/equipment/equipment_cache_key.h"
#include "render/equipment/equipment_submit.h"
#include "render/equipment/generated_equipment.h"
#include "render/equipment/oriented_archetype_utils.h"
#include "render/equipment/weapons/arrow_archetype_utils.h"
#include "render/frame/draw_context.h"
#include "render/math/creature_math_utils.h"
#include "render/math/math_utils.h"
#include "render/math/render_constants.h"

namespace Render::GL {

using Render::GL::HashXorShift::k_golden_ratio;

namespace {

enum QuiverPaletteSlot : std::uint8_t {
  k_leather_slot = 0U,
  k_wood_slot = 1U,
  k_fletching_slot = 2U,
};

auto waist_basis_point(const AttachmentFrame& waist,
                       const QVector3D& local) -> QVector3D {
  return waist.origin + waist.right * local.x() + waist.up * local.y() +
         waist.forward * local.z();
}

auto waist_basis_transform(const QMatrix4x4& parent,
                           const AttachmentFrame& waist,
                           const QVector3D& local_origin) -> QMatrix4x4 {
  QMatrix4x4 local;
  local.setColumn(0, QVector4D(waist.right, 0.0F));
  local.setColumn(1, QVector4D(waist.up, 0.0F));
  local.setColumn(2, QVector4D(waist.forward, 0.0F));
  local.setColumn(3, QVector4D(waist_basis_point(waist, local_origin), 1.0F));
  return parent * local;
}

auto quiver_body_archetype(const QuiverRenderConfig& config) -> const RenderArchetype& {
  struct CachedArchetype {
    int radius_key{0};
    int material_id{0};
    RenderArchetype archetype;
  };

  static std::deque<CachedArchetype> cache;
  int const radius_key = equipment_key(config.quiver_radius);
  for (const auto& entry : cache) {
    if (entry.radius_key == radius_key && entry.material_id == config.material_id) {
      return entry.archetype;
    }
  }

  QVector3D const foot(0.0F, -0.25F, 0.05F);
  QVector3D const mouth(0.0F, 0.15F, -0.10F);
  QVector3D const axis = (mouth - foot).normalized();
  float const radius = config.quiver_radius;
  std::array const primitives{
      generated_cylinder(foot, mouth, radius, k_leather_slot, 1.0F, config.material_id),
      generated_cylinder(foot, foot + axis * 0.035F, radius * 1.06F, k_wood_slot),
      generated_cylinder(mouth - axis * 0.025F, mouth, radius * 1.09F, k_wood_slot),
  };
  cache.push_back({radius_key,
                   config.material_id,
                   build_generated_equipment_archetype(
                       "quiver_body_" + std::to_string(radius_key), primitives)});
  return cache.back().archetype;
}

auto quiver_palette(const QuiverRenderConfig& config,
                    const HumanoidPalette& palette) -> std::array<QVector3D, 3> {
  return {palette.leather, palette.wood, config.fletching_color};
}

void append_quiver_arrow(EquipmentBatch& batch,
                         const DrawContext& ctx,
                         const AttachmentFrame& waist,
                         const QuiverRenderConfig& config,
                         std::span<const QVector3D> palette,
                         const QVector3D& q_top_local,
                         const QVector3D& shaft_local_end) {
  QVector3D const arrow_origin = waist_basis_point(waist, q_top_local);
  QVector3D const shaft_tip = waist_basis_point(waist, q_top_local + shaft_local_end);
  QVector3D const shaft_axis = shaft_tip - arrow_origin;

  auto shaft_palette = std::array{palette[k_wood_slot]};
  append_equipment_archetype(
      batch,
      arrow_shaft_archetype(0.010F, config.material_id, "quiver_shaft"),
      oriented_segment_transform(ctx.model, arrow_origin, shaft_axis),
      shaft_palette);
  append_equipment_archetype(
      batch,
      arrow_fletching_archetype(0.025F, config.material_id, "quiver_fletching"),
      oriented_segment_transform(
          ctx.model, shaft_tip, -shaft_axis.normalized() * 0.055F),
      palette);
}

} // namespace

QuiverRenderer::QuiverRenderer(QuiverRenderConfig config)
    : m_config(config) {
}

void QuiverRenderer::render(const DrawContext& ctx,
                            const BodyFrames& frames,
                            const HumanoidPalette& palette,
                            const HumanoidAnimationContext& anim,
                            EquipmentBatch& batch) {
  submit(m_config, ctx, frames, palette, anim, batch);
}

void QuiverRenderer::submit(const QuiverRenderConfig& config,
                            const DrawContext& ctx,
                            const BodyFrames& frames,
                            const HumanoidPalette& palette,
                            const HumanoidAnimationContext&,
                            EquipmentBatch& batch) {
  const AttachmentFrame& waist = frames.waist;
  if (waist.radius <= 0.0F) {
    return;
  }

  QVector3D const quiver_pos_local(waist.radius * 0.9F + 0.15F, -0.10F, 0.0F);
  QVector3D const q_top_local = quiver_pos_local + QVector3D(0.0F, 0.15F, -0.10F);
  auto const palette_slots = quiver_palette(config, palette);

  append_equipment_archetype(batch,
                             quiver_body_archetype(config),
                             waist_basis_transform(ctx.model, waist, quiver_pos_local),
                             palette_slots);

  uint32_t seed = 0U;
  if (ctx.entity != nullptr) {
    seed = Render::Creature::stable_entity_seed(ctx.entity->get_id());
  }

  float const j = (hash_01(seed) - 0.5F) * 0.04F;
  float const k = (hash_01(seed ^ k_golden_ratio) - 0.5F) * 0.04F;

  append_quiver_arrow(batch,
                      ctx,
                      waist,
                      config,
                      palette_slots,
                      q_top_local,
                      QVector3D(j - 0.015F, 0.16F, k - 0.055F));

  if (config.num_arrows >= 2) {
    append_quiver_arrow(batch,
                        ctx,
                        waist,
                        config,
                        palette_slots,
                        q_top_local,
                        QVector3D(0.025F - j, 0.13F, -0.016F - k));
  }
}

auto quiver_fill_role_colors(const HumanoidPalette& palette,
                             const QuiverRenderConfig& config,
                             QVector3D* out,
                             std::size_t max) -> std::uint32_t {
  if (max < k_quiver_role_count) {
    return 0;
  }
  out[k_leather_slot] = palette.leather;
  out[k_wood_slot] = palette.wood;
  out[k_fletching_slot] = config.fletching_color;
  return k_quiver_role_count;
}

auto quiver_make_static_attachments(const QuiverRenderConfig& config,
                                    std::uint16_t socket_bone_index,
                                    std::uint8_t base_role_byte)
    -> std::array<Render::Creature::StaticAttachmentSpec, 5> {
  const AttachmentFrame& bw = Render::Humanoid::humanoid_bind_body_frames().waist;
  QVector3D const quiver_pos_local(bw.radius * 0.9F + 0.15F, -0.10F, 0.0F);
  QVector3D const q_top_local = quiver_pos_local + QVector3D(0.0F, 0.15F, -0.10F);

  auto make_spec =
      [&](const RenderArchetype& arch,
          const QMatrix4x4& unit_local_transform,
          std::uint8_t slot0_role,
          std::uint8_t slot2_role) -> Render::Creature::StaticAttachmentSpec {
    auto spec = Render::Equipment::build_static_attachment({
        .archetype = &arch,
        .socket_bone_index = socket_bone_index,
        .unit_local_pose_at_bind = unit_local_transform,
    });
    spec.palette_role_remap[0] = slot0_role;
    spec.palette_role_remap[1] = static_cast<std::uint8_t>(base_role_byte + 1U);
    spec.palette_role_remap[2] = slot2_role;
    return spec;
  };

  const std::uint8_t leather_role = base_role_byte;
  const auto wood_role = static_cast<std::uint8_t>(base_role_byte + 1U);
  const auto fletching_role = static_cast<std::uint8_t>(base_role_byte + 2U);

  QMatrix4x4 const body_transform =
      waist_basis_transform(QMatrix4x4{}, bw, quiver_pos_local);

  QVector3D const shaft1_end_local(-0.015F, 0.16F, -0.055F);
  QVector3D const arrow1_origin_UL = waist_basis_point(bw, q_top_local);
  QVector3D const arrow1_tip_UL = waist_basis_point(bw, q_top_local + shaft1_end_local);
  QMatrix4x4 const shaft1_transform = oriented_segment_transform(
      QMatrix4x4{}, arrow1_origin_UL, arrow1_tip_UL - arrow1_origin_UL);
  QMatrix4x4 const fletching1_transform = oriented_segment_transform(
      QMatrix4x4{},
      arrow1_tip_UL,
      (arrow1_origin_UL - arrow1_tip_UL).normalized() * 0.055F);

  QVector3D const shaft2_end_local(0.025F, 0.13F, -0.016F);
  QVector3D const arrow2_origin_UL = waist_basis_point(bw, q_top_local);
  QVector3D const arrow2_tip_UL = waist_basis_point(bw, q_top_local + shaft2_end_local);
  QMatrix4x4 const shaft2_transform = oriented_segment_transform(
      QMatrix4x4{}, arrow2_origin_UL, arrow2_tip_UL - arrow2_origin_UL);
  QMatrix4x4 const fletching2_transform = oriented_segment_transform(
      QMatrix4x4{},
      arrow2_tip_UL,
      (arrow2_origin_UL - arrow2_tip_UL).normalized() * 0.055F);

  return {
      make_spec(
          quiver_body_archetype(config), body_transform, leather_role, leather_role),
      make_spec(arrow_shaft_archetype(0.010F, config.material_id, "quiver_shaft"),
                shaft1_transform,
                wood_role,
                fletching_role),
      make_spec(
          arrow_fletching_archetype(0.025F, config.material_id, "quiver_fletching"),
          fletching1_transform,
          leather_role,
          fletching_role),
      make_spec(arrow_shaft_archetype(0.010F, config.material_id, "quiver_shaft"),
                shaft2_transform,
                wood_role,
                fletching_role),
      make_spec(
          arrow_fletching_archetype(0.025F, config.material_id, "quiver_fletching"),
          fletching2_transform,
          leather_role,
          fletching_role),
  };
}

} // namespace Render::GL
