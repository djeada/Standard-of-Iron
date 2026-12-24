#pragma once

#include "render/geom/props/prop_mesh_data.h"

namespace Render::GL::BackendPipelines {

inline constexpr float k_cursed_gold_vein_rock_crown = 0.46F;

[[nodiscard]] auto build_cursed_gold_vein_mesh() -> PropMeshData;

} // namespace Render::GL::BackendPipelines
