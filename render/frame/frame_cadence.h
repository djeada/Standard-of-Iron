#pragma once

#include <algorithm>
#include <chrono>

namespace Render {

class FrameCadence {
public:
  using Clock = std::chrono::steady_clock;

  static constexpr std::chrono::milliseconds k_background_frame_interval{33};

  void set_window_active(bool active) noexcept { m_window_active = active; }
  void set_frame_rate_limit(int fps) noexcept {
    m_frame_rate_limit_fps = fps > 0 ? fps : 0;
  }
  [[nodiscard]] auto frame_rate_limit() const noexcept -> int {
    return m_frame_rate_limit_fps;
  }

  [[nodiscard]] auto
  wait_before_next_frame(Clock::time_point frame_started,
                         Clock::time_point now) const noexcept -> Clock::duration {
    Clock::duration target_interval = Clock::duration::zero();
    if (!m_window_active) {
      target_interval = k_background_frame_interval;
    }
    if (m_frame_rate_limit_fps > 0) {
      const auto cap_interval = std::chrono::duration_cast<Clock::duration>(
          std::chrono::nanoseconds(1'000'000'000LL / m_frame_rate_limit_fps));
      target_interval = std::max(target_interval, cap_interval);
    }
    if (target_interval <= Clock::duration::zero()) {
      return Clock::duration::zero();
    }
    const auto elapsed = now - frame_started;
    if (elapsed >= target_interval) {
      return Clock::duration::zero();
    }
    return target_interval - elapsed;
  }

private:
  bool m_window_active = true;
  int m_frame_rate_limit_fps = 0;
};

} // namespace Render
