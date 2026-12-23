#include "render/equipment/armor/commander_cuirass.h"
#include "render/equipment/register_equipment_internal.h"

namespace Render::GL::EquipmentRegistration {
namespace {

template <CommanderCuirassStyle Style>
auto build_commander_cuirass(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {commander_cuirass_make_static_attachment(
      Style, humanoid_chest_bone(), base_role_byte)};
}

template <CommanderCuirassStyle Style>
auto commander_cuirass_role_colors(const void* variant_void,
                                   QVector3D* out,
                                   std::uint32_t base_count,
                                   std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + commander_cuirass_fill_role_colors(
                           Style, variant.palette, colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

template <CommanderCuirassStyle Style>
void register_commander_cuirass(const char* id) {
  auto& registry = EquipmentRegistry::instance();
  registry.register_equipment_id(EquipmentCategory::Armor, id);
  register_humanoid_equipment_contribution(
      registry.resolve_handle(EquipmentCategory::Armor, id),
      {.build_attachments = &build_commander_cuirass<Style>,
       .append_role_colors = &commander_cuirass_role_colors<Style>,
       .role_count = static_cast<std::uint8_t>(k_commander_cuirass_role_count)});
}

} // namespace

void register_commander_cuirasses() {
  register_commander_cuirass<CommanderCuirassStyle::RomanMuscle>(
      "commander_muscle_cuirass");
  register_commander_cuirass<CommanderCuirassStyle::PunicTripleDisc>(
      "commander_triple_disc_cuirass");
}

} // namespace Render::GL::EquipmentRegistration
