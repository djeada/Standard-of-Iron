#pragma once

#include <optional>
#include <vector>

#include "../../core/component_combat.h"
#include "combat_action_definition.h"

namespace Game::Systems::CombatActions {

[[nodiscard]] auto crossed_events_between(const CombatActionDefinition& definition,
                                          float previous_normalized_time,
                                          float current_normalized_time,
                                          std::uint8_t first_event_index = 0U)
    -> std::vector<CombatActionEvent>;

[[nodiscard]] auto advance_combat_action_events(
    Engine::Core::RpgCommanderActionComponent& action,
    float delta_time,
    const CombatActionDefinition& definition) -> std::vector<CombatActionEvent>;

// The event the action passed last, if it has passed any.
[[nodiscard]] auto last_event(const Engine::Core::RpgCommanderActionComponent& action,
                              const CombatActionDefinition& definition)
    -> std::optional<CombatActionEventType>;

// The weapon has met something. It is held there for an instant, then drives on
// a little faster, so the recovery and every window after it keep their times.
void hold_weapon_at_contact(Engine::Core::RpgCommanderActionComponent& action);

void reset_combat_action_event_runtime(
    Engine::Core::RpgCommanderActionComponent& action,
    float entry_normalized_time = 0.0F);

} // namespace Game::Systems::CombatActions
