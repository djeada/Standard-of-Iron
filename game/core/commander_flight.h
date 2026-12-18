#pragma once

#include <algorithm>
#include <cmath>

#include "game/core/component_commander.h"
#include "game/core/component_core.h"

// A standing jump: how high it takes his feet and how long he is off the ground.
inline constexpr float k_commander_jump_height = 0.72F;
inline constexpr float k_commander_jump_seconds = 0.96F;
inline constexpr float k_commander_gravity_mps2 =
    8.0F * k_commander_jump_height /
    (k_commander_jump_seconds * k_commander_jump_seconds);
// Past the height he jumped from he drops harder, so a long fall has weight.
inline constexpr float k_commander_fall_gravity_mps2 = 12.0F;
inline constexpr float k_commander_jump_speed_mps =
    4.0F * k_commander_jump_height / k_commander_jump_seconds;

namespace Game::Commander {

inline constexpr float k_contact_skin = 1.0e-4F;
inline constexpr float k_dive_fall_velocity = -11.0F;

// The jump pose runs 0 to 1 over a flight with the top of the leap at the
// middle. Going down it follows the height still to fall, so a long drop holds
// the top of the leap until the ground comes up.
inline auto flight_phase(float velocity, float height) -> float {
  if (velocity >= 0.0F) {
    return 0.5F * (1.0F - std::min(velocity / k_commander_jump_speed_mps, 1.0F));
  }
  float const left = std::clamp(height / k_commander_jump_height, 0.0F, 1.0F);
  return 0.5F * (1.0F + std::sqrt(1.0F - left));
}

inline void begin_flight(Engine::Core::CommanderComponent& fighter,
                         float velocity = k_commander_jump_speed_mps) noexcept {
  fighter.jump_active = true;
  fighter.dive_attack_active = false;
  fighter.jump_phase = 0.0F;
  fighter.airborne_velocity = velocity;
}

// The motor supplies the ground beneath the feet. AI and player use
// exactly the same ballistic arc, dive and landing, including on handoff.
[[nodiscard]] inline auto advance_flight(Engine::Core::CommanderComponent& fighter,
                                         float height,
                                         float dt) -> float {
  if (dt <= 0.0F) {
    return height;
  }
  auto& speed = fighter.airborne_velocity;
  if (fighter.dive_attack_active) {
    speed = std::min(speed, k_dive_fall_velocity);
  }
  float const gravity = speed < -k_commander_jump_speed_mps
                            ? k_commander_fall_gravity_mps2
                            : k_commander_gravity_mps2;
  height += speed * dt - 0.5F * gravity * dt * dt;
  speed -= gravity * dt;
  if (height <= k_contact_skin) {
    fighter.jump_active = false;
    fighter.dive_attack_active = false;
    fighter.jump_phase = 0.0F;
    speed = 0.0F;
    return 0.0F;
  }
  fighter.jump_phase = flight_phase(speed, height);
  return height;
}

[[nodiscard]] inline auto
feet_height(const Engine::Core::CommanderComponent* fighter,
            const Engine::Core::TransformComponent& transform) -> float {
  return transform.position.y +
         (fighter != nullptr ? fighter->jump_height_offset : 0.0F);
}

} // namespace Game::Commander
