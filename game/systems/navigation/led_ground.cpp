#include "led_ground.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>

#include "game/map/bridge_geometry.h"
#include "game/map/scatter/world_prop_clearance_index.h"
#include "game/map/shoreline.h"
#include "game/map/terrain.h"
#include "game/map/terrain_service.h"
#include "game/util/box_walk.h"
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

// Shops in a row stand a finger apart, under one roof.
constexpr float k_lot_seam = 0.06F;

// His feet stand this far to either side of him. One of them on the edge holds him,
// so he crosses the slot between two houses in a row and does not drop into it.
constexpr float k_foothold = 0.14F;

// Where a body is, how high its feet are and how high they can go.
struct Body {
  float x;
  float z;
  float radius;
  float feet;
  float reach;
  float lift{0.0F};

  [[nodiscard]] auto head() const -> float { return feet + k_body_height + lift; }
};

// A ceiling tangent to the head is clear, allowing for the same small margin
// at the edge of a doorway and under a hanging block.
constexpr float k_brush = 0.02F;

// How deep a shoulder is in whatever stands higher than he steps: a wall, a parapet
// or a room on the roof. All of it lies square to the walls of the lot.
auto shoulder_depth(const BuildingFootprint& lot,
                    const TurnedBox& walls,
                    const PlanarPoint& at,
                    const Body& body,
                    float foundation,
                    Contact& met) -> float {
  float const radius = body.radius;
  float const level = body.reach - foundation;
  auto const stopped = [&](float side_x, float side_z) {
    float const x = at.x + side_x;
    float const z = at.z + side_z;
    constexpr float k_rounding = 1.0e-4F;
    if (std::abs(x) > walls.half_x + k_rounding ||
        std::abs(z) > walls.half_z + k_rounding) {
      return false;
    }
    auto const out = walls.out_of_body(x, z);
    float const wx = walls.center_x + out.x;
    float const wz = walls.center_z + out.z;
    if (lot.roof.has_walk()) {
      auto const opening = building_passage_at(lot, wx, wz);
      if (opening.ceiling > level && opening.ceiling > 0.0F) {
        float const lid = foundation + opening.ceiling;
        met.ceiling = std::min(met.ceiling, lid);
        if (lid < body.head() - k_brush) {
          return true;
        }
        if (opening.floor <= level) {
          return false;
        }
        // On a steep stair a shoulder reaches the second riser while the
        // leading foot is still on the first. Only the foot can take a step.
        float const distance = std::hypot(side_x, side_z);
        if (distance > k_foothold && !std::isfinite(opening.ceiling)) {
          auto const foot = walls.out_of_body(side_x * k_foothold / distance,
                                              side_z * k_foothold / distance);
          auto const tread = building_passage_at(lot, body.x + foot.x, body.z + foot.z);
          if (tread.ceiling > level && tread.floor <= level &&
              opening.floor <= tread.floor + k_step_height) {
            return false;
          }
        }
        return true;
      }
    }
    return building_roof_height(lot, wx, wz) > level;
  };
  if (stopped(0.0F, 0.0F)) {
    return radius;
  }
  // The nearest spot of the lot first: from the street that is its face or corner.
  float const near_x = std::clamp(at.x, -walls.half_x, walls.half_x) - at.x;
  float const near_z = std::clamp(at.z, -walls.half_z, walls.half_z) - at.z;
  float depth = stopped(near_x, near_z) ? radius - std::hypot(near_x, near_z) : 0.0F;
  constexpr float k_slant = 0.70711F;
  for (auto const& [way_x, way_z] : {std::pair{1.0F, 0.0F},
                                     {-1.0F, 0.0F},
                                     {0.0F, 1.0F},
                                     {0.0F, -1.0F},
                                     {k_slant, k_slant},
                                     {k_slant, -k_slant},
                                     {-k_slant, k_slant},
                                     {-k_slant, -k_slant}}) {
    if (!stopped(way_x * radius, way_z * radius)) {
      continue;
    }
    float clear = 0.0F;
    float wall = radius;
    for (int halving = 0; halving < 6; ++halving) {
      float const middle = 0.5F * (clear + wall);
      (stopped(way_x * middle, way_z * middle) ? wall : clear) = middle;
    }
    depth = std::max(depth, radius - wall);
  }
  return depth;
}

// Use the same vertical interval for the sweep and the final point. A
// hanging block can be stepped onto from above but cannot be climbed from below.
auto blocks(const Mass& mass, float foundation, const Body& body) -> bool {
  float const reach = mass.hangs() ? body.feet + k_step_height : body.reach;
  return foundation + mass.bottom < body.head() - k_brush &&
         foundation + mass.top > reach;
}

