#pragma once

#include <optional>

#include "game/commander/commander_entity_access.h"
#include "game/core/commander_climb.h"

namespace Game::Commander::Traversal {

using Climb = Engine::Core::CommanderClimbComponent;

// Even an idle player loses footing if the supporting wall is destroyed.
[[nodiscard]] auto deck_elevation(const CommanderHandles& body) -> std::optional<float>;

[[nodiscard]] auto find_hold(Engine::Core::World& world,
                             const CommanderHandles& body,
                             const QVector3D& direction) -> std::optional<Climb>;

void advance(const CommanderHandles& body, Climb& climb, bool release, float dt);

} // namespace Game::Commander::Traversal
