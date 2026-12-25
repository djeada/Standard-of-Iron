#pragma once

#include <QVector3D>

#include "game/map/scatter/scatter_world.h"
#include "game/util/planar_vector.h"
#include "render/ground/scatter/scatter_request.h"

namespace Render::Ground::Scatter {

// Camp dressing a map authored beside a building (a supply cart, a tent, a
// weapon rack) is drawn clear of that building: a prop whose ground circle
// reaches into a footprint or its drawn body is slid straight out through the
// nearer side. The map keeps the authored spot; only the drawing moves.
[[nodiscard]] inline auto clear_of_buildings(const ScatterRequest& request,
                                             const QVector3D& position,
                                             float radius) -> QVector3D {
  if (request.world == nullptr) {
    return position;
  }
  auto const at = Game::Systems::on_the_ground(position);
  auto const out = request.world->buildings().clear_prop(at, radius);
  if (out == at) {
    return position;
  }
  return {out.x, request.terrain.get_terrain_height(out.x, out.z), out.z};
}

} // namespace Render::Ground::Scatter
