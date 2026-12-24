#include "render/equipment/material_palette.h"
#include "render/equipment/register_equipment_internal.h"
#include "render/equipment/weapons/bow_renderer.h"
#include "render/equipment/weapons/commander_weapon_looks.h"
#include "render/equipment/weapons/quiver_renderer.h"
#include "render/equipment/weapons/roman_scutum.h"
#include "render/equipment/weapons/shield_carthage.h"
#include "render/equipment/weapons/shield_renderer.h"
#include "render/equipment/weapons/spear_renderer.h"
#include "render/equipment/weapons/sword_renderer.h"

namespace Render::GL::EquipmentRegistration {

auto roman_bow_config() -> const BowRenderConfig& {
  static const BowRenderConfig config = []() {
    BowRenderConfig cfg;
    cfg.bow_depth = 0.22F;
    cfg.bow_curve_factor = 1.0F;
    cfg.bow_height_scale = 1.0F;
    cfg.bow_forward_offset = 0.0F;
    cfg.bow_top_y = HumanProportions::SHOULDER_Y + 0.55F;
    cfg.bow_bot_y = HumanProportions::WAIST_Y - 0.25F;
    return cfg;
  }();
  return config;
}

auto carthage_bow_config() -> const BowRenderConfig& {
  static const BowRenderConfig config = []() {
    BowRenderConfig cfg;
    cfg.bow_depth = 0.28F;
    cfg.bow_curve_factor = 1.2F;
    cfg.bow_height_scale = 0.95F;
    cfg.bow_forward_offset = 0.0F;
    cfg.bow_top_y = HumanProportions::SHOULDER_Y + 0.55F;
    cfg.bow_bot_y = HumanProportions::WAIST_Y - 0.25F;
    return cfg;
  }();
  return config;
}

auto mounted_quiver_config() -> const QuiverRenderConfig& {
  static const QuiverRenderConfig config = []() {
    QuiverRenderConfig cfg;
    cfg.fletching_color = QVector3D(0.85F, 0.40F, 0.40F);
    cfg.quiver_radius = HumanProportions::HEAD_RADIUS * 0.45F;
    return cfg;
  }();
  return config;
}

auto roman_quiver_config() -> const QuiverRenderConfig& {
  static const QuiverRenderConfig config{};
  return config;
}

auto carthage_quiver_config() -> const QuiverRenderConfig& {
  static const QuiverRenderConfig config = []() {
    QuiverRenderConfig cfg;
    cfg.fletching_color = QVector3D(0.90F, 0.82F, 0.28F);
    cfg.quiver_radius = HumanProportions::HEAD_RADIUS * 0.45F;
    return cfg;
  }();
  return config;
}

auto marcellus_bow_config() -> const BowRenderConfig& {
  static const BowRenderConfig config = []() {
    BowRenderConfig cfg = roman_bow_config();
    cfg.bow_depth = 0.18F;
    cfg.bow_curve_factor = 0.92F;
    cfg.bow_height_scale = 0.88F;
    cfg.string_color = QVector3D(0.42F, 0.16F, 0.14F);
    return cfg;
  }();
  return config;
}

auto hasdrubal_bow_config() -> const BowRenderConfig& {
  static const BowRenderConfig config = []() {
    BowRenderConfig cfg = carthage_bow_config();
    cfg.bow_depth = 0.34F;
    cfg.bow_curve_factor = 1.36F;
    cfg.bow_height_scale = 1.04F;
    cfg.string_color = QVector3D(0.26F, 0.18F, 0.12F);
    return cfg;
  }();
  return config;
}

auto roman_sword_config() -> const SwordRenderConfig& {
  static const SwordRenderConfig config = []() {
    SwordRenderConfig cfg;
    cfg.metal_color = QVector3D(0.76F, 0.79F, 0.88F);
    return cfg;
  }();
  return config;
}

auto marcellus_quiver_config() -> const QuiverRenderConfig& {
  static const QuiverRenderConfig config = []() {
    QuiverRenderConfig cfg = roman_quiver_config();
    cfg.quiver_radius = HumanProportions::HEAD_RADIUS * 0.38F;
    cfg.fletching_color = QVector3D(0.74F, 0.22F, 0.20F);
    return cfg;
  }();
  return config;
}

auto hasdrubal_quiver_config() -> const QuiverRenderConfig& {
  static const QuiverRenderConfig config = []() {
    QuiverRenderConfig cfg = carthage_quiver_config();
    cfg.quiver_radius = HumanProportions::HEAD_RADIUS * 0.50F;
    cfg.fletching_color = QVector3D(0.92F, 0.72F, 0.16F);
    return cfg;
  }();
  return config;
}

auto fabius_spear_config() -> const SpearRenderConfig& {
  static const SpearRenderConfig config = []() {
    SpearRenderConfig cfg;
    cfg.shaft_color = QVector3D(0.46F, 0.33F, 0.20F);
    cfg.spearhead_color = QVector3D(0.82F, 0.84F, 0.88F);
    cfg.spear_length = 1.30F;
    cfg.shaft_radius = 0.021F;
    cfg.spearhead_length = 0.20F;
    cfg.spearhead_width = 0.084F;
    return cfg;
  }();
  return config;
}

auto hanno_spear_config() -> const SpearRenderConfig& {
  static const SpearRenderConfig config = []() {
    SpearRenderConfig cfg;
    cfg.shaft_color = QVector3D(0.52F, 0.34F, 0.18F);
    cfg.spearhead_color = QVector3D(0.82F, 0.68F, 0.32F);
    cfg.spear_length = 1.08F;
    cfg.shaft_radius = 0.017F;
    cfg.spearhead_length = 0.24F;
    cfg.spearhead_width = 0.074F;
    return cfg;
  }();
  return config;
}

auto carthage_sword_config() -> const SwordRenderConfig& {
  static const SwordRenderConfig config = []() {
    SwordRenderConfig cfg;
    cfg.form = SwordForm::Antennae;
    cfg.sword_length = 0.96F;
    cfg.sword_width = 0.092F;
    cfg.metal_color = QVector3D(0.78F, 0.76F, 0.72F);
    cfg.fitting_color = QVector3D(0.60F, 0.46F, 0.26F);
    cfg.grip_color = QVector3D(0.24F, 0.15F, 0.10F);
    return cfg;
  }();
  return config;
}

auto scipio_sword_config() -> const SwordRenderConfig& {
  static const SwordRenderConfig config = []() {
    SwordRenderConfig cfg;
    cfg.sword_length = 0.92F;
    cfg.sword_width = 0.110F;
    cfg.metal_color = QVector3D(0.84F, 0.86F, 0.92F);
    cfg.fitting_color = QVector3D(0.86F, 0.66F, 0.26F);
    cfg.grip_color = QVector3D(0.80F, 0.74F, 0.62F);
    return cfg;
  }();
  return config;
}

auto hannibal_sword_config() -> const SwordRenderConfig& {
  static const SwordRenderConfig config = []() {
    SwordRenderConfig cfg = carthage_sword_config();
    cfg.sword_length = 1.00F;
    cfg.sword_width = 0.100F;
    cfg.metal_color = QVector3D(0.82F, 0.76F, 0.60F);
    cfg.fitting_color = QVector3D(0.88F, 0.68F, 0.24F);
    cfg.grip_color = QVector3D(0.34F, 0.08F, 0.12F);
    return cfg;
  }();
  return config;
}

auto sepulcher_sword_config() -> const SwordRenderConfig& {
  static const SwordRenderConfig config = []() {
    SwordRenderConfig cfg;
    cfg.form = SwordForm::Barrow;
    cfg.sword_length = 1.05F;
    cfg.sword_width = 0.088F;
    cfg.metal_color = QVector3D(0.64F, 0.68F, 0.70F);
    cfg.fitting_color = QVector3D(0.36F, 0.40F, 0.38F);
    cfg.grip_color = QVector3D(0.16F, 0.13F, 0.12F);
    return cfg;
  }();
  return config;
}

auto gallic_sword_config() -> const SwordRenderConfig& {
  static const SwordRenderConfig config = []() {
    SwordRenderConfig cfg;
    cfg.form = SwordForm::LaTene;
    cfg.sword_length = 1.10F;
    cfg.sword_width = 0.090F;
    cfg.metal_color = QVector3D(0.72F, 0.75F, 0.78F);
    cfg.fitting_color = QVector3D(0.50F, 0.48F, 0.46F);
    cfg.grip_color = QVector3D(0.40F, 0.25F, 0.13F);
    return cfg;
  }();
  return config;
}

auto falcata_config() -> const SwordRenderConfig& {
  static const SwordRenderConfig config = []() {
    SwordRenderConfig cfg;
    cfg.form = SwordForm::Falcata;
    cfg.sword_length = 0.76F;
    cfg.sword_width = 0.108F;
    cfg.metal_color = QVector3D(0.76F, 0.78F, 0.80F);
    cfg.fitting_color = QVector3D(0.66F, 0.62F, 0.54F);
    cfg.grip_color = QVector3D(0.22F, 0.12F, 0.07F);
    return cfg;
  }();
  return config;
}

auto gallic_shield_config() -> const ShieldRenderConfig& {
  static const ShieldRenderConfig config = []() {
    ShieldRenderConfig cfg;
    cfg.shield_color = Nation::k_gallic_materials.accent;
    cfg.trim_color = QVector3D(0.84F, 0.73F, 0.46F);
    cfg.metal_color = QVector3D(0.58F, 0.58F, 0.56F);
    cfg.shield_radius = 0.098F;
    cfg.shield_aspect = 1.95F;
    cfg.has_spine = true;
    cfg.dome_depth = 0.24F;
    return cfg;
  }();
  return config;
}

auto caetra_config() -> const ShieldRenderConfig& {
  static const ShieldRenderConfig config = []() {
    ShieldRenderConfig cfg;
    cfg.shield_color = Nation::k_iberian_materials.accent;
    cfg.trim_color = QVector3D(0.72F, 0.56F, 0.30F);
    cfg.metal_color = QVector3D(0.80F, 0.62F, 0.34F);
    cfg.shield_radius = 0.084F;
    cfg.shield_aspect = 1.0F;
    cfg.dome_depth = 0.30F;
    return cfg;
  }();
  return config;
}
constexpr float k_scabbard_radius = 0.060F * 0.85F;
auto build_spear_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  const SpearRenderConfig& config = Render::GL::plain_spear_config();
  return {Render::GL::spear_make_static_attachment(config, base_role_byte)};
}

