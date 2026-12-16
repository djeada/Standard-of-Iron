#include "render/equipment/horse/armor/champion_renderer.h"

#include <array>

#include "render/equipment/equipment_submit.h"
#include "render/equipment/horse/horse_attachment_archetype.h"
#include "render/equipment/horse/tack/tack_mesh.h"
#include "render/frame/render_archetype.h"
#include "render/geom/primitives.h"

namespace Render::GL {

namespace {

enum ChampionPaletteSlot : std::uint8_t {
  k_body_slot = 0U,
  k_trim_slot = 1U,
  k_shadow_slot = 2U,
};

} // namespace

auto champion_archetype() -> const RenderArchetype& {
  static const RenderArchetype archetype = [] {
    RenderArchetypeBuilder builder("horse_champion_barding");
    static const auto collar = make_breastcollar(0.128F);
    builder.add_palette_mesh(collar.get(), {}, k_body_slot, nullptr, 1.0F, 4);
    const QVector3D centre =
        QVector3D(0.0F, 1.171F, 0.741F) - horse_baseline_chest_frame().origin;
    builder.add_palette_mesh(get_unit_sphere(6, 12),
                             box_local_model(centre, {0.095F, 0.095F, 0.027F}),
                             k_trim_slot,
                             nullptr,
                             1.0F,
                             1);
    builder.add_palette_mesh(get_unit_sphere(5, 10),
                             box_local_model(centre + QVector3D(0.0F, 0.0F, 0.021F),
                                             {0.055F, 0.055F, 0.022F}),
                             k_shadow_slot,
                             nullptr,
                             1.0F,
                             1);
    return std::move(builder).build();
  }();
  return archetype;
}

auto champion_fill_role_colors(const HorseVariant& variant,
                               QVector3D* out,
                               std::size_t max) -> std::uint32_t {
  if (max < k_champion_role_count) {
    return 0;
  }
  const QVector3D armor_color = variant.tack_color * 0.82F;
  out[k_body_slot] = armor_color;
  out[k_trim_slot] = QVector3D(0.72F, 0.46F, 0.18F);
  out[k_shadow_slot] = variant.blanket_color;
  return k_champion_role_count;
}

auto champion_make_static_attachment(std::uint16_t socket_bone_index,
                                     std::uint8_t base_role_byte,
                                     const HorseAttachmentFrame& bind_pose_frame)
    -> Render::Creature::StaticAttachmentSpec {
  auto spec = make_static_attachment_spec_from_horse_renderer(
      champion_archetype(), socket_bone_index, bind_pose_frame);
  spec.palette_role_remap[k_body_slot] =
      static_cast<std::uint8_t>(base_role_byte + k_body_slot);
  spec.palette_role_remap[k_trim_slot] =
      static_cast<std::uint8_t>(base_role_byte + k_trim_slot);
  spec.palette_role_remap[k_shadow_slot] =
      static_cast<std::uint8_t>(base_role_byte + k_shadow_slot);
  return spec;
}

void ChampionRenderer::submit(const DrawContext& ctx,
                              const HorseBodyFrames& frames,
                              const HorseVariant& variant,
                              const HorseAnimationContext&,
                              EquipmentBatch& batch) {
  QVector3D const armor_color = variant.tack_color * 0.82F;
  std::array<QVector3D, 3> const palette{
      armor_color, QVector3D(0.72F, 0.46F, 0.18F), variant.blanket_color};
  append_horse_attachment_archetype(
      batch, ctx, frames.chest, champion_archetype(), palette);
}

} // namespace Render::GL
