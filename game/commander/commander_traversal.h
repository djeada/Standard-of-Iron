#pragma once

#include <optional>

#include "game/commander/commander_entity_access.h"
#include "game/core/commander_climb.h"

namespace Game::Commander::Traversal {

using Climb = Engine::Core::CommanderClimbComponent;

// Even an idle player loses footing if the supporting wall is destroyed.
[[nodiscard]] auto deck_elevation(const CommanderHandles& body) -> std::optional<float>;

// Takes him off the wall walk with his feet at the height it carried them.
void leave_deck(const CommanderHandles& body);

[[nodiscard]] auto find_hold(Engine::Core::World& world,
                             const CommanderHandles& body,
                             const QVector3D& direction,
                             bool running_approach = false) -> std::optional<Climb>;

[[nodiscard]] auto remaining_seconds(const Climb& climb) -> float;

void advance(const CommanderHandles& body, Climb& climb, bool release, float dt);

} // namespace Game::Commander::Traversal
