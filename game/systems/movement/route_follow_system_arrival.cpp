#include "route_follow_system_arrival.h"

#include <algorithm>

#include "route_follow_system_gate.h"
#include "route_follow_system_progress.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"
#include "util/planar_vector.h"

namespace Game::Systems::RouteArrival {

using RouteProgress::repath_to;
using RouteProgress::settle_arrival;

namespace {

constexpr float k_short_route_slack = 0.75F;
constexpr float k_occupied_goal_slack = 1.5F;
constexpr float k_occupied_goal_press_seconds = 0.5F;

auto route_now_reaches(const Engine::Core::MovementComponent& movement,
                       const QVector3D& from,
                       const QVector3D& goal) -> bool {
  auto* pathfinder = NavGrid::get_pathfinder();
  if (pathfinder == nullptr) {
    return false;
  }
  pathfinder->update_navigation_grid();
  Point const start = NavGrid::world_to_grid(from.x(), from.z());
  Point const end = NavGrid::world_to_grid(goal.x(), goal.z());
  auto const passability = movement.get_can_enter_forest()
                               ? Pathfinding::Passability::Light
                               : Pathfinding::Passability::Heavy;
  std::uint32_t const start_region = pathfinder->region_of(start, passability);
  if (start_region != Pathfinding::k_unreachable_region &&
      start_region != pathfinder->region_of(end, passability)) {
    return false;
  }
  auto const path = pathfinder->find_path(
      start, end, passability, movement.get_navigation_clearance());
  return !path.empty() && path.back() == end;
}

// The road ends before the place it was sent to. It waits there for the rest to open,
// or for whoever sent it to think again, until the stall gives it up.
void wait_where_the_road_ends(FollowFrame& frame) {
  auto const& movement = frame.movement;
  auto& progress = frame.facts.progress;
  bool const looks_for_itself =
      !movement.get_issuer_retargets() && movement.get_structure_approach_target() == 0;
  QVector3D const requested = level(movement.get_destination());
  if (looks_for_itself && !is_movement_point_allowed(requested, frame.entity)) {
    settle_arrival(frame.entity, frame.movement, frame.facts, true);
    return;
  }
  if (looks_for_itself && progress.short_route_replans == 0U) {
    ++progress.short_route_replans;
    repath_to(frame, requested, Engine::Core::MovementRepathReason::RouteInvalid);
    return;
  }

  bool const a_second_passed =
      Engine::Core::passes_a_second(progress.holding_seconds, frame.delta_time);
  QVector3D const here(frame.transform.position.x, 0.0F, frame.transform.position.z);
  if (looks_for_itself && a_second_passed &&
      route_now_reaches(movement, here, requested)) {
    progress.holding_seconds = 0.0F;
    progress.short_route_replans = 0;
    repath_to(
        frame, requested, Engine::Core::MovementRepathReason::ObstructionReleased);
    return;
  }
  progress.enter(Engine::Core::MovementOrderState::LocallyBlocked);
}

} // namespace

auto resolve(FollowFrame& frame, float arrive_radius) -> bool {
  auto& movement = frame.movement;
  auto& facts = frame.facts;
  auto const& route = movement.get_route();
  PlanarPoint const here{.x = frame.transform.position.x,
                         .z = frame.transform.position.z};
  float const to_the_end =
      std::max(route.remaining(), planar_length(route.end() - here));

  bool const pressed_against_a_standing_friend =
      facts.steering.valid && facts.steering.body_overlap > 0.0F &&
      facts.progress.stalled_seconds > k_occupied_goal_press_seconds;
  bool const goal_is_held_by_friends =
      pressed_against_a_standing_friend && !movement.get_issuer_retargets() &&
      movement.get_structure_approach_target() == 0 &&
      to_the_end <= arrive_radius + k_occupied_goal_slack;
  if (goal_is_held_by_friends) {
    settle_arrival(frame.entity, movement, facts, true);
    return true;
  }
  if (to_the_end > arrive_radius) {
    return false;
  }

  bool const order_leads_on = planar_length(movement.get_destination() - here) >
                              arrive_radius + k_short_route_slack;
  if (order_leads_on) {
    wait_where_the_road_ends(frame);
    return true;
  }
  settle_arrival(frame.entity, movement, facts, false);

  auto* guard_mode =
      frame.world.try_get<Engine::Core::GuardModeComponent>(frame.entity.get_id());
  if ((guard_mode != nullptr) && guard_mode->active &&
      guard_mode->returning_to_guard_position) {
    guard_mode->returning_to_guard_position = false;
  }
  return true;
}

} // namespace Game::Systems::RouteArrival