auto build_fabius_spear_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {
      Render::GL::spear_make_static_attachment(fabius_spear_config(), base_role_byte)};
}

auto build_hanno_spear_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {
      Render::GL::spear_make_static_attachment(hanno_spear_config(), base_role_byte)};
}

auto build_roman_scutum_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::roman_scutum_make_static_attachment(base_role_byte)};
}

auto build_carthage_shield_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::carthage_shield_make_static_attachment(
      Render::GL::CarthageShieldConfig{}, base_role_byte)};
}

auto build_held_scroll_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::held_scroll_make_static_attachment(base_role_byte)};
}

auto build_held_wax_tablet_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::held_wax_tablet_make_static_attachment(base_role_byte)};
}

auto build_manacles_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return Render::GL::manacles_make_static_attachments(base_role_byte);
}

auto build_roman_sword_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {
      Render::GL::sword_make_static_attachment(roman_sword_config(), base_role_byte),
      Render::GL::scabbard_make_static_attachment(
          k_scabbard_radius,
          humanoid_pelvis_bone(),
          static_cast<std::uint8_t>(base_role_byte + Render::GL::k_sword_role_count)),
  };
}

auto build_scipio_sword_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {
      Render::GL::sword_make_static_attachment(scipio_sword_config(), base_role_byte),
      Render::GL::scabbard_make_static_attachment(
          k_scabbard_radius * 1.08F,
          humanoid_pelvis_bone(),
          static_cast<std::uint8_t>(base_role_byte + Render::GL::k_sword_role_count)),
  };
}

