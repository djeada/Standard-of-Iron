#pragma once

#include "render/geom/sculpt/mesh.h"

namespace Render::GL::Sculpt {

// A plot of old burials inside a broken kerb: carved stones that lean, a
// soldier's grave marked with his own arms, and one that did not stay shut. The
// stones look towards +z, over their mounds.
[[nodiscard]] auto build_graves() -> Mesh;

// A stone house for the dead: porch, tiled gable and two bronze doors, of which
// one is ajar. The doorway faces +z.
[[nodiscard]] auto build_mausoleum() -> Mesh;

} // namespace Render::GL::Sculpt
