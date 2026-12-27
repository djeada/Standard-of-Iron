#pragma once

#include <QVector3D>

#include <array>
#include <vector>

namespace Render::GL {

class Mesh;

// Woven cloth hung up by its edges. The back edge is pegged to a wall, a rail or a
// ridge pole; the front edge is tied to poles, sinks between them and hangs over by
// `fall`. It lies in the building's own units.
struct BuildingSheet {
  QVector3D back_from;
  QVector3D back_to;
  QVector3D front_from;
  QVector3D front_to;
  // How far its middle sinks, and its front edge between two poles.
  float sag{0.07F};
  float droop{0.05F};
  float fall{0.07F};
  // Folds run from the back to the front, and grow deeper towards the free edge.
  float ripple{0.010F};
  int folds{4};
  int ties{2};
  int seed{0};
  // Dyed through, with undyed bands; or undyed wool with bands in the dye.
  bool dyed{false};
};

// The sheet drawn around `middle`, which becomes its origin.
[[nodiscard]] auto building_sheet_mesh(const BuildingSheet& sheet,
                                       const QVector3D& middle,
                                       bool distant) -> Mesh*;

struct SheetBounds {
  QVector3D middle;
  QVector3D half;
};
[[nodiscard]] auto building_sheet_bounds(const BuildingSheet& sheet) -> SheetBounds;

// Where the poles meet the front edge.
[[nodiscard]] auto
building_sheet_ties(const BuildingSheet& sheet) -> std::vector<QVector3D>;

// A peeled branch, thinner at its top and never quite straight.
[[nodiscard]] auto rough_pole_mesh() -> Mesh*;
// A few turns of rope.
[[nodiscard]] auto lashing_mesh() -> Mesh*;

} // namespace Render::GL
