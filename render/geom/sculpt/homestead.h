#pragma once

#include "render/geom/sculpt/mesh.h"

namespace Render::GL::Sculpt {

// A farmhouse nobody came back to: rubble walls that sink from the one gable
// still under tiles, bare rafters, and the rest of the roof on the floor. The
// doorway looks towards -z.
[[nodiscard]] auto build_abandoned_home() -> Mesh;

} // namespace Render::GL::Sculpt
