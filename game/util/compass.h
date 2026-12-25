#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace Game::Util {

// The names of the eight directions, from east on by way of north.
using CompassNames = std::array<const char*, 8>;

// The name of the way that leads so far east and so far south. North is where z grows
// smaller, as the compass rose of the minimap shows it.
[[nodiscard]] inline auto
compass_name(const CompassNames& names, float east, float south) -> const char* {
  constexpr float k_octant = std::numbers::pi_v<float> / 4.0F;
  const auto turn = std::lround(std::atan2(-south, east) / k_octant);
  return names[static_cast<std::size_t>((turn + 8) % 8)];
}

} // namespace Game::Util