auto build_carthage_sword_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {
      Render::GL::sword_make_static_attachment(carthage_sword_config(), base_role_byte),
      Render::GL::scabbard_make_static_attachment(
          k_scabbard_radius,
          humanoid_pelvis_bone(),
          static_cast<std::uint8_t>(base_role_byte + Render::GL::k_sword_role_count)),
  };
}

auto build_hannibal_sword_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {
      Render::GL::sword_make_static_attachment(hannibal_sword_config(), base_role_byte),
      Render::GL::scabbard_make_static_attachment(
          k_scabbard_radius * 1.02F,
          humanoid_pelvis_bone(),
          static_cast<std::uint8_t>(base_role_byte + Render::GL::k_sword_role_count)),
  };
}

auto build_sepulcher_sword_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::sword_make_static_attachment(
      sepulcher_sword_config(), base_role_byte, QVector3D(0.02F, 0.90F, 0.36F))};
}

auto build_gallic_sword_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {
      Render::GL::sword_make_static_attachment(gallic_sword_config(), base_role_byte),
      Render::GL::scabbard_make_static_attachment(
          k_scabbard_radius * 0.92F,
          humanoid_pelvis_bone(),
          static_cast<std::uint8_t>(base_role_byte + Render::GL::k_sword_role_count)),
  };
}

