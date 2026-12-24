#include "render/geom/packed_pose.h"

#include <algorithm>
#include <cmath>

namespace Render::GL {

namespace {

using Column = std::array<float, 4>;

// Four numbers at a time, which compilers turn into vector instructions.
void widen(Column& largest, const float* column) noexcept {
  for (std::size_t row = 0; row < largest.size(); ++row) {
    largest[row] = std::max(largest[row], std::abs(column[row]));
  }
}

auto largest_of(const Column& column) noexcept -> float {
  constexpr float k_smallest = 1.0e-6F;
  return std::max({column[0], column[1], column[2], column[3], k_smallest});
}

} // namespace

auto pose_range(std::span<const QMatrix4x4> bones) noexcept -> PoseRange {
  Column axes{};
  Column moves{};
  for (const QMatrix4x4& bone : bones) {
    const float* const columns = bone.constData();
    widen(axes, columns);
    widen(axes, columns + 4);
    widen(axes, columns + 8);
    widen(moves, columns + 12);
  }
  return {.axes = largest_of(axes), .moves = largest_of(moves)};
}

void pack_pose(std::span<const QMatrix4x4> bones,
               const PoseRange& range,
               PoseTexel* out) noexcept {
  // -range becomes 0 and +range 65535.
  constexpr float k_half = 32767.5F;
  constexpr float k_middle = k_half + 0.5F;
  const float axes = k_half / range.axes;
  const std::array<float, 4> scale{axes, axes, axes, k_half / range.moves};
  for (const QMatrix4x4& bone : bones) {
    const float* const columns = bone.constData();
    std::array<std::array<std::int32_t, 4>, 4> shares;
    for (std::size_t column = 0; column < 4U; ++column) {
      for (std::size_t row = 0; row < 4U; ++row) {
        shares[column][row] = static_cast<std::int32_t>(
            columns[(column * 4U) + row] * scale[column] + k_middle);
      }
    }
    for (std::size_t row = 0; row < k_bone_texels; ++row) {
      for (std::size_t column = 0; column < 4U; ++column) {
        out[row][column] = static_cast<std::uint16_t>(shares[column][row]);
      }
    }
    out += k_bone_texels;
  }
}

} // namespace Render::GL
