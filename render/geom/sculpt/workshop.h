#pragma once

#include "render/geom/props/sculpted_props.h"
#include "render/geom/sculpt/mesh.h"

namespace Render::GL::Sculpt {

// Makes a prop from scratch, standing on y = 0. Takes a few tenths of a second,
// so this belongs in the build and in tests, never in the game.
[[nodiscard]] auto sculpt(SculptedProp prop) -> Mesh;

} // namespace Render::GL::Sculpt