auto build_falcata_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {
      Render::GL::sword_make_static_attachment(falcata_config(), base_role_byte),
      Render::GL::scabbard_make_static_attachment(
          k_scabbard_radius * 1.08F,
          humanoid_pelvis_bone(),
          static_cast<std::uint8_t>(base_role_byte + Render::GL::k_sword_role_count)),
  };
}

auto build_gallic_shield_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::shield_make_static_attachment(gallic_shield_config(),
                                                    base_role_byte)};
}

auto build_caetra_attachment(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::shield_make_static_attachment(caetra_config(), base_role_byte)};
}

auto build_roman_bow_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return to_vector(
      Render::GL::bow_make_static_attachments(roman_bow_config(), base_role_byte));
}

auto build_marcellus_bow_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return to_vector(
      Render::GL::bow_make_static_attachments(marcellus_bow_config(), base_role_byte));
}

auto build_carthage_bow_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return to_vector(
      Render::GL::bow_make_static_attachments(carthage_bow_config(), base_role_byte));
}

auto build_hasdrubal_bow_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return to_vector(
      Render::GL::bow_make_static_attachments(hasdrubal_bow_config(), base_role_byte));
}

auto build_quiver_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::quiver_make_static_attachment(
      mounted_quiver_config(), humanoid_pelvis_bone(), base_role_byte)};
}

auto build_roman_quiver_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::quiver_make_static_attachment(
      roman_quiver_config(), humanoid_pelvis_bone(), base_role_byte)};
}

auto build_marcellus_quiver_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::quiver_make_static_attachment(
      marcellus_quiver_config(), humanoid_pelvis_bone(), base_role_byte)};
}

auto build_carthage_quiver_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::quiver_make_static_attachment(
      carthage_quiver_config(), humanoid_pelvis_bone(), base_role_byte)};
}

