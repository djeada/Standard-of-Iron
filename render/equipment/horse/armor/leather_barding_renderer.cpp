#include "render/equipment/horse/armor/leather_barding_renderer.h"

#include <array>

#include "render/equipment/equipment_submit.h"
#include "render/equipment/horse/horse_attachment_archetype.h"
#include "render/equipment/horse/tack/tack_mesh.h"
#include "render/frame/render_archetype.h"

namespace Render::GL {

namespace {

enum LeatherBardingPaletteSlot : std::uint8_t {
  k_barding_slot = 0U,
};

} // namespace

auto leather_barding_chest_archetype() -> const RenderArchetype& {
  static const RenderArchetype archetype = [] {
    RenderArchetypeBuilder builder("horse_leather_barding_chest");
    static const auto collar = make_breastcollar(0.077F);
    builder.add_palette_mesh(collar.get(), {}, k_barding_slot, nullptr, 1.0F, 4);
    return std::move(builder).build();
  }();
  return archetype;
}

auto leather_barding_barrel_archetype() -> const RenderArchetype& {
  static const RenderArchetype archetype = [] {
    RenderArchetypeBuilder builder("horse_leather_barding_barrel");
    static const auto left = make_girth(-1.0F);
    static const auto right = make_girth(1.0F);
    for (auto* strap : {left.get(), right.get()}) {
      builder.add_palette_mesh(strap, {}, k_barding_slot, nullptr, 1.0F, 4);
    }
    return std::move(builder).build();
  }();
  return archetype;
}

auto leather_barding_fill_role_colors(const HorseVariant& variant,
                                      QVector3D* out,
                                      std::size_t max) -> std::uint32_t {
  if (max < k_leather_barding_role_count) {
    return 0;
  }
  out[0] = variant.saddle_color * 0.90F;
  return k_leather_barding_role_count;
}

auto leather_barding_make_static_attachment(const RenderArchetype& archetype,
                                            std::uint16_t socket_bone_index,
                                            std::uint8_t base_role_byte,
                                            const HorseAttachmentFrame& bind_pose_frame)
    -> Render::Creature::StaticAttachmentSpec {
  auto spec = make_static_attachment_spec_from_horse_renderer(
      archetype, socket_bone_index, bind_pose_frame);
  spec.palette_role_remap[k_barding_slot] = base_role_byte;
  return spec;
}

void LeatherBardingRenderer::submit(const DrawContext& ctx,
                                    const HorseBodyFrames& frames,
                                    const HorseVariant& variant,
                                    const HorseAnimationContext&,
                                    EquipmentBatch& batch) {
  std::array<QVector3D, 1> const palette{variant.saddle_color * 0.90F};
  append_horse_attachment_archetype(
      batch, ctx, frames.chest, leather_barding_chest_archetype(), palette);
  append_horse_attachment_archetype(
      batch, ctx, frames.barrel, leather_barding_barrel_archetype(), palette);
}

} // namespace Render::GL
