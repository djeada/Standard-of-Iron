#pragma once

#include "../../core/component_commander.h"
#include "combat_action_definition.h"

namespace Game::Systems::CombatActions {

// A proposed move is cheap to preview. It spends the previous contact only
// when the swing actually starts, after input, stamina and recovery checks.
struct CommanderBlow {
  CombatActionId id{CombatActionId::None};
  int step{0};
  bool heavy{false};
};

[[nodiscard]] inline auto
attack_stamina_cost(const CombatActionDefinition& move,
                    const Engine::Core::EquippedWeaponEffect* weapon,
                    bool heavy) noexcept -> float {
  float const cost = heavy ? move.heavy_stamina_cost : move.light_stamina_cost;
  return weapon != nullptr ? cost * weapon->stamina : cost;
}

[[nodiscard]] auto
weapon_family_of(Engine::Core::CombatAttackFamily family) noexcept -> WeaponFamily;

[[nodiscard]] inline auto
confirmed_hits(const Engine::Core::CommanderComponent& commander) noexcept -> int {
  return commander.combo_step + static_cast<int>(commander.has_combo_contact());
}

[[nodiscard]] auto
combo_source(const Engine::Core::CommanderComponent& commander,
             const Engine::Core::RpgCommanderActionComponent* action) noexcept
    -> const CombatActionDefinition*;

[[nodiscard]] auto plan_commander_blow(
    const Engine::Core::CommanderComponent& commander,
    const Engine::Core::RpgCommanderActionComponent* action,
    WeaponFamily weapon,
    Engine::Core::CommanderCombatIntentType intent,
    bool outside_reach = false,
    CombatActionId directional_opener = CombatActionId::None) noexcept -> CommanderBlow;

void commit_commander_blow(Engine::Core::CommanderComponent& commander,
                           const CommanderBlow& blow,
                           const CombatActionDefinition& definition) noexcept;

void advance_combo(Engine::Core::CommanderComponent& commander,
                   const Engine::Core::RpgCommanderActionComponent* action,
                   float dt) noexcept;

} // namespace Game::Systems::CombatActions
