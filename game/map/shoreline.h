#pragma once

#include <span>
#include <vector>

#include "bridge_geometry.h"
#include "terrain_features.h"

namespace Game::Map {

class TerrainHeightMap;
struct MapDefinition;

// The water of a map and what spans it.
struct Waters {
  std::span<const RiverSegment> rivers;
  std::span<const Lake> lakes;
  std::span<const Bridge> bridges;
  float tile_size{1.0F};
};
[[nodiscard]] auto waters_of(const TerrainHeightMap& map) -> Waters;
[[nodiscard]] auto waters_of(const MapDefinition& map) -> Waters;

// The rivers of it that come within `radius` of a place, for whoever asks about the
// water there many times over. The rest is dry land to all who stay that close.
[[nodiscard]] auto rivers_near(const Waters& waters,
                               float world_x,
                               float world_z,
                               float radius) -> std::vector<RiverSegment>;

// The edge of the water as the player sees it, where navigation closes whole
// cells well back from the bank.

// How many metres past that edge a point lies; negative on dry land.
[[nodiscard]] auto
water_reach(const Waters& waters, float world_x, float world_z) -> float;

// How far a point lies from the nearest bridge, its rails included, and nothing on it.
[[nodiscard]] auto
off_bridge(const Waters& waters, float world_x, float world_z) -> float;

// How far a point lies in open water for someone who wades `shallows` metres in
// from the bank. Over a bridge or at a ford it is not open: from there it counts
// from the rail or the edge of the crossing.
[[nodiscard]] auto open_water_depth(const TerrainHeightMap& map,
                                    float world_x,
                                    float world_z,
                                    float shallows) -> float;

} // namespace Game::Map
