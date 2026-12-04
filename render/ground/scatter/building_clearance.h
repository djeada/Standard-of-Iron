#pragma once

#include <QVector3D>

#include <algorithm>
#include <cmath>

#include "game/map/scatter/scatter_world.h"
#include "game/systems/building_collision_registry.h"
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
    if (building.wall_link) {
      continue;
    }
    float half_x = (building.width * 0.5F) + building.grid_padding;
    float half_z = (building.depth * 0.5F) + building.grid_padding;
    float centre_x = building.center_x;
    float centre_z = building.center_z;
    if (building.body_width > 0.0F && building.body_depth > 0.0F) {
      float const min_x = std::min(centre_x - half_x,
                                   building.body_center_x - building.body_width * 0.5F);
      float const max_x = std::max(centre_x + half_x,
                                   building.body_center_x + building.body_width * 0.5F);
      float const min_z = std::min(centre_z - half_z,
                                   building.body_center_z - building.body_depth * 0.5F);
      float const max_z = std::max(centre_z + half_z,
                                   building.body_center_z + building.body_depth * 0.5F);
      centre_x = (min_x + max_x) * 0.5F;
      centre_z = (min_z + max_z) * 0.5F;
      half_x = (max_x - min_x) * 0.5F;
      half_z = (max_z - min_z) * 0.5F;
    }
    float const dx = out.x() - centre_x;
    float const dz = out.z() - centre_z;
    float const reach_x = half_x + radius - std::abs(dx);
    float const reach_z = half_z + radius - std::abs(dz);
    if (reach_x <= 0.0F || reach_z <= 0.0F) {
      continue;
    }
    if (reach_x <= reach_z) {
      out.setX(centre_x + (dx < 0.0F ? -1.0F : 1.0F) * (half_x + radius));
    } else {
      out.setZ(centre_z + (dz < 0.0F ? -1.0F : 1.0F) * (half_z + radius));
    }
  }
  if (out != position) {
    out.setY(request.terrain.get_terrain_height(out.x(), out.z()));
  }
  return out;
}

} // namespace Render::Ground::Scatter
