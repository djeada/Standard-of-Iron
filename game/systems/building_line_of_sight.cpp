#include "building_line_of_sight.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "../util/planar_math.h"
#include "building_collision_registry.h"
#include "building_roof.h"

namespace Game::Systems {

auto first_building_intersection_fraction(const BuildingCollisionRegistry& registry,
                                          const QVector3D& start,
                                          const QVector3D& end,
                                          unsigned int ignore_entity_id) -> float {
  float best_fraction = 1.0F;
  const QVector3D delta = end - start;
  float const min_x = std::min(start.x(), end.x());
  float const max_x = std::max(start.x(), end.x());
  float const min_z = std::min(start.z(), end.z());
  float const max_z = std::max(start.z(), end.z());
  registry.for_each_building_in_region(
      min_x, max_x, min_z, max_z, [&](const BuildingFootprint& building) {
        if (ignore_entity_id != 0 && building.entity_id == ignore_entity_id) {
          return;
        }

        if (auto const span = segment_box_span(start.x() - building.center_x,
                                               start.z() - building.center_z,
                                               delta.x(),
                                               delta.z(),
                                               building.width * 0.5F,
                                               building.depth * 0.5F)) {
          best_fraction = std::min(best_fraction, span->enter);
        }
      });
  return best_fraction;
}

auto first_building_body_intersection_fraction(
    const BuildingCollisionRegistry& registry,
    const QVector3D& start,
    const QVector3D& end,
    float radius,
    unsigned int ignore_entity_id,
    bool skip_height_limited) -> float {
  float best_fraction = 1.0F;
  const QVector3D delta = end - start;
  float const grow = std::max(0.0F, radius);
  float const min_x = std::min(start.x(), end.x()) - grow;
  float const max_x = std::max(start.x(), end.x()) + grow;
  float const min_z = std::min(start.z(), end.z()) - grow;
  float const max_z = std::max(start.z(), end.z()) + grow;

  registry.for_each_building_blocker_in_region(
      min_x, max_x, min_z, max_z, [&](const BuildingFootprint& building) {
        if (best_fraction <= 0.0F || !building.blocks_navigation) {
          return;
        }
        if (ignore_entity_id != 0 && building.entity_id == ignore_entity_id) {
          return;
        }
        if (skip_height_limited && has_finite_top(building)) {
          return;
        }

        BuildingBodyBox const body = body_box_of(building);
        float const half_x = body.half_x + grow;
        float const half_z = body.half_z + grow;
        auto const local_start =
            body.into_body(start.x() - body.center_x, start.z() - body.center_z);

        auto const local_delta = body.into_body(delta.x(), delta.z());
        if (std::abs(local_start.x) <= half_x && std::abs(local_start.z) <= half_z) {
          // A commander at a door can be closer to the facade than the lens
          // radius. Allow the boom to extend out of the padding, provided it
          // starts outside the solid wall and moves away from that face.
          if ((std::abs(local_start.x) > body.half_x &&
               local_start.x * local_delta.x > 0.0F) ||
              (std::abs(local_start.z) > body.half_z &&
               local_start.z * local_delta.z > 0.0F)) {
            return;
          }
          best_fraction = 0.0F;
          return;
        }

        if (auto const span = segment_box_span(local_start.x,
                                               local_start.z,
                                               local_delta.x,
                                               local_delta.z,
                                               half_x,
                                               half_z)) {
          best_fraction = std::min(best_fraction, span->enter);
        }
      });
  return best_fraction;
}

auto depenetrate_from_building_bodies(const BuildingCollisionRegistry& registry,
                                      const QVector3D& point,
                                      float radius,
                                      bool skip_height_limited) -> QVector3D {
  QVector3D resolved = point;
  float const grow = std::max(0.0F, radius);

  for (int pass = 0; pass < 4; ++pass) {
    bool moved = false;
    registry.for_each_building_blocker_in_region(
        resolved.x() - grow,
        resolved.x() + grow,
        resolved.z() - grow,
        resolved.z() + grow,
        [&](const BuildingFootprint& building) {
          if (!building.blocks_navigation ||
              (skip_height_limited && has_finite_top(building))) {
            return;
          }
          BuildingBodyBox const body = body_box_of(building);
          float const half_x = body.half_x + grow;
          float const half_z = body.half_z + grow;
          auto local = body.into_body(resolved.x() - body.center_x,
                                      resolved.z() - body.center_z);
          float const overlap_x = half_x - std::abs(local.x);
          float const overlap_z = half_z - std::abs(local.z);
          if (overlap_x <= 0.0F || overlap_z <= 0.0F) {
            return;
          }

          if (overlap_x <= overlap_z) {
            local.x = local.x >= 0.0F ? half_x : -half_x;
          } else {
            local.z = local.z >= 0.0F ? half_z : -half_z;
          }
          auto const world = body.out_of_body(local.x, local.z);
          resolved.setX(body.center_x + world.x);
          resolved.setZ(body.center_z + world.z);
          moved = true;
        });
    if (!moved) {
      break;
    }
  }
  return resolved;
}

auto nearest_building_body_clearance(const BuildingCollisionRegistry& registry,
                                     const QVector3D& point,
                                     bool skip_height_limited) -> float {
  float clearance = std::numeric_limits<float>::max();
  auto consider = [&](const BuildingFootprint& building) {
    if (!building.blocks_navigation ||
        (skip_height_limited && has_finite_top(building))) {
      return;
    }
    BuildingBodyBox const body = body_box_of(building);
    auto const local =
        body.into_body(point.x() - body.center_x, point.z() - body.center_z);
    float const offset_x = std::abs(local.x) - body.half_x;
    float const offset_z = std::abs(local.z) - body.half_z;

    float distance = 0.0F;
    if (offset_x > 0.0F || offset_z > 0.0F) {
      float const outside_x = std::max(offset_x, 0.0F);
      float const outside_z = std::max(offset_z, 0.0F);
      distance = std::sqrt((outside_x * outside_x) + (outside_z * outside_z));
    } else {
      distance = std::max(offset_x, offset_z);
    }
    clearance = std::min(clearance, distance);
  };

  for (float const reach : {8.0F, 24.0F}) {
    registry.for_each_building_blocker_in_region(point.x() - reach,
                                                 point.x() + reach,
                                                 point.z() - reach,
                                                 point.z() + reach,
                                                 consider);
    if (clearance <= reach) {
      return clearance;
    }
  }
  return std::min(clearance, 24.0F);
}

auto has_clear_building_los(const BuildingCollisionRegistry& buildings,
                            const QVector3D& start,
                            const QVector3D& end,
                            unsigned int ignore_entity_id) -> bool {
  return first_building_body_intersection_fraction(
             buildings, start, end, 0.0F, ignore_entity_id) >= 1.0F;
}

} // namespace Game::Systems
