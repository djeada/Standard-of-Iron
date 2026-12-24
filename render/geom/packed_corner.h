#pragma once

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>

// The graphics card reads a model corner by corner, every time it is drawn. Written the
// ways below a corner takes half the bytes it would as floats, and on a machine whose
// graphics card shares its memory with the processor that is half the traffic between
// them.
namespace Render::GL {

namespace Detail {

[[nodiscard]] inline auto ten_bits(float value) noexcept -> std::uint32_t {
  return static_cast<std::uint32_t>(std::lround(value)) & 0x3FFU;
}

} // namespace Detail

// A direction with ten bits to each axis (GL_INT_2_10_10_10_REV). It comes back a unit
// long and turned by less than a tenth of a degree.
[[nodiscard]] inline auto
pack_direction(const QVector3D& direction) noexcept -> std::uint32_t {
  const float length = direction.length();
  const float share = length > 0.0F ? 511.0F / length : 0.0F;
  return Detail::ten_bits(direction.x() * share) |
         (Detail::ten_bits(direction.y() * share) << 10U) |
         (Detail::ten_bits(direction.z() * share) << 20U);
}

[[nodiscard]] inline auto unpack_direction(std::uint32_t packed) noexcept -> QVector3D {
  const auto axis = [packed](std::uint32_t shift) {
    const auto bits = static_cast<std::int32_t>((packed >> shift) & 0x3FFU);
    return static_cast<float>(bits >= 512 ? bits - 1024 : bits);
  };
  return QVector3D(axis(0U), axis(10U), axis(20U)).normalized();
}

// A color with ten bits to each channel (GL_UNSIGNED_INT_2_10_10_10_REV), which may be
// up to twice as bright as white. The root is kept instead of the number itself, so
// that dark colors are as exact as light ones: a shader squares it and takes it twice.
[[nodiscard]] inline auto pack_color(const QVector3D& color) noexcept -> std::uint32_t {
  const auto channel = [](float value) {
    return Detail::ten_bits(1023.0F * std::sqrt(std::clamp(value, 0.0F, 2.0F) * 0.5F));
  };
  return channel(color.x()) | (channel(color.y()) << 10U) | (channel(color.z()) << 20U);
}

[[nodiscard]] inline auto unpack_color(std::uint32_t packed) noexcept -> QVector3D {
  const auto channel = [packed](std::uint32_t shift) {
    const float root = static_cast<float>((packed >> shift) & 0x3FFU) / 1023.0F;
    return 2.0F * root * root;
  };
  return {channel(0U), channel(10U), channel(20U)};
}

} // namespace Render::GL
