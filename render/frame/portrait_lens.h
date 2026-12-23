#pragma once

#include <algorithm>

namespace Render {

// In the camera's focus plane, the height in world units is 2 * distance
// divided by projection(1,1). A narrow field of view alone could equally
// well be a telephoto view of an army.
[[nodiscard]] constexpr auto portrait_aperture(float distance,
                                               float vertical_scale,
                                               bool perspective) noexcept -> float {
  if (!perspective || distance <= 0.0F || distance >= 8.0F || vertical_scale <= 2.5F) {
    return 0.0F;
  }
  auto fade = [](float t) {
    t = std::clamp(t, 0.0F, 1.0F);
    return t * t * (3.0F - 2.0F * t);
  };
  float const height = 2.0F * distance / vertical_scale;
  return fade((vertical_scale - 2.5F) / 1.4F) * fade((3.75F - height) / 2.45F) *
         fade((8.0F - distance) / 4.0F);
}

} // namespace Render
