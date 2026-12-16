#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include "animation/rig/horse_attachment_frames.h"
#include "render/cache/static_attachment_spec.h"
#include "render/equipment/equipment_submit.h"
#include "render/frame/draw_context.h"

namespace Render::GL {

auto horse_baseline_back_center_frame() noexcept -> HorseAttachmentFrame;

auto horse_baseline_barrel_frame() noexcept -> HorseAttachmentFrame;

auto horse_baseline_chest_frame() noexcept -> HorseAttachmentFrame;

auto horse_baseline_rump_frame() noexcept -> HorseAttachmentFrame;

auto horse_baseline_neck_base_frame() noexcept -> HorseAttachmentFrame;

auto horse_baseline_head_frame() noexcept -> HorseAttachmentFrame;

auto horse_baseline_muzzle_frame() noexcept -> HorseAttachmentFrame;

inline void
append_horse_attachment_archetype(EquipmentBatch& batch,
                                  const DrawContext& ctx,
                                  const HorseAttachmentFrame& frame,
                                  const RenderArchetype& archetype,
                                  std::span<const QVector3D> palette = {},
                                  Texture* default_texture = nullptr,
                                  float alpha_multiplier = 1.0F,
                                  RenderArchetypeLod lod = RenderArchetypeLod::Full) {
  append_equipment_archetype(
      batch,
      archetype,
      frame.make_local_transform(ctx.model, QVector3D(0.0F, 0.0F, 0.0F), 1.0F),
      palette,
      default_texture,
      alpha_multiplier,
      lod);
}

inline auto make_static_attachment_spec_from_horse_renderer(
    const RenderArchetype& archetype,
    std::uint16_t socket_bone_index,
    const HorseAttachmentFrame& bind_pose_frame)
    -> Render::Creature::StaticAttachmentSpec {
  Render::Creature::StaticAttachmentSpec spec;
  spec.archetype = &archetype;
  spec.socket_bone_index = socket_bone_index;
  spec.uniform_scale = 1.0F;

  // The skinning palette already contains the inverse bind transform.
  // Bake each attachment into the same model space as the horse mesh.
  spec.local_offset = bind_pose_frame.make_local_transform({}, {}, 1.0F);
  return spec;
}

} // namespace Render::GL
