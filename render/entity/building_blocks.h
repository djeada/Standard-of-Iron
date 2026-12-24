#pragma once

#include <QVector3D>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Render::GL {

class Mesh;

// A box in a building: its middle, the directions of its own axes and half of what it
// measures along them.
struct BuildingBlock {
  QVector3D center;
  std::array<QVector3D, 3> axes;
  QVector3D half;
};

// Some of the twelve edges of a box, one bit each.
using BlockEdges = std::uint16_t;

// The edge along axis k, where the sides facing up or down the next two axes meet.
[[nodiscard]] constexpr auto block_edge(int k, bool up_u, bool up_v) -> BlockEdges {
  return static_cast<BlockEdges>(1U << ((k * 4) + (up_u ? 1 : 0) + (up_v ? 2 : 0)));
}

// Some of its six sides: two bits for each axis, the lower one for the side that faces
// down it.
using BlockSides = std::uint8_t;

[[nodiscard]] constexpr auto block_side(int axis, bool up) -> BlockSides {
  return static_cast<BlockSides>(1U << ((axis * 2) + (up ? 1 : 0)));
}

// Where a block touches others: the sides that lie against one, and the edges beside
// which one goes on.
struct BlockJoints {
  BlockEdges edges{0U};
  BlockSides sides{0U};

  auto operator==(const BlockJoints&) const -> bool = default;
};

// A wall is laid from many blocks, and nobody is to see where one ends and the next
// begins.
[[nodiscard]] auto
joints_of(std::span<const BuildingBlock> blocks) -> std::vector<BlockJoints>;

// Lets a block reach into those it touches by a hair, or the background would shine
// through between them.
void reach_into_neighbours(BuildingBlock& block, BlockSides joined);

// Where the next piece of the same wall or arcade begins: this far from the middle
// along x (0) or z (2).
struct BuildingContinuation {
  int axis{0};
  float at{0.0F};
};

// Lets what ends at a wall's or an arcade's next piece go on beneath that, far enough
// to hide its worn end there. All of it goes on by the same length, end walls too, so
// where no piece follows the end looks as it was built.
void run_on(BuildingBlock& block, std::span<const BuildingContinuation> pieces);

// The box that reaches from -1 to 1, for a block of this size and material. Its edges
// are worn off, all but the joined ones, where that would leave a groove in the wall.
[[nodiscard]] auto
building_block_mesh(const QVector3D& half, int material, BlockEdges joined) -> Mesh*;

} // namespace Render::GL
