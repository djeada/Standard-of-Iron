#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "render/geom/packed_corner.h"
#include "render/geom/rigged_mesh.h"

namespace Render::GL {

// A creature's corner as the graphics card reads it. An army is millions of them in
// every frame, so it is as small as it can be without anybody seeing it.
// assets/shaders/include/creature_data.glsl knows what is in it.
struct RiggedCorner {
  std::array<float, 3> position{};
  std::uint32_t normal{0};
  std::array<float, 2> tex_coord{};
  std::array<std::uint8_t, 4> bones{};
  // How much the first three bones pull at it, in shares of 255. What is left is the
  // fourth one's.
  std::array<std::uint8_t, 3> weights{};
  std::uint8_t color_role{0};
};
static_assert(sizeof(RiggedCorner) == 32U);

[[nodiscard]] inline auto packed_weights(const std::array<float, 4>& weights) noexcept
    -> std::array<std::uint8_t, 3> {
  const float total = weights[0] + weights[1] + weights[2] + weights[3];
  if (!(total > 0.0F)) {
    return {255U, 0U, 0U};
  }
  // Rounding the sums up to each bone, and not each share, keeps their total exact and
  // leaves nothing to a bone that does not pull.
  std::array<std::uint8_t, 3> packed{};
  float sum = 0.0F;
  long before = 0;
  for (std::size_t bone = 0; bone < packed.size(); ++bone) {
    sum += weights[bone];
    const long up_to_here = std::lround(255.0F * sum / total);
    packed[bone] = static_cast<std::uint8_t>(up_to_here - before);
    before = up_to_here;
  }
  return packed;
}

[[nodiscard]] inline auto
packed_corners(const std::vector<RiggedVertex>& vertices) -> std::vector<RiggedCorner> {
  std::vector<RiggedCorner> corners;
  corners.reserve(vertices.size());
  for (const RiggedVertex& vertex : vertices) {
    const auto& normal = vertex.normal_bone_local;
    corners.push_back({.position = vertex.position_bone_local,
                       .normal = pack_direction({normal[0], normal[1], normal[2]}),
                       .tex_coord = vertex.tex_coord,
                       .bones = vertex.bone_indices,
                       .weights = packed_weights(vertex.bone_weights),
                       .color_role = vertex.color_role});
  }
  return corners;
}

} // namespace Render::GL
