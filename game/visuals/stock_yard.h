#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "town_layout.h"

namespace Game::Visuals::Town::StockYardLot {

enum class StockLoad : std::uint8_t {
  Wood,
  Stone,
  Iron,
  Food
};
inline constexpr std::array k_stock_loads{
    StockLoad::Wood, StockLoad::Stone, StockLoad::Iron, StockLoad::Food};

// So many pieces of it lie there when the stores are full.
[[nodiscard]] constexpr auto stock_pieces(StockLoad load) -> int {
  switch (load) {
  case StockLoad::Wood:
  case StockLoad::Iron:
    return 9;
  case StockLoad::Stone:
    return 10;
  case StockLoad::Food:
    return 6;
  }
  return 0;
}

// The renderer and the collision field change on the same piece, even while
// a deposit is settling. A change of fill within a piece costs no rebuild.
using StockCounts = std::array<std::uint8_t, k_stock_loads.size()>;

[[nodiscard]] inline auto pieces_lying(StockLoad load, float fill) -> std::uint8_t {
  if (!(fill > 0.01F)) {
    return 0;
  }
  const int full = stock_pieces(load);
  const auto count = std::lround(std::min(fill, 1.0F) * static_cast<float>(full));
  return static_cast<std::uint8_t>(std::max(1L, count));
}

[[nodiscard]] inline auto counts_of(const auto& stores) -> StockCounts {
  return {pieces_lying(StockLoad::Wood, stores.wood_fill),
          pieces_lying(StockLoad::Stone, stores.stone_fill),
          pieces_lying(StockLoad::Iron, stores.iron_fill),
          pieces_lying(StockLoad::Food, stores.food_fill)};
}

inline constexpr float k_bay_x = (k_rear_x + k_wall_half + k_part_end) * 0.5F;
inline constexpr float k_bay_z =
    (k_part_z + k_part_half + k_side_z - k_wall_half) * 0.5F;

// Stock is laid in the turned frame of the yard. Keep the small irregularities
// reproducible with the same integer hash as the lots.
struct Piece {
  float x;
  float y;
  float z;
  float half_x;
  float half_y;
  float half_z;
  float yaw{0.0F};
};

constexpr auto variation(int seed) -> float {
  return lot_fraction(mix_lot(static_cast<std::uint32_t>(seed)));
}

inline constexpr auto k_logs = [] {
  std::array<Piece, stock_pieces(StockLoad::Wood)> logs{};
  int laid = 0;
  for (int row = 0; row < 3; ++row) {
    const int count = 4 - row;
    for (int i = 0; i < count; ++i, ++laid) {
      const float across = static_cast<float>(i) - static_cast<float>(count - 1) * 0.5F;
      const float radius = 0.105F * (0.91F + 0.12F * variation(laid + 3));
      logs.at(static_cast<std::size_t>(laid)) = {
          k_bay_x + across * 0.224F,
          k_floor + 0.105F + static_cast<float>(row) * 0.184F,
          k_center_z - k_bay_z + 0.07F * (variation(laid + 31) - 0.5F),
          radius, radius, 0.50F};
    }
  }
  return logs;
}();

inline constexpr auto k_stones = [] {
  std::array<Piece, stock_pieces(StockLoad::Stone)> stones{};
  int laid = 0;
  for (int row = 0; row < 4; ++row) {
    const int count = 4 - row;
    for (int i = 0; i < count; ++i, ++laid) {
      const float across = static_cast<float>(i) - static_cast<float>(count - 1) * 0.5F;
      stones.at(static_cast<std::size_t>(laid)) = {
          k_bay_x + 0.05F * (variation(laid + 7) - 0.5F),
          k_floor + 0.077F + static_cast<float>(row) * 0.158F,
          k_center_z + across * 0.262F,
          0.250F, 0.077F, 0.123F,
          5.0F * (variation(laid + 41) - 0.5F)};
    }
  }
  return stones;
}();

struct Vessel {
  float x;
  float base;
  float z;
  float radius;
  float height;
};

[[nodiscard]] constexpr auto ore_heap(int pieces) -> Vessel {
  const float share =
      static_cast<float>(pieces) / static_cast<float>(stock_pieces(StockLoad::Iron));
  return {k_bay_x, k_floor, k_center_z + k_bay_z,
          0.32F + 0.20F * share, 0.13F + 0.27F * share};
}

inline constexpr auto k_sacks = [] {
  constexpr auto sack = [](int i, float x, float y, float z) -> Vessel {
    return {k_open_x - 0.62F + x, k_floor + y * 0.35F, k_center_z - 1.42F + z,
            0.165F * (0.94F + 0.12F * variation(i + 71)),
            0.35F * (0.92F + 0.16F * variation(i + 83))};
  };
  return std::array{sack(0, -0.18F, 0.0F, -0.16F),
                    sack(1, 0.19F, 0.0F, -0.13F),
                    sack(2, 0.02F, 0.0F, 0.17F),
                    sack(3, -0.36F, 0.0F, 0.16F),
                    sack(4, 0.39F, 0.0F, 0.18F),
                    sack(5, 0.02F, 0.72F, -0.02F)};
}();
static_assert(k_sacks.size() == stock_pieces(StockLoad::Food));

inline constexpr std::array k_jars{
    Vessel{k_open_x - 0.50F, k_floor, k_center_z + 1.62F, 0.185F, 0.56F},
    Vessel{k_open_x - 0.92F, k_floor, k_center_z + 1.67F, 0.165F, 0.48F},
    Vessel{k_open_x - 0.40F, k_floor, k_center_z + 1.20F, 0.150F, 0.44F}};

} // namespace Game::Visuals::Town::StockYardLot
