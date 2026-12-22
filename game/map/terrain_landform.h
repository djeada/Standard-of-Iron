#pragma once

#include <cstdint>

#include "hill_shape.h"

namespace Game::Map::Landform {

struct HillConfig {
  float outer_radius_x = 8.0F;
  float outer_radius_z = 8.0F;
  float crown_radius_x = 5.0F;
  float crown_radius_z = 5.0F;
  float height = 2.0F;
  float phase = 0.0F;
  std::uint32_t seed = 1337U;
  bool rounded_crown = true;
  HillShapeGeometry shape;
};

// Where a point sits on a hill: 1 is the foot of the slope and the rim of the
// crown, less is further in. The domain is the position in hill widths; uphill
// points at the crown and has no set length.
struct HillDistances {
  float outer = 2.0F;
  float crown = 2.0F;
  HillShapePoint domain;
  HillShapePoint uphill;
};

[[nodiscard]] auto hill_distances(HillShapePoint local,
                                  const HillConfig& config) -> HillDistances;

// Fraction of the hill's height reached at a point inside its foot.
[[nodiscard]] auto hill_elevation(HillShapePoint local,
                                  const HillDistances& distances,
                                  const HillConfig& config) -> float;

struct MountainConfig {
  float ridge_radius = 18.0F;
  float slope_radius = 6.0F;
  float height_cells = 8.0F;
  float phase = 0.0F;
  std::uint32_t seed = 1337U;
};

// Fraction of the summit height; zero outside the footprint.
[[nodiscard]] auto sample_mountain(HillShapePoint local,
                                   const MountainConfig& config) -> float;

} // namespace Game::Map::Landform
