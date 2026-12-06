#include "render/equipment/register_equipment_commander_weapons.h"

#include <cstdint>
#include <string>
#include <vector>

#include "render/equipment/register_equipment_internal.h"
#include "render/equipment/weapons/spear_renderer.h"
#include "render/equipment/weapons/sword_renderer.h"

namespace Render::GL::EquipmentRegistration {
namespace {

constexpr float k_scabbard_radius = 0.060F * 0.85F;
const QVector3D k_bare_blade_axis{0.02F, 0.90F, 0.36F};

template <const SwordRenderConfig& (*ConfigFn)(), WeaponGlow Glow>
auto glowing_sword() -> const SwordRenderConfig& {
  static const SwordRenderConfig config = with_glow(ConfigFn(), Glow);
  return config;
}

template <const SpearRenderConfig& (*ConfigFn)(), WeaponGlow Glow>
auto glowing_spear() -> const SpearRenderConfig& {
  static const SpearRenderConfig config = with_glow(ConfigFn(), Glow);
  return config;
}

template <const BowLook& (*LookFn)(), WeaponGlow Glow>
auto glowing_bow() -> const BowLook& {
  static const BowLook look = with_glow(LookFn(), Glow);
  return look;
}

template <const SwordRenderConfig& (*ConfigFn)(), WeaponGlow Glow, int ScabbardPermille>
auto build_sword(std::uint8_t base_role_byte) -> std::vector<StaticAttachmentSpec> {
  const auto& config = glowing_sword<ConfigFn, Glow>();
  if (ScabbardPermille <= 0) {
    return {Render::GL::sword_make_static_attachment(
        config, base_role_byte, k_bare_blade_axis)};
  }
  return {
      Render::GL::sword_make_static_attachment(config, base_role_byte),
      Render::GL::scabbard_make_static_attachment(
          k_scabbard_radius * (static_cast<float>(ScabbardPermille) / 1000.0F),
          humanoid_pelvis_bone(),
          static_cast<std::uint8_t>(base_role_byte + Render::GL::k_sword_role_count)),
  };
}

template <const SwordRenderConfig& (*ConfigFn)(), WeaponGlow Glow, int ScabbardPermille>
auto sword_colors(const void* variant_void,
                  QVector3D* out,
                  std::uint32_t base_count,
                  std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        count += Render::GL::sword_fill_role_colors(variant.palette,
                                                    glowing_sword<ConfigFn, Glow>(),
                                                    colors + count,
                                                    max - count);
        if (ScabbardPermille <= 0 || max <= count) {
          return count;
        }
        return count + Render::GL::scabbard_fill_role_colors(
                           variant.palette, colors + count, max - count);
      },
      out,
      base_count,
      max_count);
}

template <const SpearRenderConfig& (*ConfigFn)(), WeaponGlow Glow>
auto build_spear(std::uint8_t base_role_byte) -> std::vector<StaticAttachmentSpec> {
  return to_vector(Render::GL::spear_make_static_attachments(
      glowing_spear<ConfigFn, Glow>(), base_role_byte));
}

template <const SpearRenderConfig& (*ConfigFn)(), WeaponGlow Glow>
auto spear_colors(const void* variant_void,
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
               Render::GL::spear_fill_role_colors(variant.palette,
                                                  glowing_spear<ConfigFn, Glow>(),
                                                  colors + count,
                                                  max - count);
      },
      out,
      base_count,
      max_count);
}

template <const BowLook& (*LookFn)(), WeaponGlow Glow>
auto build_bow(std::uint8_t base_role_byte) -> std::vector<StaticAttachmentSpec> {
  return to_vector(Render::GL::bow_make_static_attachments(
      glowing_bow<LookFn, Glow>().config, base_role_byte));
}

