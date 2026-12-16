#pragma once

namespace Game::Map {

class TerrainHeightMap;

// The edge of the water as the player sees it, where navigation closes whole
// cells well back from the bank.

// How many metres past that edge a point lies; negative on dry land.
[[nodiscard]] auto
water_reach(const TerrainHeightMap& map, float world_x, float world_z) -> float;

// How far a point lies in open water for someone who wades `shallows` metres in
// from the bank. Over a bridge or at a ford it is not open: from there it counts
// from the rail or the edge of the crossing.
[[nodiscard]] auto open_water_depth(const TerrainHeightMap& map,
                                    float world_x,
                                    float world_z,
                                    float shallows) -> float;

} // namespace Game::Map
