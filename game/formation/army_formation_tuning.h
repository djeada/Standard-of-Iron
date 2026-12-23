#pragma once

#include <cmath>
#include <cstddef>

namespace Game::Formation::Tuning {

// From this far away the ground at the goal begins to matter. More troops need
// more of it.
[[nodiscard]] inline auto arrival_metres(std::size_t troops) -> float {
  return 8.0F + 3.0F * std::sqrt(static_cast<float>(troops));
}

inline constexpr float k_in_slot_radius_scale = 1.35F;
inline constexpr float k_facing_aligned_degrees = 4.0F;

inline constexpr float k_formed_cohesion = 0.8F;
inline constexpr float k_disrupted_cohesion = 0.45F;

inline constexpr float k_formed_damage_floor = 0.88F;
inline constexpr float k_disrupted_damage_penalty = 1.08F;

} // namespace Game::Formation::Tuning
