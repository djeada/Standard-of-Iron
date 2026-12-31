#pragma once

#include <optional>

#include "component_commander.h"
#include "duellist.h"
#include "registry.h"
#include "scrambler.h"

namespace Engine::Core {

// How high over the ground his feet are, for a fighter who goes by what is drawn before
// him: a commander led in person, a champion of the arena, a man on his way up after
// somebody. Everybody else keeps to the roads and has none.
[[nodiscard]] inline auto own_feet(const Registry& registry,
                                   EntityID id) -> std::optional<float> {
  auto const* scrambler = registry.try_get<ScramblerComponent>(id);
  auto const* commander = registry.try_get<CommanderComponent>(id);
  if (commander == nullptr) {
    return scrambler != nullptr ? std::optional(scrambler->height) : std::nullopt;
  }
  bool const goes_by_himself = commander->fpv_controlled || scrambler != nullptr ||
                               registry.has<DuellistComponent>(id);
  return goes_by_himself ? std::optional(commander->jump_height_offset) : std::nullopt;
}

} // namespace Engine::Core
