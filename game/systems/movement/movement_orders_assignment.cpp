#include "movement_orders_assignment.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

#include "command_service.h"
#include "map/terrain_service.h"
#include "movement_orders_targets.h"
#include "systems/navigation/gate_service.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/route_corridor_planner.h"

namespace Game::Systems {

using namespace MovementTargeting;

namespace {

constexpr float same_target_threshold_sq = 0.01F;
constexpr float k_route_keep_goal_shift = 1.5F;

auto recovery_leg_is_clear(const QVector3D& here,
                           const QVector3D& next,
                           const Engine::Core::MovementComponent& movement) -> bool {
  return !GateService::blocks_line(here, next) &&
         !GateService::blocks_move(here, next) &&
         is_direct_path_walkable(here,
                                 next,
                                 passability_for(movement),
                                 movement.get_navigation_clearance());
}

} // namespace

void MovementSystem::Assignment::stamp_route_revision(
    Engine::Core::MovementComponent& movement) {
  auto const* pathfinder = NavGrid::get_pathfinder();
  movement.begin_route(pathfinder != nullptr ? pathfinder->navigation_revision() : 0U);
}

void MovementSystem::Assignment::assign_direct_target(
    Engine::Core::MovementComponent& movement, const QVector3D& target) {
  stamp_route_revision(movement);
  if (movement.route_id == 0U) {
    movement.route_id =
        RouteCorridorPlanner::identity({target}, movement.get_topology_revision());
  }
  movement.clear_path();
  movement.target_x = target.x();
  movement.target_y = target.z();
  movement.goal_x = target.x();
  movement.goal_y = target.z();
  movement.has_target = true;
}

namespace {

auto plain_waypoints(const std::vector<QVector3D>& waypoints)
    -> std::vector<std::pair<float, float>> {
  std::vector<std::pair<float, float>> plain;
  plain.reserve(waypoints.size());
  for (const auto& waypoint : waypoints) {
    if (!plain.empty()) {
      float const dx = waypoint.x() - plain.back().first;
      float const dz = waypoint.z() - plain.back().second;
      if ((dx * dx) + (dz * dz) <= 1.0e-6F) {
        continue;
      }
    }
    plain.emplace_back(waypoint.x(), waypoint.z());
  }
  return plain;
}

} // namespace

void MovementSystem::Assignment::append_aligned_waypoints(
    const std::vector<QVector3D>& waypoints,
    Engine::Core::MovementComponent& movement) {
  for (std::size_t index = 0; index < waypoints.size(); ++index) {
    QVector3D const waypoint = align_portal_waypoint(
        waypoints[index],
        index + 1U == waypoints.size(),
        movement.path.empty()
            ? std::optional<QVector3D>{}
            : std::optional<QVector3D>{QVector3D(
                  movement.path.back().first, 0.0F, movement.path.back().second)});
    if (!movement.path.empty()) {
      auto const& previous = movement.path.back();
      float const dx = waypoint.x() - previous.first;
      float const dz = waypoint.z() - previous.second;
      if (dx * dx + dz * dz <= 1.0e-6F) {
        continue;
      }
    }
    movement.path.emplace_back(waypoint.x(), waypoint.z());
  }
}

void MovementSystem::Assignment::straighten_path(
    Pathfinding& pathfinder,
    const Engine::Core::TransformComponent& transform,
    Engine::Core::MovementComponent& movement) {
  if (movement.path.size() < 3U) {
    return;
  }
  auto cornered = movement.path;
  pull_path_taut(pathfinder,
                 transform,
                 passability_for(movement),
                 Pathfinding::routing_clearance(movement.get_navigation_clearance()),
                 movement.path);
  if (!path_legs_are_walkable(
          pathfinder, transform, passability_for(movement), movement.path)) {
    movement.path = std::move(cornered);
  }
}

void MovementSystem::Assignment::skip_reached_waypoints(
    const Engine::Core::TransformComponent& transform,
    Engine::Core::MovementComponent& movement) {
  constexpr float skip_threshold_sq = CommandService::WAYPOINT_SKIP_THRESHOLD_SQ;
  while (movement.has_waypoints()) {
    const auto& wp = movement.current_waypoint();
    float const dx = wp.first - transform.position.x;
    float const dz = wp.second - transform.position.z;
    if (dx * dx + dz * dz <= skip_threshold_sq) {
      movement.advance_waypoint();
    } else {
      break;
    }
  }
}

auto MovementSystem::Assignment::assign_waypoints_to_movement(
    Pathfinding& pathfinder,
    const std::vector<QVector3D>& waypoints,
    const QVector3D& resolved_goal,
    const Engine::Core::TransformComponent& transform,
    Engine::Core::MovementComponent& movement) -> bool {
  if (waypoints.empty()) {
    return false;
  }

  stamp_route_revision(movement);
  if (movement.route_id == 0U) {
    movement.route_id =
        RouteCorridorPlanner::identity(waypoints, movement.get_topology_revision());
  }
  movement.clear_path();
  movement.route_lane_min_scale = 1.0F;
  movement.route_opening_waypoint_index = 0U;
  movement.route_reform_waypoint_index = 0U;
  const auto* map = Game::Map::TerrainService::instance().get_height_map();
  if (map != nullptr && map->may_have_navigation_portals()) {
    movement.path.reserve(waypoints.size());
    append_aligned_waypoints(waypoints, movement);
    if (!path_legs_are_walkable(
            pathfinder, transform, passability_for(movement), movement.path)) {
      movement.path = plain_waypoints(waypoints);
    }
  } else {
    movement.path = plain_waypoints(waypoints);
  }
  straighten_path(pathfinder, transform, movement);
  skip_reached_waypoints(transform, movement);

  if (!movement.has_waypoints()) {
    return false;
  }

  const auto& wp = movement.current_waypoint();
  movement.target_x = wp.first;
  movement.target_y = wp.second;
  movement.goal_x = resolved_goal.x();
  movement.goal_y = resolved_goal.z();
  movement.requested_goal_x = resolved_goal.x();
  movement.requested_goal_z = resolved_goal.z();
  movement.has_requested_goal = true;
  movement.has_target = true;
  return true;
}

auto MovementSystem::Assignment::keep_route_toward(
    Pathfinding* pathfinder,
    const Engine::Core::TransformComponent& transform,
    Engine::Core::MovementComponent& movement,
    const QVector3D& requested_target) -> bool {
  if (!(movement.has_requested_goal && movement.has_target &&
        movement.has_waypoints() && movement.remaining_waypoints() > 1U)) {
    return false;
  }
  float const moved_x = requested_target.x() - movement.requested_goal_x;
  float const moved_z = requested_target.z() - movement.requested_goal_z;

  auto const& next = movement.current_waypoint();
  float const to_waypoint_x = next.first - transform.position.x;
  float const to_waypoint_z = next.second - transform.position.z;
  float const to_goal_x = requested_target.x() - transform.position.x;
  float const to_goal_z = requested_target.z() - transform.position.z;
  bool const old_route_still_leads_there =
      (to_waypoint_x * to_goal_x) + (to_waypoint_z * to_goal_z) >= 0.0F;
  if (old_route_still_leads_there &&
      moved_x * moved_x + moved_z * moved_z <=
          k_route_keep_goal_shift * k_route_keep_goal_shift &&
      (pathfinder == nullptr ||
       pathfinder->is_world_position_walkable(
           requested_target, passability_for(movement), 0.0F))) {
    movement.requested_goal_x = requested_target.x();
    movement.requested_goal_z = requested_target.z();
    movement.path.back() = {requested_target.x(), requested_target.z()};
    movement.goal_x = requested_target.x();
    movement.goal_y = requested_target.z();
    return true;
  }
  return false;
}

void MovementSystem::Assignment::route_to_planned_target(
    Pathfinding& pathfinder,
    const Engine::Core::TransformComponent& transform,
    Engine::Core::MovementComponent& movement,
    const QVector3D& current_pos,
    const QVector3D& planned_target) {
  Point const start =
      NavGrid::world_to_grid(transform.position.x, transform.position.z);
  Point const end = NavGrid::world_to_grid(planned_target.x(), planned_target.z());

  bool const portal_route =
      segment_traverses_navigation_portal(current_pos, planned_target);
  bool const direct_clear =
      is_direct_path_walkable(current_pos,
                              planned_target,
                              passability_for(movement),
                              movement.get_navigation_clearance());
  if ((start == end && direct_clear) || (direct_clear && !portal_route)) {
    assign_direct_target(
        movement,
        resolve_walkable_direct_target(planned_target, passability_for(movement)));
    return;
  }

  auto const corridor = RouteCorridorPlanner::plan(pathfinder,
                                                   current_pos,
                                                   planned_target,
                                                   passability_for(movement),
                                                   movement.get_navigation_clearance());
  if (!corridor.reachable() || !assign_waypoints_to_movement(pathfinder,
                                                             corridor.centerline,
                                                             corridor.centerline.back(),
                                                             transform,
                                                             movement)) {
    QVector3D const fallback =
        corridor.centerline.empty()
            ? resolve_walkable_direct_target(planned_target, passability_for(movement))
            : corridor.centerline.back();
    assign_direct_target(movement, fallback);
  }
}

void MovementSystem::Assignment::assign_navigation_target(
    Pathfinding* pathfinder,
    const Engine::Core::TransformComponent& transform,
    Engine::Core::MovementComponent& movement,
    const QVector3D& requested_target) {
  if (keep_route_toward(pathfinder, transform, movement, requested_target)) {
    return;
  }
  movement.end_escape();
  if (pathfinder == nullptr) {
    assign_direct_target(movement, requested_target);
  } else {
    QVector3D const current(transform.position.x, 0.0F, transform.position.z);
    auto const target = resolve_walkable_target_toward(
        requested_target, current, passability_for(movement));
    if (!assign_escape_if_sealed(*pathfinder, transform, movement, target)) {
      route_to_planned_target(*pathfinder, transform, movement, current, target);
    }
  }

  movement.requested_goal_x = requested_target.x();
  movement.requested_goal_z = requested_target.z();
  movement.has_requested_goal = true;
}

void MovementSystem::Assignment::prepend_waypoint(
    Engine::Core::MovementComponent& movement, const QVector3D& point) {
  if (!movement.has_waypoints()) {
    movement.path.emplace_back(movement.goal_x, movement.goal_y);
  }
  movement.path.insert(movement.path.begin() +
                           static_cast<std::ptrdiff_t>(movement.path_index),
                       {point.x(), point.z()});
  movement.target_x = point.x();
  movement.target_y = point.z();
}

auto MovementSystem::Assignment::assign_escape_if_sealed(
    Pathfinding& pathfinder,
    const Engine::Core::TransformComponent& transform,
    Engine::Core::MovementComponent& movement,
    const QVector3D& target) -> bool {
  Point const here = NavGrid::world_to_grid(transform.position.x, transform.position.z);
  if (!pathfinder.is_walkable(here.x, here.y, passability_for(movement))) {
    return false;
  }
  auto const exit_cell = pathfinder.find_escape_point(
      here, NavGrid::world_to_grid(target.x(), target.z()), passability_for(movement));
  if (!exit_cell.has_value()) {
    return false;
  }
  QVector3D const exit = NavGrid::grid_to_world(*exit_cell);
  Engine::Core::TransformComponent at_exit = transform;
  at_exit.position.x = exit.x();
  at_exit.position.z = exit.z();
  auto const corridor = RouteCorridorPlanner::plan(pathfinder,
                                                   QVector3D(exit.x(), 0.0F, exit.z()),
                                                   target,
                                                   passability_for(movement),
                                                   movement.get_navigation_clearance());
  bool const routed =
      corridor.reachable() && assign_waypoints_to_movement(pathfinder,
                                                           corridor.centerline,
                                                           corridor.centerline.back(),
                                                           at_exit,
                                                           movement);
  if (!routed) {
    assign_direct_target(movement, target);
  }
  prepend_waypoint(movement, exit);
  movement.begin_escape(exit.x(), exit.z());
  return true;
}

auto MovementSystem::Assignment::skip_blocked_waypoint(
    const QVector3D& here, Engine::Core::MovementComponent& movement) -> bool {
  // Keep the remaining lane and its original indices. Rebuilding the route
  // from this cursor invalidates the old projection past the blocked turn.
  if (movement.get_escape_active()) {
    return false;
  }
  for (auto i = movement.path_index + 1U; i < movement.path.size(); ++i) {
    auto const [x, z] = movement.path[i];
    QVector3D const next(x, 0.0F, z);
    if (!recovery_leg_is_clear(here, next, movement)) {
      continue;
    }
    movement.path_index = i;
    movement.target_x = x;
    movement.target_y = z;
    stamp_route_revision(movement);
    return true;
  }
  return false;
}

auto MovementSystem::Assignment::assign_local_recovery_move(
    const QVector3D& here,
    const QVector3D& goal,
    Engine::Core::MovementComponent& movement) -> bool {
  auto* pathfinder = NavGrid::get_pathfinder();
  if (pathfinder == nullptr || movement.get_escape_active()) {
    return false;
  }

  // A sidestep starts on valid ground. Try both sides of the blocked
  // segment, then let the ordinary planner take over from the clear side.
  QVector3D const side =
      QVector3D(movement.target_y - here.z(), 0.0F, here.x() - movement.target_x)
          .normalized();
  for (float sign : {1.0F, -1.0F}) {
    auto const step = here + side * (sign * pathfinder->grid_cell_size());
    if ((step - here).lengthSquared() <= same_target_threshold_sq ||
        !recovery_leg_is_clear(here, step, movement)) {
      continue;
    }
    Engine::Core::TransformComponent from;
    from.position.x = step.x();
    from.position.z = step.z();
    movement.clear_path();
    assign_navigation_target(pathfinder, from, movement, goal);
    prepend_waypoint(movement, step);
    return true;
  }
  return false;
}

auto MovementSystem::Assignment::retarget_unit(Engine::Core::World& world,
                                               Engine::Core::EntityID entity_id,
                                               const QVector3D& goal) -> bool {
  auto* movement = world.try_get<Engine::Core::MovementComponent>(entity_id);
  auto* transform = world.try_get<Engine::Core::TransformComponent>(entity_id);
  if (movement == nullptr || transform == nullptr) {
    return false;
  }

  movement->has_requested_goal = false;
  assign_navigation_target(NavGrid::get_pathfinder(), *transform, *movement, goal);
  return true;
}

} // namespace Game::Systems
