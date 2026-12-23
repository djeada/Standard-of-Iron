#include "render/equipment/armor/allied_garments.h"
#include "render/equipment/armor/arm_guards_renderer.h"
#include "render/equipment/armor/armor_heavy_carthage.h"
#include "render/equipment/armor/armor_light_carthage.h"
#include "render/equipment/armor/carthage_shoulder_cover.h"
#include "render/equipment/armor/cloak_renderer.h"
#include "render/equipment/armor/commander_pauldron.h"
#include "render/equipment/armor/commander_regalia.h"
#include "render/equipment/armor/roman_armor.h"
#include "render/equipment/armor/roman_greaves.h"
#include "render/equipment/armor/roman_shoulder_cover.h"
#include "render/equipment/armor/tool_belt_renderer.h"
#include "render/equipment/armor/work_apron_renderer.h"
#include "render/equipment/register_equipment_internal.h"

namespace Render::GL::EquipmentRegistration {
namespace {

enum class CommanderCloakStyle : std::uint8_t {
  Fabius,
  Scipio,
  Marcellus,
  Hanno,
  Hasdrubal,
  Hannibal,
};

auto commander_cloak_config(CommanderCloakStyle style) -> const CloakConfig& {
  static const CloakConfig fabius = [] {
    CloakConfig cfg;

    cfg.primary_color = {0.34F, 0.055F, 0.045F};
    cfg.trim_color = {0.72F, 0.56F, 0.30F};
    cfg.length_scale = 1.04F;
    cfg.width_scale = 0.92F;
    cfg.shoulder_anchor_up = 0.06F;
    cfg.team_blend = 0.20F;
    cfg.team_shade = 0.92F;
    cfg.back_material_id = 12;
    cfg.shoulder_material_id = 13;
    return cfg;
  }();
  static const CloakConfig scipio = [] {
    CloakConfig cfg;

    cfg.primary_color = {0.43F, 0.025F, 0.06F};
    cfg.trim_color = {0.94F, 0.68F, 0.24F};
    cfg.length_scale = 1.10F;
    cfg.width_scale = 0.92F;
    cfg.shoulder_anchor_up = 0.07F;
    cfg.team_blend = 0.18F;
    cfg.team_shade = 0.98F;
    cfg.back_material_id = 12;
    cfg.shoulder_material_id = 13;
    return cfg;
  }();
  static const CloakConfig marcellus = [] {
    CloakConfig cfg;
    cfg.primary_color = {0.32F, 0.04F, 0.055F};
    cfg.trim_color = {0.62F, 0.44F, 0.23F};
    cfg.length_scale = 0.68F;
    cfg.width_scale = 0.78F;
    cfg.shoulder_anchor_up = 0.12F;
    cfg.show_clasp = false;
    cfg.team_blend = 0.22F;
    cfg.team_shade = 1.0F;
    cfg.back_material_id = 12;
    cfg.shoulder_material_id = 13;
    return cfg;
  }();
  static const CloakConfig hanno = [] {
    CloakConfig cfg;
    cfg.primary_color = {0.66F, 0.47F, 0.22F};
    cfg.trim_color = {0.90F, 0.62F, 0.22F};
    cfg.length_scale = 1.10F;
    cfg.width_scale = 1.06F;
    cfg.shoulder_anchor_up = 0.25F;
    cfg.leopard_pelt = true;
    return cfg;
  }();
  static const CloakConfig hasdrubal = [] {
    CloakConfig cfg;
    cfg.primary_color = {0.60F, 0.44F, 0.21F};
    cfg.trim_color = {0.54F, 0.57F, 0.41F};
    cfg.length_scale = 0.76F;
    cfg.width_scale = 0.86F;
    cfg.shoulder_anchor_up = 0.12F;
    cfg.show_clasp = false;
    cfg.leopard_pelt = true;
    return cfg;
  }();
  static const CloakConfig hannibal = [] {
    CloakConfig cfg;

    cfg.primary_color = {0.70F, 0.48F, 0.20F};
    cfg.trim_color = {0.82F, 0.54F, 0.18F};
    cfg.length_scale = 1.12F;
    cfg.width_scale = 0.92F;
    cfg.shoulder_anchor_up = 0.08F;
    cfg.drape_anchor_back = 0.60F;
    cfg.leopard_pelt = true;
    cfg.back_material_id = 12;
    cfg.shoulder_material_id = 13;
    return cfg;
  }();
  switch (style) {
  case CommanderCloakStyle::Fabius:
    return fabius;
  case CommanderCloakStyle::Scipio:
    return scipio;
  case CommanderCloakStyle::Marcellus:
    return marcellus;
  case CommanderCloakStyle::Hanno:
    return hanno;
  case CommanderCloakStyle::Hasdrubal:
    return hasdrubal;
  case CommanderCloakStyle::Hannibal:
    return hannibal;
  }
  return fabius;
}

template <CommanderCloakStyle Style>
auto build_commander_cloak(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::cloak_make_static_attachment(
      commander_cloak_config(Style),
      Render::GL::shared_cloak_meshes(commander_cloak_config(Style)),
      humanoid_chest_bone(),
      base_role_byte)};
}

template <CommanderCloakStyle Style>
auto commander_cloak_role_colors(const void* variant_void,
                                 QVector3D* out,
                                 std::uint32_t base_count,
                                 std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        if (max - count < Render::GL::k_cloak_role_count) {
          return count;
        }
        auto const& config = commander_cloak_config(Style);
        colors[count] = Render::GL::cloak_mantle_color(config, variant.palette);
        colors[count + 1U] = config.trim_color;
        return count + Render::GL::k_cloak_role_count;
      },
      out,
      base_count,
      max_count);
}

} // namespace

