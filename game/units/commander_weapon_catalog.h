#pragma once

#include <QByteArray>
#include <QString>

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../core/component_commander.h"

namespace Game::Units {

// The body decides which weapons a commander can use: a spear commander fights
// with spears, a sword commander with swords, and a bow commander carries a bow
// and a sidearm. A weapon of another family can still be carried in the bag.
enum class WeaponFamily : std::uint8_t {
  Sword = 0,
  Spear,
  Bow,
};

enum class WeaponTier : std::uint8_t {
  Ordinary = 0,
  Improved,
  Rare,
};

enum class WeaponSlot : std::uint8_t {
  Melee = 0,
  Ranged,
};

using WeaponMagic = Engine::Core::WeaponMagic;
using WeaponStats = Engine::Core::EquippedWeaponEffect;

// Magic that can be laid on any weapon. Its stats multiply the weapon's own
// (reach and range add), so an enchantment carries a price as well as a gift.
struct EnchantmentDefinition {
  std::string id;
  std::string name;
  // The enchanted weapon's name, with {weapon} standing for the plain one.
  std::string name_pattern;
  std::string description;
  std::array<float, 3> tint{1.0F, 1.0F, 1.0F};
  WeaponStats stats{};
};

// A weapon as the game uses it: a plain one from the catalogue, or a plain one
// with an enchantment on top. The id of an enchanted weapon is written
// <weapon>+<enchantment>.
struct WeaponDefinition {
  std::string id;
  // The plain weapon underneath; the same as `id` when there is no magic.
  std::string base_id;
  // The enchantment's id, empty for a plain weapon.
  std::string enchantment;
  // The plain weapon's name. `name_pattern` is empty for a plain weapon and
  // otherwise wraps it, as in "Venomed {weapon}".
  std::string name;
  std::string name_pattern;
  std::string description;
  std::string magic_description;
  // The render equipment id drawn in the commander's hand: the plain weapon's
  // look, with +<enchantment> appended when it is enchanted.
  std::string visual;
  std::array<float, 3> tint{1.0F, 1.0F, 1.0F};
  WeaponFamily family = WeaponFamily::Sword;
  WeaponTier tier = WeaponTier::Ordinary;
  WeaponStats stats{};

  [[nodiscard]] auto enchanted() const noexcept -> bool { return !enchantment.empty(); }
  // The name in the catalogue's own language, pattern applied.
  [[nodiscard]] auto full_name() const -> std::string;
};

struct CommanderLoadoutIds {
  std::string melee;
  std::string ranged;
};

struct LootTable {
  std::string id;
  int ordinary_weight = 0;
  int improved_weight = 0;
  int rare_weight = 0;
  // The share of drops that come enchanted, and how the enchantments are
  // weighted against each other.
  float enchant_chance = 0.0F;
  std::vector<std::pair<std::string, int>> enchant_weights;
  std::vector<std::string> excluded;

  [[nodiscard]] auto weight(WeaponTier tier) const -> int;
  [[nodiscard]] auto total_weight() const -> int {
    return ordinary_weight + improved_weight + rare_weight;
  }
};

inline constexpr std::string_view k_shrine_loot_table = "iron_sepulcher_shrine";

[[nodiscard]] auto weapon_family_key(WeaponFamily family) -> std::string_view;
[[nodiscard]] auto weapon_tier_key(WeaponTier tier) -> std::string_view;
[[nodiscard]] auto weapon_magic_key(WeaponMagic magic) -> std::string_view;
[[nodiscard]] auto
parse_weapon_family(std::string_view key) -> std::optional<WeaponFamily>;
[[nodiscard]] auto parse_weapon_tier(std::string_view key) -> std::optional<WeaponTier>;

[[nodiscard]] inline auto weapon_slot_of(WeaponFamily family) -> WeaponSlot {
  return family == WeaponFamily::Bow ? WeaponSlot::Ranged : WeaponSlot::Melee;
}

// Splits <weapon>+<enchantment> into its halves; the second is empty for a
// plain weapon.
[[nodiscard]] auto
split_weapon_id(std::string_view id) -> std::pair<std::string_view, std::string_view>;
[[nodiscard]] auto enchanted_weapon_id(std::string_view base,
                                       std::string_view enchantment) -> std::string;

class CommanderWeaponCatalog {
public:
  // The shipped catalogue, loaded from assets/data/commanders/weapons.json the
  // first time it is asked for.
  [[nodiscard]] static auto instance() -> const CommanderWeaponCatalog&;

  // Replaces the shared catalogue. Returns false, and leaves it as it was, when
  // the file cannot be read or holds no usable weapon.
  static auto load_from_file(const QString& path) -> bool;
  static auto load_from_json(const QByteArray& json) -> bool;
  static void reload_default();

  // The plain weapons, in file order.
  [[nodiscard]] auto weapons() const -> const std::vector<WeaponDefinition>& {
    return m_weapons;
  }
  [[nodiscard]] auto enchantments() const -> const std::vector<EnchantmentDefinition>& {
    return m_enchantments;
  }
  // Every weapon the game can hand out: the plain ones and each of them under
  // each enchantment.
  [[nodiscard]] auto all_weapons() const -> std::vector<const WeaponDefinition*>;

  // Looks up a plain or an enchanted weapon by id.
  [[nodiscard]] auto find(std::string_view id) const -> const WeaponDefinition*;
  [[nodiscard]] auto
  find_enchantment(std::string_view id) const -> const EnchantmentDefinition*;
  [[nodiscard]] auto
  weapons_of(WeaponFamily family) const -> std::vector<const WeaponDefinition*>;

  [[nodiscard]] auto
  default_for_family(WeaponFamily family) const -> const WeaponDefinition*;

  // The weapons a commander starts a match with. `melee_family` is what his body
  // fights with up close; `carries_bow` adds the ranged slot.
  [[nodiscard]] auto default_loadout(std::string_view commander_id,
                                     WeaponFamily melee_family,
                                     bool carries_bow) const -> CommanderLoadoutIds;

  [[nodiscard]] auto loot_table(std::string_view id) const -> const LootTable*;

  // One draw from a loot table. The answer is a pure function of `seed`, so the
  // same shrine in the same match always gives the same weapon however often
  // the question is asked.
  [[nodiscard]] auto roll_loot(std::string_view table_id,
                               std::uint64_t seed) const -> const WeaponDefinition*;

  // The share of draws from a table that land on a tier, for tests and tuning.
  [[nodiscard]] auto tier_chance(std::string_view table_id,
                                 WeaponTier tier) const -> float;
  // The share of draws from a table that come enchanted.
  [[nodiscard]] auto enchant_chance(std::string_view table_id) const -> float;

  [[nodiscard]] auto bag_capacity() const -> int { return m_bag_capacity; }
  [[nodiscard]] auto pickup_radius() const -> float { return m_pickup_radius; }

private:
  friend auto parse_catalog(const QByteArray& json,
                            CommanderWeaponCatalog& out) -> bool;

  std::vector<WeaponDefinition> m_weapons;
  std::vector<EnchantmentDefinition> m_enchantments;
  // Every plain weapon under every enchantment, built once at load so a lookup
  // hands back a stable definition.
  std::vector<WeaponDefinition> m_enchanted;
  std::vector<std::pair<std::string, CommanderLoadoutIds>> m_commander_defaults;
  std::string m_default_sword;
  std::string m_default_spear;
  std::string m_default_bow;
  std::vector<LootTable> m_loot_tables;
  int m_bag_capacity = 12;
  float m_pickup_radius = 2.2F;
};

} // namespace Game::Units
