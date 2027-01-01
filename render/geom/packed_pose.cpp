#include "render/geom/packed_pose.h"

#include <algorithm>
#include <cmath>

namespace Render::GL {

namespace {

constexpr float k_most = 65535.0F;

// From 0 to 1.
auto share(float value) noexcept -> std::uint16_t {
  return static_cast<std::uint16_t>(value * k_most + 0.5F);
}

// From -1 to 1. Rounding may have carried the value a little further.
auto signed_share(float value) noexcept -> std::uint16_t {
  return share(std::clamp(value * 0.5F + 0.5F, 0.0F, 1.0F));
}

using Turn = std::array<float, 4>;

// `parts` are four times the products of each part with the one that `square` is four
// times the square of.
auto from_products(Turn parts, float square) noexcept -> Turn {
  const float scale = 0.5F / std::sqrt(square);
  for (float& part : parts) {
    part *= scale;
  }
  return parts;
}

// The quaternion of a turn. Works from its largest part, which is never small, so that
// no turn is a special case.
auto turn_of(const float* m) noexcept -> Turn {
  const float xx = m[0];
  const float yy = m[5];
  const float zz = m[10];
  if (zz < 0.0F && xx > yy) {
    const float square = 1.0F + xx - yy - zz;
    return from_products({square, m[1] + m[4], m[8] + m[2], m[6] - m[9]}, square);
  }
  if (zz < 0.0F) {
    const float square = 1.0F - xx + yy - zz;
    return from_products({m[1] + m[4], square, m[6] + m[9], m[8] - m[2]}, square);
  }
  if (xx < -yy) {
    const float square = 1.0F - xx - yy + zz;
    return from_products({m[8] + m[2], m[6] + m[9], square, m[1] - m[4]}, square);
  }
  const float square = 1.0F + xx + yy + zz;
  return from_products({m[6] - m[9], m[8] - m[2], m[1] - m[4], square}, square);
}

} // namespace

void pack_pose(std::span<const QMatrix4x4> bones, PoseTexel* out) noexcept {
  for (const QMatrix4x4& bone : bones) {
    const float* const m = bone.constData();
    const Turn turn = turn_of(m);
    const float* const move = m + 12;
    const float longest =
        std::max({std::abs(move[0]), std::abs(move[1]), std::abs(move[2])});
    // Rounded up, so that no part of the move is more than all of it.
    const auto reach = static_cast<std::uint16_t>(
        std::min(std::ceil(longest * (k_most / k_longest_move)), k_most));
    const float to_share =
        reach != 0U ? k_most / (k_longest_move * static_cast<float>(reach)) : 0.0F;
    out[0] = {signed_share(turn[0]),
              signed_share(turn[1]),
              signed_share(turn[2]),
              signed_share(turn[3])};
    out[1] = {signed_share(move[0] * to_share),
              signed_share(move[1] * to_share),
              signed_share(move[2] * to_share),
              reach};
    out += k_bone_texels;
  }
}

} // namespace Render::GL
