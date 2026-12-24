#pragma once

#include <QVector3D>

#include <vector>

#include "core/component_combat.h"
#include "core/world.h"
#include "movement_system.h"
#include "systems/navigation/pathfinding.h"

namespace Game::Systems {

// A road that leads to the last of these corners. Without any there is none.
struct PlannedRoad {
  using FirstLeg = Engine::Core::Route::FirstLeg;

  std::vector<QVector3D> corners;
  FirstLeg first_leg{FirstLeg::Open};
};

class MovementSystem::Assignment {
public:
  // Sends a troop from where it stands to where it is ordered. To a place on a wall it
  // walks as far as the foot of the stair, and whoever is up on a wall needs no road.
  static void send(Engine::Core::World& world,
                   Engine::Core::Entity& entity,
                   const QVector3D& requested_target);

  [[nodiscard]] static auto lay(const QVector3D& here,
                                const PlannedRoad& road) -> Engine::Core::Route;

  // Whether an order takes a troop up a wall, along it, or down from it.
  [[nodiscard]] static auto goes_over_a_wall(const Engine::Core::World& world,
                                             const Engine::Core::Entity& entity,
                                             const QVector3D& requested_target) -> bool;

  // Out of a place that something sealed about the troop, then on to its target. There
  // is none if nothing did.
  [[nodiscard]] static auto
  road_out_of_a_seal(Pathfinding& pathfinder,
                     const QVector3D& here,
                     const Engine::Core::MovementComponent& movement,
                     const QVector3D& target,
                     int doors_of) -> PlannedRoad;

  // What a troop tries that does not get on: straight to a corner further on, or round
  // what is in its way by a step to the side.
  [[nodiscard]] static auto
  skip_blocked_corner(const QVector3D& here,
                      Engine::Core::MovementComponent& movement) -> bool;
  [[nodiscard]] static auto step_aside(Engine::Core::World& world,
                                       Engine::Core::Entity& entity,
                                       const QVector3D& here,
                                       const QVector3D& goal) -> bool;

private:
  [[nodiscard]] static auto plan_road(Engine::Core::World& world,
                                      Engine::Core::Entity& entity,
                                      const QVector3D& from,
                                      const QVector3D& requested_target) -> PlannedRoad;
};

} // namespace Game::Systems
