#pragma once

#include <cstdint>
#include <vector>

namespace Game::Map::Erosion {

struct GullySlope {
  float x;
  float z;
  // Uphill gradient, rise over run. Water runs the other way.
  float gradient_x;
  float gradient_z;
  // How high the point sits in its landform: -1 on the valley floor, 1 at the peak.
  float prominence;
};

struct GullyPattern {
  float widest_cells;
  std::uint32_t seed;
};

// Branching ridges and gullies, -1 to 1, that run down the slope at a point.
//
// Rainwater carves a hillside without being simulated: every octave draws
// stripes down the current slope and then tilts that slope by the stripe's own
// sides, so finer gullies branch off coarser ones. Each octave fades out on the
// crests and creases already drawn, which keeps them crisp. Written for this
// project after the technique Rune Skovbo Johansen describes in "Fast and
// Gorgeous Erosion Filter" (blog.runevision.com, 2026).
[[nodiscard]] auto gully_relief(const GullySlope& slope,
                                const GullyPattern& pattern) -> float;

struct SettleField {
  std::vector<float>& heights;
  const std::vector<float>& strength;
  const std::vector<std::uint8_t>& protected_cells;
  int width;
  int height;
  float tile_size;
};

// Cuts shallow channels where water gathers, then lets over-steep ground slump.
// Protected cells keep their height.
void settle(const SettleField& field);

} // namespace Game::Map::Erosion
