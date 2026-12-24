#include "route_follow_system_steering.h"

#include <algorithm>
#include <cmath>

#include "command_service.h"
#include "core/component_commander.h"
#include "movement_orders_targets.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"
#include "util/planar_vector.h"

namespace Game::Systems::RouteSteering {

namespace {

constexpr float k_lookahead_speed_seconds = 0.9F;
constexpr float k_lookahead_min = 1.5F;
constexpr float k_lookahead_max = 4.0F;
constexpr float k_projection_window_min = 1.5F;
constexpr float k_degenerate_aim_distance = 0.15F;

constexpr float k_minimum_aim_fraction = 0.75F;

} // namespace

void publish_direct_control_intent(const Engine::Core::Entity& entity,
                                   const Engine::Core::TransformComponent& transform,
                                   Engine::Core::MovementFactsComponent& facts) {
  auto const* commander = entity.get_component<Engine::Core::CommanderComponent>();
  if (commander == nullptr || !commander->fpv_motion_requested) {
    return;
  }
  float const speed =
      Game::Systems::planar_length(commander->fpv_motion_vx, commander->fpv_motion_vz);
  if (speed <= 1.0e-4F) {
    return;
  }
  facts.desired.valid = true;
  facts.desired.velocity_x = commander->fpv_motion_vx;
  facts.desired.velocity_z = commander->fpv_motion_vz;
  facts.desired.tangent_x = commander->fpv_motion_vx / speed;
  facts.desired.tangent_z = commander->fpv_motion_vz / speed;
  facts.desired.heading_x = facts.desired.tangent_x;
  facts.desired.heading_z = facts.desired.tangent_z;
  facts.desired.lookahead_x = transform.position.x + commander->fpv_motion_vx;
  facts.desired.lookahead_z = transform.position.z + commander->fpv_motion_vz;
  facts.desired.speed_limit = speed;
  facts.desired.source = Engine::Core::DesiredMotionSource::DirectControl;
}

auto arrive_radius_for(const FollowFrame& frame, float max_speed) -> float {
  float const waypoint_arrive_radius =
      std::clamp(max_speed * frame.delta_time * 2.0F, 0.05F, 0.25F);
  if (frame.movement.get_precise_arrival()) {
    return waypoint_arrive_radius;
  }
  return CommandService::arrival_radius(frame.world, frame.entity.get_id());
}

auto aim_along_road(FollowFrame& frame, float max_speed) -> RouteAim {
  auto& movement = frame.movement;
  auto& progress = frame.facts.progress;
  PlanarPoint const here{.x = frame.transform.position.x,
                         .z = frame.transform.position.z};
  float const window = std::max(k_projection_window_min,
                                max_speed * frame.delta_time * 8.0F +
                                    movement.get_navigation_clearance());
  auto const& route = movement.get_route();
  auto const corners_before = route.corners_ahead().size();
  progress.lateral_route_error = movement.come_along(here, window).aside;
  bool const passed_a_corner = route.corners_ahead().size() < corners_before;
  progress.blocked_steps = passed_a_corner ? 0U : progress.blocked_steps;

  float const lookahead = std::clamp(
      max_speed * k_lookahead_speed_seconds, k_lookahead_min, k_lookahead_max);
  bool const recovers = progress.state == Engine::Core::MovementOrderState::Recovering;
  auto const* pathfinder = NavGrid::get_pathfinder();
  auto const passability = MovementTargeting::passability_for(movement);
  float aim_at = route.steering_aim(
      here,
      lookahead,
      recovers ? 0.0F : lookahead * k_minimum_aim_fraction,
      [&](PlanarPoint from, PlanarPoint to) {
        return pathfinder == nullptr || pathfinder->is_world_segment_walkable(
                                            level(from), level(to), passability, 0.0F);
      });

  constexpr int k_max_degenerate_advances = 8;
  for (int advance = 0;
       advance < k_max_degenerate_advances && aim_at < route.length() &&
       planar_length(route.point_at(aim_at) - here) < k_degenerate_aim_distance;
       ++advance) {
    aim_at = route.next_corner_after(aim_at);
  }

  auto const at = route.point_at(aim_at);
  auto const chord = at - route.point_at(route.travelled());
  float const chord_length = planar_length(chord);
  return {.at = at,
          .tangent = chord_length > 0.001F ? chord * (1.0F / chord_length)
                                           : route.tangent_at(route.travelled())};
}

void publish_desired_motion(FollowFrame& frame,
                            const RouteAim& aim,
                            float arrive_radius,
                            float max_speed) {
  PlanarPoint const here{.x = frame.transform.position.x,
                         .z = frame.transform.position.z};
  auto const way = aim.at - here;
  auto const heading = way * (1.0F / std::max(0.0001F, planar_length(way)));
  auto const tangent = aim.tangent == PlanarPoint{} ? heading : aim.tangent;

  auto const* attack =
      frame.world.try_get<Engine::Core::AttackComponent>(frame.entity.get_id());
  bool const ranged_mode =
      attack != nullptr && attack->can_ranged &&
      attack->current_mode == Engine::Core::AttackComponent::CombatMode::Ranged;
  float const slow_radius = ranged_mode ? arrive_radius : arrive_radius * 1.5F;
  float const speed =
      max_speed * std::min(1.0F, frame.movement.get_route().remaining() / slow_radius);

  auto& desired = frame.facts.desired;
  desired.valid = true;
  desired.source = Engine::Core::DesiredMotionSource::Route;
  desired.velocity_x = heading.x * speed;
  desired.velocity_z = heading.z * speed;
  desired.tangent_x = tangent.x;
  desired.tangent_z = tangent.z;
  desired.heading_x = tangent.x;
  desired.heading_z = tangent.z;
  desired.lookahead_x = aim.at.x;
  desired.lookahead_z = aim.at.z;
  desired.speed_limit = max_speed;
}

} // namespace Game::Systems::RouteSteering
