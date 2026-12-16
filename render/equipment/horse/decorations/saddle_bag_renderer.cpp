#include "render/equipment/horse/decorations/saddle_bag_renderer.h"

#include <array>

#include "render/equipment/equipment_submit.h"
#include "render/equipment/horse/horse_attachment_archetype.h"
#include "render/equipment/horse/tack/tack_mesh.h"
#include "render/frame/render_archetype.h"
#include "render/geom/primitives.h"

namespace Render::GL {

namespace {

enum SaddleBagPaletteSlot : std::uint8_t {
  k_bag_slot = 0U,
  k_strap_slot = 1U,
};

auto make_bag_strap(float side) -> std::unique_ptr<Mesh> {
  std::array<QVector3D, 7> const path{{
      {side * 0.13F, 1.601F, -0.332F},
      {side * 0.230F, 1.543F, -0.351F},
      {side * 0.308F, 1.496F, -0.376F},
      {side * 0.364F, 1.456F, -0.380F},
      {side * 0.393F, 1.399F, -0.380F},
      {side * 0.387F, 1.325F, -0.380F},
      {side * 0.356F, 1.273F, -0.380F},
  }};
  return make_tack_strap(path,
                         horse_baseline_back_center_frame().origin,
                         {0.0F, 0.0F, 1.0F},
                         0.039F,
                         0.010F);
}

} // namespace

auto saddle_bag_archetype() -> const RenderArchetype& {
  static const RenderArchetype archetype = [] {
    RenderArchetypeBuilder builder("horse_saddle_bags");
    static const auto left = make_bag_strap(-1.0F);
    static const auto right = make_bag_strap(1.0F);
    for (float side : {-1.0F, 1.0F}) {
      auto const centre = QVector3D(side * 0.317F, 1.369F, -0.380F) -
                          horse_baseline_back_center_frame().origin;
      builder.add_palette_mesh(get_unit_sphere(6, 10),
                               box_local_model(centre, {0.074F, 0.123F, 0.122F}),
                               k_bag_slot,
                               nullptr,
                               1.0F,
                               4);
      builder.add_palette_mesh(
          side < 0.0F ? left.get() : right.get(), {}, k_strap_slot, nullptr, 1.0F, 4);
    }
    return std::move(builder).build();
  }();
  return archetype;
}

auto saddle_bag_fill_role_colors(const HorseVariant& variant,
                                 QVector3D* out,
                                 std::size_t max) -> std::uint32_t {
  if (max < k_saddle_bag_role_count) {
    return 0;
  }
  out[k_bag_slot] = variant.saddle_color * 0.85F;
  out[k_strap_slot] = variant.tack_color * 0.45F;
  return k_saddle_bag_role_count;
}

auto saddle_bag_make_static_attachment(std::uint16_t socket_bone_index,
                                       std::uint8_t base_role_byte,
                                       const HorseAttachmentFrame& bind_pose_frame)
    -> Render::Creature::StaticAttachmentSpec {
  auto spec = make_static_attachment_spec_from_horse_renderer(
      saddle_bag_archetype(), socket_bone_index, bind_pose_frame);
  spec.palette_role_remap[k_bag_slot] =
      static_cast<std::uint8_t>(base_role_byte + k_bag_slot);
  spec.palette_role_remap[k_strap_slot] =
      static_cast<std::uint8_t>(base_role_byte + k_strap_slot);
  return spec;
}

void SaddleBagRenderer::submit(const DrawContext& ctx,
                               const HorseBodyFrames& frames,
                               const HorseVariant& variant,
                               const HorseAnimationContext&,
                               EquipmentBatch& batch) {
  QVector3D const bag_color = variant.saddle_color * 0.85F;
  std::array<QVector3D, 2> const palette{bag_color, variant.tack_color * 0.45F};
  append_horse_attachment_archetype(
      batch, ctx, frames.back_center, saddle_bag_archetype(), palette);
}

} // namespace Render::GL
