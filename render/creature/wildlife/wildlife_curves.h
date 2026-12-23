#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

// The handful of curves every wildlife clip is written with.
namespace Render::Wildlife::Curve {

inline constexpr float k_pi = 3.14159265F;

[[nodiscard]] inline auto cycle(float turns) noexcept -> float {
  return std::cos(turns * 2.0F * k_pi);
}

[[nodiscard]] inline auto wave(float turns) noexcept -> float {
  return std::sin(turns * 2.0F * k_pi);
}

[[nodiscard]] inline auto ease(float t) noexcept -> float {
  float const x = std::clamp(t, 0.0F, 1.0F);
  return x * x * (3.0F - (2.0F * x));
}

[[nodiscard]] inline auto rise(float at, float from, float to) noexcept -> float {
  return ease((at - from) / (to - from));
}

// Up between `from` and `full`, down again between `hold` and `to`.
[[nodiscard]] inline auto
swell(float at, float from, float full, float hold, float to) noexcept -> float {
  return rise(at, from, full) * (1.0F - rise(at, hold, to));
}

[[nodiscard]] inline auto blip(float at, float centre, float width) noexcept -> float {
  return ease(1.0F - (std::fabs(at - centre) / width));
}

struct Key {
  float at;
  float value;
};

[[nodiscard]] inline auto keyed(float at, std::span<const Key> keys) noexcept -> float {
  for (std::size_t i = 1; i < keys.size(); ++i) {
    if (at <= keys[i].at) {
      return keys[i - 1U].value + ((keys[i].value - keys[i - 1U].value) *
                                   rise(at, keys[i - 1U].at, keys[i].at));
    }
  }
  return keys.back().value;
}

} // namespace Render::Wildlife::Curve
