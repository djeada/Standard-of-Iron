#pragma once

#include <algorithm>

namespace Engine::Core {
class Entity;
}

namespace Game::Units::IronDragonGeometry {

// World-space offsets from the ground anchor. The dragon cruises high, then
// the jaws pass through the same low socket on every ranged release.
inline constexpr float k_flight_height = 4.85F;
inline constexpr float k_mouth_height = 2.45F;
inline constexpr float k_mouth_forward = 1.8F;
inline constexpr float k_body_radius = 0.75F;
// Visibility bounds start at the ground anchor. Include the raised wing
// and its hooked tip above the cruising body, even during a bank.
inline constexpr float k_cull_radius = k_flight_height + 5.0F;
inline constexpr float k_breath_release = .46F;

// Keep the low pass through the release window, then climb into the bank.
// Picking, missile aim and the rig sample the same authored action clock.
[[nodiscard]] constexpr auto flight_height(float phase) noexcept -> float {
  constexpr float low = k_mouth_height + .15F;
  auto ease = [](float t) {
    float const x = std::clamp(t, 0.F, 1.F);
    return x * x * (3.F - 2.F * x);
  };
  float const dive = ease((phase - .08F) / (k_breath_release - .08F));
  float const climb = ease((phase - .52F) / .44F);
  return k_flight_height - (k_flight_height - low) * (dive - climb);
}

[[nodiscard]] auto flight_height(const Engine::Core::Entity& dragon) -> float;

} // namespace Game::Units::IronDragonGeometry