// A pitched wing may overhang its facade. Match meet_house, which only reads the
// roof profile inside the walls. Awnings and balconies have their own masses.
auto crown_walls(const TurnedBox& walls,
                 PlanarPoint origin,
                 const BuildingRoofCrown& crown) -> std::optional<TurnedBox> {
  float const x = origin.x + crown.x;
  float const z = origin.z + crown.z;
  float const left = std::max(-walls.half_x, x - crown.half_x);
  float const right = std::min(walls.half_x, x + crown.half_x);
  float const back = std::max(-walls.half_z, z - crown.half_z);
  float const front = std::min(walls.half_z, z + crown.half_z);
  if (left >= right || back >= front) {
    return std::nullopt;
  }
  auto box =
      walls.moved(walls.out_of_body((left + right) * 0.5F, (back + front) * 0.5F));
  box.half_x = (right - left) * 0.5F;
  box.half_z = (front - back) * 0.5F;
  return box;
}

// A block is a floor to whoever is above it, a wall to whoever comes at it level, and a
// ceiling to whoever is below. Its heights are over `foundation`.
void meet_mass(const Mass& mass, float foundation, const Body& body, Contact& met) {
  float const depth = mass.ground.overlap_depth(body.x, body.z, body.radius);
  if (depth <= 0.0F) {
    return;
  }
  if (blocks(mass, foundation, body)) {
    met.depth = std::max(met.depth, depth);
  } else if (foundation + mass.bottom >= body.head() - k_brush) {
    met.ceiling = std::min(met.ceiling, foundation + mass.bottom);
  } else if (depth >= body.radius - k_foothold) {
    met.support = std::max(met.support, foundation + mass.top);
  }
}

// A house is met by its roof. A quay has a shed at its back: only that part of the lot
// has a facade.
void meet_house(const BuildingFootprint& lot,
                float foundation,
                const Body& man,
                Contact& met) {
  auto const [x, z, radius, feet, reach, lift] = man;
  auto const body = walls_of(lot);
  float const depth = body.overlap_depth(x, z, radius);
  if (depth <= 0.0F) {
    return;
  }
  auto const& roof = lot.roof;
  if (roof.eave <= 0.0F) {
    met.depth = std::max(met.depth, depth);
    return;
  }
  // Under an arcade he has its floor, and the shops behind it for a wall.
  float const level = reach - foundation;
  if (roof.dock && reach < foundation + roof.eave) {
    auto const local = body.into_body(x - lot.center_x, z - lot.center_z);
    float const overlap = radius + (roof.ridge + roof.half_run) - local.z;
    met.depth = std::max(met.depth, std::min(depth, overlap));
  }
  met.depth =
      std::max(met.depth,
               shoulder_depth(lot,
                              body,
                              body.into_body(x - body.center_x, z - body.center_z),
                              man,
                              foundation,
                              met));
  // The deck is under his feet even where a room on it stops his shoulder. The
  // shoulder can overlap the eave before the feet cross its edge.
  float const top = building_height_at_level(lot, x, z, level);
  if (depth >= radius - k_foothold && top <= level) {
    met.support = std::max(met.support, foundation + top);
    // A foot reaching for a step must not extend the quay out over open water.
    if (roof.dock && top < roof.eave && depth >= radius) {
      met.on_quay = true;
    }
  }
}

