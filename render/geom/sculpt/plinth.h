#pragma once

#include <QVector3D>

#include "render/geom/sculpt/mesh.h"

// The dressed block a statue stands on.
namespace Render::GL::Sculpt {

struct Plinth {
  // Half sizes of the plain shaft between the mouldings.
  float half_x{0.315F};
  float half_z{0.315F};
  float shaft{0.40F};
  // Only the two bottom steps are left, cracked and missing a corner.
  bool ruined{false};
  // What burns in the votive lamps.
  Material lamps{Material::Flame};
};

// How high the figure's feet stand above the ground.
[[nodiscard]] auto plinth_height(const Plinth& plinth) -> float;

[[nodiscard]] auto plinth_field(const Plinth& plinth, const QVector3D& p) -> float;

void append_plinth(Mesh& mesh, const Plinth& plinth, const Field& everything);

// Oil lamps on the front corners of the bottom step.
void append_votive_lamps(Mesh& mesh, const Plinth& plinth, const Field& everything);

} // namespace Render::GL::Sculpt
