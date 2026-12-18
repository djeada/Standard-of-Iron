#pragma once

#include <cmath>

namespace Game::Commander {

inline constexpr float k_commander_rest_view_pitch_degrees = -6.0F;
inline constexpr float k_commander_view_pitch_limit_degrees = 70.0F;
// Inside the player's footprint the bearing to a crossing target can flip
// in one tick. Keep the same view and movement axes through that crossing.
inline constexpr float k_lock_minimum_distance = 0.42F;

inline constexpr float k_degrees_to_radians = 0.017453292519943295F;
inline constexpr float k_radians_to_degrees = 57.29577951308232F;

[[nodiscard]] inline auto wrap_angle_degrees(float degrees) -> float {
  degrees = std::fmod(degrees, 360.0F);
  if (degrees < 0.0F) {
    degrees += 360.0F;
  }
  return degrees;
}

[[nodiscard]] inline auto signed_angle_delta(float target_degrees,
                                             float current_degrees) -> float {
  float diff = target_degrees - current_degrees;
  while (diff > 180.0F) {
    diff -= 360.0F;
  }
  while (diff < -180.0F) {
    diff += 360.0F;
  }
  return diff;
}

[[nodiscard]] inline auto rightward_look_delta(float yaw_degrees,
                                               float previous_yaw_degrees) -> float {
  return -signed_angle_delta(yaw_degrees, previous_yaw_degrees);
}

} // namespace Game::Commander
