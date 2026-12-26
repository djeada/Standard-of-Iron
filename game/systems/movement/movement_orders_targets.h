#pragma once

#include <QVector3D>

#include <optional>
#include <utility>
#include <vector>

#include "core/component_combat.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"
#include "systems/navigation/route_corridor_planner.h"

namespace Game::Systems::MovementTargeting {

[[nodiscard]] auto passability_for(const Engine::Core::MovementComponent& movement)
    -> Pathfinding::Passability;

// A walk leads through the gates of its own side, for they open when it gets there. Men
// after an enemy do not leave the walls for him.
[[nodiscard]] auto doors_of(const Engine::Core::Entity& entity) -> int;

[[nodiscard]] auto traveller_for(const Engine::Core::MovementComponent& movement,
                                 int doors_of) -> Traveller;

[[nodiscard]] auto resolve_flight_target(const QVector3D& target) -> QVector3D;

[[nodiscard]] auto is_direct_path_walkable(const QVector3D& from,
                                           const QVector3D& to,
                                           Pathfinding::Passability passability,
                                           float clearance_radius) -> bool;

[[nodiscard]] auto
resolve_walkable_direct_target(const QVector3D& target,
                               Pathfinding::Passability passability) -> QVector3D;

[[nodiscard]] auto
resolve_walkable_target_toward(const QVector3D& target,
                               const QVector3D& from,
                               Pathfinding::Passability passability) -> QVector3D;

} // namespace Game::Systems::MovementTargeting
