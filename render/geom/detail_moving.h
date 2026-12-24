#pragma once

#include <cstdint>
#include <vector>

#include "render/geom/detail_corners.h"

namespace Render::GL {

// Fewer triangles for the skin of something that moves. In none of its poses does any
// of it move by more than `error`, and neither does the pattern on it. The light on it
// changes by no more than a trace.
//
// Where several sides meet in an edge, the edge moves as one, and every side keeps the
// way it faces. `corners` is given those that takes.
[[nodiscard]] auto simplify_moving(ModelCorners& corners,
                                   const std::vector<std::uint32_t>& triangles,
                                   float error) -> std::vector<std::uint32_t>;

} // namespace Render::GL
