#pragma once

#include "strategic_events.h"

namespace Game::Strategic::Detail {

// Validation must see the state just before each effect, including the
// changes made by earlier effects in this event. A failed effect is reported
// without cancelling the rest of the event or rolling back those changes.
template <typename BeforeEffect, typename OnError>
auto walk_event(const WorldDefinition& def,
                WorldState& state,
                const WorldEvent& event,
                BeforeEffect before,
                OnError on_error) -> bool {
  if (state.applied_events.contains(event.id)) {
    on_error(-1, QStringLiteral("event already applied"));
    return false;
  }
  bool ok = true;
  for (int i = 0; i < event.effects.size(); ++i) {
    const auto& effect = event.effects[i];
    before(effect);
    QString message;
    if (!apply_effect(def, state, effect, &message)) {
      ok = false;
      on_error(i, message);
    }
  }
  state.applied_events.append(event.id);
  return ok;
}

} // namespace Game::Strategic::Detail
