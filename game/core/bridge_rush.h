#pragma once

#include <algorithm>
#include <cstdint>

namespace Engine::Core {

// Only companies picked at spawn wait for the signal. Once it sounds the
// movement tick owns the timer, even if the wave clears with stragglers.
struct BridgeRush {
  static constexpr float k_windup_seconds = 1.5F;
  static constexpr float k_sprint_seconds = 7.5F;
  static constexpr float k_speed_multiplier = 1.7F;

  bool waiting = false;
  float remaining = 0.0F;

  [[nodiscard]] static constexpr auto runner_count(int phase, int swords) -> int {
    if (phase < 2 || swords <= 0) {
      return 0;
    }
    const std::int64_t percent = phase == 2 ? 20 : (phase == 3 ? 35 : 45);
    return static_cast<int>((swords * percent + 50) / 100);
  }

  void start() {
    waiting = false;
    remaining = k_windup_seconds + k_sprint_seconds;
  }

  void advance(float seconds) {
    remaining = std::max(0.0F, remaining - seconds);
  }

  [[nodiscard]] auto winding_up() const -> bool {
    return remaining > k_sprint_seconds;
  }

  [[nodiscard]] auto sprinting() const -> bool {
    return remaining > 0.0F && !winding_up();
  }
};

} // namespace Engine::Core