auto carthage_cloak_config() -> const CloakConfig& {
  static const CloakConfig config = []() {
    CloakConfig cfg;
    cfg.primary_color = QVector3D(0.14F, 0.38F, 0.54F);
    cfg.trim_color = QVector3D(0.75F, 0.66F, 0.42F);
    cfg.team_blend = 0.80F;
    return cfg;
  }();
  return config;
}

auto carthage_mounted_cloak_config() -> const CloakConfig& {
  static const CloakConfig config = []() {
    CloakConfig cfg = carthage_cloak_config();
    cfg.length_scale = 0.94F;
    cfg.shoulder_anchor_up = 0.06F;
    cfg.drape_anchor_up = 0.00F;
    cfg.drape_anchor_back = 0.62F;
    cfg.clasp_anchor_up = 0.06F;
    return cfg;
  }();
  return config;
}

auto sepulcher_cloak_config() -> const CloakConfig& {
  static const CloakConfig config = []() {
    CloakConfig cfg;
    cfg.primary_color = QVector3D(0.095F, 0.095F, 0.11F);
    cfg.trim_color = QVector3D(0.50F, 0.53F, 0.56F);
    cfg.team_blend = 0.70F;
    cfg.length_scale = 1.08F;
    cfg.width_scale = 0.92F;
    cfg.shoulder_anchor_up = 0.10F;
    cfg.drape_anchor_up = 0.02F;
    cfg.drape_anchor_back = 0.60F;
    cfg.clasp_anchor_up = 0.08F;
    cfg.back_material_id = 12;
    cfg.shoulder_material_id = 13;
    return cfg;
  }();
  return config;
}

auto roman_cloak_config() -> const CloakConfig& {
  static const CloakConfig config = []() {
    CloakConfig cfg;
    cfg.primary_color = QVector3D(0.70F, 0.15F, 0.18F);
    cfg.trim_color = QVector3D(0.78F, 0.72F, 0.58F);
    cfg.team_blend = 0.80F;
    cfg.back_material_id = 12;
    cfg.shoulder_material_id = 13;
    return cfg;
  }();
  return config;
}

auto roman_auxiliary_cloak_config() -> const CloakConfig& {
  static const CloakConfig config = []() {
    CloakConfig cfg = roman_cloak_config();
    cfg.primary_color = QVector3D(0.33F, 0.23F, 0.15F);
    cfg.trim_color = QVector3D(0.58F, 0.47F, 0.32F);
    return cfg;
  }();
  return config;
}

auto roman_mounted_cloak_config() -> const CloakConfig& {
  static const CloakConfig config = []() {
    CloakConfig cfg = roman_cloak_config();
    cfg.length_scale = 0.94F;
    cfg.shoulder_anchor_up = 0.06F;
    cfg.drape_anchor_up = 0.00F;
    cfg.drape_anchor_back = 0.62F;
    cfg.clasp_anchor_up = 0.06F;
    return cfg;
  }();
  return config;
}
auto build_roman_light_armor_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::roman_light_armor_make_static_attachment(humanoid_chest_bone(),
                                                               base_role_byte)};
}

