#include "movement_orders_assignment.h"

#include <optional>
#include <utility>

#include "core/component_gameplay.h"
#include "movement_orders_targets.h"
#include "systems/navigation/gate_service.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/route_corridor_planner.h"
#include "systems/navigation/wall_walk_orders.h"
#include "units/spawn_type.h"
#include "util/planar_vector.h"

namespace Game::Systems {

using namespace MovementTargeting;

namespace {

auto leg_is_clear(const QVector3D& here,
                  const QVector3D& next,
                  const Engine::Core::MovementComponent& movement) -> bool {
  return !GateService::blocks_line(here, next) &&
         !GateService::blocks_move(here, next) &&
         is_direct_path_walkable(here,
                                 next,
                                 passability_for(movement),
                                 movement.get_navigation_clearance());
}

// The way over the wall leads it, up, along or down, until all of it are down again.
auto is_led_over_a_wall(const Engine::Core::World& world,
                        const Engine::Core::Entity& entity) -> bool {
  return world.has<Engine::Core::WallWalkerComponent>(entity.get_id());
}

// The place on a wall an order means, for a troop that gets up there.
auto post_on_a_wall(const Engine::Core::World& world,
                    const Engine::Core::Entity& entity,
                    const QVector3D& requested) -> std::optional<WallWalk::Post> {
  auto const* unit = world.try_get<Engine::Core::UnitComponent>(entity.get_id());
  if (unit == nullptr || !WallWalk::can_climb_walls(unit->spawn_type)) {
    return std::nullopt;
  }
  return WallWalk::wall_walk_order_at(world, unit->owner_id, on_the_ground(requested));
}

// Where the road of an order ends: at the foot of the stair, for a place on a wall.
auto end_of_the_road(const Engine::Core::World& world,
                     const Engine::Core::Entity& entity,
                     const QVector3D& here,
                     const QVector3D& requested) -> QVector3D {
  auto const post = post_on_a_wall(world, entity, requested);
  if (!post) {
    return requested;
  }
  auto const* unit = world.try_get<Engine::Core::UnitComponent>(entity.get_id());
  auto const way_up =
      WallWalk::way_up_to(world, unit->owner_id, on_the_ground(here), post->place);
  return way_up ? level(way_up->foot()) : requested;
}

} // namespace

auto MovementSystem::Assignment::lay(const QVector3D& here,
                                     const PlannedRoad& road) -> Engine::Core::Route {
  Engine::Core::Route route;
  route.lay(on_the_ground(here), on_the_ground(road.corners.front()), road.first_leg);
  for (std::size_t next = 1; next < road.corners.size(); ++next) {
    route.go_on_to(on_the_ground(road.corners[next]));
  }
  return route;
}

void MovementSystem::Assignment::send(Engine::Core::World& world,
                                      Engine::Core::Entity& entity,
                                      const QVector3D& requested_target) {
  auto const id = entity.get_id();
  auto* movement = world.try_get<Engine::Core::MovementComponent>(id);
  auto const* transform = world.try_get<Engine::Core::TransformComponent>(id);
  if (movement == nullptr || transform == nullptr) {
    return;
  }
  if (auto const* unit = world.try_get<Engine::Core::UnitComponent>(id);
      unit != nullptr && Game::Units::is_flying(unit->spawn_type)) {
    auto const goal = on_the_ground(resolve_flight_target(requested_target));
    Engine::Core::Route flight;
    flight.lay({.x = transform->position.x, .z = transform->position.z}, goal);
    movement->send_to(goal);
    movement->take_road(std::move(flight));
    return;
  }
  movement->send_to(on_the_ground(requested_target));
  if (is_led_over_a_wall(world, entity)) {
    movement->leave_road();
    return;
  }
  QVector3D const here(transform->position.x, 0.0F, transform->position.z);
  movement->take_road(lay(here, plan_road(world, entity, here, requested_target)));
}

auto MovementSystem::Assignment::goes_over_a_wall(const Engine::Core::World& world,
                                                  const Engine::Core::Entity& entity,
                                                  const QVector3D& requested_target)
    -> bool {
  return is_led_over_a_wall(world, entity) ||
         post_on_a_wall(world, entity, requested_target).has_value();
}

auto MovementSystem::Assignment::plan_road(Engine::Core::World& world,
                                           Engine::Core::Entity& entity,
                                           const QVector3D& from,
                                           const QVector3D& requested_target)
    -> PlannedRoad {
  auto const& movement =
      *world.try_get<Engine::Core::MovementComponent>(entity.get_id());
  auto const end = end_of_the_road(world, entity, from, requested_target);
  auto* pathfinder = NavGrid::get_pathfinder();
  if (pathfinder == nullptr) {
    return {.corners = {end}};
  }
  auto const target =
      resolve_walkable_target_toward(end, from, passability_for(movement));
  int const doors = doors_of(entity);
  auto road = road_out_of_a_seal(*pathfinder, from, movement, target, doors);
  if (road.corners.empty()) {
    road.corners = RouteCorridorPlanner::plan(
        *pathfinder, from, target, traveller_for(movement, doors));
  }
  if (road.corners.empty()) {
    road.corners.push_back(from);
  }
  return road;
}

auto MovementSystem::Assignment::road_out_of_a_seal(
    Pathfinding& pathfinder,
    const QVector3D& here,
    const Engine::Core::MovementComponent& movement,
    const QVector3D& target,
    int doors_of) -> PlannedRoad {
  // Nobody goes through a wall to get at an enemy, or to keep his place in a line.
  Point const cell = NavGrid::world_to_grid(here.x(), here.z());
  if (movement.keeps_at_something_that_moves() ||
      !pathfinder.is_walkable(cell.x, cell.y, passability_for(movement))) {
    return {};
  }
  auto const exit_cell = pathfinder.find_escape_point(
      cell, NavGrid::world_to_grid(target.x(), target.z()), passability_for(movement));
  if (!exit_cell.has_value()) {
    return {};
  }
  QVector3D const exit = NavGrid::grid_to_world(*exit_cell);
  PlannedRoad road{.corners = RouteCorridorPlanner::plan(
                       pathfinder, exit, target, traveller_for(movement, doors_of)),
                   .first_leg = PlannedRoad::FirstLeg::BreaksOut};
  road.corners.insert(road.corners.begin(), exit);
  return road;
}

auto MovementSystem::Assignment::skip_blocked_corner(
    const QVector3D& here, Engine::Core::MovementComponent& movement) -> bool {
  auto& route = movement.route;
  if (!route.is_laid() || route.is_breaking_out()) {
    return false;
  }
  PlannedRoad road;
  for (const auto& corner : route.corners_ahead().subspan(1U)) {
    auto const next = level(corner.at);
    if (!road.corners.empty() || leg_is_clear(here, next, movement)) {
      road.corners.push_back(next);
    }
  }
  if (road.corners.empty()) {
    return false;
  }
  movement.take_road(lay(here, road));
  return true;
}

auto MovementSystem::Assignment::step_aside(Engine::Core::World& world,
                                            Engine::Core::Entity& entity,
                                            const QVector3D& here,
                                            const QVector3D& goal) -> bool {
  constexpr float k_shortest_step_sq = 0.01F;
  auto& movement = *world.try_get<Engine::Core::MovementComponent>(entity.get_id());
  auto const* pathfinder = NavGrid::get_pathfinder();
  if (pathfinder == nullptr || movement.route.is_breaking_out()) {
    return false;
  }

  // A sidestep starts on valid ground. Try both sides of the blocked
  // segment, then let the ordinary planner take over from the clear side.
  auto const ahead = level(movement.route.next_corner()) - here;
  QVector3D const side = QVector3D(ahead.z(), 0.0F, -ahead.x()).normalized();
  for (float sign : {1.0F, -1.0F}) {
    auto const step = here + side * (sign * pathfinder->grid_cell_size());
    if ((step - here).lengthSquared() <= k_shortest_step_sq ||
        !leg_is_clear(here, step, movement)) {
      continue;
    }
    auto road = plan_road(world, entity, step, goal);
    road.corners.insert(road.corners.begin(), step);
    movement.send_to(on_the_ground(goal));
    movement.take_road(lay(here, road));
    return true;
  }
  return false;
}

} // namespace Game::Systems
