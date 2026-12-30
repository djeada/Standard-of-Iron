#pragma once

#include <algorithm>

namespace Game::Systems::CombatActions {

struct GuardTimeline {
  float raise_seconds{0.06F};
  float perfect_window_seconds{0.16F};
  float release_seconds{0.08F};
  float break_recovery_seconds{1.0F};
};

struct DodgeTimeline {
  float startup_seconds{0.0F};
  float invulnerable_start_seconds{0.0F};
  float invulnerable_end_seconds{0.20F};
  // Long enough in the air to turn over once and be seen doing it.
  float roll_seconds{0.50F};
  float recovery_seconds{0.16F};

  [[nodiscard]] constexpr auto invulnerable_seconds() const noexcept -> float {
    return invulnerable_end_seconds - invulnerable_start_seconds;
  }
};

inline constexpr GuardTimeline k_commander_guard_timeline{};
inline constexpr DodgeTimeline k_commander_dodge_timeline{};

// A dodge is a leap. This far it takes him from a standing start.
inline constexpr float k_standing_leap_metres = 2.5F;

// The share of the way he has behind him. He leaves the ground faster than he comes
// down on it.
[[nodiscard]] constexpr auto leap_travelled(float phase) noexcept -> float {
  constexpr float k_front_load = 0.25F;
  float const p = std::clamp(phase, 0.0F, 1.0F);
  return p * (1.0F + (k_front_load * (1.0F - p)));
}

} // namespace Game::Systems::CombatActions
