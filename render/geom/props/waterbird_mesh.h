#pragma once

#include <QVector3D>

#include <vector>

#include "render/geom/mesh.h"

namespace Render::GL {

enum class Waterbird {
  Goose,
  Gull
};
enum class BirdJoint {
  Body,
  Head,
  Bill,
  LeftWing,
  RightWing,
  LeftFoot,
  RightFoot,
  Count
};

// Each surface is rigid in the local space of its joint. A single colour per
// surface lets the normal instanced mesh path draw a whole flock.
struct BirdSurface {
  BirdJoint joint;
  QVector3D colour;
  std::vector<Vertex> vertices;
  std::vector<unsigned> indices;
};

[[nodiscard]] auto build_waterbird_mesh(Waterbird species,
                                        bool distant) -> std::vector<BirdSurface>;

} // namespace Render::GL
