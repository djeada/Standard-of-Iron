#include "walkability.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "game/core/nav_profile.h"
#include "game/map/bridge_geometry.h"
#include "game/map/scatter/world_prop_clearance_index.h"
#include "game/map/terrain.h"
#include "game/map/terrain_service.h"
#include "game/util/planar_math.h"
#include "gate_service.h"
#include "nav_grid.h"
#include "systems/building_collision_registry.h"

namespace Game::Systems::Walkability {

namespace {

using CellValue = Pathfinding::CellValue;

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

auto building_body_penetration(float x, float z, float radius) -> float {
  float deepest = 0.0F;
  registry().for_each_solid_body_near(
      x,
      z,
      std::max(radius, 0.0F),
      [x, z, radius, &deepest](
          float center_x, float center_z, float half_x, float half_z) {
        float const dx = x - std::clamp(x, center_x - half_x, center_x + half_x);
        float const dz = z - std::clamp(z, center_z - half_z, center_z + half_z);
        deepest = std::max(deepest, radius - Game::Systems::planar_length(dx, dz));
      });
  return std::max(0.0F, deepest);
}

auto bridge_parapet_penetration(const Pathfinding* pathfinder,
                                float x,
                                float z,
                                float radius) -> float {
  auto const* terrain = pathfinder != nullptr ? pathfinder->terrain_service() : nullptr;
  if (terrain == nullptr || !terrain->is_initialized()) {
    return 0.0F;
  }
  auto const* height_map = terrain->get_height_map();
  if (height_map == nullptr) {
    return 0.0F;
  }
  float deepest = 0.0F;
  for (auto const& bridge : height_map->get_bridges()) {
    deepest =
        std::max(deepest, Game::Map::bridge_parapet_penetration(bridge, x, z, radius));
  }
  return deepest;
}

auto prop_body_penetration(float x, float z, float radius) -> float {
  auto const props = Game::Map::shared_world_prop_clearance_index();
  return props != nullptr ? std::max(0.0F, props->overlap_depth(x, z, radius)) : 0.0F;
}

// A facade body (the commander) collides with what is drawn -- building
// bodies, bridge parapets and every solid prop as its turned box -- at his
// real radius, where everyone else stops at whole navigation cells.
auto facade_penetration(const Pathfinding* pathfinder,
                        float x,
                        float z,
                        float radius) -> float {
  return std::max({building_body_penetration(x, z, radius),
                   bridge_parapet_penetration(pathfinder, x, z, radius),
                   prop_body_penetration(x, z, radius)});
}

auto cell_is_open(const Pathfinding& pathfinder,
                  int grid_x,
                  int grid_z,
                  const BodyProfile& profile) -> bool {
  if (pathfinder.is_walkable(grid_x, grid_z, profile.passability)) {
    return true;
  }
  if (profile.scrambles_hill_slopes && pathfinder.is_scramble_slope(grid_x, grid_z)) {
    return true;
  }
  if (!profile.stops_at_building_facade) {
    return false;
  }

  if (!pathfinder.is_terrain_walkable(grid_x, grid_z)) {
    return false;
  }
  // Prop and building-padding cells are open to a facade body: the drawn
  // shapes in facade_penetration stop him instead.
  auto const value = pathfinder.cell_value(grid_x, grid_z);
  if (value == CellValue::Forest) {
    return false;
  }
  if (value == CellValue::Tree || value == CellValue::Boulder ||
      value == CellValue::IronOre || pathfinder.is_world_prop_cell(grid_x, grid_z)) {
    return true;
  }
  return padding_covers_cell(pathfinder, grid_x, grid_z);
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

    return building_body_penetration(position.x(), position.z(), profile.radius) <=
           0.0F;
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
  if (profile.stops_at_building_facade) {
    return facade_penetration(pathfinder, position.x(), position.z(), profile.radius) <=
           0.0F;
  }
  return true;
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
  float deepest =
      profile.stops_at_building_facade
          ? facade_penetration(pathfinder, position.x(), position.z(), profile.radius)
          : 0.0F;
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

auto slope_footing(const QVector3D& position) -> SlopeFooting {
  SlopeFooting footing;
  auto* pathfinder = current_pathfinder();
  auto const* terrain = pathfinder != nullptr ? pathfinder->terrain_service() : nullptr;
  if (terrain == nullptr || !terrain->is_initialized()) {
    return footing;
  }
  Point const cell = pathfinder->world_to_grid(position.x(), position.z());
  footing.on_slope = pathfinder->is_scramble_slope(cell.x, cell.y);
  if (!footing.on_slope) {
    return footing;
  }
  constexpr float k_probe = 0.5F;
  float const rise_x =
      terrain->get_terrain_height(position.x() + k_probe, position.z()) -
      terrain->get_terrain_height(position.x() - k_probe, position.z());
  float const rise_z =
      terrain->get_terrain_height(position.x(), position.z() + k_probe) -
      terrain->get_terrain_height(position.x(), position.z() - k_probe);
  QVector3D const uphill(rise_x, 0.0F, rise_z);
  float const rise = uphill.length();
  footing.grade = rise / (2.0F * k_probe);
  if (rise > 1.0e-4F) {
    footing.downhill = -uphill / rise;
  }
  return footing;
}

auto can_traverse(const QVector3D& from,
                  const QVector3D& to,
                  const BodyProfile& profile) -> bool {
  Engine::Core::count_nav(Engine::Core::NavCounter::SegmentTests);
  if (GateService::blocks_move(from, to)) {
    return false;
  }
  auto* pathfinder = current_pathfinder();
  if (pathfinder == nullptr) {
    return can_stand_on(nullptr, to, profile);
  }

  QVector3D const delta = to - from;
  float const length = Game::Systems::planar_length(delta.x(), delta.z());
  float const spacing = std::max(0.2F, pathfinder->grid_cell_size() * 0.35F);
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
                       const std::optional<QVector3D>& approach_from)
    -> std::optional<QVector3D> {
  Engine::Core::NavScope const scope(
      Engine::Core::NavCounter::NearestStandableSearches);
  auto* pathfinder = current_pathfinder();
  if (can_stand_on(pathfinder, position, profile)) {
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

  for (int ring = 1; ring <= max_rings; ++ring) {
    std::optional<QVector3D> best;
    float best_score = std::numeric_limits<float>::max();
    for_each_ring_cell(ring, [&](int dx, int dz) {
      Point const cell{origin.x + dx, origin.y + dz};
      Engine::Core::count_nav(Engine::Core::NavCounter::NearestStandableCellsScanned);
      QVector3D const candidate = pathfinder->grid_to_world(cell);
      if (!can_stand_on(pathfinder, candidate, profile)) {
        return;
      }
      float score = (candidate - position).lengthSquared();
      if (approach_from.has_value()) {

        score += (candidate - *approach_from).lengthSquared() * 0.25F;
      }
      if (score < best_score) {
        best_score = score;
        best = candidate;
      }
    });
    if (best.has_value()) {
      return best;
    }
  }
  return std::nullopt;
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
