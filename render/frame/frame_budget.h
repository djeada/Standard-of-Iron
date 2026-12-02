#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>

namespace Render {

struct FrameBudgetConfig {
  float target_frame_ms = 12.0F;
  float hard_deadline_ms = 14.0F;

  bool allow_partial_render = false;
  bool enabled = true;
};

enum class CommandPriority : std::uint8_t {
  Critical = 0,
  High = 1,
  Normal = 2,
  Low = 3
};

class FrameTimeTracker {
public:
  void begin_frame() { m_frame_start = std::chrono::steady_clock::now(); }

  [[nodiscard]] auto elapsed_ms() const -> float {
    auto now = std::chrono::steady_clock::now();
    return std::chrono::duration<float, std::milli>(now - m_frame_start).count();
  }

  [[nodiscard]] auto should_defer(const FrameBudgetConfig& config) const -> bool {
    if (!config.enabled || !config.allow_partial_render)
      return false;
    return elapsed_ms() >= config.hard_deadline_ms;
  }

  [[nodiscard]] auto
  is_approaching_budget(const FrameBudgetConfig& config) const -> bool {
    if (!config.enabled)
      return false;
    return elapsed_ms() >= config.target_frame_ms;
  }

private:
  std::chrono::steady_clock::time_point m_frame_start{};
};

} // namespace Render