auto build_roman_heavy_armor_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::roman_heavy_armor_make_static_attachment(humanoid_chest_bone(),
                                                               base_role_byte)};
}

auto build_carthage_light_armor_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::armor_light_carthage_make_static_attachment(humanoid_chest_bone(),
                                                                  base_role_byte)};
}

auto build_carthage_heavy_armor_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::armor_heavy_carthage_make_static_attachment(humanoid_chest_bone(),
                                                                  base_role_byte)};
}

auto build_roman_greaves_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {
      Render::GL::roman_greaves_make_static_attachment(
          humanoid_knee_l_bone(), base_role_byte, humanoid_shin_bind_matrix(true)),
      Render::GL::roman_greaves_make_static_attachment(
          humanoid_knee_r_bone(), base_role_byte, humanoid_shin_bind_matrix(false)),
  };
}

auto build_gallic_braccae_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  (void)base_role_byte;
  std::uint8_t const cloth_role = humanoid_cloth_dark_role_byte();
  return {
      Render::GL::gallic_braccae_make_static_attachment(
          humanoid_knee_l_bone(), cloth_role, humanoid_shin_bind_matrix(true)),
      Render::GL::gallic_braccae_make_static_attachment(
          humanoid_knee_r_bone(), cloth_role, humanoid_shin_bind_matrix(false)),
  };
}

auto build_gallic_tunic_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::gallic_tunic_make_static_attachment(base_role_byte)};
}

auto build_stola_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return Render::GL::stola_make_static_attachments(base_role_byte);
}

auto build_iberian_tunic_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  std::uint8_t const crimson_role = base_role_byte + 1U;
  return {Render::GL::iberian_tunic_make_static_attachment(base_role_byte),
          Render::GL::iberian_hem_band_make_static_attachment(true, crimson_role),
          Render::GL::iberian_hem_band_make_static_attachment(false, crimson_role)};
}

auto build_roman_shoulder_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {
      Render::GL::roman_shoulder_cover_make_static_attachment(
          humanoid_shoulder_l_bone(),
          base_role_byte,
          humanoid_shoulder_bind_matrix(true)),
      Render::GL::roman_shoulder_cover_make_static_attachment(
          humanoid_shoulder_r_bone(),
          base_role_byte,
          humanoid_shoulder_bind_matrix(false)),
  };
}

auto build_commander_pauldron_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  (void)base_role_byte;
  std::uint8_t const metal_role = humanoid_metal_role_byte();
  std::uint8_t const strap_role = humanoid_leather_dark_role_byte();
  return {
      Render::GL::commander_pauldron_make_static_attachment(
          humanoid_shoulder_l_bone(),
          metal_role,
          strap_role,
          humanoid_shoulder_bind_matrix(true)),
      Render::GL::commander_pauldron_make_static_attachment(
          humanoid_shoulder_r_bone(),
          metal_role,
          strap_role,
          humanoid_shoulder_bind_matrix(false)),
  };
}

auto commander_pauldron_role_colors(const void* variant_void,
                                    QVector3D* out,
                                    std::uint32_t base_count,
                                    std::size_t max_count) -> std::uint32_t {
  (void)variant_void;
  (void)out;
  (void)max_count;
  return base_count;
}

namespace {

template <CommanderRegaliaStyle Style>
auto build_commander_dress(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  auto attachments = build_commander_pauldron_attachments(base_role_byte);
  for (auto const& part : commander_regalia_make_static_attachments(
           Style,
           humanoid_chest_bone(),
           {.belt = humanoid_leather_dark_role_byte(),
            .strap = Render::Humanoid::k_humanoid_leather_role,
            .metal = humanoid_metal_role_byte()})) {
    attachments.push_back(part);
  }
  return attachments;
}

template <CommanderRegaliaStyle Style>
void register_commander_dress(const char* id) {
  auto& registry = EquipmentRegistry::instance();
  registry.register_equipment_id(EquipmentCategory::Armor, id);
  register_humanoid_equipment_contribution(
      registry.resolve_handle(EquipmentCategory::Armor, id),
      {.build_attachments = &build_commander_dress<Style>,
       .append_role_colors = &commander_pauldron_role_colors,
       .role_count = 0U});
}

} // namespace

