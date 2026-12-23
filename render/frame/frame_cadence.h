#pragma once

#include <algorithm>
#include <chrono>

namespace Render {

// Decides when the next frame may start.
//
// Frames are held to a timetable and not to a pause after each one. A pause adds its
// own lateness to every frame, so a limit of 60 came out as 49 where the clock was
// exact and as 32 where it was coarse; on a timetable a frame that starts late is
// followed by one that starts on time, and the rate comes out as asked.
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

  [[nodiscard]] auto interval() const noexcept -> Clock::duration {
    Clock::duration interval = Clock::duration::zero();
    if (!m_window_active) {
      interval = k_background_frame_interval;
    }
    if (m_frame_rate_limit_fps > 0) {
      interval =
          std::max(interval,
                   std::chrono::duration_cast<Clock::duration>(std::chrono::nanoseconds(
                       1'000'000'000LL / m_frame_rate_limit_fps)));
    }
    return interval;
  }

  // The moment the frame about to be drawn may start, never before `now`. Call it once
  // per frame.
  [[nodiscard]] auto next_start(Clock::time_point now) noexcept -> Clock::time_point {
    const auto step = interval();
    if (step <= Clock::duration::zero()) {
      m_due = now;
      return now;
    }
    // One slow frame may be caught up on. After a longer stall the timetable starts
    // afresh, or the frames that follow would rush to make up for it.
    if (now - m_due > step) {
      m_due = now;
    }
    const auto start = std::max(now, m_due);
    m_due += step;
    return start;
  }

private:
  Clock::time_point m_due;
  bool m_window_active = true;
  int m_frame_rate_limit_fps = 0;
};

} // namespace Render
