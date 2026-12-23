#include "render/geom/sculpt/statue.h"

#include <algorithm>
#include <cstddef>

#include "render/geom/sculpt/plinth.h"

namespace Render::GL::Sculpt {

auto build_statue(const Figure& figure) -> Mesh {
  Plinth const& plinth = figure.plinth;
  float const size = figure.size;
  QVector3D const lift(0.0F, plinth_height(plinth), 0.0F);

  Field const solid = all_of(figure.carvings);
  Field const whole = [&](const QVector3D& p) {
    return std::min({plinth_field(plinth, p), solid((p - lift) / size) * size, p.y()});
  };
  Mesh mesh;
  append_plinth(mesh, plinth, whole);

  std::size_t const first = mesh.vertices.size();
  Field const from_feet = [&](const QVector3D& p) {
    return std::min(solid(p), plinth_field(plinth, (p * size) + lift) / size);
  };
  carve_all(mesh, figure.carvings, from_feet);
  if (figure.fittings) {
    figure.fittings(mesh, from_feet);
  }
  for (std::size_t i = first; i < mesh.vertices.size(); ++i) {
    mesh.vertices[i].first = (mesh.vertices[i].first * size) + lift;
  }
  if (!plinth.ruined) {
    append_votive_lamps(mesh, plinth, whole);
  }
  return mesh;
}

} // namespace Render::GL::Sculpt