void meet_bridge_rails(const Game::Map::TerrainHeightMap& map,
                       float x,
                       float z,
                       float radius,
                       float reach,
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
    if (rail_top > reach) {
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

auto meet(const Body& body) -> Contact {
  auto const [x, z, radius, feet, reach, lift] = body;
  float const ground = surface_height(x, z);
  Contact met{.support = ground};
  Pathfinding::building_collisions().for_each_blocker_near(
      x, z, radius, [&](const BuildingFootprint& building) {
        float const foundation = surface_height(building.center_x, building.center_z);
        if (!building.wall_link) {
          meet_house(building, foundation, body, met);
        }
        for_each_mass(building, [&](const Mass& mass) {
          meet_mass(mass, foundation, body, met);
        });
      });
  for (auto const& gate : GateService::blockers()) {
    meet_mass(gate.grates, 0.0F, body, met);
  }
  if (auto const props = Game::Map::shared_world_prop_clearance_index();
      props != nullptr) {
    auto const prop = props->footing(x, z, radius, reach - ground);
    met.depth = std::max(met.depth, prop.depth);
    met.support = std::max(met.support, ground + prop.top);
  }
  if (auto const* map = height_map(); map != nullptr) {
    meet_bridge_rails(*map, x, z, radius, reach, met);
    if (!met.on_quay) {
      met.depth =
          std::max(met.depth, Game::Map::open_water_depth(*map, x, z, k_shallows));
    }
  }
  return met;
}

// Separate pieces may provide the floor and ceiling. Check their combined
// clearance after visiting them all, independently of registration order.
auto has_headroom(const Contact& met, float lift) -> bool {
  return met.support + k_body_height + lift <= met.ceiling + k_brush;
}

} // namespace

auto surface_height(float x, float z) -> float {
  auto const* service = terrain();
  return service != nullptr ? service->resolve_surface_world_y(x, z, 0.0F, 0.0F) : 0.0F;
}

auto building_floor(float x, float z, float reach, float offset) -> BuildingFloor {
  BuildingFloor result;
  Pathfinding::building_collisions().for_each_footprint_with_bounds(
      x,
      z,
      std::max(k_foothold, reach),
      [&](const BuildingFootprint& lot, const TurnedBox& bounds) {
        if (!lot.blocks_navigation) {
          return;
        }
        result.near_building = true;
        // A nearby wall restricts visual offsets, but only a floor under a
        // foot can raise the soldier. Use the same bounds as the spatial
        // index, including all extensions beyond the main building.
        if (lot.wall_link || lot.roof.eave <= 0.0F ||
            std::abs(bounds.center_x - x) > bounds.bounds_half_x() + k_foothold ||
            std::abs(bounds.center_z - z) > bounds.bounds_half_z() + k_foothold) {
          return;
        }
        float const ground = surface_height(x, z);
        float const base = surface_height(lot.center_x, lot.center_z);
        float const feet = ground + offset;
        Body const body{x, z, k_body_radius, feet, feet + k_step_height};
        Contact met{.support = ground};
        meet_house(lot, base, body, met);
        for_each_mass(lot, [&](const Mass& mass) { meet_mass(mass, base, body, met); });
        result.elevation = std::max(result.elevation, met.support - ground);
      });
  return result;
}

auto contact(float x, float z, float radius, float feet, float lift) -> Contact {
  auto met = meet({.x = x,
                   .z = z,
                   .radius = radius,
                   .feet = feet,
                   .reach = feet + k_step_height,
                   .lift = lift});
  if (!has_headroom(met, lift)) {
    met.depth = std::max(met.depth, radius);
  }
  return met;
}

auto walks_across(const QVector3D& from, const QVector3D& to) -> bool {
  constexpr float k_stride = 0.4F;
  constexpr float k_same_level = 0.7F;
  PlanarPoint const start{from.x(), from.z()};
  auto const way = PlanarPoint{to.x(), to.z()} - start;
  int const strides = 1 + static_cast<int>(planar_length(way) / k_stride);
  float feet = from.y();
  for (int stride = 1; stride <= strides; ++stride) {
    auto const at =
        start + (way * (static_cast<float>(stride) / static_cast<float>(strides)));
    auto const met = contact(at.x, at.z, k_body_radius, feet);
    if (met.depth > 0.0F || met.support > feet + k_step_height) {
      return false;
    }
    feet = met.support;
  }
  return std::abs(feet - to.y()) < k_same_level;
}

auto clears_buildings(const QVector3D& from,
                      const QVector3D& to,
                      float radius,
                      float feet,
                      float lift) -> bool {
  PlanarPoint const start{from.x(), from.z()};
  PlanarPoint const end{to.x(), to.z()};
  auto const middle = (start + end) * 0.5F;
  float const span = std::max(std::abs(end.x - start.x), std::abs(end.z - start.z));
  Body const body{start.x, start.z, radius, feet, feet + k_step_height, lift};
  bool clear = true;
  auto const sweep = [&](const TurnedBox& box) {
    clear = clear && open_disc_share(box, start, end, radius) >= 1.0F;
  };
  Pathfinding::building_collisions().for_each_blocker_near(
      middle.x, middle.z, span * 0.5F + radius, [&](const BuildingFootprint& lot) {
        if (!clear) {
          return;
        }
        float const base = surface_height(lot.center_x, lot.center_z);
        for_each_mass(lot, [&](const Mass& mass) {
          if (blocks(mass, base, body)) {
            sweep(mass.ground);
          }
        });
        // Only sweep a whole house where it is solid across its entire plan.
        // Doors, sloping roofs and stairs use the local profile at each sample.
        auto const& roof = lot.roof;
        if (lot.wall_link || roof.has_walk() || roof.dock) {
          return;
        }
        float const level = body.reach - base;
        // A crown can also cut down into the roof, as in an open court.
        auto const walls = walls_of(lot);
        bool const solid = roof.eave + std::min(0.0F, roof.parapet) > level &&
                           (roof.apron <= 0.0F || roof.apron > level) &&
                           std::ranges::none_of(roof.crowns, [level](const auto& part) {
                             return part.top > 0.0F && part.top <= level;
                           });
        if (roof.eave <= 0.0F || solid) {
          sweep(walls);
          return;
        }
        auto const origin = walls.local({lot.center_x, lot.center_z});
        for (auto const& part : roof.crowns) {
          if (part.top <= 0.0F || part.top <= level) {
            continue;
          }
          if (auto const box = crown_walls(walls, origin, part)) {
            sweep(*box);
          }
        }
      });
  // Gate leaves move independently of the gatehouse. Use the same height
  // interval as point contact even when both ends of a step miss the grate.
  for (auto const& gate : GateService::blockers()) {
    if (blocks(gate.grates, 0.0F, body)) {
      sweep(gate.grates.ground);
    }
  }
  return clear;
}

auto hung_over(float x, float z, float radius, float low, float high) -> bool {
  bool hung = false;
  Pathfinding::building_collisions().for_each_blocker_near(
      x, z, radius, [&](const BuildingFootprint& building) {
        float const foundation = surface_height(building.center_x, building.center_z);
        for_each_mass(building, [&](const Mass& mass) {
          hung = hung || (mass.hangs() && foundation + mass.bottom < high &&
                          foundation + mass.top > low &&
                          mass.ground.overlap_depth(x, z, radius) > 0.0F);
        });
      });
  return hung;
}

auto under_roof(float x, float z, float feet) -> bool {
  bool under = false;
  // Shops in a row share one walk. The seam between two lots is under it too.
  Pathfinding::building_collisions().for_each_blocker_near(
      x, z, k_lot_seam, [&](const BuildingFootprint& lot) {
        if (!lot.roof.has_walk() ||
            body_box_of(lot).overlap_depth(x, z, k_lot_seam) < 0.0F) {
          return;
        }
        float const level =
            feet + k_step_height - surface_height(lot.center_x, lot.center_z);
        under = under || is_under_building_roof(lot, x, z, level);
      });
  return under;
}

auto ledge_height(float x, float z, float radius, float feet, float max_rise)
    -> std::optional<float> {
  if (auto const* grid = NavGrid::get_pathfinder()) {
    auto const cells = grid->cells_covering(x, z, radius, radius);
    if (cells.min_x < 0 || cells.max_x >= grid->grid_width() || cells.min_z < 0 ||
        cells.max_z >= grid->grid_height()) {
      return std::nullopt;
    }
  }
  float const reach = feet + max_rise;
  auto met = meet({.x = x, .z = z, .radius = radius, .feet = feet, .reach = reach});
  // The ceiling seen from the street can lie below the proposed rooftop.
  // Check standing room up there. Traversal checks the path past the overhang.
  if (met.depth <= 0.0F && met.support <= reach && met.support >= met.ceiling) {
    met = meet({.x = x, .z = z, .radius = radius, .feet = met.support, .reach = reach});
  }
  if (met.depth > 0.0F || met.support > reach || !has_headroom(met, 0.0F)) {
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

auto footing(const QVector3D& at,
             const QVector3D& way,
             float feet,
             float lift) -> Footing {
  // How steeply his feet rise to a step before him, and how often he looks at the
  // stride ahead.
  constexpr float k_lift = 0.9F;
  constexpr int k_looks = 5;
  float const ground = surface_height(at.x(), at.z());
  auto const here = contact(at.x(), at.z(), k_body_radius, feet, lift);
  float rise = here.support - ground;
  float grade = grade_at(at.x(), at.z());
  for (int look = 1; look <= k_looks && !way.isNull(); ++look) {
    float const ahead = k_stride * static_cast<float>(look) / k_looks;
    auto const spot = at + (way * ahead);
    auto const met = contact(spot.x(), spot.z(), k_body_radius, feet, lift);
    if (met.depth > 0.0F) {
      break;
    }
    // The leading foot is already on a tread a foothold ahead of his
    // centre. Allow the rise to finish there, before the body reaches it.
    float const remaining = std::max(0.0F, ahead - k_foothold);
    // A flat quay stays at one world height as the lake bed drops away.
    float const base = met.on_quay ? ground : surface_height(spot.x(), spot.z());
    float const lifted = met.support - base - (remaining * k_lift);
    if (lifted > rise) {
      rise = lifted;
      grade = std::max(grade, k_lift);
    }
  }
  return {.height = ground + rise,
          .support = here.support,
          .grade = grade,
          .ceiling = here.ceiling};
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
         Game::Map::water_reach(Game::Map::waters_of(*map), ahead_x, ahead_z) >
             -k_quay_margin &&
         !contact(to.x(), to.z(), k_body_radius, feet).on_quay;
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
