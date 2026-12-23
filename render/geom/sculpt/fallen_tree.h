#pragma once

#include "render/geom/sculpt/mesh.h"

namespace Render::GL::Sculpt {

// An old tree the wind put down: roots torn out at -x, a trunk that is losing
// its bark, and a forked top snapped off at +x. It lies along x.
[[nodiscard]] auto build_fallen_tree() -> Mesh;

} // namespace Render::GL::Sculpt
