#pragma once

#include <memory>

namespace Game::Map {
class TerrainHeightMap;
class TerrainService;
class WorldPropClearanceIndex;
} // namespace Game::Map

namespace Game::Systems {

// The room for a man between the things that are drawn: houses, the rails of bridges
// and every solid prop, each as its turned box. Without a terrain there are only
// houses.
class StandingRoom {
public:
  explicit StandingRoom(const Game::Map::TerrainService* terrain);

  [[nodiscard]] static auto
  depth_in_houses(float x, float z, float radius) -> float;

  // How deep a body of `radius` would stand in one of them.
  [[nodiscard]] auto depth(float x, float z, float radius) const -> float;

  // Whether a man finds a place to stand anywhere in the square about (x, z), and no
  // rail cuts it in two.
  [[nodiscard]] auto for_one_man(float x, float z, float half_side) const -> bool;

private:
  const Game::Map::TerrainHeightMap* m_ground{nullptr};
  std::shared_ptr<const Game::Map::WorldPropClearanceIndex> m_props;
};

} // namespace Game::Systems
