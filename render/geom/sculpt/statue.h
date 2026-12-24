#pragma once

#include "render/geom/sculpt/figures.h"
#include "render/geom/sculpt/mesh.h"

namespace Render::GL::Sculpt {

// Sets a figure on its plinth. The monument stands on y = 0 and faces +x.
[[nodiscard]] auto build_statue(const Figure& figure) -> Mesh;

} // namespace Render::GL::Sculpt
