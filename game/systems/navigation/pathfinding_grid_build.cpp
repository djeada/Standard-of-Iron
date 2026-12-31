#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>
#include <utility>
#include <vector>

#include "game/core/nav_profile.h"
#include "gate_service.h"
#include "map/bridge_geometry.h"
#include "map/forest_outline.h"
#include "map/scatter/world_prop_clearance_index.h"
#include "map/terrain.h"
#include "map/terrain_service.h"
#include "pathfinding.h"
#include "standing_room.h"
#include "systems/building_collision_registry.h"

namespace Game::Systems {

namespace {
auto hill_entrance_opens_cell(const Game::Map::TerrainHeightMap& height_map,
                              Game::Map::TerrainType terrain_type,
                              int x,
                              int z) -> bool {
  return height_map.isHillEntrance(x, z) &&
         terrain_type != Game::Map::TerrainType::Mountain &&
         !Game::Map::is_water_terrain(terrain_type);
}

} // namespace

auto Pathfinding::terrain_cell_value(const Game::Map::TerrainService& terrain_service,
                                     const Game::Map::TerrainHeightMap* height_map,
                                     int x,
                                     int z) -> CellValue {
  if (height_map == nullptr || x < 0 || x >= height_map->get_width() || z < 0 ||
      z >= height_map->get_height()) {
    return Pathfinding::CellValue::Blocked;
  }

  Game::Map::TerrainType const terrain_type = terrain_service.get_terrain_type(x, z);
  if (terrain_type == Game::Map::TerrainType::Mountain) {
    return Pathfinding::CellValue::Blocked;
  }

  if (height_map->isBridgeCell(x, z) || height_map->is_ford_cell(x, z) ||
      hill_entrance_opens_cell(*height_map, terrain_type, x, z)) {
    return Pathfinding::CellValue::Walkable;
  }

  if (Game::Map::is_water_terrain(terrain_type)) {
    return height_map->isBridgeCenterline(x, z) ? Pathfinding::CellValue::Walkable
                                                : Pathfinding::CellValue::Blocked;
  }

  return terrain_service.is_walkable(x, z) ? Pathfinding::CellValue::Walkable
                                           : Pathfinding::CellValue::Blocked;
}

void Pathfinding::update_region(int min_x, int max_x, int min_z, int max_z) {
  Engine::Core::count_nav(
      Engine::Core::NavCounter::DirtyCellsRebuilt,
      static_cast<std::uint64_t>(std::max(0, max_x - min_x + 1)) *
          static_cast<std::uint64_t>(std::max(0, max_z - min_z + 1)));

  auto& terrain_service = *m_terrain;
  const Game::Map::TerrainHeightMap* height_map = nullptr;

  if (terrain_service.is_initialized()) {
    height_map = terrain_service.get_height_map();
  }

  for (int z = min_z; z <= max_z; ++z) {
    for (int x = min_x; x <= max_x; ++x) {
      CellValue const value =
          terrain_service.is_initialized()
              ? terrain_cell_value(terrain_service, height_map, x, z)
              : CellValue::Walkable;
      m_navigation_grid.set(x, z, value);
    }
  }

  apply_forest_cells(min_x, max_x, min_z, max_z);

  std::vector<CellValue> base;
  base.reserve(static_cast<std::size_t>(max_x - min_x + 3) *
               static_cast<std::size_t>(max_z - min_z + 3));
  for (int z = min_z - 1; z <= max_z + 1; ++z) {
    for (int x = min_x - 1; x <= max_x + 1; ++x) {

      bool const slope =
          x >= 0 && z >= 0 && x < m_width && z < m_height &&
          terrain_service.is_initialized() &&
          terrain_service.get_terrain_type(x, z) == Game::Map::TerrainType::Hill &&
          terrain_cell_value(terrain_service, height_map, x, z) == CellValue::Blocked;
      base.push_back(slope ? CellValue::Blocked : CellValue::Walkable);
    }
  }

  auto& registry = building_collisions();
  registry.for_each_building_in_region(
      static_cast<float>(min_x) + m_grid_offset_x,
      static_cast<float>(max_x) + m_grid_offset_x,
      static_cast<float>(min_z) + m_grid_offset_z,
      static_cast<float>(max_z) + m_grid_offset_z,
      [this, min_x, max_x, min_z, max_z](BuildingFootprint const& building) {
        apply_building_cells(building, min_x, max_x, min_z, max_z);
      });

  open_padding_lanes(base, min_x, max_x, min_z, max_z);
  force_navigation_passages_walkable(min_x, max_x, min_z, max_z);
  force_map_passage_cells_walkable(min_x, max_x, min_z, max_z);
  // Whatever stands on a ramp, a bridge or in a doorway is in the way there too.
  CellRange const region{
      .min_x = min_x, .max_x = max_x, .min_z = min_z, .max_z = max_z};
  apply_props(region);
  close_cells_without_room(region);
  apply_gate_blocker_cells(min_x, max_x, min_z, max_z);

  rebuild_elevation(min_x - 1, max_x + 1, min_z - 1, max_z + 1);
  rebuild_clearance(min_x - 1, max_x + 1, min_z - 1, max_z + 1);
}

void Pathfinding::apply_gate_blocker_cells(int min_x, int max_x, int min_z, int max_z) {
  for (int const index : closed_gate_cells(min_x, max_x, min_z, max_z)) {
    Point const cell = to_point(index);
    m_navigation_grid.set(cell.x, cell.y, CellValue::Blocked);
  }
}

auto Pathfinding::gate_cells(const GateBlocker& gate) const -> CellRange {
  return cells_covering((gate.min_x + gate.max_x) * 0.5F,
                        (gate.min_z + gate.max_z) * 0.5F,
                        (gate.max_x - gate.min_x) * 0.5F,
                        (gate.max_z - gate.min_z) * 0.5F);
}

auto Pathfinding::closed_gate_cells(int min_x,
                                    int max_x,
                                    int min_z,
                                    int max_z) const -> std::vector<int> {
  std::vector<int> cells;
  if (!clamp_to_grid(min_x, max_x, min_z, max_z)) {
    return cells;
  }
  for (auto const& blocker : GateService::blockers()) {
    auto const range = gate_cells(blocker);
    for (int grid_z = std::max(range.min_z, min_z);
         grid_z <= std::min(range.max_z, max_z);
         ++grid_z) {
      for (int grid_x = std::max(range.min_x, min_x);
           grid_x <= std::min(range.max_x, max_x);
           ++grid_x) {
        cells.push_back(to_index(grid_x, grid_z));
      }
    }
  }
  std::sort(cells.begin(), cells.end());
  return cells;
}

void Pathfinding::force_navigation_passages_walkable(int min_x,
                                                     int max_x,
                                                     int min_z,
                                                     int max_z) {
  if (!clamp_to_grid(min_x, max_x, min_z, max_z)) {
    return;
  }

  constexpr float k_touch_epsilon = 1.0e-3F;

  auto const& registry = building_collisions();
  for (const auto& passage : registry.navigation_passages()) {
    auto const range = cells_covering(
        passage.center_x, passage.center_z, passage.width * 0.5F, passage.depth * 0.5F);
    for (int grid_z = std::max(range.min_z, min_z);
         grid_z <= std::min(range.max_z, max_z);
         ++grid_z) {
      for (int grid_x = std::max(range.min_x, min_x);
           grid_x <= std::min(range.max_x, max_x);
           ++grid_x) {
        auto const cell = cell_range_world_bounds(
            {.min_x = grid_x, .max_x = grid_x, .min_z = grid_z, .max_z = grid_z});
        if (registry.is_rect_overlapping_blocking_building(cell.min_x + k_touch_epsilon,
                                                           cell.max_x - k_touch_epsilon,
                                                           cell.min_z + k_touch_epsilon,
                                                           cell.max_z - k_touch_epsilon,
                                                           passage.source_entity_id)) {
          continue;
        }
        m_navigation_grid.set(grid_x, grid_z, CellValue::Walkable);
      }
    }
  }
}

auto Pathfinding::building_cell_ranges(const BuildingFootprint& building) const
    -> BuildingCellRanges {
  auto const cells_under = [this](const TurnedBox& ground) {
    return cells_covering(
        ground.center_x, ground.center_z, ground.half_x, ground.half_z);
  };
  return {.hard = cells_under(ground_of(building, 0.0F)),
          .padded = cells_under(ground_of(building, building.grid_padding))};
}

void Pathfinding::apply_building_cells(
    const BuildingFootprint& building, int min_x, int max_x, int min_z, int max_z) {
  if (!building.blocks_navigation) {
    return;
  }

  auto const ranges = building_cell_ranges(building);
  auto const& range = ranges.padded;
  auto const& registry = building_collisions();
  bool const soft_padding = !building.wall_link && !building.wall_tower;
  bool const arch = building.roof.hall == Game::Units::LandmarkWalk::Hall::Arch;
  int const from_x = std::max({range.min_x, min_x, 0});
  int const to_x = std::min({range.max_x, max_x, m_width - 1});
  int const from_z = std::max({range.min_z, min_z, 0});
  int const to_z = std::min({range.max_z, max_z, m_height - 1});
  for (int grid_z = from_z; grid_z <= to_z; ++grid_z) {
    for (int grid_x = from_x; grid_x <= to_x; ++grid_x) {
      // Leave room to turn into a single-file gate. Only a neighbouring lot's
      // margin yields here. Its solid footprint and the gateposts still block.
      if (soft_padding && !ranges.hard.covers({grid_x, grid_z})) {
        auto const at = grid_to_world({grid_x, grid_z});
        if (registry.point_in_navigation_passage(at.x(), at.z())) {
          continue;
        }
      }
      if (arch) {
        // Preserve the street and any other blockers already in the opening.
        auto const body = body_box_of(building);
        auto const local =
            body.local({.x = static_cast<float>(grid_x) + m_grid_offset_x,
                        .z = static_cast<float>(grid_z) + m_grid_offset_z});
        float const half_cell =
            (std::abs(body.cosine) + std::abs(body.sine)) * grid_cell_size() * 0.5F;
        if (std::abs(local.x) + half_cell <=
            Game::Units::LandmarkWalk::Arch::k_half_opening) {
          continue;
        }
      }
      m_navigation_grid.set(grid_x, grid_z, CellValue::Blocked);
    }
  }
}

namespace {

auto range_contains(const CellRange& range, int x, int z) -> bool {
  return x >= range.min_x && x <= range.max_x && z >= range.min_z && z <= range.max_z;
}

} // namespace

void Pathfinding::open_padding_lanes(
    const std::vector<CellValue>& base, int min_x, int max_x, int min_z, int max_z) {
  if (std::find(base.begin(), base.end(), CellValue::Blocked) == base.end()) {
    return;
  }
  struct Blocker {
    CellRange hard;
    CellRange padded;
    bool soft_padding;
  };
  std::vector<Blocker> blockers;
  building_collisions().for_each_building_in_region(
      static_cast<float>(min_x - 2) + m_grid_offset_x,
      static_cast<float>(max_x + 2) + m_grid_offset_x,
      static_cast<float>(min_z - 2) + m_grid_offset_z,
      static_cast<float>(max_z + 2) + m_grid_offset_z,
      [this, &blockers](const BuildingFootprint& building) {
        if (!building.blocks_navigation) {
          return;
        }
        auto const ranges = building_cell_ranges(building);
        blockers.push_back(
            {.hard = ranges.hard,
             .padded = ranges.padded,
             .soft_padding = !building.wall_link && !building.wall_tower});
      });
  if (blockers.empty()) {
    return;
  }

  int const span_x = max_x - min_x + 3;
  auto const base_blocked = [&](int x, int z) {
    if (x < 0 || z < 0 || x >= m_width || z >= m_height) {
      return false;
    }
    int const index = (z - (min_z - 1)) * span_x + (x - (min_x - 1));
    return base[static_cast<std::size_t>(index)] == CellValue::Blocked;
  };

  std::vector<Point> lanes;
  for (int z = min_z; z <= max_z; ++z) {
    for (int x = min_x; x <= max_x; ++x) {
      if (m_navigation_grid.get(x, z) != CellValue::Blocked) {
        continue;
      }
      // Only padding beside an impassable slope can become a lane. Rule
      // out other cells before consulting the region's building list.
      bool opens = false;
      for (int dz = -1; dz <= 1 && !opens; ++dz) {
        for (int dx = -1; dx <= 1 && !opens; ++dx) {
          opens = (dx != 0 || dz != 0) && base_blocked(x + dx, z + dz);
        }
      }
      if (!opens || !is_terrain_walkable(x, z)) {
        continue;
      }
      bool soft_only = false;
      for (const auto& blocker : blockers) {
        if (!range_contains(blocker.padded, x, z)) {
          continue;
        }
        // A wall or a solid footprint always wins, even if a different
        // building contributes soft padding to the same cell.
        if (!blocker.soft_padding || range_contains(blocker.hard, x, z)) {
          soft_only = false;
          break;
        }
        soft_only = true;
      }
      if (soft_only) {
        lanes.push_back({x, z});
      }
    }
  }
  for (const auto& cell : lanes) {
    m_navigation_grid.set(cell.x, cell.y, CellValue::Walkable);
  }
}

void Pathfinding::force_map_passage_cells_walkable(int min_x,
                                                   int max_x,
                                                   int min_z,
                                                   int max_z) {
  auto& terrain_service = *m_terrain;
  if (!terrain_service.is_initialized()) {
    return;
  }

  const auto* height_map = terrain_service.get_height_map();
  if (height_map == nullptr) {
    return;
  }

  if (!clamp_to_grid(min_x, max_x, min_z, max_z)) {
    return;
  }

  constexpr float k_touch_epsilon = 1.0e-3F;
  auto const& registry = building_collisions();

  for (int z = min_z; z <= max_z; ++z) {
    for (int x = min_x; x <= max_x; ++x) {
      if (m_navigation_grid.get(x, z) == CellValue::Walkable) {
        continue;
      }
      if (!height_map->isBridgeCell(x, z) && !height_map->isBridgeCenterline(x, z) &&
          !hill_entrance_opens_cell(
              *height_map, terrain_service.get_terrain_type(x, z), x, z)) {
        continue;
      }

      auto const cell =
          cell_range_world_bounds({.min_x = x, .max_x = x, .min_z = z, .max_z = z});
      if (registry.is_rect_overlapping_blocking_building(cell.min_x + k_touch_epsilon,
                                                         cell.max_x - k_touch_epsilon,
                                                         cell.min_z + k_touch_epsilon,
                                                         cell.max_z -
                                                             k_touch_epsilon)) {
        continue;
      }
      m_navigation_grid.set(x, z, CellValue::Walkable);
    }
  }
}

namespace {

auto value_of(Game::Map::WorldProp::Type type) -> Pathfinding::CellValue {
  using CellValue = Pathfinding::CellValue;
  if (Game::Map::is_tree_world_prop_type(type)) {
    return CellValue::Tree;
  }
  if (Game::Map::is_boulder_world_prop_type(type)) {
    return CellValue::Boulder;
  }
  return Game::Map::is_iron_ore_world_prop_type(type) ? CellValue::IronOre
                                                      : CellValue::Occupied;
}

} // namespace

auto Pathfinding::cells_near(const Game::Map::WorldProp& prop) const -> CellRange {
  float const reach =
      Game::Map::world_prop_navigation_bounding_radius(prop.type, prop.scale) +
      k_person_body_radius;
  return cells_covering(prop.x, prop.z, reach, reach);
}

void Pathfinding::cover_cells(const Game::Map::WorldProp& prop,
                              const CellRange& region) {
  auto const cells = cells_near(prop).within(region);
  for (int z = cells.min_z; z <= cells.max_z; ++z) {
    for (int x = cells.min_x; x <= cells.max_x; ++x) {
      auto const here = grid_to_world({x, z});
      bool const covered = Game::Map::world_prop_blocks_navigation_at(
          prop.type, prop.scale, prop.rotation, here.x() - prop.x, here.z() - prop.z);
      // A prop beside a road never walls it off.
      if (covered && !is_resource(cell_value(x, z)) &&
          !m_terrain->is_point_on_road(here.x(), here.z())) {
        m_navigation_grid.set(x, z, value_of(prop.type));
      }
    }
  }
}

void Pathfinding::apply_props(const CellRange& region) {
  // No prop covers a cell further from its box than this.
  constexpr float k_reach = 4.0F;
  auto const area = cell_range_world_bounds(region);
  std::vector<std::uint32_t> near;
  m_props->ground().for_each_within(
      area.middle(),
      area.half_x() + k_reach,
      area.half_z() + k_reach,
      [&near](std::uint32_t index) { near.push_back(index); });
  std::ranges::sort(near);

  auto const& props = m_props->props();
  for (auto const index : near) {
    cover_cells(props[index], region);
  }
  // The cell under its middle is named after a prop: whoever works it looks there.
  for (auto const index : near) {
    Point const cell = world_to_grid(props[index].x, props[index].z);
    if (region.covers(cell)) {
      m_navigation_grid.set(cell.x, cell.y, value_of(props[index].type));
    }
  }
}

void Pathfinding::close_cells_without_room(const CellRange& region) {
  StandingRoom const room(m_terrain);
  auto const close = [&](PlanarPoint middle, float half_x, float half_z) {
    auto const cells =
        cells_covering(middle.x, middle.z, half_x, half_z).within(region);
    for (int z = cells.min_z; z <= cells.max_z; ++z) {
      for (int x = cells.min_x; x <= cells.max_x; ++x) {
        auto const here = grid_to_world({x, z});
        if (is_walkable(x, z) &&
            !room.for_one_man(here.x(), here.z(), m_grid_cell_size * 0.5F) &&
            !m_terrain->is_point_on_road(here.x(), here.z())) {
          m_navigation_grid.set(x, z, CellValue::Occupied);
        }
      }
    }
  };

  auto const area = cell_range_world_bounds(region);
  for (auto const* drawn :
       {&m_props->ground(), &building_collisions().solid_bodies()}) {
    drawn->for_each_within(area.middle(),
                           area.half_x() + k_person_body_radius,
                           area.half_z() + k_person_body_radius,
                           [&](std::uint32_t index) {
                             auto const& box = drawn->boxes()[index];
                             close({.x = box.center_x, .z = box.center_z},
                                   box.bounds_half_x() + k_person_body_radius,
                                   box.bounds_half_z() + k_person_body_radius);
                           });
  }

  auto const* ground = m_terrain->get_height_map();
  if (ground == nullptr) {
    return;
  }
  for (auto const& bridge : ground->get_bridges()) {
    // Its rails spread at both ends.
    float const flare =
        bridge.width + Game::Map::bridge_visual_landing_run(bridge.width);
    auto const middle = (bridge.start + bridge.end) * 0.5F;
    auto const half = (bridge.end - bridge.start) * 0.5F;
    close({.x = middle.x(), .z = middle.z()},
          std::abs(half.x()) + flare,
          std::abs(half.z()) + flare);
  }
}

auto Pathfinding::ground_of_changed_props(
    const Game::Map::WorldPropClearanceIndex& now) const -> std::vector<DirtyRegion> {
  auto const is_same = [](const Game::Map::WorldProp& was,
                          const Game::Map::WorldProp& is) {
    return was.type == is.type && was.x == is.x && was.z == is.z &&
           was.scale == is.scale && was.rotation == is.rotation;
  };
  std::vector<DirtyRegion> changed;
  auto const note = [&](const Game::Map::WorldProp& prop) {
    auto cells = cells_near(prop);
    if (clamp_to_grid(cells.min_x, cells.max_x, cells.min_z, cells.max_z)) {
      changed.emplace_back(cells.min_x, cells.max_x, cells.min_z, cells.max_z);
    }
  };
  // Props are only ever taken out of the list or added at its end.
  auto next = now.props().begin();
  for (auto const& prop : m_props->props()) {
    if (next != now.props().end() && is_same(prop, *next)) {
      ++next;
    } else {
      note(prop);
    }
  }
  std::for_each(next, now.props().end(), note);
  return changed;
}

void Pathfinding::rebuild_forest_index() {
  m_forest_cells.assign(
      static_cast<std::size_t>(m_width) * static_cast<std::size_t>(m_height), false);

  m_forest_region.assign(m_forest_cells.size(), 0U);

  auto& terrain_service = *m_terrain;
  if (!terrain_service.is_initialized() || terrain_service.forests().empty()) {
    return;
  }

  const auto* height_map = terrain_service.get_height_map();
  float const tile_size =
      height_map != nullptr ? std::max(height_map->get_tile_size(), 0.0001F) : 1.0F;
  bool const world_space =
      terrain_service.coord_system() == Game::Map::CoordSystem::World;

  for (auto const& forest : terrain_service.forests()) {
    float center_x = forest.x;
    float center_z = forest.z;
    float radius = forest.radius;
    if (world_space) {
      center_x = forest.x / tile_size - m_grid_offset_x;
      center_z = forest.z / tile_size - m_grid_offset_z;
      radius = forest.radius / tile_size;
    }

    float const reach = radius * Game::Map::k_forest_outline_reach;
    int const min_x = std::max(0, static_cast<int>(std::floor(center_x - reach)));
    int const max_x =
        std::min(m_width - 1, static_cast<int>(std::ceil(center_x + reach)));
    int const min_z = std::max(0, static_cast<int>(std::floor(center_z - reach)));
    int const max_z =
        std::min(m_height - 1, static_cast<int>(std::ceil(center_z + reach)));

    for (int grid_z = min_z; grid_z <= max_z; ++grid_z) {
      for (int grid_x = min_x; grid_x <= max_x; ++grid_x) {
        float const dx = static_cast<float>(grid_x) - center_x;
        float const dz = static_cast<float>(grid_z) - center_z;
        float const edge =
            radius * Game::Map::forest_outline_scale(forest.outline_seed, dx, dz);
        if (dx * dx + dz * dz > edge * edge) {
          continue;
        }

        QVector3D const world = grid_to_world({grid_x, grid_z});
        if (terrain_service.is_point_on_road(world.x(), world.z())) {
          continue;
        }
        if (height_map != nullptr && height_map->is_fields(grid_x, grid_z)) {
          continue;
        }
        m_forest_cells[static_cast<std::size_t>(to_index(grid_x, grid_z))] = true;
      }
    }
  }
  label_forest_regions();
}

void Pathfinding::label_forest_regions() {
  // Eight-connected flood fill over the authored forest ground, in row order,
  // so the same map always numbers its woods the same way. Cells a building
  // later claims keep their label: the wood around a house is still one wood.
  std::uint32_t next_region = 0U;
  std::vector<int> frontier;
  for (int grid_z = 0; grid_z < m_height; ++grid_z) {
    for (int grid_x = 0; grid_x < m_width; ++grid_x) {
      auto const seed = static_cast<std::size_t>(to_index(grid_x, grid_z));
      if (!m_forest_cells[seed] || m_forest_region[seed] != 0U) {
        continue;
      }
      ++next_region;
      m_forest_region[seed] = next_region;
      frontier.assign(1, static_cast<int>(seed));
      while (!frontier.empty()) {
        int const cell = frontier.back();
        frontier.pop_back();
        int const cell_x = cell % m_width;
        int const cell_z = cell / m_width;
        for (int dz = -1; dz <= 1; ++dz) {
          for (int dx = -1; dx <= 1; ++dx) {
            int const nx = cell_x + dx;
            int const nz = cell_z + dz;
            if ((dx == 0 && dz == 0) || !in_bounds(nx, nz)) {
              continue;
            }
            auto const neighbour = static_cast<std::size_t>(to_index(nx, nz));
            if (m_forest_cells[neighbour] && m_forest_region[neighbour] == 0U) {
              m_forest_region[neighbour] = next_region;
              frontier.push_back(static_cast<int>(neighbour));
            }
          }
        }
      }
    }
  }
}

void Pathfinding::apply_forest_cells(int min_x, int max_x, int min_z, int max_z) {
  if (m_forest_cells.empty()) {
    return;
  }
  for (int grid_z = min_z; grid_z <= max_z; ++grid_z) {
    for (int grid_x = min_x; grid_x <= max_x; ++grid_x) {
      auto const index = static_cast<std::size_t>(to_index(grid_x, grid_z));
      if (index >= m_forest_cells.size() || !m_forest_cells[index]) {
        continue;
      }

      if (m_navigation_grid.get(grid_x, grid_z) == CellValue::Walkable) {
        m_navigation_grid.set(grid_x, grid_z, CellValue::Forest);
      }
    }
  }
}

void Pathfinding::update_navigation_grid() {
  auto& terrain_service = *m_terrain;
  std::uint64_t const terrain_topology_revision =
      terrain_service.navigation_topology_revision();
  std::uint64_t const world_props_revision =
      terrain_service.is_initialized() ? terrain_service.world_props_revision() : 0;
  if (terrain_topology_revision !=
          m_applied_terrain_topology_revision.load(std::memory_order_acquire) ||
      world_props_revision !=
          m_applied_world_props_revision.load(std::memory_order_acquire)) {
    m_navigation_grid_dirty.store(true, std::memory_order_release);
  }

  if (!m_navigation_grid_dirty.load(std::memory_order_acquire)) {
    return;
  }

  std::unique_lock<std::shared_mutex> const lock(m_navigation_mutex);

  if (!m_navigation_grid_dirty.load(std::memory_order_acquire)) {
    return;
  }

  if (terrain_topology_revision !=
      m_applied_terrain_topology_revision.load(std::memory_order_acquire)) {
    rebuild_forest_index();
    std::lock_guard<std::mutex> const dirty_lock(m_dirty_mutex);
    m_full_update_required = true;
  }
  if (world_props_revision !=
      m_applied_world_props_revision.load(std::memory_order_acquire)) {
    auto props = Game::Map::shared_world_prop_clearance_index(terrain_service);
    auto const changed = ground_of_changed_props(*props);
    m_props = std::move(props);
    std::lock_guard<std::mutex> const dirty_lock(m_dirty_mutex);
    m_dirty_regions.insert(m_dirty_regions.end(), changed.begin(), changed.end());
  }
  Engine::Core::count_nav(Engine::Core::NavCounter::GridRebuilds);
  const DirtyRegion rebuilt = process_dirty_regions();
  m_applied_terrain_topology_revision.store(terrain_topology_revision,
                                            std::memory_order_release);
  m_applied_world_props_revision.store(world_props_revision, std::memory_order_release);
  m_navigation_revision.fetch_add(1, std::memory_order_release);
  note_navigation_change(rebuilt.min_x, rebuilt.max_x, rebuilt.min_z, rebuilt.max_z);

  m_navigation_grid_dirty.store(false, std::memory_order_release);
}

void Pathfinding::prewarm_navigation() {
  update_navigation_grid();
  for (std::size_t index = 0; index < k_passability_count; ++index) {
    (void)region_of(Point{}, static_cast<Passability>(index));
  }
}
} // namespace Game::Systems
