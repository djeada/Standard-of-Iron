#pragma once

#include <QVector3D>

#include <cstdint>

#include "render/geom/sculpt/mesh.h"

namespace Render::GL::Sculpt {

struct Ivy {
  QVector3D centre;
  float reach{0.30F};
  int leaves{120};
  float leaf{0.080F};
  std::uint32_t seed{1U};
  // No leaf reaches further out than this.
  float limit_x{10.0F};
  float limit_z{10.0F};
};

// Hangs single leaves on the surface of `wall`, thickest at the centre of the
// plant and ragged at its edge.
void append_ivy(Mesh& mesh, const Field& wall, const Ivy& ivy);

} // namespace Render::GL::Sculpt
