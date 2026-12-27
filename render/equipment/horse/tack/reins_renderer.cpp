#include "render/equipment/horse/tack/reins_renderer.h"

#include <array>

#include "animation/rig/mounted_seat.h"
#include "render/creature/horse/horse_spec.h"
#include "render/equipment/equipment_submit.h"
#include "render/equipment/horse/horse_attachment_archetype.h"
#include "render/equipment/horse/tack/tack_mesh.h"

namespace Render::GL {

namespace {

constexpr std::uint8_t k_rein_slot = 0U;

auto make_rein(float side) -> std::unique_ptr<Mesh> {
  // Both reins collect at the rider's left hand. Keep some slack over
  // the shoulders so the straps can bend as the head nods.
  std::array<QVector3D, 12> const path{{
      {-0.086F + side * 0.012F, 1.617F, 0.036F},
      Animation::Rig::MountedSeat::rein_grip + QVector3D(side * 0.010F, 0.0F, 0.0F),
      {-0.085F + side * 0.009F, 1.734F, 0.152F},
      {-0.063F + side * 0.015F, 1.683F, 0.235F},
      {side * 0.116F, 1.664F, 0.311F},
      {side * 0.184F, 1.612F, 0.403F},
      {side * 0.218F, 1.529F, 0.549F},
      {side * 0.213F, 1.477F, 0.695F},
      {side * 0.196F, 1.465F, 0.835F},
      {side * 0.171F, 1.488F, 0.978F},
      {side * 0.138F, 1.541F, 1.087F},
      bridle_ring(side),
  }};
  return make_tack_strap(path,
                         horse_baseline_back_center_frame().origin,
                         {0.0F, 1.0F, 0.0F},
                         0.018F,
                         0.009F,
                         3U);
}

} // namespace

auto reins_archetype() -> const RenderArchetype& {
  static const RenderArchetype archetype = [] {
    static const auto left = make_rein(-1.0F);
    static const auto right = make_rein(1.0F);
    RenderArchetypeBuilder builder("horse_reins");
    for (auto* rein : {left.get(), right.get()}) {
      builder.add_palette_mesh(rein, {}, k_rein_slot, nullptr, 1.0F, 4);
    }
    return std::move(builder).build();
  }();
  return archetype;
}

auto reins_fill_role_colors(const HorseVariant& variant,
                            QVector3D* out,
                            std::size_t max) -> std::uint32_t {
  if (max < k_reins_role_count) {
    return 0;
  }
  out[0] = variant.tack_color * 0.48F;
  return k_reins_role_count;
}

auto reins_make_static_attachment(std::uint16_t socket_bone_index,
                                  std::uint8_t base_role_byte,
                                  const HorseAttachmentFrame& bind_pose_frame)
    -> Render::Creature::StaticAttachmentSpec {
  auto spec = make_static_attachment_spec_from_horse_renderer(
      reins_archetype(), socket_bone_index, bind_pose_frame);
  spec.palette_role_remap[k_rein_slot] = base_role_byte;
  spec.span_end_bone = static_cast<std::uint16_t>(Render::Horse::HorseBone::Head);
  return spec;
}

void ReinsRenderer::submit(const DrawContext& ctx,
                           const HorseBodyFrames& frames,
                           const HorseVariant& variant,
                           const HorseAnimationContext&,
                           EquipmentBatch& batch) {
  std::array<QVector3D, k_reins_role_count> palette{};
  reins_fill_role_colors(variant, palette.data(), palette.size());
  append_equipment_archetype(
      batch,
      reins_archetype(),
      frames.back_center.make_local_transform(ctx.model, QVector3D(), 1.0F),
      palette);
}

} // namespace Render::GL
