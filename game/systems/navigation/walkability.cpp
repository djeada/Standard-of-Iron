#include "walkability.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "game/core/nav_profile.h"
#include "game/util/box_walk.h"
#include "game/util/planar_math.h"
#include "gate_service.h"
#include "led_ground.h"
#include "nav_grid.h"
#include "standing_room.h"
#include "systems/building_collision_registry.h"

namespace Game::Systems::Walkability {

namespace {

auto registry() -> const BuildingCollisionRegistry& {
  return Pathfinding::building_collisions();
}

constexpr float k_bearing_samples = 24.0F;
constexpr float k_two_pi = 6.28318530718F;

auto padding_covers_cell(const Pathfinding& pathfinder,
                         int grid_x,
                         int grid_z) -> bool {
  constexpr float k_cell_slack = 1.0F;
  float const cell_x = static_cast<float>(grid_x) + pathfinder.get_grid_offset_x();
  float const cell_z = static_cast<float>(grid_z) + pathfinder.get_grid_offset_z();
  bool covered = false;
  registry().for_each_blocker_near(
      cell_x, cell_z, k_cell_slack, [&](const BuildingFootprint& footprint) {
        if (covered || !footprint.blocks_navigation) {
          return;
        }
        float const half_width =
            (footprint.width * 0.5F) + footprint.grid_padding + k_cell_slack;
        float const half_depth =
            (footprint.depth * 0.5F) + footprint.grid_padding + k_cell_slack;
        covered = std::abs(cell_x - footprint.center_x) <= half_width &&
                  std::abs(cell_z - footprint.center_z) <= half_depth;
      });
  return covered;
}

// Ground troops meet the solid parts even in a partially open cell. The
// commander can also enter the navigation margin and pass below a roof.
auto facade_penetration(const Pathfinding* pathfinder,
                        float x,
                        float z,
                        const BodyProfile& profile) -> float {
  if (profile.feet.has_value()) {
    return LedGround::contact(x, z, profile.radius, *profile.feet, profile.rider_lift)
        .depth;
  }
  if (!profile.stops_at_building_facade) {
    return StandingRoom::depth_in_houses(x, z, profile.radius);
  }
  auto const* terrain = pathfinder != nullptr ? pathfinder->terrain_service() : nullptr;
  return StandingRoom(terrain).depth(x, z, profile.radius);
}

auto cell_is_open(const Pathfinding& pathfinder,
                  int grid_x,
                  int grid_z,
                  const BodyProfile& profile) -> bool {
  if (pathfinder.is_walkable(grid_x, grid_z, profile.passability)) {
    return true;
  }
  if (!profile.stops_at_building_facade && !profile.feet) {
    return false;
  }

  if (!pathfinder.is_terrain_walkable(grid_x, grid_z)) {
    // Slopes and water are met by their shape, not by the cell they close.
    return profile.feet.has_value() && grid_x >= 0 && grid_z >= 0 &&
           grid_x < pathfinder.grid_width() && grid_z < pathfinder.grid_height();
  }
  if (pathfinder.is_forest(grid_x, grid_z)) {
    return profile.feet.has_value();
  }
  // Occupied and building-padding cells are open to a facade body: the drawn
  // shapes in facade_penetration stop him instead.
  return pathfinder.is_occupied(grid_x, grid_z) ||
         padding_covers_cell(pathfinder, grid_x, grid_z);
}

template <typename Report>
void sweep_body_circle(const Pathfinding& pathfinder,
                       const QVector3D& position,
                       const BodyProfile& profile,
                       float radius,
                       Report&& report) {
  Point const grid = pathfinder.world_to_grid(position.x(), position.z());
  float const half_cell = pathfinder.grid_cell_size() * 0.5F;
  float const center_u = position.x() - pathfinder.get_grid_offset_x();
  float const center_v = position.z() - pathfinder.get_grid_offset_z();

  CellRange const box = body_cell_range(center_u, center_v, radius, half_cell);
  Engine::Core::count_nav(Engine::Core::NavCounter::StandabilityCellsScanned,
                          static_cast<std::uint64_t>(cell_count(box)));

  for (int cell_z = box.min_z; cell_z <= box.max_z; ++cell_z) {
    for (int cell_x = box.min_x; cell_x <= box.max_x; ++cell_x) {
      if (cell_is_open(pathfinder, cell_x, cell_z, profile)) {
        continue;
      }
      if (cell_x == grid.x && cell_z == grid.y) {

        if (!report(radius + half_cell)) {
          return;
        }
        continue;
      }
      float const gap =
          cell_gap(center_u, center_v, cell_x, cell_z, half_cell).length();
      if (gap >= radius) {
        continue;
      }
      if (!report(radius - gap)) {
        return;
      }
    }
  }
}

auto current_pathfinder() -> Pathfinding* {
  auto* pathfinder = NavGrid::get_pathfinder();
  if (pathfinder != nullptr) {
    pathfinder->update_navigation_grid();
  }
  return pathfinder;
}

auto can_stand_on(Pathfinding* pathfinder,
                  const QVector3D& position,
                  const BodyProfile& profile) -> bool {
  Engine::Core::NavScope const scope(Engine::Core::NavCounter::StandabilityTests);
  if (pathfinder == nullptr) {
    return facade_penetration(nullptr, position.x(), position.z(), profile) <= 0.0F;
  }

  float const radius = profile.clearance();
  bool blocked = false;
  sweep_body_circle(*pathfinder, position, profile, radius, [&blocked](float) -> bool {
    blocked = true;
    return false;
  });
  if (blocked) {
    return false;
  }
  return profile.radius <= 0.0F ||
         facade_penetration(pathfinder, position.x(), position.z(), profile) <= 0.0F;
}

} // namespace

void refresh() {
  if (auto* pathfinder = NavGrid::get_pathfinder()) {
    pathfinder->update_navigation_grid();
  }
}

auto can_stand(const QVector3D& position, const BodyProfile& profile) -> bool {
  return can_stand_on(current_pathfinder(), position, profile);
}

auto penetration(const QVector3D& position, const BodyProfile& profile) -> float {
  auto* pathfinder = current_pathfinder();
  float deepest = facade_penetration(pathfinder, position.x(), position.z(), profile);
  if (pathfinder == nullptr) {
    return deepest;
  }
  float const radius = profile.clearance();
  sweep_body_circle(
      *pathfinder, position, profile, radius, [&deepest](float depth) -> bool {
        deepest = std::max(deepest, depth);
        return true;
      });
  return deepest;
}

auto clears_buildings(const QVector3D& from,
                      const QVector3D& to,
                      const BodyProfile& profile) -> bool {
  if (profile.feet) {
    return LedGround::clears_buildings(
        from, to, profile.radius, *profile.feet, profile.rider_lift);
  }
  auto const& field = registry().solid_bodies();
  PlanarPoint const start{from.x(), from.z()};
  PlanarPoint const end{to.x(), to.z()};
  bool clear = true;
  field.for_each_within((start + end) * 0.5F,
                        std::abs(end.x - start.x) * 0.5F + profile.radius,
                        std::abs(end.z - start.z) * 0.5F + profile.radius,
                        [&](std::uint32_t index) {
                          clear = clear && open_disc_share(field.boxes()[index],
                                                           start,
                                                           end,
                                                           profile.radius) >= 1.0F;
                        });
  for (auto const& gate : GateService::blockers()) {
    if (open_disc_share(gate.grates.ground, start, end, profile.radius) < 1.0F) {
      return false;
    }
  }
  return clear;
}

auto can_traverse(const QVector3D& from,
                  const QVector3D& to,
                  const BodyProfile& profile) -> bool {
  Engine::Core::count_nav(Engine::Core::NavCounter::SegmentTests);
  if (GateService::blocks_move(from, to) || !clears_buildings(from, to, profile)) {
    return false;
  }
  auto* pathfinder = current_pathfinder();
  if (profile.feet.has_value() && LedGround::refuses_step(from, to, *profile.feet)) {
    return false;
  }

  QVector3D const delta = to - from;
  float const length = Game::Systems::planar_length(delta.x(), delta.z());
  // Sample the varying height of stairs and openings independently of the
  // resolution of the route grid. Individual blocks were swept above.
  float const spacing = profile.feet || !pathfinder
                            ? 0.10F
                            : std::max(0.2F, pathfinder->grid_cell_size() * 0.35F);
  int const samples = std::max(1, static_cast<int>(std::ceil(length / spacing)));
  for (int sample = 0; sample <= samples; ++sample) {
    float const t = static_cast<float>(sample) / static_cast<float>(samples);
    if (!can_stand_on(pathfinder, from + (delta * t), profile)) {
      return false;
    }
  }
  return true;
}

auto nearest_standable(const QVector3D& position,
                       const BodyProfile& profile,
                       float max_search_radius,
                       const std::optional<QVector3D>& approach_from,
                       const std::function<bool(const QVector3D&)>& accept)
    -> std::optional<QVector3D> {
  Engine::Core::NavScope const scope(
      Engine::Core::NavCounter::NearestStandableSearches);
  auto* pathfinder = current_pathfinder();
  if (can_stand_on(pathfinder, position, profile) && (!accept || accept(position))) {
    return position;
  }
  if (pathfinder == nullptr) {
    return std::nullopt;
  }

  Point const origin = pathfinder->world_to_grid(position.x(), position.z());
  int const max_rings =
      std::max(1,
               static_cast<int>(std::ceil(
                   max_search_radius / std::max(0.01F, pathfinder->grid_cell_size()))));

  std::optional<QVector3D> best;
  float best_score = std::numeric_limits<float>::max();
  for (int ring = 1; ring <= max_rings; ++ring) {
    for_each_ring_cell(ring, [&](int dx, int dz) {
      Point const cell{origin.x + dx, origin.y + dz};
      Engine::Core::count_nav(Engine::Core::NavCounter::NearestStandableCellsScanned);
      QVector3D const candidate = pathfinder->grid_to_world(cell);
      float score = (candidate - position).lengthSquared();
      if (approach_from.has_value()) {
        score += (candidate - *approach_from).lengthSquared() * 0.25F;
      }
      if (score >= best_score || !can_stand_on(pathfinder, candidate, profile) ||
          (accept && !accept(candidate))) {
        return;
      }
      best_score = score;
      best = candidate;
    });
    // For a constrained exit a corner of this ring can be further away
    // than a face of the next. Keep the existing first-ring placement rule
    // for ordinary orders.
    float const next = (static_cast<float>(ring) + 0.5F) * pathfinder->grid_cell_size();
    if (best && (!accept || best_score <= next * next)) {
      break;
    }
  }
  return best;
}

auto standing_point_around(const QVector3D& target,
                           float preferred_bearing_radians,
                           float distance,
                           const BodyProfile& profile) -> std::optional<QVector3D> {
  auto const samples = static_cast<int>(k_bearing_samples);

  for (int step = 0; step <= samples / 2; ++step) {
    for (int sign : {1, -1}) {
      if (step == 0 && sign < 0) {
        continue;
      }
      float const bearing =
          preferred_bearing_radians +
          (static_cast<float>(sign * step) * k_two_pi / static_cast<float>(samples));
      for (float scale : {1.0F, 0.85F, 1.2F}) {
        QVector3D const candidate(target.x() + (std::cos(bearing) * distance * scale),
                                  target.y(),
                                  target.z() + (std::sin(bearing) * distance * scale));
        if (!can_stand(candidate, profile)) {
          continue;
        }
        if (!can_traverse(candidate, target, profile)) {
          continue;
        }
        return candidate;
      }
    }
  }
  return std::nullopt;
}

} // namespace Game::Systems::Walkability
