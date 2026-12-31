#include "combat_action_events.h"

#include <algorithm>

namespace Game::Systems::CombatActions {

namespace {

// The moment of the stroke that is shown and traced, `elapsed` into the action.
// It is behind for as long as the weapon is held and has caught up at `recovery`,
// fastest as the weapon breaks free and at its own pace again by then.
auto stroke_time(float elapsed, float contact, float held, float recovery) -> float {
  constexpr float k_creep = 0.06F;
  constexpr float k_longest_hold_share = 0.45F;
  if (contact <= 0.0F || elapsed <= contact || elapsed >= recovery) {
    return elapsed;
  }
  float const since = elapsed - contact;
  float const hold = std::min(held, (recovery - contact) * k_longest_hold_share);
  if (since <= hold) {
    return contact + (since * k_creep);
  }
  float const released_at = contact + (hold * k_creep);
  float const left = recovery - released_at;
  float const time_left = recovery - contact - hold;
  float const u = (since - hold) / time_left;
  float const lag = 1.0F - (time_left / left);
  return released_at + (left * u * (1.0F + lag - (lag * u)));
}

} // namespace

auto stroke_at(const Engine::Core::RpgCommanderActionComponent& action,
               const CombatActionDefinition& definition,
               float seconds) -> float {
  float const duration = action.action_duration;
  if (duration <= 0.0F) {
    return 1.0F;
  }
  return std::clamp(stroke_time(seconds / duration,
                                action.contact_normalized_time,
                                hit_stop_seconds(definition) / duration,
                                action_timing(definition).recovery),
                    0.0F,
                    1.0F);
}

auto crossed_events_between(const CombatActionDefinition& definition,
                            float previous_normalized_time,
                            float current_normalized_time,
                            std::uint8_t first_event_index)
    -> std::vector<CombatActionEvent> {
  std::vector<CombatActionEvent> crossed;
  if (definition.events.empty()) {
    return crossed;
  }

  previous_normalized_time = std::clamp(previous_normalized_time, 0.0F, 1.0F);
  current_normalized_time = std::clamp(current_normalized_time, 0.0F, 1.0F);
  if (current_normalized_time < previous_normalized_time) {
    previous_normalized_time = 0.0F;
  }

  for (std::size_t i = first_event_index; i < definition.events.size(); ++i) {
    auto const& event = definition.events[i];
    if (event.normalized_time > current_normalized_time) {
      break;
    }
    if (event.normalized_time >= previous_normalized_time) {
      crossed.push_back(event);
    }
  }
  return crossed;
}

auto advance_combat_action_events(Engine::Core::RpgCommanderActionComponent& action,
                                  float delta_time,
                                  const CombatActionDefinition& definition)
    -> std::vector<CombatActionEvent> {
  if (!action.action_running && !action.action_completed &&
      action.action_duration <= 0.0F) {
    action.action_duration = definition.duration_seconds;
    action.action_running = true;
  }
  if (!action.action_running || action.action_completed) {
    return {};
  }
  action.action_duration = action.action_duration > 0.0F ? action.action_duration
                                                         : definition.duration_seconds;
  action.action_elapsed_time = std::min(
      action.action_duration, action.action_elapsed_time + std::max(0.0F, delta_time));
  float const current = stroke_at(action, definition, action.action_elapsed_time);
  if (current < action.normalized_action_time) {
    // The clock was wound back, as a jolted bow draw is.
    action.next_event_index = 0U;
    action.normalized_action_time = 0.0F;
  }

  auto crossed = crossed_events_between(
      definition, action.normalized_action_time, current, action.next_event_index);
  while (action.next_event_index < definition.events.size() &&
         definition.events[action.next_event_index].normalized_time <= current) {
    ++action.next_event_index;
  }

  action.previous_normalized_action_time = action.normalized_action_time;
  action.normalized_action_time = current;
  if (current >= 1.0F) {
    action.action_running = false;
    action.action_completed = true;
    action.phase = Engine::Core::RpgCommanderActionPhase::None;
  }
  return crossed;
}

auto last_event(const Engine::Core::RpgCommanderActionComponent& action,
                const CombatActionDefinition& definition)
    -> std::optional<CombatActionEventType> {
  auto const passed =
      std::min<std::size_t>(action.next_event_index, definition.events.size());
  if (passed == 0U) {
    return std::nullopt;
  }
  return definition.events[passed - 1U].type;
}

void hold_weapon_at_contact(Engine::Core::RpgCommanderActionComponent& action) {
  if (action.contact_normalized_time <= 0.0F) {
    action.contact_normalized_time = action.normalized_action_time;
  }
}

void reset_combat_action_event_runtime(
    Engine::Core::RpgCommanderActionComponent& action, float entry_normalized_time) {
  float const entry = std::clamp(entry_normalized_time, 0.0F, 0.9F);
  action.normalized_action_time = entry;
  action.previous_normalized_action_time = entry;
  action.contact_normalized_time = 0.0F;
  action.exchange_outcome = Animation::MeleeExchangeOutcome::Clean;
  action.action_elapsed_time = action.action_duration * entry;
  action.next_event_index = 0U;
  action.action_running = true;
  action.action_completed = false;
  action.hit_target_ids.fill(0U);
  action.hit_target_soldier_slots.fill(
      Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot);
  action.hit_target_count = 0U;
  action.last_damage = 0;
  action.pending_impact_speed = 0.0F;
  action.last_hit_target_id = 0U;
  action.last_hit_soldier_slot =
      Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot;
}

} // namespace Game::Systems::CombatActions
