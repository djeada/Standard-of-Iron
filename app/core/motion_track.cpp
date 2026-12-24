#include "app/core/motion_track.h"

#include <algorithm>
#include <cmath>

namespace App::Core {

namespace {

// A view that lands this far away in one tick was moved there, not flown there.
constexpr float k_jump_floor = 3.0F;
constexpr float k_jump_per_distance = 0.5F;

constexpr std::chrono::microseconds k_arrival_margin{500};

// Every change of the delay makes the view run fast or slow for a frame. So it is held
// for as long as steps this expensive keep coming, and then given back unnoticeably.
constexpr int k_ticks_held = 120;
constexpr std::chrono::microseconds k_given_back_per_tick{60};

[[nodiscard]] auto turn_between(float from, float to) -> float {
  return std::remainder(to - from, 360.0F);
}

} // namespace

auto MotionTrack::sample(std::size_t age) const -> const Sample& {
  return m_samples[(m_newest + k_samples - age) % k_samples];
}

auto MotionTrack::jumped(const PresentedMotion& from,
                         const PresentedMotion& to) -> bool {
  const float reach =
      std::max(k_jump_floor, (to.eye - to.target).length() * k_jump_per_distance);
  return (to.target - from.target).length() > reach ||
         (to.eye - from.eye).length() > reach;
}

void MotionTrack::record(Clock::time_point at,
                         const PresentedMotion& motion,
                         bool cut) {
  if (m_count > 0 && (cut || jumped(sample(0).motion, motion))) {
    m_count = 0;
  }
  if (m_count > 0 && at <= sample(0).at) {
    m_samples[m_newest].motion = motion;
    return;
  }
  m_newest = (m_newest + 1) % k_samples;
  m_samples[m_newest] = {.at = at, .motion = motion};
  m_count = std::min(m_count + 1, k_samples);
}

auto MotionTrack::latest() const -> const PresentedMotion& {
  return sample(0).motion;
}

auto MotionTrack::latest_time() const -> Clock::time_point {
  return sample(0).at;
}

auto MotionTrack::blend(const PresentedMotion& from,
                        const PresentedMotion& to,
                        float amount) -> PresentedMotion {
  const auto mix = [amount](const auto& a, const auto& b) {
    return a + (b - a) * amount;
  };
  PresentedMotion result = to;
  result.eye = mix(from.eye, to.eye);
  result.target = mix(from.target, to.target);
  result.fov_degrees = mix(from.fov_degrees, to.fov_degrees);
  result.animation_time = mix(from.animation_time, to.animation_time);
  if (result.commander.has_value() && from.commander.has_value() &&
      from.commander->entity_id == to.commander->entity_id) {
    const auto& before = *from.commander;
    const auto turn = [amount](float a, float b) {
      return a + turn_between(a, b) * amount;
    };
    result.commander->position = mix(before.position, to.commander->position);
    result.commander->yaw = turn(before.yaw, to.commander->yaw);
    result.commander->mount_yaw = turn(before.mount_yaw, to.commander->mount_yaw);
    result.commander->lift = mix(before.lift, to.commander->lift);
  }
  return result;
}

auto MotionTrack::at(Clock::time_point moment) const -> PresentedMotion {
  if (m_count == 0) {
    return {};
  }
  const auto part = [](Clock::duration elapsed, Clock::duration step) {
    return static_cast<float>(std::chrono::duration<double>(elapsed) /
                              std::chrono::duration<double>(step));
  };
  for (std::size_t age = 0; age + 1 < m_count; ++age) {
    const Sample& later = sample(age);
    const Sample& earlier = sample(age + 1);
    if (moment < earlier.at) {
      continue;
    }
    const auto elapsed =
        std::min(moment - earlier.at, later.at - earlier.at + k_max_coast);
    return blend(earlier.motion, later.motion, part(elapsed, later.at - earlier.at));
  }
  return sample(m_count - 1).motion;
}

void PresentationDelay::observe_tick_cost(Duration cost) {
  cost = std::min(cost, m_tick_period);
  if (cost >= m_tick_cost) {
    m_tick_cost = cost;
    m_recent_peak = Duration::zero();
    m_ticks_below = 0;
    return;
  }
  m_recent_peak = std::max(m_recent_peak, cost);
  if (++m_ticks_below > k_ticks_held) {
    m_tick_cost =
        std::max<Duration>(m_tick_cost - k_given_back_per_tick, m_recent_peak);
  }
}

auto PresentationDelay::value() const -> Duration {
  return m_tick_period + m_tick_cost + k_arrival_margin;
}

} // namespace App::Core
