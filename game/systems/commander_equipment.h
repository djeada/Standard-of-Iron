#pragma once

#include <QString>

#include <optional>
#include <string>
#include <string_view>

#include "../core/component_commander.h"
#include "../units/commander_weapon_catalog.h"
#include "../units/spawn_type.h"

namespace Engine::Core {
class World;
class Entity;
class AttackComponent;
class UnitComponent;
} // namespace Engine::Core

// What a commander holds and what it does to him. The catalogue says what a
// weapon is; this turns the equipped pair into the attack numbers the rest of
// the simulation already reads. Every commander may wield every weapon: a
// sword or a spear in hand, and a bow.
//
// A commander's troop profile was tuned with the weapon he is known for in his
// hand. So a weapon's catalogue numbers are not applied raw: they are measured
// against that signature weapon. With his own kit a commander fights exactly
// as his profile says, and any other weapon moves him by the difference. A
// family outside his own kit is measured against that family's plain weapon and
// goes without the mastery bonus.
namespace Game::Systems::CommanderEquipment {

inline constexpr float k_favoured_weapon_bonus = 0.2F;

struct BodyWeapons {
  Game::Units::WeaponFamily melee = Game::Units::WeaponFamily::Sword;
  bool carries_bow = false;
};

// The weapons a body is trained in, or nothing for a unit that is not a
// commander body at all.
[[nodiscard]] auto
body_weapons(Game::Units::SpawnType spawn_type) -> std::optional<BodyWeapons>;

[[nodiscard]] auto can_wield(Game::Units::SpawnType spawn_type,
                             const Game::Units::WeaponDefinition& weapon) -> bool;

// The family a commander is known for: the bow for one who carries it, else
// his close weapon.
[[nodiscard]] auto favoured_family(Game::Units::SpawnType spawn_type)
    -> std::optional<Game::Units::WeaponFamily>;

// Whether a family is part of the body's own kit, and so fought with the
// mastery bonus. A bow commander's sidearm counts.
[[nodiscard]] auto is_trained_with(Game::Units::SpawnType spawn_type,
                                   Game::Units::WeaponFamily family) -> bool;

// The weapons a commander is known for: what he starts a match holding and
// what every other weapon is measured against.
[[nodiscard]] auto signature_loadout(std::string_view commander_id,
                                     Game::Units::SpawnType spawn_type)
    -> Game::Units::CommanderLoadoutIds;

// What a weapon does in the hands of a commander whose signature weapon for
// that slot is `signature`: multipliers divided, reach, range and finisher
// subtracted, the magic taken as it is. A null signature measures against a
// featureless weapon.
[[nodiscard]] auto relative_effect(const Game::Units::WeaponStats& weapon,
                                   const Game::Units::WeaponStats* signature)
    -> Engine::Core::EquippedWeaponEffect;

// The effect a weapon would have in this commander's hands, whether or not he
// holds it. The HUD compares weapons with this.
[[nodiscard]] auto effect_for(std::string_view commander_id,
                              Game::Units::SpawnType spawn_type,
                              const Game::Units::WeaponDefinition& weapon)
    -> Engine::Core::EquippedWeaponEffect;

// A weapon's name in the player's language, enchantment and all.
[[nodiscard]] auto display_name(const Game::Units::WeaponDefinition& weapon) -> QString;

// Re-reads the look and the numbers of both slots from the catalogue. A slot
// whose weapon the catalogue no longer knows is emptied.
void refresh(Engine::Core::CommanderEquipmentComponent& equipment,
             std::string_view commander_id,
             Game::Units::SpawnType spawn_type);

// Gives a commander without equipment the weapons he is known for. Returns the
// component either way, or null for a unit that is not a commander.
auto ensure_loadout(Engine::Core::Entity& commander)
    -> Engine::Core::CommanderEquipmentComponent*;

struct Swap {
  bool equipped = false;
  // What was in the hand before, empty when the slot was bare.
  std::string previous_item;
  std::string previous_key;
};

// Puts a weapon in the slot its family belongs to. Refused when the body
// cannot fight with it.
auto equip(Engine::Core::Entity& commander,
           const Game::Units::WeaponDefinition& weapon,
           std::string_view key) -> Swap;

// The attack numbers a body would have with a pair of weapon effects, without
// touching anything. The HUD compares weapons with this, so what it prints is
// what the simulation uses.
struct AttackNumbers {
  int melee_damage = 0;
  float melee_range = 0.0F;
  float melee_cooldown = 0.0F;
  int ranged_damage = 0;
  float ranged_range = 0.0F;
  float ranged_cooldown = 0.0F;
  // The body has no bow of its own and shoots with one it picked up.
  bool borrowed_bow = false;
};

[[nodiscard]] auto
attack_numbers(const Engine::Core::UnitComponent& unit,
               const Engine::Core::EquippedWeaponEffect* melee,
               const Engine::Core::EquippedWeaponEffect* ranged) -> AttackNumbers;

// Hands every commander who has none the weapons he is known for: a freshly
// spawned one, and one loaded from a save older than commander equipment.
void ensure_loadouts(Engine::Core::World& world);

// Writes every equipped commander's attack numbers from his troop profile and
// his weapons. Run each tick after the profile reset, so the result never
// compounds and a loaded save needs no fix-up.
void apply_attack_stats(Engine::Core::World& world);

} // namespace Game::Systems::CommanderEquipment
