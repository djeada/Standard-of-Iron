#pragma once

#include <QVector4D>

#include <array>
#include <cstddef>

namespace Render::GL {

// The tilled land of a map, as include/farmland.glsl reads it. Two vectors to a field:
// its middle and half its size in metres, then the direction its length lies in.
struct FarmFields {
  static constexpr std::size_t k_most = 16U;

  std::array<QVector4D, k_most * 2U> lines{};
  int count = 0;
};

} // namespace Render::GL
