#pragma once

#include <QVector2D>
#include <QVector3D>

#include <cstdint>
#include <vector>

namespace Render::GL {

class Mesh;

// The section of a shape that keeps it all along one axis: a flight of steps, a
// moulding, an arcade, a hanging cloth. Its points may go round either way, but no two
// of its edges may cross.
using BuildingOutline = std::vector<QVector2D>;

// The box from -1 to 1 filled by an outline that reaches from -1 to 1, drawn out along
// x (0), y (1) or z (2). Its first coordinate runs along x, or along z if it is drawn
// out along x; the second runs up, or along z if it is drawn out along y. `half` is
// what the finished shape measures: arcs are told from corners by it, and the edges at
// both ends are worn off by up to `bevel`. With a `mitre` of 1 or -1 both ends are cut
// at 45 degrees, so that only the side at its larger or smaller first coordinate runs
// the full length: four such mouldings close round a building without a seam.
[[nodiscard]] auto building_extrusion_mesh(const BuildingOutline& outline,
                                           int axis,
                                           const QVector3D& half,
                                           float bevel,
                                           float mitre = 0.0F) -> Mesh*;

// Where the outline's own coordinates lie in space.
struct ExtrusionAxes {
  int across{0};
  int up{1};
  int along{2};
};

[[nodiscard]] constexpr auto extrusion_axes(int axis) noexcept -> ExtrusionAxes {
  if (axis == 0) {
    return {.across = 2, .up = 1, .along = 0};
  }
  if (axis == 1) {
    return {.across = 0, .up = 2, .along = 1};
  }
  return {.across = 0, .up = 1, .along = 2};
}

} // namespace Render::GL
