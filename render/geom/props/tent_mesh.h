#pragma once

#include "render/geom/props/dead_tree_mesh.h"

namespace Render::GL::BackendPipelines {

[[nodiscard]] auto build_tent_mesh() -> PropMeshData;

} // namespace Render::GL::BackendPipelines
