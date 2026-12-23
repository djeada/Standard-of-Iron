#pragma once

#include "render/geom/props/prop_mesh_builder.h"

namespace Render::GL::BackendPipelines {

struct SettlementMesh {
  PropMeshVerts vertices;
  PropMeshIndices indices;
};

[[nodiscard]] auto build_supply_cart_mesh() -> SettlementMesh;
[[nodiscard]] auto build_ruins_mesh() -> SettlementMesh;
[[nodiscard]] auto build_statue_mesh() -> SettlementMesh;

} // namespace Render::GL::BackendPipelines
