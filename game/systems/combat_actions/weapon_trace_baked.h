#pragma once

#include "combat_action_definition.h"
#include "weapon_trace_sampling.h"

namespace Game::Systems::CombatActions {

// Where the clip an action plays carries the weapon, read from the sockets
// baked with it.
[[nodiscard]] auto sample_baked_sword_sweep(const CombatActionDefinition& definition,
                                            float previous,
                                            float current) -> WeaponSweep;

[[nodiscard]] auto sample_baked_spear_sweep(const CombatActionDefinition& definition,
                                            float previous,
                                            float current) -> WeaponSweep;

} // namespace Game::Systems::CombatActions
