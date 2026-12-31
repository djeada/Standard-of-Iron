#pragma once

#include "../../core/component_gameplay.h"
#include "../../core/entity.h"
#include "../combat_actions/combat_action_definition.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems::Combat {

[[nodiscard]] auto
is_rts_melee_action(Game::Systems::CombatActions::CombatActionId id) -> bool;

[[nodiscard]] auto
is_rts_attack_action(Game::Systems::CombatActions::CombatActionId id) -> bool;

[[nodiscard]] auto is_advanced_rts_commander_melee(
    const Engine::Core::Entity& attacker,
    const Game::Systems::CombatActions::CombatActionDefinition& definition) -> bool;

[[nodiscard]] auto target_uses_rpg_combat(Engine::Core::World& world,
                                          Engine::Core::EntityID target_id) -> bool;

[[nodiscard]] auto
rts_melee_reach(const Engine::Core::AttackComponent* attack,
                const Engine::Core::CommanderComponent* commander,
                const Game::Systems::CombatActions::CombatActionDefinition& definition,
                bool advanced_commander_melee) -> float;

[[nodiscard]] auto rts_melee_target_still_stands(
    Engine::Core::World& world,
    const Engine::Core::Entity& attacker,
    const Engine::Core::RpgCommanderActionComponent& action) -> bool;

[[nodiscard]] auto melee_contact_comes_from_the_sweep(
    Engine::Core::World& world,
    const Engine::Core::Entity& attacker,
    const Game::Systems::CombatActions::CombatActionDefinition& definition,
    const Engine::Core::RpgCommanderActionComponent& action) -> bool;

// Struck out of his stance, not just made to blink.
[[nodiscard]] auto is_off_balance(const Engine::Core::Entity& fighter) -> bool;

// A light stroke of his has come back at him off a shield, and he has not got the
// weapon in hand again.
[[nodiscard]] auto is_thrown_back(const Engine::Core::Entity& fighter) -> bool;

// The moment his man waits for: he is off his balance, has nothing left to cover
// himself with, or his stroke is spent.
[[nodiscard]] auto lies_open(const Engine::Core::Entity& fighter) -> bool;

void halt_action(Engine::Core::RpgCommanderActionComponent& action);

// The weapon is let down again and the body is free.
void abandon_blow(Engine::Core::Entity& fighter);

// The same, and the string of blows it belonged to is at an end.
void break_off_blow(Engine::Core::Entity& fighter);

} // namespace Game::Systems::Combat
