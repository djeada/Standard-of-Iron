#pragma once

#include <QVector3D>
#include <QVector4D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace Render::GL {

// The water pass needs a level centre line, even as the blades rock with the hull.
struct VesselWake {
  static constexpr std::size_t k_limit = 4;
  static constexpr std::size_t k_blades = 4;

  std::uint64_t owner{0};
  QVector4D hull;  // Centre and heading in world XZ.
  QVector4D shape; // Half length and beam in metres, strength and stroke phase.
  std::array<QVector4D, k_blades> blades{};

  void dip(std::size_t index, const QVector3D& tip, float surface, float effort) {
    // At the first touch only a sliver of the blade has gone under.
    float const wet = std::clamp((surface - tip.y()) / 0.075F, 0.0F, 1.0F);
    blades[index] = {tip.x(), tip.z(), wet * effort, 0.0F};
  }

  [[nodiscard]] static auto strength(float pace) -> float {
    return std::clamp((std::abs(pace) - 0.08F) / 4.5F, 0.0F, 1.0F);
  }
};

} // namespace Render::GL
