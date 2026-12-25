#pragma once

#include <algorithm>
#include <cmath>

namespace Render::Creature::Quadruped {

// How fast an animal turns as it is drawn, in degrees a second. One that turns on the
// spot has to step round.
struct TurnWatch {
  float yaw{0.0F};
  float time{0.0F};
  float rate{0.0F};
  bool seen{false};

  auto advance(float yaw_now, float now) noexcept -> float {
    constexpr float k_follow = 6.0F;
    if (float const passed = now - time; seen && passed > 0.0F) {
      float const turned = std::abs(std::remainder(yaw_now - yaw, 360.0F));
      rate += ((turned / std::max(passed, 1.0e-3F)) - rate) *
              std::min(passed * k_follow, 1.0F);
    }
    yaw = yaw_now;
    time = now;
    seen = true;
    return rate;
  }
};

} // namespace Render::Creature::Quadruped
