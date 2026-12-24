#include "building_line_of_sight.h"

#include <algorithm>
#include <cmath>

#include "../util/planar_math.h"
#include "../util/planar_vector.h"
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

namespace {

// How far a line from `start` over `delta` comes before it is `grow` from a facade.
auto entry_fraction(const TurnedBox& body,
                    const QVector3D& start,
                    const QVector3D& delta,
                    float grow) -> float {
  auto const from = body.local(on_the_ground(start));
  auto const way = body.into_body(delta.x(), delta.z());
  // A commander at a door can be closer to the facade than the lens radius. Allow the
  // boom to extend out of the padding, provided it starts outside the solid wall and
  // moves away from that face.
  bool const leaves = body.holds(on_the_ground(start), grow) &&
                      ((std::abs(from.x) > body.half_x && from.x * way.x > 0.0F) ||
                       (std::abs(from.z) > body.half_z && from.z * way.z > 0.0F));
  auto const span = segment_box_span(
      from.x, from.z, way.x, way.z, body.half_x + grow, body.half_z + grow);
  return span && !leaves ? span->enter : 1.0F;
}

// Calls visit(ground) for the walls of every building no further than `grow` from the
// rectangle between two places. `skip_height_limited` leaves out what has a top.
template <typename Visit>
void for_each_facade(const BuildingCollisionRegistry& registry,
                     const QVector3D& start,
                     const QVector3D& end,
                     float grow,
                     bool skip_height_limited,
                     Engine::Core::EntityID ignore,
                     Visit&& visit) {
  registry.for_each_building_in_region(
      std::min(start.x(), end.x()) - grow,
      std::max(start.x(), end.x()) + grow,
      std::min(start.z(), end.z()) - grow,
      std::max(start.z(), end.z()) + grow,
      [&](const BuildingFootprint& building) {
        if (building.blocks_navigation &&
            (ignore == 0 || building.entity_id != ignore) &&
            !(skip_height_limited && has_finite_top(building))) {
          for_each_solid_ground(building, walls_of(building), visit);
        }
      });
}

} // namespace

auto first_building_body_intersection_fraction(
    const BuildingCollisionRegistry& registry,
    const QVector3D& start,
    const QVector3D& end,
    float radius,
    unsigned int ignore_entity_id,
    bool skip_height_limited) -> float {
  float clear = 1.0F;
  float const grow = std::max(0.0F, radius);
  for_each_facade(registry,
                  start,
                  end,
                  grow,
                  skip_height_limited,
                  ignore_entity_id,
                  [&](const TurnedBox& body) {
                    clear =
                        std::min(clear, entry_fraction(body, start, end - start, grow));
                  });
  return clear;
}

auto depenetrate_from_building_bodies(const BuildingCollisionRegistry& registry,
                                      const QVector3D& point,
                                      float radius,
                                      bool skip_height_limited) -> QVector3D {
  constexpr int k_passes = 4;
  QVector3D resolved = point;
  float const grow = std::max(0.0F, radius);
  for (int pass = 0; pass < k_passes; ++pass) {
    QVector3D const before = resolved;
    for_each_facade(registry,
                    before,
                    before,
                    grow,
                    skip_height_limited,
                    0,
                    [&](const TurnedBox& body) {
                      resolved += level(body.way_out(on_the_ground(resolved), grow));
                    });
    if (resolved == before) {
      break;
    }
  }
  return resolved;
}

auto nearest_building_body_clearance(const BuildingCollisionRegistry& registry,
                                     const QVector3D& point,
                                     float reach,
                                     bool skip_height_limited) -> float {
  float clearance = reach;
  for_each_facade(registry,
                  point,
                  point,
                  reach,
                  skip_height_limited,
                  0,
                  [&](const TurnedBox& body) {
                    clearance =
                        std::min(clearance, body.distance_to(on_the_ground(point)));
                  });
  return clearance;
}

auto has_clear_building_los(const BuildingCollisionRegistry& buildings,
                            const QVector3D& start,
                            const QVector3D& end,
                            unsigned int ignore_entity_id) -> bool {
  return first_building_body_intersection_fraction(
             buildings, start, end, 0.0F, ignore_entity_id) >= 1.0F;
}

} // namespace Game::Systems