// Bow roles in the order the bow model reads them: limbs, string, then the
// nocked arrow's shaft, head and fletching.
template <const BowLook& (*LookFn)(), WeaponGlow Glow>
auto bow_colors(const void* variant_void,
                QVector3D* out,
                std::uint32_t base_count,
                std::size_t max_count) -> std::uint32_t {
  return with_variant_palette(
      variant_void,
      [](const HumanoidVariant& variant,
         QVector3D* colors,
         std::uint32_t count,
         std::size_t max) {
        if (max - count < Render::GL::k_bow_role_count) {
          return count;
        }
        const auto& look = glowing_bow<LookFn, Glow>();
        colors[count] = look.body_color;
        colors[count + 1] = look.config.string_color;
        colors[count + 2] = variant.palette.wood;
        colors[count + 3] = look.config.metal_color;
        colors[count + 4] = look.config.fletching_color;
        return count + static_cast<std::uint32_t>(Render::GL::k_bow_role_count);
      },
      out,
      base_count,
      max_count);
}

// A plain weapon the troops already carry keeps the registration it has; only
// what is missing is added, so soldiers' models do not change.
void add_weapon(const char* plain_id,
                WeaponGlow glow,
                HumanoidEquipmentContribution contribution) {
  std::string id = plain_id;
  if (glow != WeaponGlow::None) {
    id += '+';
    id += weapon_glow_suffix(glow);
  }
  auto& registry = EquipmentRegistry::instance();
  if (registry.has(EquipmentCategory::Weapon, id)) {
    return;
  }
  registry.register_equipment_id(EquipmentCategory::Weapon, id);
  register_humanoid_equipment_contribution(
      registry.resolve_handle(EquipmentCategory::Weapon, id), contribution);
}

template <const SwordRenderConfig& (*ConfigFn)(), WeaponGlow Glow, int ScabbardPermille>
void add_sword(const char* id) {
  const auto roles = Render::GL::k_sword_role_count +
                     (ScabbardPermille > 0 ? Render::GL::k_scabbard_role_count : 0U);
  add_weapon(id,
             Glow,
             {.build_attachments = &build_sword<ConfigFn, Glow, ScabbardPermille>,
              .append_role_colors = &sword_colors<ConfigFn, Glow, ScabbardPermille>,
              .role_count = static_cast<std::uint8_t>(roles)});
}

template <const SpearRenderConfig& (*ConfigFn)(), WeaponGlow Glow>
void add_spear(const char* id) {
  add_weapon(id,
             Glow,
             {.build_attachments = &build_spear<ConfigFn, Glow>,
              .append_role_colors = &spear_colors<ConfigFn, Glow>,
              .role_count = static_cast<std::uint8_t>(Render::GL::k_spear_role_count)});
}

template <const BowLook& (*LookFn)(), WeaponGlow Glow>
void add_bow(const char* id) {
  add_weapon(id,
             Glow,
             {.build_attachments = &build_bow<LookFn, Glow>,
              .append_role_colors = &bow_colors<LookFn, Glow>,
              .role_count = static_cast<std::uint8_t>(Render::GL::k_bow_role_count)});
}

} // namespace

void register_commander_weapon_equipment() {
  using G = WeaponGlow;
#define SOI_ADD_SWORD(id, config, scabbard)                                            \
  add_sword<config, G::None, scabbard>(id);                                            \
  add_sword<config, G::Fire, scabbard>(id);                                            \
  add_sword<config, G::Ice, scabbard>(id);                                             \
  add_sword<config, G::Poison, scabbard>(id);
#define SOI_ADD_SPEAR(id, config)                                                      \
  add_spear<config, G::None>(id);                                                      \
  add_spear<config, G::Fire>(id);                                                      \
  add_spear<config, G::Ice>(id);                                                       \
  add_spear<config, G::Poison>(id);
#define SOI_ADD_BOW(id, look)                                                          \
  add_bow<look, G::None>(id);                                                          \
  add_bow<look, G::Fire>(id);                                                          \
  add_bow<look, G::Ice>(id);                                                           \
  add_bow<look, G::Poison>(id);
  SOI_COMMANDER_SWORDS(SOI_ADD_SWORD)
  SOI_COMMANDER_SPEARS(SOI_ADD_SPEAR)
  SOI_COMMANDER_BOWS(SOI_ADD_BOW)
#undef SOI_ADD_SWORD
#undef SOI_ADD_SPEAR
#undef SOI_ADD_BOW
}

} // namespace Render::GL::EquipmentRegistration
