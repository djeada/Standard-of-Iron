#include "render/equipment/weapons/commander_weapon_looks.h"

#include <algorithm>
#include <array>

#include "animation/rig/humanoid_proportions.h"
#include "render/equipment/register_equipment_commander_weapons.h"
#include "render/equipment/weapons/spear_renderer.h"
#include "render/equipment/weapons/sword_renderer.h"

namespace Render::GL {

namespace {

using HP = HumanProportions;

[[nodiscard]] auto mix(const QVector3D& a, const QVector3D& b, float t) -> QVector3D {
  return (a * (1.0F - t)) + (b * t);
}

[[nodiscard]] auto look_of(const SwordRenderConfig& cfg) -> CommanderWeaponLook {
  CommanderWeaponLook look;
  look.kind = CommanderWeaponLook::Kind::Sword;
  look.parts = {&forged_sword(cfg)};
  look.colors.resize(k_sword_role_count);
  sword_fill_role_colors(cfg, look.colors.data(), look.colors.size());
  look.length = cfg.sword_length;
  return look;
}

[[nodiscard]] auto look_of(const SpearRenderConfig& cfg) -> CommanderWeaponLook {
  CommanderWeaponLook look;
  look.kind = CommanderWeaponLook::Kind::Spear;
  look.parts = {&forged_spear(cfg)};
  look.colors.resize(k_spear_role_count);
  HumanoidPalette plain;
  plain.leather = QVector3D(0.36F, 0.22F, 0.12F);
  spear_fill_role_colors(plain, cfg, look.colors.data(), look.colors.size());
  look.length = cfg.spear_length + cfg.spearhead_length;
  return look;
}

[[nodiscard]] auto look_of(const BowLook& bow) -> CommanderWeaponLook {
  CommanderWeaponLook look;
  look.kind = CommanderWeaponLook::Kind::Bow;
  auto const forged = forged_bow(bow.config);
  look.parts.assign(forged.begin(), forged.end());
  look.colors = {bow.body_color, bow.config.string_color};
  look.length =
      (bow.config.bow_top_y - bow.config.bow_bot_y) * bow.config.bow_height_scale;
  return look;
}

[[nodiscard]] auto standing_bow(float depth, float curve, float height) -> BowLook {
  BowLook look;
  look.config.bow_depth = depth;
  look.config.bow_curve_factor = curve;
  look.config.bow_height_scale = height;
  look.config.bow_forward_offset = 0.0F;
  look.config.bow_top_y = HP::SHOULDER_Y + 0.55F;
  look.config.bow_bot_y = HP::WAIST_Y - 0.25F;
  return look;
}

} // namespace

auto weapon_glow_tint(WeaponGlow glow) -> QVector3D {
  switch (glow) {
  case WeaponGlow::Fire:
    return {1.0F, 0.42F, 0.08F};
  case WeaponGlow::Ice:
    return {0.55F, 0.85F, 1.0F};
  case WeaponGlow::Poison:
    return {0.45F, 0.95F, 0.25F};
  case WeaponGlow::None:
    break;
  }
  return {1.0F, 1.0F, 1.0F};
}

auto weapon_glow_suffix(WeaponGlow glow) -> std::string_view {
  switch (glow) {
  case WeaponGlow::Fire:
    return "fire";
  case WeaponGlow::Ice:
    return "ice";
  case WeaponGlow::Poison:
    return "poison";
  case WeaponGlow::None:
    break;
  }
  return "";
}

auto split_weapon_visual(std::string_view visual_id)
    -> std::pair<std::string_view, WeaponGlow> {
  const auto plus = visual_id.find('+');
  if (plus == std::string_view::npos) {
    return {visual_id, WeaponGlow::None};
  }
  const auto suffix = visual_id.substr(plus + 1);
  for (const auto glow : {WeaponGlow::Fire, WeaponGlow::Ice, WeaponGlow::Poison}) {
    if (weapon_glow_suffix(glow) == suffix) {
      return {visual_id.substr(0, plus), glow};
    }
  }
  return {visual_id.substr(0, plus), WeaponGlow::None};
}

// An enchanted blade keeps its shape and takes the colour of its magic.
auto with_glow(const SwordRenderConfig& base, WeaponGlow glow) -> SwordRenderConfig {
  if (glow == WeaponGlow::None) {
    return base;
  }
  SwordRenderConfig cfg = base;
  const QVector3D tint = weapon_glow_tint(glow);
  cfg.metal_color = mix(base.metal_color, tint, 0.78F);
  return cfg;
}

auto with_glow(const SpearRenderConfig& base, WeaponGlow glow) -> SpearRenderConfig {
  if (glow == WeaponGlow::None) {
    return base;
  }
  SpearRenderConfig cfg = base;
  const QVector3D tint = weapon_glow_tint(glow);
  cfg.spearhead_color = mix(base.spearhead_color, tint, 0.82F);
  cfg.shaft_color = mix(base.shaft_color, tint, 0.16F);
  return cfg;
}

auto with_glow(const BowLook& base, WeaponGlow glow) -> BowLook {
  if (glow == WeaponGlow::None) {
    return base;
  }
  BowLook look = base;
  const QVector3D tint = weapon_glow_tint(glow);
  look.body_color = mix(base.body_color, tint, 0.42F);
  look.config.string_color = tint;
  look.config.metal_color = mix(base.config.metal_color, tint, 0.7F);
  return look;
}

// The issue spear: every plain spear in the game is this one, at the issue
// length the hit trace measures with.
auto plain_spear_config() -> const SpearRenderConfig& {
  static const SpearRenderConfig config = []() {
    SpearRenderConfig cfg;
    cfg.shaft_color = QVector3D(0.5F, 0.3F, 0.2F) * QVector3D(0.85F, 0.75F, 0.65F);
    cfg.spearhead_color = QVector3D(0.75F, 0.76F, 0.80F);
    cfg.shaft_radius = 0.018F;
    return cfg;
  }();
  return config;
}

// A short, broad, leaf-waisted blade of bright steel: the Saguntine smiths'
// answer to the gladius.
auto saguntine_sword_config() -> const SwordRenderConfig& {
  static const SwordRenderConfig config = []() {
    SwordRenderConfig cfg;
    cfg.form = SwordForm::Leaf;
    cfg.sword_length = 0.80F;
    cfg.sword_width = 0.104F;
    cfg.metal_color = QVector3D(0.90F, 0.92F, 0.96F);
    cfg.fitting_color = QVector3D(0.74F, 0.56F, 0.28F);
    cfg.grip_color = QVector3D(0.46F, 0.12F, 0.10F);
    return cfg;
  }();
  return config;
}

// Light, thin and short-headed: made to be thrown, quick in the hand.
auto numidian_javelin_config() -> const SpearRenderConfig& {
  static const SpearRenderConfig config = []() {
    SpearRenderConfig cfg;
    cfg.shaft_color = QVector3D(0.62F, 0.46F, 0.26F);
    cfg.spearhead_color = QVector3D(0.70F, 0.70F, 0.72F);
    cfg.spear_length = 0.98F;
    cfg.shaft_radius = 0.014F;
    cfg.spearhead_length = 0.13F;
    cfg.spearhead_width = 0.044F;
    return cfg;
  }();
  return config;
}

// The Gallic gaesum: a heavy shaft under a long, broad iron head.
auto gaesum_config() -> const SpearRenderConfig& {
  static const SpearRenderConfig config = []() {
    SpearRenderConfig cfg;
    cfg.shaft_color = QVector3D(0.34F, 0.24F, 0.15F);
    cfg.spearhead_color = QVector3D(0.56F, 0.58F, 0.60F);
    cfg.spear_length = 1.22F;
    cfg.shaft_radius = 0.025F;
    cfg.spearhead_length = 0.34F;
    cfg.spearhead_width = 0.110F;
    return cfg;
  }();
  return config;
}

// As long as a commander can swing at all, with a small bright head.
auto sarissa_config() -> const SpearRenderConfig& {
  static const SpearRenderConfig config = []() {
    SpearRenderConfig cfg;
    cfg.shaft_color = QVector3D(0.50F, 0.38F, 0.22F);
    cfg.spearhead_color = QVector3D(0.86F, 0.80F, 0.56F);
    cfg.spear_length = 1.72F;
    cfg.shaft_radius = 0.019F;
    cfg.spearhead_length = 0.22F;
    cfg.spearhead_width = 0.056F;
    return cfg;
  }();
  return config;
}

// Barrow iron on a black shaft, the head long and thin as a grave marker.
auto sepulcher_spear_config() -> const SpearRenderConfig& {
  static const SpearRenderConfig config = []() {
    SpearRenderConfig cfg;
    cfg.shaft_color = QVector3D(0.16F, 0.15F, 0.16F);
    cfg.spearhead_color = QVector3D(0.60F, 0.72F, 0.70F);
    cfg.spear_length = 1.42F;
    cfg.shaft_radius = 0.020F;
    cfg.spearhead_length = 0.40F;
    cfg.spearhead_width = 0.062F;
    return cfg;
  }();
  return config;
}

auto roman_bow_look() -> const BowLook& {
  static const BowLook look{.config = EquipmentRegistration::roman_bow_config()};
  return look;
}

auto carthage_bow_look() -> const BowLook& {
  static const BowLook look{.config = EquipmentRegistration::carthage_bow_config()};
  return look;
}

auto marcellus_bow_look() -> const BowLook& {
  static const BowLook look{.config = EquipmentRegistration::marcellus_bow_config(),
                            .body_color = QVector3D(0.07F, 0.04F, 0.02F)};
  return look;
}

auto hasdrubal_bow_look() -> const BowLook& {
  static const BowLook look{.config = EquipmentRegistration::hasdrubal_bow_config(),
                            .body_color = QVector3D(0.09F, 0.05F, 0.02F)};
  return look;
}

// Tall and deep, of horn and sinew: the Cretan archers' bow.
auto cretan_bow_look() -> const BowLook& {
  static const BowLook look = []() {
    BowLook out = standing_bow(0.30F, 1.12F, 1.10F);
    out.body_color = QVector3D(0.42F, 0.30F, 0.16F);
    out.config.string_color = QVector3D(0.78F, 0.72F, 0.60F);
    return out;
  }();
  return look;
}

// Short and savagely recurved, a horseman's bow.
auto scythian_bow_look() -> const BowLook& {
  static const BowLook look = []() {
    BowLook out = standing_bow(0.36F, 1.62F, 0.74F);
    out.body_color = QVector3D(0.50F, 0.18F, 0.10F);
    out.config.string_color = QVector3D(0.86F, 0.78F, 0.52F);
    return out;
  }();
  return look;
}

// Pale as old bone, strung with something that was never gut.
auto sepulcher_bow_look() -> const BowLook& {
  static const BowLook look = []() {
    BowLook out = standing_bow(0.26F, 1.30F, 1.16F);
    out.body_color = QVector3D(0.74F, 0.76F, 0.70F);
    out.config.string_color = QVector3D(0.30F, 0.86F, 0.62F);
    out.config.bow_rod_radius = 0.030F;
    return out;
  }();
  return look;
}

auto commander_weapon_look(std::string_view visual_id)
    -> std::optional<CommanderWeaponLook> {
  const auto [plain, glow] = split_weapon_visual(visual_id);
  std::optional<CommanderWeaponLook> look;
#define SOI_SWORD_LOOK(id, config, sheathed)                                           \
  if (plain == (id)) {                                                                 \
    look = look_of(with_glow(EquipmentRegistration::config(), glow));                  \
  }
#define SOI_SPEAR_LOOK(id, config)                                                     \
  if (plain == (id)) {                                                                 \
    look = look_of(with_glow(EquipmentRegistration::config(), glow));                  \
  }
#define SOI_BOW_LOOK(id, bow)                                                          \
  if (plain == (id)) {                                                                 \
    look = look_of(with_glow(bow(), glow));                                            \
  }
  SOI_COMMANDER_SWORDS(SOI_SWORD_LOOK)
  SOI_COMMANDER_SPEARS(SOI_SPEAR_LOOK)
  SOI_COMMANDER_BOWS(SOI_BOW_LOOK)
#undef SOI_SWORD_LOOK
#undef SOI_SPEAR_LOOK
#undef SOI_BOW_LOOK
  if (look.has_value()) {
    look->glow = glow;
    look->glow_tint = weapon_glow_tint(glow);
  }
  return look;
}

auto commander_weapon_visual_ids() -> std::vector<std::string> {
  std::vector<std::string> ids;
#define SOI_SWORD_ID(id, config, sheathed) ids.emplace_back(id);
#define SOI_PLAIN_ID(id, config) ids.emplace_back(id);
  SOI_COMMANDER_SWORDS(SOI_SWORD_ID)
  SOI_COMMANDER_SPEARS(SOI_PLAIN_ID)
  SOI_COMMANDER_BOWS(SOI_PLAIN_ID)
#undef SOI_SWORD_ID
#undef SOI_PLAIN_ID
  return ids;
}

} // namespace Render::GL
