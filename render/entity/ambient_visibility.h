#pragma once

#include <algorithm>

namespace Render::GL {

// Fade before the existing submission limits. Negative pixel size means
// projection data is unavailable (previews and headless rendering).
[[nodiscard]] constexpr auto ambient_visibility(float distance_sq,
                                                 float far_metres,
                                                 float pixels = -1.0F,
                                                 float min_pixels = 0.0F) -> float {
  const auto ease = [](float x) {
    const float t = std::clamp(x, 0.0F, 1.0F);
    return t * t * (3.0F - 2.0F * t);
  };
  const float end = far_metres * far_metres;
  const float distance = ease((end - distance_sq) / (0.36F * end));
  const float size = pixels < 0.0F || min_pixels <= 0.0F
                         ? 1.0F
                         : ease((pixels - min_pixels) / (0.35F * min_pixels));
  return std::min(distance, size);
}

} // namespace Render::GL
