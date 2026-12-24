#pragma once

#include <QVector3D>

#include "game/map/scatter/scatter_world.h"
#include "game/systems/building_collision_registry.h"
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
  QVector3D out = position;
  for (const auto& building : request.world->buildings().buildings) {
    if (!building.wall_link) {
      auto const ground = Game::Systems::ground_of(building, building.grid_padding);
      out += Game::Systems::level(
          ground.way_out(Game::Systems::on_the_ground(out), radius));
    }
  }
  if (out != position) {
    out.setY(request.terrain.get_terrain_height(out.x(), out.z()));
  }
  return out;
}

} // namespace Render::Ground::Scatter
