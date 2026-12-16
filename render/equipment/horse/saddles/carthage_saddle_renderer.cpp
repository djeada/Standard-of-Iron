#include "render/equipment/horse/saddles/carthage_saddle_renderer.h"

#include <array>

#include "render/equipment/equipment_submit.h"
#include "render/equipment/horse/horse_attachment_archetype.h"
#include "render/equipment/horse/tack/tack_mesh.h"
#include "render/frame/render_archetype.h"

namespace Render::GL {

namespace {

enum CarthageSaddlePaletteSlot : std::uint8_t {
  k_saddle_slot = 0U,
};

} // namespace

auto carthage_saddle_archetype() -> const RenderArchetype& {
  static const RenderArchetype archetype = [] {
    RenderArchetypeBuilder builder("carthage_horse_saddle");
    add_saddle_seat(builder, k_saddle_slot, 0.230F, 0.278F, 0.103F);
    return std::move(builder).build();
  }();
  return archetype;
}

auto carthage_saddle_fill_role_colors(const HorseVariant& variant,
                                      QVector3D* out,
                                      std::size_t max) -> std::uint32_t {
  if (max < k_carthage_saddle_role_count) {
    return 0;
  }
  out[0] = variant.saddle_color;
  return k_carthage_saddle_role_count;
}

auto carthage_saddle_make_static_attachment(std::uint16_t socket_bone_index,
                                            std::uint8_t base_role_byte,
                                            const HorseAttachmentFrame& bind_pose_frame)
    -> Render::Creature::StaticAttachmentSpec {
  auto spec = make_static_attachment_spec_from_horse_renderer(
      carthage_saddle_archetype(), socket_bone_index, bind_pose_frame);
  spec.palette_role_remap[k_saddle_slot] = base_role_byte;
  return spec;
}

} // namespace Render::GL
