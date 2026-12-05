#include "simulation_clock.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Game::Session {

SimulationClock::SimulationClock(double tick_seconds)
    : m_tick_seconds(tick_seconds > 0.0 ? tick_seconds : k_default_tick_seconds) {
}

void SimulationClock::reset() {
  m_accumulator = 0.0;
  m_tick = 0;
  m_dropped_ticks = 0;
  m_pending_ticks = 0;
  m_paused = false;
  m_time_scale = 1.0;
}

void SimulationClock::drop_pending_ticks() {
  if (m_pending_ticks > 0) {
    m_dropped_ticks += static_cast<std::uint64_t>(m_pending_ticks);
    m_pending_ticks = 0;
  }
}

auto SimulationClock::consume_dropped_ticks() -> std::uint64_t {
  const std::uint64_t dropped = m_dropped_ticks;
  m_dropped_ticks = 0;
  return dropped;
}

void SimulationClock::set_time_scale(double scale) {
  m_time_scale = std::isfinite(scale) ? std::max(0.0, scale) : 0.0;
}

auto SimulationClock::advance(double real_delta_seconds,
                              bool keep_elapsed,
                              double pacing,
                              std::optional<double> playback_speed) -> int {
  if (m_paused || real_delta_seconds <= 0.0 || !std::isfinite(real_delta_seconds) ||
      pacing <= 0.0 || !std::isfinite(pacing)) {
    if (!keep_elapsed) {
      m_pending_ticks = 0;
    }
    return m_paused ? 0 : m_pending_ticks;
  }

  const double clamped = keep_elapsed
                             ? real_delta_seconds
                             : std::min(real_delta_seconds, k_max_frame_seconds);
  const double scale = playback_speed.value_or(m_time_scale) * pacing;
  if (clamped < real_delta_seconds) {
    const double discarded = (real_delta_seconds - clamped) * scale;
    m_dropped_ticks += static_cast<std::uint64_t>(discarded / m_tick_seconds);
  }
  m_accumulator += clamped * scale;

  const double capacity = std::numeric_limits<int>::max() - m_pending_ticks;
  const int fresh =
      static_cast<int>(std::min(capacity, m_accumulator / m_tick_seconds));
  m_accumulator -= static_cast<double>(fresh) * m_tick_seconds;
  m_pending_ticks += fresh;
  return m_pending_ticks;
}

void SimulationClock::queue_through(std::uint64_t available_tick, int max_steps) {
  const auto available = available_tick > m_tick ? available_tick - m_tick : 0;
  m_pending_ticks = static_cast<int>(
      std::min(available, static_cast<std::uint64_t>(std::max(0, max_steps))));
}

void SimulationClock::follow(std::uint64_t available_tick, int cushion) {
  constexpr std::uint64_t k_most_queued = 1U << 20U;
  const auto behind = static_cast<int>(std::min(
      available_tick > m_tick ? available_tick - m_tick : 0, k_most_queued));
  m_pending_ticks =
      std::clamp(m_pending_ticks, std::max(0, behind - cushion), behind);
}

auto SimulationClock::consume_tick() -> bool {
  if (m_pending_ticks <= 0) {
    return false;
  }
  --m_pending_ticks;
  ++m_tick;
  return true;
}

auto SimulationClock::now_seconds() const -> double {
  return static_cast<double>(m_tick) * m_tick_seconds;
}

void SimulationClock::restore(std::uint64_t tick_count) {
  m_tick = tick_count;
  m_accumulator = 0.0;
  m_pending_ticks = 0;
}

} // namespace Game::Session
