#include "led_ground.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>

#include "game/core/wall_walk_geometry.h"
#include "game/map/bridge_geometry.h"
#include "game/map/scatter/world_prop_clearance_index.h"
#include "game/map/shoreline.h"
#include "game/map/terrain.h"
#include "game/map/terrain_service.h"
#include "gate_service.h"
#include "nav_grid.h"
#include "pathfinding.h"
#include "systems/building_collision_registry.h"
#include "systems/building_roof.h"

namespace Game::Systems::LedGround {

namespace {

// How far past the drawn edge of the water he may wet his boots.
constexpr float k_shallows = 0.5F;

// He reads the ground one stride ahead, so a kerb is a step and not a cliff.
constexpr float k_stride = 0.5F;

// Along a steep face the ground still rises and falls a little.
constexpr float k_contour_grade = 0.2F;

// A bank above water steeper than this is a quay. He stops at its edge: there is
// no way back up out of the water.
constexpr float k_climb_back_grade = 1.0F;
constexpr float k_quay_margin = 1.0F;

auto terrain() -> const Game::Map::TerrainService* {
  auto const* pathfinder = NavGrid::get_pathfinder();
  auto const* service = pathfinder != nullptr ? pathfinder->terrain_service() : nullptr;
  return service != nullptr && service->is_initialized() ? service : nullptr;
}

auto height_map() -> const Game::Map::TerrainHeightMap* {
  auto const* service = terrain();
  return service != nullptr ? service->get_height_map() : nullptr;
}

// Lots in a row stand a finger apart. A foot on that seam is on the row.
constexpr float k_lot_seam = 0.06F;

// A quay has a shed at its back. Only that part of the lot has a facade.
void meet_building(const BuildingFootprint& lot,
                   const BuildingBodyBox& body,
                   float x,
                   float z,
                   float radius,
                   float reach,
                   Contact& met) {
  float const depth = body.overlap_depth(x, z, radius);
  if (depth <= 0.0F) {
    return;
  }
  auto const& roof = lot.roof;
  // A curtain wall ends at its crest. Whoever comes over it at that height
  // has the battlements under his feet.
  if (roof.eave <= 0.0F && lot.wall_link) {
    float const crest = surface_height(lot.center_x, lot.center_z) +
                        Game::Systems::WallWalk::k_crest_height;
    if (crest > reach) {
      met.depth = std::max(met.depth, depth);
    } else if (depth >= radius) {
      met.support = std::max(met.support, crest);
    }
    return;
  }
  if (roof.eave <= 0.0F) {
    met.depth = std::max(met.depth, depth);
    return;
  }
  float const foundation = surface_height(lot.center_x, lot.center_z);
  // Under an arcade he has its floor, and the shops behind it for a wall.
  float const level = reach - foundation;
  float const top = foundation + building_height_at_level(lot, x, z, level);
  // A higher part of the same roof stops the shoulder, not the spine.
  float wall = top;
  for (auto const [side_x, side_z] :
       {std::pair{radius, 0.0F}, {-radius, 0.0F}, {0.0F, radius}, {0.0F, -radius}}) {
    auto const out = body.out_of_body(side_x, side_z);
    if (body.overlap_depth(x + out.x, z + out.z, 0.0F) >= 0.0F) {
      wall = std::max(wall,
                      foundation +
                          building_height_at_level(lot, x + out.x, z + out.z, level));
    }
  }
  if (roof.dock && reach < foundation + roof.eave) {
    auto const local = body.into_body(x - lot.center_x, z - lot.center_z);
    float const overlap = radius + (roof.ridge + roof.half_run) - local.z;
    met.depth = std::max(met.depth, std::min(depth, overlap));
  }
  if (wall > reach) {
    met.depth = std::max(met.depth, depth);
    return;
  }
  // The shoulder can overlap the eave before the feet cross its edge.
  if (depth >= radius - k_lot_seam) {
    met.support = std::max(met.support, top);
  }
}

// A gate is met as it is drawn: two towers to climb, a bridge between them
// that is a floor for whoever is up there and nothing at all to whoever
// walks the road beneath it, and its doors across the whole opening when
// they are shut.
void meet_gate(const BuildingFootprint& gate,
               float x,
               float z,
               float radius,
               float reach,
               Contact& met) {
  auto const masses = gate_masses(gate);
  float const foundation = surface_height(gate.center_x, gate.center_z);
  auto const stand = [&](const GateMass& mass, float depth) {
    if (depth >= radius - k_lot_seam) {
      met.support = std::max(met.support, foundation + mass.top);
    }
  };
  for (std::size_t tower = 0; tower < 2; ++tower) {
    float const depth = masses[tower].box.overlap_depth(x, z, radius);
    if (depth <= 0.0F) {
      continue;
    }
    if (foundation + masses[tower].top > reach) {
      met.depth = std::max(met.depth, depth);
    } else {
      stand(masses[tower], depth);
    }
  }
  auto const& bridge = masses[2];
  float const under = bridge.box.overlap_depth(x, z, radius);
  if (under <= 0.0F) {
    return;
  }
  if (foundation + bridge.top <= reach) {
    stand(bridge, under);
    return;
  }
  constexpr float k_door_half_thickness = 0.3F;
  for (auto const& shut : GateService::blockers()) {
    if (shut.entity_id != gate.entity_id) {
      continue;
    }
    bool const along_x = gate.width >= gate.depth;
    BuildingBodyBox const doors{bridge.box.center_x,
                                bridge.box.center_z,
                                along_x ? bridge.box.half_x : k_door_half_thickness,
                                along_x ? k_door_half_thickness : bridge.box.half_z};
    met.depth = std::max(met.depth, doors.overlap_depth(x, z, radius));
  }
}

void meet_bridge_rails(const Game::Map::TerrainHeightMap& map,
                       float x,
                       float z,
                       float radius,
                       float feet,
                       Contact& contact) {
  for (auto const& bridge : map.get_bridges()) {
    auto const at = Game::Map::bridge_coordinates(bridge, x, z);
    if (at.length <= 0.0F) {
      continue;
    }
    auto const profile =
        Game::Map::bridge_profile_at(bridge, map.get_tile_size(), at.along);
    float const depth = Game::Map::bridge_rail_penetration(profile, at.across, radius);
    if (depth <= 0.0F) {
      continue;
    }
    float const rail_top =
        Game::Map::bridge_deck_world_y(bridge, at.along / at.length) +
        profile.rail_height;
    if (rail_top > feet + k_step_height) {
      contact.depth = std::max(contact.depth, depth);
    } else if (std::abs(at.across - profile.rail_centre) <=
               profile.rail_half_thickness) {
      contact.support = std::max(contact.support, rail_top);
    }
  }
}

// Which way the ground rises, and by how much over a metre.
auto rise_at(float x, float z) -> QVector3D {
  constexpr float k_half = 0.5F;
  return {surface_height(x + k_half, z) - surface_height(x - k_half, z),
          0.0F,
          surface_height(x, z + k_half) - surface_height(x, z - k_half)};
}

auto climb_limit(const Game::Map::TerrainHeightMap& map, float x, float z) -> float {
  auto const cell = NavGrid::world_to_grid(x, z);
  return map.getTerrainType(cell.x, cell.y) == Game::Map::TerrainType::Mountain
             ? k_mountain_climb_grade
             : k_hill_climb_grade;
}

} // namespace

auto surface_height(float x, float z) -> float {
  auto const* service = terrain();
  return service != nullptr ? service->resolve_surface_world_y(x, z, 0.0F, 0.0F) : 0.0F;
}

auto contact(float x, float z, float radius, float feet, std::uint64_t climbing_wall)
    -> Contact {
  float const ground = surface_height(x, z);
  Contact met{.support = ground};
  // A gatehouse is drawn wider than the lot it stands on.
  constexpr float k_gate_overhang = 2.3F;
  Pathfinding::building_collisions().for_each_blocker_near(
      x, z, radius + k_gate_overhang, [&](const BuildingFootprint& lot) {
        if (lot.wall_link && !lot.wall_gate &&
            (climbing_wall == k_every_wall ||
             (climbing_wall != 0 && lot.entity_id == climbing_wall))) {
          return;
        }
        if (lot.wall_gate) {
          if (lot.blocks_navigation) {
            meet_gate(lot, x, z, radius, feet + k_step_height, met);
          }
          return;
        }
        BuildingCollisionRegistry::for_each_solid_body(
            lot, [&](const BuildingBodyBox& body) {
              meet_building(lot, body, x, z, radius, feet + k_step_height, met);
            });
      });
  if (auto const props = Game::Map::shared_world_prop_clearance_index();
      props != nullptr) {
    auto const prop = props->footing(x, z, radius, (feet - ground) + k_step_height);
    met.depth = std::max(met.depth, prop.depth);
    met.support = std::max(met.support, ground + prop.top);
  }
  if (auto const* map = height_map(); map != nullptr) {
    meet_bridge_rails(*map, x, z, radius, feet, met);
    met.depth =
        std::max(met.depth, Game::Map::open_water_depth(*map, x, z, k_shallows));
  }
  return met;
}

auto under_roof(float x, float z, float feet) -> bool {
  bool under = false;
  // Shops in a row share one walk. The seam between two lots is under it too.
  Pathfinding::building_collisions().for_each_blocker_near(
      x, z, k_lot_seam, [&](const BuildingFootprint& lot) {
        if (lot.roof.arcade <= 0.0F ||
            body_box_of(lot).overlap_depth(x, z, k_lot_seam) < 0.0F) {
          return;
        }
        float const level =
            feet + k_step_height - surface_height(lot.center_x, lot.center_z);
        under = under || is_under_building_roof(lot, x, z, level);
      });
  return under;
}

auto ledge_height(float x,
                  float z,
                  float radius,
                  float feet,
                  float max_rise,
                  std::uint64_t climbing_wall) -> std::optional<float> {
  if (auto const* grid = NavGrid::get_pathfinder()) {
    auto const cells = grid->cells_covering(x, z, radius, radius);
    if (cells.min_x < 0 || cells.max_x >= grid->grid_width() || cells.min_z < 0 ||
        cells.max_z >= grid->grid_height()) {
      return std::nullopt;
    }
  }
  for (auto const& gate : GateService::blockers()) {
    if (gate.contains(x, z)) {
      return std::nullopt;
    }
  }
  float const reach = feet + max_rise;
  auto const met = contact(x, z, radius, reach - k_step_height, climbing_wall);
  if (met.depth > 0.0F || met.support > reach) {
    return std::nullopt;
  }
  return met.support;
}

auto slope_at(float x, float z) -> Slope {
  Slope slope;
  auto const* map = height_map();
  if (map == nullptr) {
    return slope;
  }
  auto const cell = NavGrid::world_to_grid(x, z);
  auto const type = map->getTerrainType(cell.x, cell.y);
  if (type != Game::Map::TerrainType::Hill &&
      type != Game::Map::TerrainType::Mountain) {
    return slope;
  }
  QVector3D const uphill = rise_at(x, z);
  slope.grade = uphill.length();
  slope.too_steep = slope.grade > climb_limit(*map, x, z);
  if (slope.grade > 1.0e-4F) {
    slope.downhill = -uphill / slope.grade;
  }
  return slope;
}

auto grade_at(float x, float z) -> float {
  return rise_at(x, z).length();
}

auto refuses_step(const QVector3D& from, const QVector3D& to, float feet) -> bool {
  auto const* map = height_map();
  float const dx = to.x() - from.x();
  float const dz = to.z() - from.z();
  float const length = std::hypot(dx, dz);
  if (map == nullptr || length < 1.0e-5F) {
    return false;
  }
  float const ahead_x = from.x() + (dx / length * k_stride);
  float const ahead_z = from.z() + (dz / length * k_stride);
  float const ahead = surface_height(ahead_x, ahead_z);
  if (ahead - feet > k_contour_grade * k_stride) {
    return slope_at(to.x(), to.z()).too_steep;
  }
  return surface_height(from.x(), from.z()) - ahead > k_climb_back_grade * k_stride &&
         Game::Map::water_reach(*map, ahead_x, ahead_z) > -k_quay_margin;
}

auto along_the_slope(const QVector3D& from,
                     const QVector3D& to,
                     float feet) -> QVector3D {
  if (!refuses_step(from, to, feet)) {
    return to;
  }
  auto const slope = slope_at(to.x(), to.z());
  QVector3D const step(to.x() - from.x(), 0.0F, to.z() - from.z());
  float const climb = -QVector3D::dotProduct(step, slope.downhill);
  return climb > 0.0F ? to + (slope.downhill * climb) : to;
}

} // namespace Game::Systems::LedGround
