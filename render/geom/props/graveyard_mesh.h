#pragma once

#include "render/geom/props/prop_mesh_builder.h"

namespace Render::GL::BackendPipelines {

struct GraveyardMeshData {
  PropMeshVerts vertices;
  PropMeshIndices indices;
};

// A plot of old burials: leaning stelae, a toppled slab, grave mounds with a
// kerb of fieldstone and a short broken column. Walkable, so fights spill
// between the stones.
[[nodiscard]] auto build_graves_mesh() -> GraveyardMeshData;

// A stone house for the dead: stepped plinth, pilastered walls, a pediment, a
// black doorway with its iron grille and two bronze bowls flanking the steps.
// The doorway faces +z.
[[nodiscard]] auto build_mausoleum_mesh() -> GraveyardMeshData;

// Where the two bowls stand in the mausoleum's model space, so their fire and
// light can be drawn on top of them.
inline constexpr float k_mausoleum_bowl_x = 0.78F;
inline constexpr float k_mausoleum_bowl_height = 0.62F;
inline constexpr float k_mausoleum_bowl_z = 0.98F;

} // namespace Render::GL::BackendPipelines
