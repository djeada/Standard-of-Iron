#pragma once

namespace Game::Formation::Tuning {

inline constexpr float k_in_slot_radius_scale = 1.35F;
inline constexpr float k_facing_aligned_degrees = 4.0F;

inline constexpr float k_formed_cohesion = 0.8F;
inline constexpr float k_disrupted_cohesion = 0.45F;

inline constexpr float k_formed_damage_floor = 0.88F;
inline constexpr float k_disrupted_damage_penalty = 1.08F;

} // namespace Game::Formation::Tuning
