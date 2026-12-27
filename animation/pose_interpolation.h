#pragma once

#include <algorithm>

#include "pose_manifest.h"

namespace Animation::PoseInterpolation {

[[nodiscard]] inline auto lerp(PoseVec3 a, PoseVec3 b, float t) noexcept -> PoseVec3 {
  return add(scaled(a, 1.0F - t), scaled(b, t));
}

[[nodiscard]] inline auto smoothstep(float t) noexcept -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

[[nodiscard]] inline auto ease_out(float t) noexcept -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return 1.0F - (1.0F - t) * (1.0F - t);
}

} // namespace Animation::PoseInterpolation