void register_commander_regalia_descriptors() {
  register_commander_cuirasses();
  register_commander_dress<CommanderRegaliaStyle::Fabius>("regalia_fabius");
  register_commander_dress<CommanderRegaliaStyle::Scipio>("regalia_scipio");
  register_commander_dress<CommanderRegaliaStyle::Marcellus>("regalia_marcellus");
  register_commander_dress<CommanderRegaliaStyle::Hanno>("regalia_hanno");
  register_commander_dress<CommanderRegaliaStyle::Hasdrubal>("regalia_hasdrubal");
  register_commander_dress<CommanderRegaliaStyle::Hannibal>("regalia_hannibal");
}

auto build_carthage_shoulder_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {
      Render::GL::carthage_shoulder_cover_make_static_attachment(
          humanoid_shoulder_l_bone(),
          base_role_byte,
          humanoid_shoulder_bind_matrix(true)),
      Render::GL::carthage_shoulder_cover_make_static_attachment(
          humanoid_shoulder_r_bone(),
          base_role_byte,
          humanoid_shoulder_bind_matrix(false)),
  };
}

auto build_tool_belt_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return to_vector(Render::GL::tool_belt_make_static_attachments(humanoid_pelvis_bone(),
                                                                 base_role_byte));
}

auto build_work_apron_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return to_vector(Render::GL::work_apron_make_static_attachments(
      humanoid_pelvis_bone(), humanoid_chest_bone(), base_role_byte));
}

auto build_arm_guards_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return to_vector(Render::GL::arm_guards_make_static_attachments(
      humanoid_forearm_l_bone(), humanoid_forearm_r_bone(), base_role_byte));
}
auto build_carthage_cloak_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::cloak_make_static_attachment(
      carthage_cloak_config(),
      Render::GL::shared_cloak_meshes(carthage_cloak_config()),
      humanoid_chest_bone(),
      base_role_byte)};
}

auto build_carthage_mounted_cloak_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::cloak_make_static_attachment(
      carthage_mounted_cloak_config(),
      Render::GL::shared_cloak_meshes(carthage_mounted_cloak_config()),
      humanoid_chest_bone(),
      base_role_byte)};
}

auto build_sepulcher_cloak_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::cloak_make_static_attachment(
      sepulcher_cloak_config(),
      Render::GL::shared_cloak_meshes(sepulcher_cloak_config()),
      humanoid_chest_bone(),
      base_role_byte)};
}

auto build_roman_cloak_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::cloak_make_static_attachment(
      roman_cloak_config(),
      Render::GL::shared_cloak_meshes(roman_cloak_config()),
      humanoid_chest_bone(),
      base_role_byte)};
}

auto build_roman_auxiliary_cloak_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::cloak_make_static_attachment(
      roman_auxiliary_cloak_config(),
      Render::GL::shared_cloak_meshes(roman_auxiliary_cloak_config()),
      humanoid_chest_bone(),
      base_role_byte)};
}

auto build_roman_mounted_cloak_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::cloak_make_static_attachment(
      roman_mounted_cloak_config(),
      Render::GL::shared_cloak_meshes(roman_mounted_cloak_config()),
      humanoid_chest_bone(),
      base_role_byte)};
}

auto build_fabius_cloak_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return build_commander_cloak<CommanderCloakStyle::Fabius>(base_role_byte);
}

auto build_scipio_cloak_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return build_commander_cloak<CommanderCloakStyle::Scipio>(base_role_byte);
}

auto build_marcellus_cloak_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return build_commander_cloak<CommanderCloakStyle::Marcellus>(base_role_byte);
}

auto build_hanno_cloak_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return build_commander_cloak<CommanderCloakStyle::Hanno>(base_role_byte);
}

auto build_hasdrubal_cloak_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return build_commander_cloak<CommanderCloakStyle::Hasdrubal>(base_role_byte);
}