auto build_hasdrubal_quiver_attachments(std::uint8_t base_role_byte)
    -> std::vector<StaticAttachmentSpec> {
  return {Render::GL::quiver_make_static_attachment(
      hasdrubal_quiver_config(), humanoid_pelvis_bone(), base_role_byte)};
}
template <const SwordRenderConfig& (*ConfigFn)()>
auto sword_with_scabbard_role_colors(const void* variant_void,
                                     QVector3D* out,
                                     std::uint32_t base_count,
                                     std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        count +=
            Render::GL::sword_fill_role_colors(ConfigFn(), colors + count, max - count);
        if (max <= count) {
          return count;
        }
        return count + Render::GL::scabbard_fill_role_colors(
                           variant.palette, colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

template <const QuiverRenderConfig& (*ConfigFn)()>
auto quiver_config_role_colors(const void* variant_void,
                               QVector3D* out,
                               std::uint32_t base_count,
                               std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::quiver_fill_role_colors(
                           variant.palette, ConfigFn(), colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

template <const SpearRenderConfig& (*ConfigFn)()>
auto spear_config_role_colors(const void* variant_void,
                              QVector3D* out,
                              std::uint32_t base_count,
                              std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::spear_fill_role_colors(
                           variant.palette, ConfigFn(), colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

auto spear_role_colors(const void* variant_void,
                       QVector3D* out,
                       std::uint32_t base_count,
                       std::size_t max_count) -> std::uint32_t {
  const SpearRenderConfig& config = Render::GL::plain_spear_config();
  return with_variant_palette(
      variant_void,
      [&](const HumanoidVariant& variant,
          QVector3D* colors,
          std::uint32_t count,
          std::size_t max) {
        return count + Render::GL::spear_fill_role_colors(
                           variant.palette, config, colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

auto fabius_spear_role_colors(const void* variant_void,
                              QVector3D* out,
                              std::uint32_t base_count,
                              std::size_t max_count) -> std::uint32_t {
  return spear_config_role_colors<fabius_spear_config>(
      variant_void, out, base_count, max_count);
}

auto hanno_spear_role_colors(const void* variant_void,
                             QVector3D* out,
                             std::uint32_t base_count,
                             std::size_t max_count) -> std::uint32_t {
  return spear_config_role_colors<hanno_spear_config>(
      variant_void, out, base_count, max_count);
}

auto roman_scutum_role_colors(const void* variant_void,
                              QVector3D* out,
                              std::uint32_t base_count,
                              std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::roman_scutum_fill_role_colors(
                           variant.palette, colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

auto carthage_shield_role_colors(const void* variant_void,
                                 QVector3D* out,
                                 std::uint32_t base_count,
                                 std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::carthage_shield_fill_role_colors(
                           variant.palette, colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

auto roman_sword_role_colors(const void* variant_void,
                             QVector3D* out,
                             std::uint32_t base_count,
                             std::size_t max_count) -> std::uint32_t {
  return sword_with_scabbard_role_colors<roman_sword_config>(
      variant_void, out, base_count, max_count);
}

auto scipio_sword_role_colors(const void* variant_void,
                              QVector3D* out,
                              std::uint32_t base_count,
                              std::size_t max_count) -> std::uint32_t {
  return sword_with_scabbard_role_colors<scipio_sword_config>(
      variant_void, out, base_count, max_count);
}

auto carthage_sword_role_colors(const void* variant_void,
                                QVector3D* out,
                                std::uint32_t base_count,
                                std::size_t max_count) -> std::uint32_t {
  return sword_with_scabbard_role_colors<carthage_sword_config>(
      variant_void, out, base_count, max_count);
}

auto hannibal_sword_role_colors(const void* variant_void,
                                QVector3D* out,
                                std::uint32_t base_count,
                                std::size_t max_count) -> std::uint32_t {
  return sword_with_scabbard_role_colors<hannibal_sword_config>(
      variant_void, out, base_count, max_count);
}

auto sepulcher_sword_role_colors(const void* variant_void,
                                 QVector3D* out,
                                 std::uint32_t base_count,
                                 std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::sword_fill_role_colors(
                           sepulcher_sword_config(), colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

auto gallic_sword_role_colors(const void* variant_void,
                              QVector3D* out,
                              std::uint32_t base_count,
                              std::size_t max_count) -> std::uint32_t {
  return sword_with_scabbard_role_colors<gallic_sword_config>(
      variant_void, out, base_count, max_count);
}

auto falcata_role_colors(const void* variant_void,
                         QVector3D* out,
                         std::uint32_t base_count,
                         std::size_t max_count) -> std::uint32_t {
  return sword_with_scabbard_role_colors<falcata_config>(
      variant_void, out, base_count, max_count);
}

template <const ShieldRenderConfig& (*ConfigFn)()>
auto shield_config_role_colors(const void* variant_void,
                               QVector3D* out,
                               std::uint32_t base_count,
                               std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::shield_fill_role_colors(
                           variant.palette, ConfigFn(), colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

auto gallic_shield_role_colors(const void* variant_void,
                               QVector3D* out,
                               std::uint32_t base_count,
                               std::size_t max_count) -> std::uint32_t {
  return shield_config_role_colors<gallic_shield_config>(
      variant_void, out, base_count, max_count);
}

auto caetra_role_colors(const void* variant_void,
                        QVector3D* out,
                        std::uint32_t base_count,
                        std::size_t max_count) -> std::uint32_t {
  return shield_config_role_colors<caetra_config>(
      variant_void, out, base_count, max_count);
}

auto bow_role_colors(const void* variant_void,
                     QVector3D* out,
                     std::uint32_t base_count,
                     std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        return count + Render::GL::bow_fill_role_colors(
                           variant.palette, colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

auto marcellus_bow_role_colors(const void* variant_void,
                               QVector3D* out,
                               std::uint32_t base_count,
                               std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant&,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        if (max - count < Render::GL::k_bow_role_count) {
          return count;
        }
        colors[count] = QVector3D(0.07F, 0.04F, 0.02F);
        colors[count + 1] = marcellus_bow_config().string_color;
        return count + static_cast<std::uint32_t>(Render::GL::k_bow_role_count);
      },
      out,
      base_count,
      max_count);
}

auto hasdrubal_bow_role_colors(const void* variant_void,
                               QVector3D* out,
                               std::uint32_t base_count,
                               std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant&,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        if (max - count < Render::GL::k_bow_role_count) {
          return count;
        }
        colors[count] = QVector3D(0.09F, 0.05F, 0.02F);
        colors[count + 1] = hasdrubal_bow_config().string_color;
        return count + static_cast<std::uint32_t>(Render::GL::k_bow_role_count);
      },
      out,
      base_count,
      max_count);
}

auto quiver_role_colors(const void* variant_void,
                        QVector3D* out,
                        std::uint32_t base_count,
                        std::size_t max_count) -> std::uint32_t {
  return quiver_config_role_colors<mounted_quiver_config>(
      variant_void, out, base_count, max_count);
}

auto marcellus_quiver_role_colors(const void* variant_void,
                                  QVector3D* out,
                                  std::uint32_t base_count,
                                  std::size_t max_count) -> std::uint32_t {
  return quiver_config_role_colors<marcellus_quiver_config>(
      variant_void, out, base_count, max_count);
}

auto roman_quiver_role_colors(const void* variant_void,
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
               Render::GL::quiver_fill_role_colors(
                   variant.palette, roman_quiver_config(), colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

auto hasdrubal_quiver_role_colors(const void* variant_void,
                                  QVector3D* out,
                                  std::uint32_t base_count,
                                  std::size_t max_count) -> std::uint32_t {
  return quiver_config_role_colors<hasdrubal_quiver_config>(
      variant_void, out, base_count, max_count);
}

auto carthage_quiver_role_colors(const void* variant_void,
                                 QVector3D* out,
                                 std::uint32_t base_count,
                                 std::size_t max_count) -> std::uint32_t {
  return quiver_config_role_colors<carthage_quiver_config>(
      variant_void, out, base_count, max_count);
}

} // namespace Render::GL::EquipmentRegistration
