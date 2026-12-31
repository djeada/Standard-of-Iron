#pragma once

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <limits>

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
// What he steps onto without breaking stride, and tucks his feet over in a jump.
inline constexpr float k_commander_step_height = 0.45F;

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

// The harder he lands the deeper his knees go and the longer he takes over it.
inline constexpr float k_landing_seconds = 0.55F;
[[nodiscard]] inline auto landing_seconds(float speed) -> float {
  constexpr float k_barely_felt = 1.5F;
  constexpr float k_as_hard_as_it_gets = 7.0F;
  return k_landing_seconds *
         std::clamp((speed - k_barely_felt) / (k_as_hard_as_it_gets - k_barely_felt),
                    0.0F,
                    1.0F);
}

inline void begin_flight(Engine::Core::CommanderComponent& fighter,
                         float velocity = k_commander_jump_speed_mps) noexcept {
  fighter.jump_active = true;
  fighter.dive_attack_active = false;
  fighter.landing_left = 0.0F;
  fighter.airborne_velocity = velocity;
}

[[nodiscard]] inline auto flight_gravity(float speed) -> float {
  return speed < -k_commander_jump_speed_mps ? k_commander_fall_gravity_mps2
                                             : k_commander_gravity_mps2;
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
  float const gravity = flight_gravity(speed);
  height += speed * dt - 0.5F * gravity * dt * dt;
  speed -= gravity * dt;
  if (height <= k_contact_skin) {
    fighter.jump_active = false;
    fighter.dive_attack_active = false;
    fighter.air_clearance = 0.0F;
    fighter.landing_left = landing_seconds(-speed);
    speed = 0.0F;
    return 0.0F;
  }
  fighter.air_clearance = height;
  return height;
}

// The same for feet over ground at `support`, both in world height. A ledge he is
// still rising past does not end the leap. Something over his head does: he comes no
// higher than `highest` and falls from there.
[[nodiscard]] inline auto
fly(Engine::Core::CommanderComponent& fighter,
    float feet,
    float support,
    float dt,
    float highest = std::numeric_limits<float>::infinity()) -> float {
  float const floor =
      fighter.airborne_velocity > 0.0F ? std::min(support, feet) : support;
  float const next = floor + advance_flight(fighter, feet - floor, dt);
  if (next <= highest) {
    return next;
  }
  fighter.airborne_velocity = std::min(fighter.airborne_velocity, 0.0F);
  return std::max(highest, std::min(feet, next));
}

[[nodiscard]] inline auto
feet_height(const Engine::Core::CommanderComponent* fighter,
            const Engine::Core::TransformComponent& transform) -> float {
  return transform.position.y +
         (fighter != nullptr ? fighter->jump_height_offset : 0.0F);
}

// Where he stands, at the height of his feet.
[[nodiscard]] inline auto
feet_of(const Engine::Core::CommanderComponent* fighter,
        const Engine::Core::TransformComponent& transform) -> QVector3D {
  return {transform.position.x, feet_height(fighter, transform), transform.position.z};
}

} // namespace Game::Commander
