#include "render/equipment/horse/armor/crupper_renderer.h"

#include <array>

#include "render/equipment/equipment_submit.h"
#include "render/equipment/horse/horse_attachment_archetype.h"
#include "render/equipment/horse/tack/tack_mesh.h"
#include "render/frame/render_archetype.h"
#include "render/geom/primitives.h"

namespace Render::GL {

namespace {

enum CrupperPaletteSlot : std::uint8_t {
  k_armor_slot = 0U,
  k_stud_slot = 1U,
};

auto make_rump_band() -> std::unique_ptr<Mesh> {
  std::array<QVector3D, 13> const path{{
      {-0.182F, 1.571F, -0.297F},
      {-0.276F, 1.485F, -0.391F},
      {-0.330F, 1.337F, -0.467F},
      {-0.313F, 1.279F, -0.546F},
      {-0.259F, 1.256F, -0.615F},
      {-0.144F, 1.243F, -0.664F},
      {0.0F, 1.239F, -0.673F},
      {0.144F, 1.243F, -0.664F},
      {0.259F, 1.256F, -0.615F},
      {0.313F, 1.279F, -0.546F},
      {0.330F, 1.337F, -0.467F},
      {0.276F, 1.485F, -0.391F},
      {0.182F, 1.571F, -0.297F},
  }};
  return make_tack_strap(
      path, horse_baseline_rump_frame().origin, {0.0F, 1.0F, -1.0F}, 0.065F, 0.017F);
}

} // namespace

auto crupper_archetype() -> const RenderArchetype& {
  static const RenderArchetype archetype = [] {
    RenderArchetypeBuilder builder("horse_crupper_barding");
    static const auto band = make_rump_band();
    builder.add_palette_mesh(band.get(), {}, k_armor_slot, nullptr, 1.0F, 4);
    for (float side : {-1.0F, 1.0F}) {
      const auto centre = QVector3D(side * 0.338F, 1.337F, -0.467F) -
                          horse_baseline_rump_frame().origin;
      builder.add_palette_mesh(get_unit_sphere(5, 10),
                               box_local_model(centre, {0.019F, 0.049F, 0.049F}),
                               k_stud_slot,
                               nullptr,
                               1.0F,
                               1);
    }
    return std::move(builder).build();
  }();
  return archetype;
}

auto crupper_fill_role_colors(const HorseVariant& variant,
                              QVector3D* out,
                              std::size_t max) -> std::uint32_t {
  if (max < k_crupper_role_count) {
    return 0;
  }
  const QVector3D armor_color = variant.tack_color * 0.88F;
  out[k_armor_slot] = armor_color;
  out[k_stud_slot] = QVector3D(0.73F, 0.45F, 0.15F);
  return k_crupper_role_count;
}

auto crupper_make_static_attachment(std::uint16_t socket_bone_index,
                                    std::uint8_t base_role_byte,
                                    const HorseAttachmentFrame& bind_pose_frame)
    -> Render::Creature::StaticAttachmentSpec {
  auto spec = make_static_attachment_spec_from_horse_renderer(
      crupper_archetype(), socket_bone_index, bind_pose_frame);
  spec.palette_role_remap[k_armor_slot] =
      static_cast<std::uint8_t>(base_role_byte + k_armor_slot);
  spec.palette_role_remap[k_stud_slot] =
      static_cast<std::uint8_t>(base_role_byte + k_stud_slot);
  return spec;
}

void CrupperRenderer::submit(const DrawContext& ctx,
                             const HorseBodyFrames& frames,
                             const HorseVariant& variant,
                             const HorseAnimationContext&,
                             EquipmentBatch& batch) {
  QVector3D const armor_color = variant.tack_color * 0.88F;
  std::array<QVector3D, 2> const palette{armor_color, QVector3D(0.73F, 0.45F, 0.15F)};
  append_horse_attachment_archetype(
      batch, ctx, frames.rump, crupper_archetype(), palette);
}

} // namespace Render::GL
