#pragma once

#include <array>
#include <limits>

#include "animation/combat_root_motion_manifest.h"
#include "component_commander.h"

namespace Engine::Core {

// What a led commander can do besides his blows. Each has to rest once it is spent,
// and shows on his body while it is fresh.
struct CommanderAbility {
  float cooldown_seconds{0.0F};
  float CommanderComponent::*rest_left{nullptr};
  Animation::BodyGesture gesture{Animation::BodyGesture::None};
  // Whether he can do it from the back of an animal as well.
  bool in_the_saddle{false};
  bool in_the_howdah{false};

  void spend(CommanderComponent& commander) const {
    commander.*rest_left = cooldown_seconds;
  }
  // Forgotten once it has rested.
  [[nodiscard]] auto seconds_since(const CommanderComponent& commander) const -> float {
    float const left = commander.*rest_left;
    return left > 0.0F ? cooldown_seconds - left : std::numeric_limits<float>::max();
  }
};

inline constexpr CommanderAbility k_shield_bash{
    .cooldown_seconds = 3.0F,
    .rest_left = &CommanderComponent::shield_bash_cooldown_remaining,
    .gesture = Animation::BodyGesture::Shove};
inline constexpr CommanderAbility k_vanguard_rush{
    .cooldown_seconds = 4.5F,
    .rest_left = &CommanderComponent::vanguard_rush_cooldown_remaining,
    .gesture = Animation::BodyGesture::Charge,
    .in_the_saddle = true};
inline constexpr CommanderAbility k_second_wind{
    .cooldown_seconds = 8.0F,
    .rest_left = &CommanderComponent::second_wind_cooldown_remaining,
    .gesture = Animation::BodyGesture::Breath,
    .in_the_saddle = true,
    .in_the_howdah = true};
inline constexpr std::array k_commander_abilities{
    k_shield_bash, k_vanguard_rush, k_second_wind};

} // namespace Engine::Core
