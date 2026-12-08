#include "render/equipment/weapons/commander_weapon_looks.h"

#include <algorithm>
#include <array>

#include "animation/rig/humanoid_proportions.h"
#include "render/equipment/register_equipment_commander_weapons.h"

namespace Render::GL {

namespace {

using HP = HumanProportions;

[[nodiscard]] auto mix(const QVector3D& a, const QVector3D& b, float t) -> QVector3D {
  return (a * (1.0F - t)) + (b * t);
}

[[nodiscard]] auto sword_shape(const SwordRenderConfig& cfg) -> CommanderWeaponShape {
  CommanderWeaponShape shape;
  shape.kind = CommanderWeaponShape::Kind::Sword;
  shape.length = cfg.sword_length;
  shape.width = cfg.sword_width;
  shape.guard_half_width = cfg.guard_half_width;
  shape.curve = cfg.blade_curve;
  shape.mid_width_scale = cfg.blade_mid_width_scale;
  shape.tip_width_scale = cfg.blade_tip_width_scale;
  shape.taper_bias = cfg.blade_taper_bias;
  shape.pommel_radius = cfg.pommel_radius;
  shape.hooked_pommel = cfg.has_hooked_pommel;
  shape.guard_spikes = cfg.guard_spike_length > 0.08F;
  shape.primary = cfg.metal_color;
  shape.secondary = cfg.grip_color.lengthSquared() > 1.0e-6F
                        ? cfg.grip_color
                        : QVector3D(0.36F, 0.22F, 0.12F);
  return shape;
}

[[nodiscard]] auto spear_shape(const SpearRenderConfig& cfg) -> CommanderWeaponShape {
  CommanderWeaponShape shape;
  shape.kind = CommanderWeaponShape::Kind::Spear;
  shape.length = cfg.spear_length;
  shape.width = cfg.shaft_radius * 2.0F;
  shape.head_length = cfg.spearhead_length;
  shape.primary = cfg.spearhead_color;
  shape.secondary = cfg.shaft_color;
  return shape;
}

[[nodiscard]] auto bow_shape(const BowLook& look) -> CommanderWeaponShape {
  CommanderWeaponShape shape;
  shape.kind = CommanderWeaponShape::Kind::Bow;
  shape.length =
      (look.config.bow_top_y - look.config.bow_bot_y) * look.config.bow_height_scale;
  shape.width = look.config.bow_rod_radius * 2.0F;
  shape.curve = look.config.bow_depth;
  shape.recurve = look.config.bow_curve_factor;
  shape.primary = look.body_color;
  shape.secondary = look.config.string_color;
  return shape;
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

// An enchanted blade keeps its shape and takes the colour of its magic: the
// edge nearly all of it, the darker fuller the rest.
auto with_glow(const SwordRenderConfig& base, WeaponGlow glow) -> SwordRenderConfig {
  if (glow == WeaponGlow::None) {
    return base;
  }
  SwordRenderConfig cfg = base;
  const QVector3D tint = weapon_glow_tint(glow);
  cfg.metal_color = mix(base.metal_color, tint, 0.78F);
  cfg.fuller_color = tint * 0.62F;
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
    cfg.metal_color = QVector3D(0.90F, 0.92F, 0.96F);
    cfg.grip_color = QVector3D(0.46F, 0.12F, 0.10F);
    cfg.sword_length = 0.80F;
    cfg.sword_width = 0.084F;
    cfg.guard_half_width = 0.092F;
    cfg.handle_radius = 0.017F;
    cfg.pommel_radius = 0.050F;
    cfg.pommel_length = 0.060F;
    cfg.blade_ricasso = 0.06F;
    cfg.blade_taper_bias = 0.55F;
    cfg.blade_mid_width_scale = 1.36F;
    cfg.blade_tip_width_scale = 0.10F;
    cfg.blade_curve = 0.0F;
    cfg.guard_curve = 0.05F;
    cfg.guard_spike_length = 0.03F;
    cfg.material_id = 3;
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

auto commander_weapon_shape(std::string_view visual_id)
    -> std::optional<CommanderWeaponShape> {
  const auto [plain, glow] = split_weapon_visual(visual_id);
  std::optional<CommanderWeaponShape> shape;
#define SOI_SWORD_SHAPE(id, config, sheathed)                                          \
  if (plain == (id)) {                                                                 \
    shape = sword_shape(with_glow(EquipmentRegistration::config(), glow));             \
  }
#define SOI_SPEAR_SHAPE(id, config)                                                    \
  if (plain == (id)) {                                                                 \
    shape = spear_shape(with_glow(EquipmentRegistration::config(), glow));             \
  }
#define SOI_BOW_SHAPE(id, look)                                                        \
  if (plain == (id)) {                                                                 \
    shape = bow_shape(with_glow(look(), glow));                                        \
  }
  SOI_COMMANDER_SWORDS(SOI_SWORD_SHAPE)
  SOI_COMMANDER_SPEARS(SOI_SPEAR_SHAPE)
  SOI_COMMANDER_BOWS(SOI_BOW_SHAPE)
#undef SOI_SWORD_SHAPE
#undef SOI_SPEAR_SHAPE
#undef SOI_BOW_SHAPE
  if (shape.has_value()) {
    shape->glow = glow;
    shape->glow_tint = weapon_glow_tint(glow);
  }
  return shape;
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
