#pragma once

#include <QVector3D>

#include <algorithm>
#include <cmath>

#include "commander_flight.h"
#include "entity_id.h"

namespace Engine::Core {

// Present only while a led commander is attached to a face. Both endpoints
// are world-space foot positions. A parapet can rise above its landing.
struct CommanderClimbComponent {
  // Any face he can scale: a jump takes the first hold and the hands do the
  // rest, so the tallest tenement in a city is still a way up, not a wall.
  static constexpr float k_max_climb = 6.80F;
  static constexpr float k_running_climb = 7.40F;
  static constexpr float k_vault_height = 1.20F;
  // The jump carries him this far up a face. Past it he goes hand over hand,
  // each pull lifting him this much.
  static constexpr float k_jump_reach = 1.00F;
  static constexpr float k_pull_rise = 0.55F;
  static constexpr float k_climb_speed = 1.80F;
  static constexpr float k_max_span = 2.20F;

  QVector3D from;
  QVector3D to;
  float crest{0.0F};
  float progress{0.0F};
  EntityID wall_id{0};

  [[nodiscard]] auto is_vault() const -> bool {
    return wall_id == 0 && crest > to.y() && crest - from.y() <= k_vault_height;
  }

  struct Timing {
    float lift;
    float across;
    float drop;
    float crest_speed;
    // The part of the lift that is still the jump, and how high it reaches.
    float leap{0.0F};
    float jumped{0.0F};

    [[nodiscard]] auto duration() const -> float { return lift + across + drop; }
  };

  // Keep the crossing, release window and input buffer on the same clock.
  // The hands take some of the weight as the jump slows at the lip.
  [[nodiscard]] auto timing() const -> Timing {
    bool const vault = is_vault();
    float const launch = k_commander_jump_speed_mps * (vault ? 1.3F : 1.0F);
    float const speed = 0.5F * launch;
    float const span = std::hypot(to.x() - from.x(), to.z() - from.z());
    float const drop = crest - to.y();
    float const landing =
        std::sqrt(speed * speed + 2.0F * k_commander_fall_gravity_mps2 * drop);
    float const rise = crest - from.y();
    float const jumped = vault ? rise : std::min(rise, k_jump_reach);
    float const leap = 2.0F * jumped / (launch + speed);
    return {.lift = leap + (rise - jumped) / k_climb_speed,
            .across = std::max(0.18F, span / (vault ? 4.25F : 3.5F)),
            .drop = 2.0F * drop / (speed + landing),
            .crest_speed = speed,
            .leap = leap,
            .jumped = jumped};
  }

  // Where the hands and feet are in their cycle once he is `rise` up the face.
  [[nodiscard]] static auto grip_phase(float rise) noexcept -> float {
    float const pulls = std::max(0.0F, rise - k_jump_reach) / k_pull_rise;
    return 0.5F * pulls - std::floor(0.5F * pulls);
  }

  [[nodiscard]] auto can_release() const -> bool {
    auto const time = timing();
    return progress * time.duration() < time.lift;
  }

  [[nodiscard]] auto can_push_off() const -> bool {
    return crest - from.y() > k_vault_height && can_release();
  }

  // An interrupted climb can only resume between its original handholds.
  [[nodiscard]] auto can_resume_at(float x, float z) const -> bool {
    constexpr float tolerance = 0.001F;
    float const rise = crest - from.y();
    float const drop = crest - to.y();
    return progress >= 0.0F && progress < 1.0F && rise > 0.0F &&
           rise <= k_running_climb + tolerance && drop >= 0.0F &&
           drop <= k_running_climb + tolerance &&
           std::hypot(to.x() - from.x(), to.z() - from.z()) <= k_max_span + tolerance &&
           std::hypot(from.x() - x, from.z() - z) <= k_max_span + tolerance &&
           std::hypot(to.x() - x, to.z() - z) <= k_max_span + tolerance;
  }
};

} // namespace Engine::Core
