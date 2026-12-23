#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "render/creature/humanoid/runtime/spear_pose_utils.h"
#include "render/creature/humanoid/runtime/sword_pose_utils.h"
#include "render/equipment/weapons/bow_renderer.h"
#include "render/equipment/weapons/weapon_forge.h"

// The look of every weapon a commander can hold: one table, read by the code
// that registers the weapon models and by the HUD that draws their icons, so
// the picture in the pack is the weapon in the hand.
namespace Render::GL {

// Magic on a weapon, as it shows. The values match Engine::Core::WeaponMagic.
enum class WeaponGlow : std::uint8_t {
  None = 0,
  Fire,
  Ice,
  Poison,
};

inline constexpr std::size_t k_weapon_glow_count = 4;

[[nodiscard]] auto weapon_glow_tint(WeaponGlow glow) -> QVector3D;
[[nodiscard]] auto weapon_glow_suffix(WeaponGlow glow) -> std::string_view;

// Splits "sword_falcata+fire" into the plain weapon's id and its glow. An
// unknown suffix reads as no glow.
[[nodiscard]] auto split_weapon_visual(std::string_view visual_id)
    -> std::pair<std::string_view, WeaponGlow>;

struct BowLook {
  BowRenderConfig config;
  QVector3D body_color{0.22F, 0.145F, 0.085F};
};

[[nodiscard]] auto with_glow(const SwordRenderConfig& base,
                             WeaponGlow glow) -> SwordRenderConfig;
[[nodiscard]] auto with_glow(const SpearRenderConfig& base,
                             WeaponGlow glow) -> SpearRenderConfig;
[[nodiscard]] auto with_glow(const BowLook& base, WeaponGlow glow) -> BowLook;

// The configs of the weapons that exist only as commander loot. The ones
// troops already carry keep their configs in the equipment registration.
[[nodiscard]] auto plain_spear_config() -> const SpearRenderConfig&;
[[nodiscard]] auto saguntine_sword_config() -> const SwordRenderConfig&;
[[nodiscard]] auto numidian_javelin_config() -> const SpearRenderConfig&;
[[nodiscard]] auto gaesum_config() -> const SpearRenderConfig&;
[[nodiscard]] auto sarissa_config() -> const SpearRenderConfig&;
[[nodiscard]] auto sepulcher_spear_config() -> const SpearRenderConfig&;
[[nodiscard]] auto roman_bow_look() -> const BowLook&;
[[nodiscard]] auto carthage_bow_look() -> const BowLook&;
[[nodiscard]] auto marcellus_bow_look() -> const BowLook&;
[[nodiscard]] auto hasdrubal_bow_look() -> const BowLook&;
[[nodiscard]] auto cretan_bow_look() -> const BowLook&;
[[nodiscard]] auto scythian_bow_look() -> const BowLook&;
[[nodiscard]] auto sepulcher_bow_look() -> const BowLook&;

// A commander's weapon as it is forged, with the colour of each palette slot.
// What he holds, what lies on the ground and the icon in his pack are all this.
struct CommanderWeaponLook {
  enum class Kind : std::uint8_t {
    Sword = 0,
    Spear,
    Bow,
  };
  Kind kind = Kind::Sword;
  std::vector<const ForgedWeapon*> parts;
  std::vector<QVector3D> colors;
  // A sword's blade, a spear from the hand to its point, a bow's height.
  float length = 1.0F;
  WeaponGlow glow = WeaponGlow::None;
  QVector3D glow_tint{1.0F, 1.0F, 1.0F};
};

// The look of a weapon by its render id, enchanted or plain. Empty for an id
// that is not a commander weapon.
[[nodiscard]] auto
commander_weapon_look(std::string_view visual_id) -> std::optional<CommanderWeaponLook>;

// Every plain commander weapon id, for tests and tools.
[[nodiscard]] auto commander_weapon_visual_ids() -> std::vector<std::string>;

} // namespace Render::GL
