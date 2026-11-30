#pragma once

#include <limits>

namespace Game::Map {
class TerrainHeightMap;
class TerrainService;
} // namespace Game::Map

namespace Game::Systems {

// The ground a company standing on a hilltop may spread over: nothing lower than
// its own footing. Walkability alone also admits the ramps and the field below
// the hill. Inactive anywhere else, where it admits every point.
struct HillFooting {
  const Game::Map::TerrainHeightMap* heights{nullptr};
  float floor{-std::numeric_limits<float>::infinity()};

  [[nodiscard]] auto active() const -> bool { return heights != nullptr; }
  [[nodiscard]] auto holds(float world_x, float world_z) const -> bool;
};

// The footing of a company whose centre is at (world_x, world_z). Active only on
// the crown, or at the head of a ramp with no higher ground close by: a company
// part way up a ramp is left to file along it.
[[nodiscard]] auto hill_footing_at(const Game::Map::TerrainService& terrain,
                                   float world_x,
                                   float world_z) -> HillFooting;

} // namespace Game::Systems
