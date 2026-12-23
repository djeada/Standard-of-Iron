#pragma once

#include <QMatrix4x4>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "render/geom/detail_levels.h"
#include "render/geom/rigged_mesh.h"

namespace Render::GL {

// One of the models somebody is drawn from close up: the body, or what it wears.
struct FigurePart {
  std::span<const RiggedVertex> vertices;
  std::span<const std::uint32_t> indices;
};

struct FarFigure {
  std::vector<RiggedVertex> vertices;
  std::vector<std::uint32_t> indices;
  // Not even the finest of them is exact. Closer than its error allows, the parts have
  // to be drawn one by one.
  DetailLevels levels;
};

// All of somebody as a single model for when they are far away. It leaves out what is
// covered from every side, such as the body under the armour, and parts too small to
// fill a pixel. The rest gives up its hard edges, which nobody can tell at that size.
//
// `poses` are a few that differ as much as possible: `bone_count` matrices for the
// first, then those for the next. Something is covered only if it is in all of them.
[[nodiscard]] auto make_far_figure(std::span<const FigurePart> parts,
                                   std::span<const QMatrix4x4> poses,
                                   std::size_t bone_count) -> FarFigure;

} // namespace Render::GL
