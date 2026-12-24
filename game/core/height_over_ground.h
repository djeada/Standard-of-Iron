#pragma once

#include "component_commander.h"
#include "component_gameplay.h"
#include "registry.h"

namespace Engine::Core {

// How high a troop stands over the ground: a commander by his own leaps and climbs,
// a company on a wall by the way it goes there.
[[nodiscard]] inline auto height_over_ground(const Registry& registry,
                                             EntityID id) -> float {
  auto const* commander = registry.try_get<CommanderComponent>(id);
  auto const* walker = registry.try_get<WallWalkerComponent>(id);
  float const by_himself = commander != nullptr ? commander->jump_height_offset : 0.0F;
  return walker != nullptr ? walker->elevation : by_himself;
}

// High enough to shoot over the crest of a wall, and to find cover behind it.
[[nodiscard]] inline auto stands_as_high_as_a_walk(const Registry& registry,
                                                   EntityID id) -> bool {
  constexpr float k_nearly = 0.5F;
  return height_over_ground(registry, id) >
         Game::Systems::WallWalk::k_deck_height - k_nearly;
}

} // namespace Engine::Core
