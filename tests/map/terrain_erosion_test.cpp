#include <algorithm>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <vector>

#include "game/map/terrain.h"
#include "game/map/terrain_erosion.h"

namespace {

using Game::Map::TerrainFeature;
using Game::Map::TerrainHeightMap;
using Game::Map::TerrainType;
namespace Erosion = Game::Map::Erosion;

constexpr Erosion::GullyPattern k_pattern{.widest_cells = 14.0F, .seed = 77U};

auto relief_on_east_slope(float x, float z) -> float {
  return Erosion::gully_relief(
      {.x = x, .z = z, .gradient_x = 1.0F, .gradient_z = 0.0F, .prominence = 0.0F},
      k_pattern);
}

auto roughness(float step_x, float step_z) -> float {
  float total = 0.0F;
  for (int row = 0; row < 40; ++row) {
    for (int column = 0; column < 40; ++column) {
      const auto x = static_cast<float>(column);
      const auto z = static_cast<float>(row);
      total += std::abs(relief_on_east_slope(x + step_x, z + step_z) -
                        relief_on_east_slope(x, z));
    }
  }
  return total;
}

auto mountain_map(int size) -> TerrainHeightMap {
  TerrainFeature mountain{};
  mountain.type = TerrainType::Mountain;
  mountain.width = 90.0F;
  mountain.depth = 60.0F;
  mountain.height = 14.0F;
  TerrainHeightMap map(size, size, 1.0F);
  map.build_from_features({mountain});
  return map;
}

TEST(TerrainErosionTest, GulliesRunDownTheSlope) {
  EXPECT_GT(roughness(0.0F, 1.0F), roughness(1.0F, 0.0F) * 1.3F)
      << "crossing the slope should cross ribs that walking down it follows";
}

TEST(TerrainErosionTest, ReliefStaysInRangeAndLeavesLevelGroundAlone) {
  for (int i = 0; i < 400; ++i) {
    const float relief = relief_on_east_slope(static_cast<float>(i) * 0.37F,
                                              static_cast<float>(i) * 0.9F);
    EXPECT_GE(relief, -1.0F);
    EXPECT_LE(relief, 1.0F);
  }
  EXPECT_FLOAT_EQ(Erosion::gully_relief({.x = 3.0F,
                                         .z = 5.0F,
                                         .gradient_x = 0.0F,
                                         .gradient_z = 0.0F,
                                         .prominence = 0.4F},
                                        k_pattern),
                  0.4F);
}

TEST(TerrainErosionTest, SettlingNeverMovesProtectedCells) {
  constexpr int k_size = 16;
  std::vector<float> heights(k_size * k_size);
  for (int i = 0; i < k_size * k_size; ++i) {
    heights[i] = static_cast<float>(i % k_size) * 2.0F;
  }
  const std::vector<float> before = heights;
  const std::vector<float> strength(heights.size(), 1.0F);
  std::vector<std::uint8_t> protected_cells(heights.size(), 0);
  std::fill_n(protected_cells.begin(), heights.size() / 2, std::uint8_t{1});

  Erosion::settle({.heights = heights,
                   .strength = strength,
                   .protected_cells = protected_cells,
                   .width = k_size,
                   .height = k_size,
                   .tile_size = 1.0F});

  EXPECT_TRUE(std::equal(
      heights.begin(), heights.begin() + k_size * k_size / 2, before.begin()));
  EXPECT_NE(heights, before);
}

TEST(TerrainErosionTest, MountainsAreCarvedTheSameWayEveryTime) {
  EXPECT_EQ(mountain_map(128).get_height_data(), mountain_map(128).get_height_data());
}

TEST(TerrainErosionTest, AMountainOnlyBlocksWhereItHasVisiblyRisen) {
  const TerrainHeightMap map = mountain_map(128);
  int blocked = 0;
  for (int z = 0; z < map.get_height(); ++z) {
    for (int x = 0; x < map.get_width(); ++x) {
      if (map.getTerrainType(x, z) != TerrainType::Mountain) {
        continue;
      }
      ++blocked;
      EXPECT_GE(map.get_height_at_grid(x, z), 0.05F)
          << "an invisible wall at " << x << ", " << z;
    }
  }
  EXPECT_GT(blocked, 2000);
}

} // namespace
