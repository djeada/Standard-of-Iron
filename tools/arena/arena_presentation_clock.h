#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "game/session/simulation_clock.h"

namespace Arena::Batch {

inline constexpr int k_simulation_hz = 60;
static_assert(1.0 / k_simulation_hz ==
              Game::Session::SimulationClock::k_default_tick_seconds);

// One unit is 1 / (fps * 1,000,000) seconds. Both nominal frames and authored
// microsecond durations are exact, even at rates such as 72 or 165 Hz.
class PresentationClock {
public:
  explicit PresentationClock(int fps)
      : m_fps(std::clamp(fps, 1, 240)) {}

  struct Sample {
    std::uint64_t through_tick;
    double seconds;
    double delta_seconds;
    double residual_seconds;
  };

  [[nodiscard]] auto advance(float hitch_ms = 0.0F) -> Sample {
    constexpr std::uint64_t scale = 1'000'000;
    const auto denominator = scale * m_fps;
    const auto delta =
        hitch_ms > 0.0F
            ? static_cast<std::uint64_t>(std::llround(hitch_ms * 1000.0)) * m_fps
            : scale;
    m_elapsed += delta;
    const auto ticks = m_elapsed * k_simulation_hz;
    const double units = static_cast<double>(denominator);
    return {ticks / denominator,
            static_cast<double>(m_elapsed) / units,
            static_cast<double>(delta) / units,
            static_cast<double>(ticks % denominator) / units / k_simulation_hz};
  }

  [[nodiscard]] auto fps() const -> int { return m_fps; }
  void reset() { m_elapsed = 0; }

private:
  int m_fps;
  std::uint64_t m_elapsed = 0;
};

} // namespace Arena::Batch
