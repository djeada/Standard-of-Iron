#pragma once

#include <QMatrix4x4>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "render/geom/detail_levels.h"

namespace Render::GL {

// How the corners of a model that moves hang on its bones.
struct MovingCorners {
  // The word with the numbers of four bones, and the first of the four with how
  // strongly each of them pulls. Together that is one.
  std::size_t bones{0};
  std::size_t weights{0};
  // The first of the two words that say which spot of a pattern is there.
  std::size_t tex_coord{0};
  // The model in a few poses that differ as much as possible: `bone_count` matrices for
  // the first, then those for the next. What is left out must not be missed in any.
  std::span<const QMatrix4x4> poses{};
  std::size_t bone_count{0};
};

// How the corners of a model lie in memory: rows of 32-bit words, three of which are
// the position and three the normal. A normal of any length will do.
struct CornerFormat {
  std::size_t words{0};
  std::size_t position{0};
  std::size_t normal{3};
  // The words two corners must share to belong to the same thing: colour, material.
  std::span<const std::size_t> kind{};
  // Every triangle may be turned to face the way its normals point, so that the backs
  // of closed shapes can be left out. Not for models lit from behind.
  bool may_turn{false};
  // Set for people and animals, whose joints bend and whose skin is round.
  const MovingCorners* moving{nullptr};
};

// Appends coarser versions of a model to its corners and indices, and says where all
// its versions are, the finest one first.
//
// A coarser version is the same model with what is too small to see left out. Flat
// faces stay in their planes and every corner keeps the normal, colour and texture of
// the side it is on, so that nothing changes its shade. Parts too small to be told
// apart are thinned out: fewer of them, each larger, cover the same area, so that a
// tree keeps its crown and a basket its fruit.
[[nodiscard]] auto
add_coarser_versions(const CornerFormat& format,
                     std::vector<std::uint32_t>& corners,
                     std::vector<std::uint32_t>& indices) -> DetailLevels;

} // namespace Render::GL
