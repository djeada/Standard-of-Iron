#pragma once

namespace Game::Units::IronDragonGeometry {

// World-space offsets from the ground anchor. The flight pose, missile
// trajectories and picking all use the same height, independent of wingbeat.
inline constexpr float k_flight_height = 3.0F;
inline constexpr float k_mouth_height = 3.1F;
inline constexpr float k_mouth_forward = 1.8F;
inline constexpr float k_body_radius = 0.75F;
// Normalized release on the RTS ranged action clock.
inline constexpr float k_breath_release = .46F;

} // namespace Game::Units::IronDragonGeometry
