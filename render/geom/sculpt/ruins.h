#pragma once

#include "render/geom/sculpt/mesh.h"

namespace Render::GL::Sculpt {

// What is left of a small temple: two columns under a broken pediment, a piece
// of the back wall, and the rest where it fell. The standing parts keep to
// Game::Map::k_ruin_solids, which a commander climbs and walks round.
[[nodiscard]] auto build_ruined_temple() -> Mesh;

} // namespace Render::GL::Sculpt
