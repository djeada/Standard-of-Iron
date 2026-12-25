#pragma once

#include <optional>

#include "game/commander/commander_entity_access.h"
#include "game/core/commander_climb.h"

namespace Game::Commander::Traversal {

using Climb = Engine::Core::CommanderClimbComponent;

// Where his feet are in the world, on the ground, on a wall or in the air.
[[nodiscard]] auto feet_of(const CommanderHandles& body) -> QVector3D;

// Ground he can stand on at a spot no higher than this above his feet.
[[nodiscard]] auto footing_at(const Engine::Core::Entity& man,
                              const QVector3D& at,
                              float feet,
                              float reach) -> std::optional<QVector3D>;

// What he can go up or over if he heads this way: the first thing within arm's
// reach that has footing behind its edge.
[[nodiscard]] auto find_hold(Engine::Core::World& world,
                             const CommanderHandles& body,
                             const QVector3D& direction) -> std::optional<Climb>;

// The face he can leap to from where he hangs, this way and no farther than this.
[[nodiscard]] auto find_across(Engine::Core::World& world,
                               const CommanderHandles& body,
                               const QVector3D& direction,
                               float reach) -> std::optional<Climb>;

[[nodiscard]] auto moment_of(const CommanderHandles& body,
                             const Climb& climb) -> Engine::Core::ClimbMoment;

// Whether what he holds on to is still there.
[[nodiscard]] auto still_there(const CommanderHandles& body,
                               const Climb& climb) -> bool;

// Moves him on by a tick. False once he stands at the end of it.
auto advance(const CommanderHandles& body, Climb& climb, float dt) -> bool;

} // namespace Game::Commander::Traversal
