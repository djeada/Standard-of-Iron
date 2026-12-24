#pragma once

#include <QMatrix4x4>

#include <span>
#include <vector>

#include "render/geom/rigged_mesh.h"

namespace Render::GL {

// The vertices where a pose moves them, worked out on the processor. The game leaves
// this to the graphics card; tools and tests that have none use this.
[[nodiscard]] auto
posed_vertices(std::span<const RiggedVertex> source_vertices,
               std::span<const QMatrix4x4> frame_palette) -> std::vector<RiggedVertex>;

} // namespace Render::GL
