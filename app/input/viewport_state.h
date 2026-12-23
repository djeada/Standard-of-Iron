#pragma once

#include <QtGlobal>

#include <atomic>
#include <cmath>
#include <cstdint>

// The size of the battlefield on screen, in the units mouse events arrive in.
//
// Everything that turns a pointer into a place in the world, or a place in the world
// into a spot on screen, works in these units and in nothing else. How many pixels the
// battlefield is drawn with is the renderer's own business: Low draws fewer than the
// window has and a scaled display draws more, and neither may move a click. Keep the
// drawn size out of this struct.
struct ViewportState {
  int width = 0;
  int height = 0;

  [[nodiscard]] auto known() const noexcept -> bool { return width > 0 && height > 0; }
  [[nodiscard]] auto aspect() const noexcept -> float {
    return known() ? static_cast<float>(width) / static_cast<float>(height) : 0.0F;
  }

  friend auto operator==(const ViewportState&, const ViewportState&) -> bool = default;
};

// Carries a resize from the view to the simulation, which adopts it between ticks.
// The two run on different threads, so nobody reads a width beside a stale height.
class ViewportMailbox {
public:
  void report(qreal width, qreal height) noexcept {
    if (!(width >= 1.0) || !(height >= 1.0)) {
      return;
    }
    m_packed.store(pack(width) << 32U | pack(height), std::memory_order_release);
  }

  [[nodiscard]] auto latest() const noexcept -> ViewportState {
    const std::uint64_t packed = m_packed.load(std::memory_order_acquire);
    return {.width = static_cast<int>(packed >> 32U),
            .height = static_cast<int>(packed & 0xFFFFFFFFU)};
  }

private:
  [[nodiscard]] static auto pack(qreal extent) noexcept -> std::uint64_t {
    return static_cast<std::uint64_t>(std::lround(std::fmin(extent, 1.0e6)));
  }

  std::atomic<std::uint64_t> m_packed{0};
};
