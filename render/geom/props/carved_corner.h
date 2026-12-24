#pragma once

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>

// The sculptor says with the length of a normal what a carved corner is made of and how
// open to the sky it is, and carved_vertex.glsl reads it from there. In a pack, where
// normals have no length, both are kept on their own.
namespace Render::GL {

struct CarvedMark {
  std::int8_t material{0};
  // From 0 deep in a fold to 1 in the open.
  float openness{0.0F};
};

[[nodiscard]] inline auto carved_mark(const QVector3D& normal) noexcept -> CarvedMark {
  const float length = normal.length();
  const float material = std::floor(length - 0.25F);
  return {.material = static_cast<std::int8_t>(material),
          .openness = std::clamp((length - material - 0.5F) * 2.0F, 0.0F, 1.0F)};
}

// The normal as the shader wants it, from its direction.
[[nodiscard]] inline auto carved_normal(const QVector3D& direction,
                                        const CarvedMark& mark) noexcept -> QVector3D {
  return direction *
         (static_cast<float>(mark.material) + 0.5F + (0.5F * mark.openness));
}

} // namespace Render::GL
