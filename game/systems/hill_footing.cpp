#include "hill_footing.h"

#include <array>
#include <cmath>
#include <utility>

#include "../map/terrain.h"
#include "../map/terrain_service.h"
#include "navigation/nav_grid.h"

namespace Game::Systems {
namespace {

constexpr float k_top_drop = 0.45F;
constexpr float k_top_rise = 1.4F;
constexpr std::array<float, 2> k_rise_reach{1.5F, 3.0F};
constexpr std::array<std::pair<float, float>, 8> k_compass{{{1.0F, 0.0F},
                                                            {0.7071F, 0.7071F},
                                                            {0.0F, 1.0F},
                                                            {-0.7071F, 0.7071F},
                                                            {-1.0F, 0.0F},
                                                            {-0.7071F, -0.7071F},
                                                            {0.0F, -1.0F},
                                                            {0.7071F, -0.7071F}}};

auto still_climbing(const Game::Map::TerrainHeightMap& heights,
                    float world_x,
                    float world_z,
                    float stance) -> bool {
  for (float const reach : k_rise_reach) {
    for (auto const& [dx, dz] : k_compass) {
      if (heights.get_height_at(world_x + dx * reach, world_z + dz * reach) >
          stance + k_top_rise) {
        return true;
      }
    }
  }
  return false;
}

} // namespace

auto HillFooting::holds(float world_x, float world_z) const -> bool {
  return heights == nullptr || heights->get_height_at(world_x, world_z) >= floor;
}

auto hill_footing_at(const Game::Map::TerrainService& terrain,
                     float world_x,
                     float world_z) -> HillFooting {
  auto const* heights = terrain.get_height_map();
  if (!terrain.is_initialized() || heights == nullptr) {
    return {};
  }
  auto const cell = NavGrid::world_to_grid(world_x, world_z);
  if (terrain.get_terrain_type(cell.x, cell.y) != Game::Map::TerrainType::Hill ||
      !terrain.is_walkable(cell.x, cell.y)) {
    return {};
  }
  float const stance = heights->get_height_at(world_x, world_z);
  if (terrain.is_hill_entrance(cell.x, cell.y) &&
      still_climbing(*heights, world_x, world_z, stance)) {
    return {};
  }
  return {.heights = heights, .floor = stance - k_top_drop};
}

} // namespace Game::Systems
