#pragma once

#include "route_follow_system_frame.h"
#include "util/planar_math.h"

namespace Game::Systems::RouteSteering {

// The place to head for, and which way the road leads there.
struct RouteAim {
  PlanarPoint at;
  PlanarPoint tangent;
};

void publish_direct_control_intent(const Engine::Core::Entity& entity,
                                   const Engine::Core::TransformComponent& transform,
                                   Engine::Core::MovementFactsComponent& facts);

[[nodiscard]] auto arrive_radius_for(const FollowFrame& frame,
                                     float max_speed) -> float;

// Counts what the troop has come along its road since the last tick.
[[nodiscard]] auto aim_along_road(FollowFrame& frame, float max_speed) -> RouteAim;

void publish_desired_motion(FollowFrame& frame,
                            const RouteAim& aim,
                            float arrive_radius,
                            float max_speed);

} // namespace Game::Systems::RouteSteering
