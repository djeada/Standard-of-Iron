#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <vector>

#include "terrain.h"

namespace Game::Map {

auto TerrainHeightMap::isHillEntrance(int grid_x, int grid_z) const -> bool {
  if (!in_bounds(grid_x, grid_z)) {
    return false;
  }
  return m_hill_entrances[indexAt(grid_x, grid_z)];
}

auto TerrainHeightMap::hill_navigation() const -> HillNavigation {
  HillNavigation navigation;
  navigation.walkable.assign(m_hill_walkable.begin(), m_hill_walkable.end());
  navigation.entrances.assign(m_hill_entrances.begin(), m_hill_entrances.end());
  navigation.entrance_centerlines = m_hill_entrance_centerlines;
  return navigation;
}

} // namespace Game::Map
