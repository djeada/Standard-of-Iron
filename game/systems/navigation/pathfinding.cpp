#include "pathfinding.h"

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
#include "game/util/planar_math.h"
#include "gate_service.h"
#include "map/forest_outline.h"
#include "map/scatter/world_prop_clearance_index.h"
#include "map/terrain.h"
#include "map/terrain_service.h"
#include "systems/building_collision_registry.h"

namespace Game::Systems {

namespace {
constexpr std::uint8_t k_blocked = 1U;
constexpr std::uint8_t k_walkable = 2U;
} // namespace

Pathfinding::NavigationGrid::NavigationGrid(int width, int height)
    : m_width(std::max(width, 0))
    , m_height(std::max(height, 0))
    , m_cells(static_cast<std::size_t>(m_width) * static_cast<std::size_t>(m_height),
              static_cast<std::uint8_t>(CellValue::Walkable))
    , m_words_per_row(m_width / 64 + (m_width % 64 != 0))
    , m_occupied(static_cast<std::size_t>(m_words_per_row) * m_height) {
}

void Pathfinding::NavigationGrid::fill(CellValue value) {
  std::fill(m_cells.begin(), m_cells.end(), static_cast<std::uint8_t>(value));
  std::fill(m_occupied.begin(),
            m_occupied.end(),
            value == CellValue::Walkable ? 0U : ~std::uint64_t{0});
}

void Pathfinding::NavigationGrid::rebuild_occupancy() {
  std::fill(m_occupied.begin(), m_occupied.end(), 0U);
  for (int y = 0; y < m_height; ++y) {
    for (int x = 0; x < m_width; ++x) {
      if (at_unchecked(x, y) != CellValue::Walkable) {
        m_occupied[static_cast<std::size_t>(y) * m_words_per_row + x / 64] |=
            std::uint64_t{1} << (x % 64);
      }
    }
  }
}

auto Pathfinding::NavigationGrid::open_rectangle(int left,
                                                 int top,
                                                 int right,
                                                 int bottom) const -> bool {
  if (left < 0 || top < 0 || right >= m_width || bottom >= m_height) {
    return false;
  }
  constexpr auto all = ~std::uint64_t{0};
  const auto left_mask = all << (left % 64);
  const auto right_mask = all >> (63 - right % 64);
  const int first = left / 64;
  const int last = right / 64;
  const auto* row = m_occupied.data() + static_cast<std::size_t>(top) * m_words_per_row;
  for (int y = top; y <= bottom; ++y, row += m_words_per_row) {
    if (first == last) {
      if ((row[first] & left_mask & right_mask) != 0U) {
        return false;
      }
    } else {
      if ((row[first] & left_mask) != 0U || (row[last] & right_mask) != 0U) {
        return false;
      }
      for (int word = first + 1; word < last; ++word) {
        if (row[word] != 0U) {
          return false;
        }
      }
    }
  }
  return true;
}

auto Pathfinding::NavigationGrid::in_bounds(int x, int y) const -> bool {
  return x >= 0 && x < m_width && y >= 0 && y < m_height;
}

auto Pathfinding::NavigationGrid::get(int x, int y) const -> CellValue {
  if (!in_bounds(x, y)) {
    return CellValue::Blocked;
  }
  return at_unchecked(x, y);
}

void Pathfinding::NavigationGrid::set(int x, int y, CellValue value) {
  if (!in_bounds(x, y)) {
    return;
  }
  auto& previous = m_cells[static_cast<std::size_t>(y) * m_width + x];
  if (previous != static_cast<std::uint8_t>(value)) {
    previous = static_cast<std::uint8_t>(value);
    auto& word = m_occupied[static_cast<std::size_t>(y) * m_words_per_row + x / 64];
    const auto bit = std::uint64_t{1} << (x % 64);
    if (value == CellValue::Walkable) {
      word &= ~bit;
    } else {
      word |= bit;
    }
  }
}

Pathfinding::Pathfinding(int width, int height)
    : m_width(width)
    , m_height(height)
    , m_navigation_grid(width, height)
    , m_terrain(&Game::Map::TerrainService::instance())
    , m_terrain_walkable(std::make_unique<std::atomic<std::uint8_t>[]>(
          static_cast<std::size_t>(std::max(width, 0)) *
          static_cast<std::size_t>(std::max(height, 0))))
    , m_props(std::make_shared<const Game::Map::WorldPropClearanceIndex>()) {
  m_navigation_grid_dirty.store(true, std::memory_order_release);
}

Pathfinding::~Pathfinding() {
  release_search_buffers(this);
}

void Pathfinding::set_grid_offset(float offset_x, float offset_z) {
  m_grid_offset_x = offset_x;
  m_grid_offset_z = offset_z;
}

auto Pathfinding::world_to_grid(float world_x, float world_z) const -> Point {
  return {static_cast<int>(std::round(world_x - m_grid_offset_x)),
          static_cast<int>(std::round(world_z - m_grid_offset_z))};
}

auto Pathfinding::grid_to_world(const Point& grid_pos) const -> QVector3D {
  return {static_cast<float>(grid_pos.x) + m_grid_offset_x,
          0.0F,
          static_cast<float>(grid_pos.y) + m_grid_offset_z};
}

auto Pathfinding::cells_covering(float center_x,
                                 float center_z,
                                 float half_x,
                                 float half_z) const -> CellRange {

  constexpr float k_area_epsilon = 1.0e-4F;
  half_x = std::max(0.0F, half_x - k_area_epsilon);
  half_z = std::max(0.0F, half_z - k_area_epsilon);

  Point const low = world_to_grid(center_x - half_x, center_z - half_z);
  Point const high = world_to_grid(center_x + half_x, center_z + half_z);
  return {.min_x = std::min(low.x, high.x),
          .max_x = std::max(low.x, high.x),
          .min_z = std::min(low.y, high.y),
          .max_z = std::max(low.y, high.y)};
}

auto Pathfinding::cell_range_world_bounds(const CellRange& range) const -> WorldRect {
  QVector3D const low = grid_to_world({range.min_x, range.min_z});
  QVector3D const high = grid_to_world({range.max_x, range.max_z});
  float const half_cell = m_grid_cell_size * 0.5F;
  return {.min_x = low.x() - half_cell,
          .max_x = high.x() + half_cell,
          .min_z = low.z() - half_cell,
          .max_z = high.z() + half_cell};
}

void Pathfinding::set_obstacle(int x, int y, bool is_obstacle) {

  update_navigation_grid();

  std::unique_lock<std::shared_mutex> const lock(m_navigation_mutex);
  m_navigation_grid.set(x, y, is_obstacle ? CellValue::Blocked : CellValue::Walkable);

  rebuild_clearance(x - 1, x + 1, y - 1, y + 1);
  m_navigation_revision.fetch_add(1, std::memory_order_release);
  note_navigation_change(x - 1, x + 1, y - 1, y + 1);
}

auto Pathfinding::is_walkable(int x, int y, Passability passability) const -> bool {
  if (!in_bounds(x, y)) {
    return false;
  }
  auto const value = m_navigation_grid.at_unchecked(x, y);
  if (value == CellValue::Walkable) {
    return true;
  }
  return value == CellValue::Forest && passability == Passability::Light;
}

auto Pathfinding::is_forest(int x, int y) const -> bool {
  return cell_is(x, y, CellValue::Forest);
}

auto Pathfinding::forest_region(int x, int y) const -> std::uint32_t {
  if (!in_bounds(x, y) || !is_forest(x, y)) {
    return 0U;
  }
  auto const index = static_cast<std::size_t>(to_index(x, y));
  return index < m_forest_region.size() ? m_forest_region[index] : 0U;
}

auto Pathfinding::is_tree(int x, int y) const -> bool {
  return cell_is(x, y, CellValue::Tree);
}

auto Pathfinding::is_boulder(int x, int y) const -> bool {
  return cell_is(x, y, CellValue::Boulder);
}

auto Pathfinding::is_iron_ore(int x, int y) const -> bool {
  return cell_is(x, y, CellValue::IronOre);
}

auto Pathfinding::cell_value(int x, int y) const -> CellValue {
  return m_navigation_grid.get(x, y);
}

auto Pathfinding::is_occupied(int x, int y) const -> bool {
  auto const value = cell_value(x, y);
  return value == CellValue::Occupied || is_resource(value);
}

auto Pathfinding::is_terrain_walkable(int x, int y) const -> bool {
  if (x < 0 || x >= m_width || y < 0 || y >= m_height) {
    return false;
  }
  auto& terrain_service = *m_terrain;
  if (!terrain_service.is_initialized()) {
    return true;
  }

  std::uint64_t const revision = terrain_service.navigation_topology_revision();
  if (m_terrain_walkable_revision.load(std::memory_order_acquire) != revision) {
    const std::lock_guard<std::mutex> lock(m_terrain_walkable_mutex);
    if (m_terrain_walkable_revision.load(std::memory_order_relaxed) != revision) {
      std::size_t const cells =
          static_cast<std::size_t>(m_width) * static_cast<std::size_t>(m_height);
      for (std::size_t cell = 0; cell < cells; ++cell) {
        m_terrain_walkable[cell].store(0U, std::memory_order_relaxed);
      }
      m_terrain_walkable_revision.store(revision, std::memory_order_release);
    }
  }
  auto& known = m_terrain_walkable[static_cast<std::size_t>(y) *
                                       static_cast<std::size_t>(m_width) +
                                   static_cast<std::size_t>(x)];
  std::uint8_t answer = known.load(std::memory_order_relaxed);
  if (answer == 0U) {
    answer =
        terrain_cell_value(terrain_service, terrain_service.get_height_map(), x, y) ==
                CellValue::Walkable
            ? k_walkable
            : k_blocked;
    known.store(answer, std::memory_order_relaxed);
  }
  return answer == k_walkable;
}

auto Pathfinding::is_terrain_square_walkable(Point center, int radius) const -> bool {
  if (radius < 0 || center.x < radius || center.y < radius ||
      center.x >= m_width - radius || center.y >= m_height - radius) {
    return false;
  }
  if (!m_terrain->is_initialized()) {
    return true;
  }
  // The first lookup also refreshes the terrain map after a topology edit.
  // This query runs inside one simulation tick, like the point probes.
  if (!is_terrain_walkable(center.x, center.y)) {
    return false;
  }
  for (int z = center.y - radius; z <= center.y + radius; ++z) {
    const auto* row = m_terrain_walkable.get() + static_cast<std::size_t>(z) * m_width;
    for (int x = center.x - radius; x <= center.x + radius; ++x) {
      const auto cached = row[x].load(std::memory_order_relaxed);
      if (cached == k_blocked || (cached == 0U && !is_terrain_walkable(x, z))) {
        return false;
      }
    }
  }
  return true;
}

auto Pathfinding::is_terrain_segment_walkable(const QVector3D& from,
                                              const QVector3D& to) const -> bool {
  Point const start = world_to_grid(from.x(), from.z());
  float const length =
      Game::Systems::planar_length(to.x() - from.x(), to.z() - from.z());
  int const steps = std::max(1, static_cast<int>(std::ceil(length / 0.25F)));
  for (int i = 1; i <= steps; ++i) {
    float const t = static_cast<float>(i) / static_cast<float>(steps);
    Point const cell = world_to_grid(from.x() + (to.x() - from.x()) * t,
                                     from.z() + (to.z() - from.z()) * t);
    if ((cell.x != start.x || cell.y != start.y) &&
        !is_terrain_walkable(cell.x, cell.y)) {
      return false;
    }
  }
  return true;
}

auto Pathfinding::is_world_position_walkable(const QVector3D& world_position,
                                             Passability passability,
                                             float clearance_radius) const -> bool {
  Engine::Core::count_nav(Engine::Core::NavCounter::PositionTests);
  Point const grid = world_to_grid(world_position.x(), world_position.z());
  if (!is_walkable(grid.x, grid.y, passability)) {
    return false;
  }

  if (clearance_radius <= 0.0F) {
    return true;
  }

  float const radius = clearance_radius;
  float const half_cell = m_grid_cell_size * 0.5F;
  float const center_u = world_position.x() - m_grid_offset_x;
  float const center_v = world_position.z() - m_grid_offset_z;

  constexpr float k_gap_margin = 1.0e-4F;
  float const offset_from_cell =
      std::max(std::abs(center_u - static_cast<float>(grid.x)),
               std::abs(center_v - static_cast<float>(grid.y)));
  if (radius < 1.0F - offset_from_cell - half_cell - k_gap_margin) {
    return true;
  }

  // A body no wider than a cell can overlap at most the neighbour on
  // each near side and their shared corner. At a tie the opposite side
  // only touches the body. Keep the same strict overlap test as below.
  if (half_cell == 0.5F && radius <= half_cell) {
    int const near_x = grid.x + (center_u > static_cast<float>(grid.x) ? 1 : -1);
    int const near_z = grid.y + (center_v > static_cast<float>(grid.y) ? 1 : -1);
    CellGap const gap = cell_gap(center_u, center_v, near_x, near_z, half_cell);
    float const radius_sq = radius * radius;
    return (gap.u * gap.u >= radius_sq || is_walkable(near_x, grid.y, passability)) &&
           (gap.v * gap.v >= radius_sq || is_walkable(grid.x, near_z, passability)) &&
           (gap.squared() >= radius_sq || is_walkable(near_x, near_z, passability));
  }

  CellRange const box = body_cell_range(center_u, center_v, radius, half_cell);

  if (m_navigation_grid.open_rectangle(box.min_x, box.min_z, box.max_x, box.max_z)) {
    return true;
  }
  for (int cell_z = box.min_z; cell_z <= box.max_z; ++cell_z) {
    for (int cell_x = box.min_x; cell_x <= box.max_x; ++cell_x) {
      if (cell_x == grid.x && cell_z == grid.y) {
        continue;
      }
      if (is_walkable(cell_x, cell_z, passability)) {
        continue;
      }

      if (cell_gap(center_u, center_v, cell_x, cell_z, half_cell).squared() <
          radius * radius) {
        return false;
      }
    }
  }
  return true;
}

auto Pathfinding::is_open_ground_around(const QVector3D& middle,
                                        float reach) const -> bool {
  const Point low = world_to_grid(middle.x() - reach, middle.z() - reach);
  const Point high = world_to_grid(middle.x() + reach, middle.z() + reach);
  return m_navigation_grid.open_rectangle(low.x, low.y, high.x, high.y);
}

auto Pathfinding::is_world_segment_walkable(const QVector3D& from,
                                            const QVector3D& to,
                                            Passability passability,
                                            float clearance_radius) const -> bool {
  Engine::Core::count_nav(Engine::Core::NavCounter::SegmentTests);

  if (clearance_radius > 0.0F) {
    QVector3D const delta = to - from;
    float const length = Game::Systems::planar_length(delta.x(), delta.z());
    float const sample_spacing = std::max(0.2F, m_grid_cell_size * 0.35F);
    int const samples =
        std::max(1, static_cast<int>(std::ceil(length / sample_spacing)));
    const auto sample_at = [&](int sample) {
      const float t = static_cast<float>(sample) / static_cast<float>(samples);
      return from + delta * t;
    };
    // A linear segment is monotone on each axis. The first and last sample
    // therefore bound all intermediate centres. On the unit grid a body can
    // only overlap a cell whose centre is less than radius + 1 cells from the
    // rounded centre. Round outwards and leave the exact corner walk below
    // untouched. No cached answer survives an obstacle or gate change.
    constexpr int k_samples_per_block = 12;
    const bool group =
        samples >= 6 && m_grid_cell_size == 1.0F && clearance_radius <= 4.0F;
    const int pad = group ? static_cast<int>(std::ceil(clearance_radius + 0.5F)) : 0;
    for (int sample = 0; sample <= samples;) {
      const int last =
          group ? std::min(samples, sample + k_samples_per_block - 1) : samples;
      if (group) {
        const auto start = sample_at(sample);
        const auto finish = sample_at(last);
        const auto first_cell = world_to_grid(start.x(), start.z());
        const auto last_cell = world_to_grid(finish.x(), finish.z());
        if (in_bounds(first_cell.x, first_cell.y) &&
            in_bounds(last_cell.x, last_cell.y) &&
            m_navigation_grid.open_rectangle(std::min(first_cell.x, last_cell.x) - pad,
                                             std::min(first_cell.y, last_cell.y) - pad,
                                             std::max(first_cell.x, last_cell.x) + pad,
                                             std::max(first_cell.y, last_cell.y) +
                                                 pad)) {
          sample = last + 1;
          continue;
        }
      }
      for (; sample <= last; ++sample) {
        if (!is_world_position_walkable(
                sample_at(sample), passability, clearance_radius)) {
          return false;
        }
      }
    }
  }

  constexpr float k_boundary_epsilon = 1.0e-5F;

  if (!is_world_position_walkable(to, passability)) {
    return false;
  }

  float const start_u = from.x() - m_grid_offset_x + 0.5F;
  float const start_v = from.z() - m_grid_offset_z + 0.5F;
  float const end_u = to.x() - m_grid_offset_x + 0.5F;
  float const end_v = to.z() - m_grid_offset_z + 0.5F;

  int cell_x = static_cast<int>(std::floor(start_u));
  int cell_z = static_cast<int>(std::floor(start_v));
  int const end_x = static_cast<int>(std::floor(end_u));
  int const end_z = static_cast<int>(std::floor(end_v));

  float const delta_u = end_u - start_u;
  float const delta_v = end_v - start_v;

  int const step_x = delta_u > 0.0F ? 1 : (delta_u < 0.0F ? -1 : 0);
  int const step_z = delta_v > 0.0F ? 1 : (delta_v < 0.0F ? -1 : 0);

  auto next_boundary = [](float start, float delta, int step, int cell) -> float {
    if (step == 0) {
      return std::numeric_limits<float>::infinity();
    }
    float const boundary =
        step > 0 ? static_cast<float>(cell + 1) : static_cast<float>(cell);
    return (boundary - start) / delta;
  };

  float travel_x = next_boundary(start_u, delta_u, step_x, cell_x);
  float travel_z = next_boundary(start_v, delta_v, step_z, cell_z);
  float const stride_x =
      step_x == 0 ? std::numeric_limits<float>::infinity() : 1.0F / std::abs(delta_u);
  float const stride_z =
      step_z == 0 ? std::numeric_limits<float>::infinity() : 1.0F / std::abs(delta_v);

  constexpr float k_segment_end = 1.0F;

  int const max_steps = std::abs(end_x - cell_x) + std::abs(end_z - cell_z) + 2;
  for (int taken = 0; taken < max_steps; ++taken) {
    if (cell_x == end_x && cell_z == end_z) {
      return true;
    }

    if (std::min(travel_x, travel_z) >= k_segment_end - k_boundary_epsilon) {
      return true;
    }

    if (travel_x < travel_z - k_boundary_epsilon) {
      cell_x += step_x;
      travel_x += stride_x;
    } else if (travel_z < travel_x - k_boundary_epsilon) {
      cell_z += step_z;
      travel_z += stride_z;
    } else {

      if (!is_walkable(cell_x + step_x, cell_z, passability) ||
          !is_walkable(cell_x, cell_z + step_z, passability)) {
        return false;
      }
      cell_x += step_x;
      cell_z += step_z;
      travel_x += stride_x;
      travel_z += stride_z;
    }

    if (!is_walkable(cell_x, cell_z, passability)) {
      return false;
    }
  }

  return cell_x == end_x && cell_z == end_z;
}

auto Pathfinding::path_waypoint_world_position(const Point& path_cell) const
    -> QVector3D {
  return grid_to_world(path_cell);
}

auto Pathfinding::building_collisions() -> BuildingCollisionRegistry& {
  return BuildingCollisionRegistry::instance();
}

} // namespace Game::Systems
