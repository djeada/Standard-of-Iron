#pragma once

#include "render/geom/props/prop_mesh_data.h"

namespace Render::GL::BackendPipelines {

[[nodiscard]] auto build_tent_mesh() -> PropMeshData;

} // namespace Render::GL::BackendPipelines
