#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

#include "game/units/building_body.h"

namespace Game::Units::LandmarkWalk {

enum class Hall : std::uint8_t {
  None,
  Senate,
  Palace,
  Pantheon,
  Arch
};

// Landmarks are authored in metres, then scaled down uniformly for a market
// lot. The spawn stretches only the vertical axis a little on the way back.
inline constexpr auto k_scale = building_spawn_scale("marketplace");
inline constexpr float k_vertical = k_scale.vertical / k_scale.horizontal;

// No clearance means solid masonry. The exposed steps have no ceiling.
struct Passage {
  float floor{};
  float ceiling{};
};

inline constexpr float k_sky = std::numeric_limits<float>::infinity();

[[nodiscard]] inline auto
stair(float distance, float run, int steps, float rise) -> float {
  float const along = std::clamp(distance / run, 0.0F, 1.0F);
  int const step =
      std::min(static_cast<int>(along * static_cast<float>(steps)) + 1, steps);
  return rise * static_cast<float>(step) / static_cast<float>(steps);
}

namespace Senate {
inline constexpr float k_floor = 0.72F;
inline constexpr float k_front = 2.80F;
inline constexpr float k_rear = -4.54F;
inline constexpr float k_thickness = 0.30F;
inline constexpr float k_door_half = 0.90F;
inline constexpr float k_lintel = 3.45F;
inline constexpr float k_hall_half = 2.75F;
inline constexpr float k_aisle_half = 1.10F;
inline constexpr float k_bench_rear = -3.55F;
inline constexpr float k_bench_front = 1.65F;
inline constexpr float k_ceiling = 7.60F;
inline constexpr float k_stair_half = 3.43F;
inline constexpr float k_edge = 5.0F;
inline constexpr float k_landing = 3.80F;
inline constexpr float k_porch_ceiling = 4.12F;
inline constexpr float k_column_z = 3.51F;
inline constexpr float k_column_half = 0.26F;
inline constexpr std::array<float, 2> k_column_x{1.15F, 3.05F};
inline constexpr int k_steps = 6;

[[nodiscard]] inline auto passage(float x, float z) -> Passage {
  if (z > k_landing) {
    return {x <= k_stair_half ? stair(k_edge - z, k_edge - k_landing, k_steps, k_floor)
                              : 0.0F,
            k_sky};
  }
  if (z > k_front) {
    for (float const column : k_column_x) {
      if (std::abs(x - column) <= k_column_half &&
          std::abs(z - k_column_z) <= k_column_half) {
        return {};
      }
    }
    return {k_floor, k_porch_ceiling};
  }
  if (z < -k_landing && x <= k_door_half) {
    return {stair(k_edge + z, k_edge - k_landing, k_steps, k_floor),
            z < k_rear                 ? k_sky
            : z < k_rear + k_thickness ? k_lintel
                                       : k_ceiling};
  }
  if (z < k_rear) {
    return {k_floor, k_sky};
  }
  if (z <= k_rear + k_thickness || z >= k_front - k_thickness) {
    return x <= k_door_half ? Passage{k_floor, k_lintel} : Passage{};
  }
  if (x > k_hall_half ||
      (x >= k_aisle_half && z >= k_bench_rear && z <= k_bench_front)) {
    return {};
  }
  return {k_floor, k_ceiling};
}
} // namespace Senate

namespace Palace {
inline constexpr float k_floor = 1.10F;
inline constexpr float k_stair_half = 1.75F;
inline constexpr float k_front = 6.0F;
inline constexpr float k_landing = 3.80F;
inline constexpr int k_steps = 10;
inline constexpr float k_gate_half = 1.50F;
inline constexpr float k_hall_front = 2.40F;
inline constexpr float k_hall_half = 4.30F;
inline constexpr float k_hall_rear = -5.50F;
inline constexpr float k_dais_half = 1.35F;
inline constexpr float k_dais_front = -3.85F;
inline constexpr float k_column_x = 2.65F;
inline constexpr float k_column_half = 0.26F;
inline constexpr std::array<float, 3> k_column_z{-3.05F, -0.65F, 1.75F};
inline constexpr float k_ceiling = 5.10F;
inline constexpr float k_roof = 5.70F;

[[nodiscard]] inline auto passage(float x, float z) -> Passage {
  if (z > k_landing && x <= k_stair_half) {
    return {stair(k_front - z, k_front - k_landing, k_steps, k_floor), k_sky};
  }
  if (z > k_hall_front) {
    return x <= k_gate_half ? Passage{k_floor, k_ceiling} : Passage{};
  }
  if (x > k_hall_half || z < k_hall_rear || (x <= k_dais_half && z <= k_dais_front)) {
    return {};
  }
  for (float const column : k_column_z) {
    if (std::abs(x - k_column_x) <= k_column_half &&
        std::abs(z - column) <= k_column_half) {
      return {};
    }
  }
  return {k_floor, k_ceiling};
}
} // namespace Palace

namespace Pantheon {
inline constexpr float k_floor = 0.72F;
inline constexpr float k_front = 9.0F;
inline constexpr float k_landing = 7.80F;
inline constexpr int k_steps = 6;
inline constexpr float k_porch_half = 5.65F;
inline constexpr float k_porch_ceiling = 5.30F;
inline constexpr float k_facade = 5.10F;
inline constexpr float k_door_half = 1.18F;
inline constexpr float k_lintel = 4.70F;
inline constexpr float k_center_z = -1.80F;
inline constexpr float k_drum = 7.20F;
inline constexpr float k_clear = 5.65F;
inline constexpr float k_spring = 6.50F;
inline constexpr float k_vault = 5.82F;
inline constexpr float k_oculus = 1.12F;
inline constexpr float k_column_half = 0.32F;

// Eight columns across the front, then two rows of four flanking the nave.
struct Column {
  float x;
  float z;
};
inline constexpr std::array<Column, 8> k_columns{{
    {0.96F, 7.36F},
    {2.24F, 7.36F},
    {3.52F, 7.36F},
    {4.80F, 7.36F},
    {2.24F, 6.33F},
    {4.80F, 6.33F},
    {2.24F, 5.40F},
    {4.80F, 5.40F},
}};

[[nodiscard]] inline auto passage(float x, float z) -> Passage {
  if (z > k_landing) {
    return {x <= k_porch_half
                ? stair(k_front - z, k_front - k_landing, k_steps, k_floor)
                : 0.0F,
            k_sky};
  }
  if (z > k_facade && x <= k_porch_half) {
    for (auto const& column : k_columns) {
      if (std::abs(x - column.x) <= k_column_half &&
          std::abs(z - column.z) <= k_column_half) {
        return {};
      }
    }
    return {k_floor, k_porch_ceiling};
  }
  float const dz = z - k_center_z;
  float const radial = x * x + dz * dz;
  if (radial <= k_clear * k_clear) {
    return {k_floor,
            radial < k_oculus * k_oculus
                ? k_sky
                : k_spring + std::sqrt(k_clear * k_clear - radial)};
  }
  if (x <= k_door_half && z > k_center_z) {
    return {k_floor, k_lintel};
  }
  // The corners of the rectangular lot are open around the drum.
  if (radial > k_drum * k_drum && (x > k_porch_half || z < k_center_z)) {
    return {0.0F, k_sky};
  }
  return {};
}
// The portico has a pitched roof. Above the round cella the outer courses
// step down to the drum. The open eye is handled by passage() at every height.
[[nodiscard]] inline auto roof_at(float x, float z) -> float {
  if (z >= k_facade) {
    return (6.25F + 1.55F * std::max(0.0F, 1.0F - std::abs(x) / k_porch_half)) *
           k_vertical;
  }
  float const radius = std::hypot(x, z - k_center_z);
  float const slope = std::clamp((radius - k_oculus) / (5.30F - k_oculus), 0.0F, 1.0F);
  float const steps = std::clamp((radius - 5.30F) / (k_drum - 5.30F), 0.0F, 1.0F);
  return (12.80F - 2.70F * slope - 1.50F * steps) * k_vertical;
}
} // namespace Pantheon

namespace Arch {
inline constexpr float k_half_opening = 2.45F;
inline constexpr float k_spring = 4.35F;

[[nodiscard]] inline auto passage(float x) -> Passage {
  if (x > k_half_opening) {
    return {};
  }
  return {0.0F, k_spring + std::sqrt(k_half_opening * k_half_opening - x * x)};
}
} // namespace Arch

// The ground plans are symmetric about the approach from +Z.
[[nodiscard]] inline auto passage_at(Hall hall, float x, float z) -> Passage {
  Passage opening;
  if (hall == Hall::Senate) {
    opening = Senate::passage(std::abs(x), z);
  } else if (hall == Hall::Palace) {
    opening = Palace::passage(std::abs(x), z);
  } else if (hall == Hall::Pantheon) {
    opening = Pantheon::passage(std::abs(x), z);
  } else if (hall == Hall::Arch) {
    opening = Arch::passage(std::abs(x));
  }
  return {opening.floor * k_vertical, opening.ceiling * k_vertical};
}

} // namespace Game::Units::LandmarkWalk