auto build_hannibal_cloak_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return build_commander_cloak<CommanderCloakStyle::Hannibal>(base_role_byte);
}
auto roman_light_armor_role_colors(const void* variant_void,
                                   QVector3D* out,
                                   std::uint32_t base_count,
                                   std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::roman_light_armor_fill_role_colors(
                           variant.palette, colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

auto roman_heavy_armor_role_colors(const void* variant_void,
                                   QVector3D* out,
                                   std::uint32_t base_count,
                                   std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::roman_heavy_armor_fill_role_colors(
                           variant.palette, colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

auto carthage_light_armor_role_colors(const void* variant_void,
                                      QVector3D* out,
                                      std::uint32_t base_count,
                                      std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::armor_light_carthage_fill_role_colors(
                           variant.palette, colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

auto carthage_heavy_armor_role_colors(const void* variant_void,
                                      QVector3D* out,
                                      std::uint32_t base_count,
                                      std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::armor_heavy_carthage_fill_role_colors(
                           variant.palette, colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

auto roman_greaves_role_colors(const void* variant_void,
                               QVector3D* out,
                               std::uint32_t base_count,
                               std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::roman_greaves_fill_role_colors(
                           variant.palette, colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

auto carthage_greaves_role_colors(const void* variant_void,
                                  QVector3D* out,
                                  std::uint32_t base_count,
                                  std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant&,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        if (max - count < Render::GL::k_roman_greaves_role_count) {
          return count;
        }

        colors[count] = QVector3D(0.62F, 0.46F, 0.22F);
        return count + Render::GL::k_roman_greaves_role_count;
      },
      out,
      base_count,
      max_count);
}

auto gallic_braccae_role_colors(const void* variant_void,
                                QVector3D* out,
                                std::uint32_t base_count,
                                std::size_t max_count) -> std::uint32_t {
  (void)variant_void;
  (void)out;
  (void)max_count;
  return base_count;
}

auto gallic_tunic_role_colors(const void* variant_void,
                              QVector3D* out,
                              std::uint32_t base_count,
                              std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::gallic_tunic_fill_role_colors(
                           variant.palette, colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

auto stola_role_colors(const void* variant_void,
                       QVector3D* out,
                       std::uint32_t base_count,
                       std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::stola_fill_role_colors(
                           variant.palette, colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

auto iberian_tunic_role_colors(const void* variant_void,
                               QVector3D* out,
                               std::uint32_t base_count,
                               std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::iberian_tunic_fill_role_colors(
                           variant.palette, colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

auto roman_shoulder_role_colors(const void* variant_void,
                                QVector3D* out,
                                std::uint32_t base_count,
                                std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::roman_shoulder_cover_fill_role_colors(
                           variant.palette, colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

auto carthage_shoulder_role_colors(const void* variant_void,
                                   QVector3D* out,
                                   std::uint32_t base_count,
                                   std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::carthage_shoulder_cover_fill_role_colors(
                           variant.palette, colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}
auto carthage_cloak_role_colors(const void* variant_void,
                                QVector3D* out,
                                std::uint32_t base_count,
                                std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::cloak_fill_role_colors(carthage_cloak_config(),
                                                          variant.palette,
                                                          colors + count,
                                                          max - count);
      },
      out,
      base_count,
      max_count);
}

auto sepulcher_cloak_role_colors(const void* variant_void,
                                 QVector3D* out,
                                 std::uint32_t base_count,
                                 std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::cloak_fill_role_colors(sepulcher_cloak_config(),
                                                          variant.palette,
                                                          colors + count,
                                                          max - count);
      },
      out,
      base_count,
      max_count);
}

auto roman_cloak_role_colors(const void* variant_void,
                             QVector3D* out,
                             std::uint32_t base_count,
                             std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count +
               Render::GL::cloak_fill_role_colors(
                   roman_cloak_config(), variant.palette, colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

auto roman_auxiliary_cloak_role_colors(const void* variant_void,
                                       QVector3D* out,
                                       std::uint32_t base_count,
                                       std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count +
               Render::GL::cloak_fill_role_colors(roman_auxiliary_cloak_config(),
                                                  variant.palette,
                                                  colors + count,
                                                  max - count);
      },
      out,
      base_count,
      max_count);
}

auto fabius_cloak_role_colors(const void* variant_void,
                              QVector3D* out,
                              std::uint32_t base_count,
                              std::size_t max_count) -> std::uint32_t {
  return commander_cloak_role_colors<CommanderCloakStyle::Fabius>(
      variant_void, out, base_count, max_count);
}

auto scipio_cloak_role_colors(const void* variant_void,
                              QVector3D* out,
                              std::uint32_t base_count,
                              std::size_t max_count) -> std::uint32_t {
  return commander_cloak_role_colors<CommanderCloakStyle::Scipio>(
      variant_void, out, base_count, max_count);
}

auto marcellus_cloak_role_colors(const void* variant_void,
                                 QVector3D* out,
                                 std::uint32_t base_count,
                                 std::size_t max_count) -> std::uint32_t {
  return commander_cloak_role_colors<CommanderCloakStyle::Marcellus>(
      variant_void, out, base_count, max_count);
}

auto hanno_cloak_role_colors(const void* variant_void,
                             QVector3D* out,
                             std::uint32_t base_count,
                             std::size_t max_count) -> std::uint32_t {
  return commander_cloak_role_colors<CommanderCloakStyle::Hanno>(
      variant_void, out, base_count, max_count);
}

auto hasdrubal_cloak_role_colors(const void* variant_void,
                                 QVector3D* out,
                                 std::uint32_t base_count,
                                 std::size_t max_count) -> std::uint32_t {
  return commander_cloak_role_colors<CommanderCloakStyle::Hasdrubal>(
      variant_void, out, base_count, max_count);
}

auto hannibal_cloak_role_colors(const void* variant_void,
                                QVector3D* out,
                                std::uint32_t base_count,
                                std::size_t max_count) -> std::uint32_t {
  return commander_cloak_role_colors<CommanderCloakStyle::Hannibal>(
      variant_void, out, base_count, max_count);
}

auto roman_tool_belt_role_colors(const void* variant_void,
                                 QVector3D* out,
                                 std::uint32_t base_count,
                                 std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::tool_belt_fill_role_colors(
                           variant.palette, colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

auto carthage_tool_belt_role_colors(const void* variant_void,
                                    QVector3D* out,
                                    std::uint32_t base_count,
                                    std::size_t max_count) -> std::uint32_t {
  return roman_tool_belt_role_colors(variant_void, out, base_count, max_count);
}

auto roman_work_apron_role_colors(const void* variant_void,
                                  QVector3D* out,
                                  std::uint32_t base_count,
                                  std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        if (max - count < Render::GL::k_work_apron_role_count) {
          return count;
        }
        QVector3D const apron =
            variant.palette.leather * 0.78F + variant.palette.cloth * 0.22F;
        for (std::uint32_t i = 0; i < 7U; ++i) {
          float const t = static_cast<float>(i) / 6.0F * 0.16F;
          colors[count + i] = apron * (1.0F - t);
        }
        colors[count + 7U] = apron * 0.84F;
        colors[count + 8U] = variant.palette.leather_dark;
        return count + Render::GL::k_work_apron_role_count;
      },
      out,
      base_count,
      max_count);
}

auto carthage_work_apron_role_colors(const void* variant_void,
                                     QVector3D* out,
                                     std::uint32_t base_count,
                                     std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        if (max - count < Render::GL::k_work_apron_role_count) {
          return count;
        }
        QVector3D const apron =
            variant.palette.leather * 0.74F + variant.palette.cloth * 0.26F;
        for (std::uint32_t i = 0; i < 7U; ++i) {
          float const t = static_cast<float>(i) / 6.0F * 0.18F;
          colors[count + i] = apron * (1.0F - t);
        }
        colors[count + 7U] = apron * 0.82F;
        colors[count + 8U] = variant.palette.leather_dark;
        return count + Render::GL::k_work_apron_role_count;
      },
      out,
      base_count,
      max_count);
}

auto roman_arm_guards_role_colors(const void* variant_void,
                                  QVector3D* out,
                                  std::uint32_t base_count,
                                  std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        if (max - count < Render::GL::k_arm_guards_role_count) {
          return count;
        }
        colors[count] = variant.palette.leather_dark;
        colors[count + 1U] =
            variant.palette.leather_dark * 0.78F + variant.palette.metal * 0.22F;
        return count + Render::GL::k_arm_guards_role_count;
      },
      out,
      base_count,
      max_count);
}

auto carthage_arm_guards_role_colors(const void* variant_void,
                                     QVector3D* out,
                                     std::uint32_t base_count,
                                     std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        if (max - count < Render::GL::k_arm_guards_role_count) {
          return count;
        }
        colors[count] = variant.palette.leather_dark;
        colors[count + 1U] =
            variant.palette.leather_dark * 0.80F + variant.palette.metal * 0.20F;
        return count + Render::GL::k_arm_guards_role_count;
      },
      out,
      base_count,
      max_count);
}

} // namespace Render::GL::EquipmentRegistration
