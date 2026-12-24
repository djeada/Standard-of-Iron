#pragma once

#include "route_follow_system_frame.h"

namespace Game::Systems::RouteArrival {

// Whether a troop is at the end of its road, and what becomes of its order then.
[[nodiscard]] auto resolve(FollowFrame& frame, float arrive_radius) -> bool;

} // namespace Game::Systems::RouteArrival
