#pragma once

#include <functional>
#include <span>
#include <vector>

#include "util/planar_math.h"
#include "util/turned_box.h"

namespace Game::Systems {

// A piece of a wall, or a gate in it, as it stands in its line.
struct WallLinePiece {
  int owner_id{0};
  PlanarPoint middle;
  // Square to the line, or into the corner where it turns. Nothing where lines cross.
  PlanarPoint across;
  // So far it goes along the line from its middle.
  float reach{0.0F};
};

// A wall keeps its town on the same hand from end to end: round its corners, through
// its gates and past the towers that stand in it. Says for every piece whether the town
// lies the way of its `across` (1) or behind it (-1). `way_to_town` leads from a piece
// to the middle of all that its owner built.
[[nodiscard]] auto
town_sides(std::span<const WallLinePiece> pieces,
           std::span<const TurnedBox> towers,
           const std::function<PlanarPoint(const WallLinePiece&)>& way_to_town)
    -> std::vector<float>;

} // namespace Game::Systems
