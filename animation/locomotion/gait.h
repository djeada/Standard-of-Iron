#pragma once

#include "../locomotion_manifest.h"

namespace Animation::Locomotion {

// Both cadence and the feet need the full precision implied by stance travel.
// Camera bob uses the rounded cycle distances from the public manifest.
inline constexpr float k_walk_planted_fraction = 0.60F;
inline constexpr float k_walk_stance_travel = 0.95F;
inline constexpr float k_walk_cycle_distance =
    k_walk_stance_travel / k_walk_planted_fraction;
static_assert(k_walk_cycle_distance > k_humanoid_walk_cycle_distance - 0.001F &&
              k_walk_cycle_distance < k_humanoid_walk_cycle_distance + 0.001F);

inline constexpr float k_run_planted_fraction = 0.32F;
inline constexpr float k_run_stance_travel = 0.96F;
inline constexpr float k_run_cycle_distance =
    k_run_stance_travel / k_run_planted_fraction;
static_assert(k_run_cycle_distance > k_humanoid_run_cycle_distance - 0.001F &&
              k_run_cycle_distance < k_humanoid_run_cycle_distance + 0.001F);

[[nodiscard]] inline auto lerp(float a, float b, float t) noexcept -> float {
  return a + (b - a) * t;
}

} // namespace Animation::Locomotion
