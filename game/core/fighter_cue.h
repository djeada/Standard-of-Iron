#pragma once

#include <QVector3D>

#include <optional>
#include <source_location>

#include "component_presentation.h"
#include "event_manager.h"

namespace Engine::Core {

// A sound one fighter makes, for the ears of the side he belongs to: heard at
// `where`, or close to the ear when it has no place in the world.
inline void
publish_cue(const Entity& fighter,
            const char* cue,
            const std::optional<QVector3D>& where = std::nullopt,
            const std::source_location& caller = std::source_location::current()) {
  auto event = AudioCueEvent::for_owner(owner_id_of(fighter), cue, 1.0F, caller);
  if (where.has_value()) {
    event.at(where->x(), where->y(), where->z());
  }
  EventManager::instance().publish(event);
}

} // namespace Engine::Core
