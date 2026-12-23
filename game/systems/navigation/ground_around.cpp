#include "ground_around.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <ranges>

#include "systems/building_collision_registry.h"

namespace Game::Systems {

namespace {

constexpr int k_nearest_ground_cells = 15;
constexpr int k_not_reached = std::numeric_limits<int>::max();

constexpr int k_straight = 10;
constexpr int k_diagonal = 14;

// Further than any way there is on this side of it.
constexpr int k_through_a_gateway = 1'000'000;

// Walking round a house is still near; walking round to the next gate is not.
constexpr float k_detour = 1.5F;
constexpr float k_detour_slack_metres = 4.0F;

} // namespace

GroundAround::GroundAround(Pathfinding& grid,
                           const QVector3D& centre,
                           Pathfinding::Passability passability)
    : m_grid(grid)
    , m_passability(passability)
    , m_centre(centre) {
  grid.update_navigation_grid();
  Point const asked = grid.world_to_grid(centre.x(), centre.z());
  m_start = Pathfinding::find_nearest_walkable_point(
      asked, k_nearest_ground_cells, grid, passability);
  if (m_start != asked) {
    m_centre = grid.grid_to_world(m_start);
  }
  find_gateways();
}

auto GroundAround::holds(const QVector3D& place) -> bool {
  Point const cell = m_grid.world_to_grid(place.x(), place.z());
  auto const index = index_of(cell);
  if (!index) {
    return false;
  }
  if (is_straight_way_to(cell)) {
    return true;
  }
  float const straight = std::hypot(place.x() - m_centre.x(), place.z() - m_centre.z());
  auto const near =
      static_cast<int>((straight * k_detour + k_detour_slack_metres) *
                       static_cast<float>(k_straight) / m_grid.grid_cell_size());
  bool more = true;
  while (more && m_walked <= near && (m_walk.empty() || m_walk[*index] > near)) {
    more = walk_on();
  }
  return m_walk[*index] <= near;
}

auto GroundAround::nth(std::size_t n) -> std::optional<QVector3D> {
  while (m_ground.size() <= n) {
    if (!walk_on()) {
      return std::nullopt;
    }
  }
  return m_grid.grid_to_world(cell_at(m_ground[n]));
}

auto GroundAround::is_beyond_a_gateway(const QVector3D& ground) const -> bool {
  auto const index = index_of(m_grid.world_to_grid(ground.x(), ground.z()));
  return index && !m_walk.empty() && m_walk[*index] >= k_through_a_gateway;
}

auto GroundAround::index_of(const Point& cell) const -> std::optional<std::size_t> {
  int const across = cell.x - m_start.x + k_reach_cells;
  int const down = cell.y - m_start.y + k_reach_cells;
  if (across < 0 || across >= k_side_cells || down < 0 || down >= k_side_cells) {
    return std::nullopt;
  }
  return static_cast<std::size_t>(down * k_side_cells + across);
}

auto GroundAround::cell_at(std::size_t index) const -> Point {
  auto const cell = static_cast<int>(index);
  return {m_start.x - k_reach_cells + cell % k_side_cells,
          m_start.y - k_reach_cells + cell / k_side_cells};
}

auto GroundAround::is_open(const Point& cell) const -> bool {
  return m_grid.is_walkable(cell.x, cell.y, m_passability);
}

auto GroundAround::is_gateway(const Point& cell) const -> bool {
  return std::ranges::any_of(m_gateways,
                             [&](const auto& gateway) { return gateway.covers(cell); });
}

auto GroundAround::can_step(const Point& from, const Point& to) const -> bool {
  // Nobody squeezes through where two walls meet at the corners.
  return is_open(to) && is_open({to.x, from.y}) && is_open({from.x, to.y});
}

auto GroundAround::is_straight_way_to(const Point& cell) const -> bool {
  int const across = cell.x - m_start.x;
  int const down = cell.y - m_start.y;
  int const steps = std::max(std::abs(across), std::abs(down));
  Point here = m_start;
  for (int step = 1; step <= steps; ++step) {
    float const share = static_cast<float>(step) / static_cast<float>(steps);
    Point const next{
        m_start.x + static_cast<int>(std::lround(static_cast<float>(across) * share)),
        m_start.y + static_cast<int>(std::lround(static_cast<float>(down) * share))};
    if (!can_step(here, next) || is_gateway(next)) {
      return false;
    }
    here = next;
  }
  return true;
}

void GroundAround::find_gateways() {
  for (auto const& passage : Pathfinding::building_collisions().navigation_passages()) {
    auto const cells = m_grid.cells_covering(
        passage.center_x, passage.center_z, passage.width * 0.5F, passage.depth * 0.5F);
    bool const in_reach = cells.max_x >= m_start.x - k_reach_cells &&
                          cells.min_x <= m_start.x + k_reach_cells &&
                          cells.max_z >= m_start.y - k_reach_cells &&
                          cells.min_z <= m_start.y + k_reach_cells;
    // Whoever is sent into a gateway may stand on either side of it.
    if (in_reach && !cells.covers(m_start)) {
      m_gateways.push_back(cells);
    }
  }
}

void GroundAround::step_to(const Point& cell, int walk) {
  auto const index = index_of(cell);
  if (!index || walk >= m_walk[*index]) {
    return;
  }
  int const total = is_gateway(cell) ? walk + k_through_a_gateway : walk;
  if (total < m_walk[*index]) {
    m_walk[*index] = total;
    m_ahead.emplace(total, *index);
  }
}

auto GroundAround::walk_on() -> bool {
  if (m_walk.empty()) {
    m_walk.assign(static_cast<std::size_t>(k_side_cells) * k_side_cells, k_not_reached);
    if (is_open(m_start)) {
      step_to(m_start, 0);
    }
  }
  // A shorter way may have led to a cell since it was put on the list.
  while (!m_ahead.empty() && m_ahead.top().first > m_walk[m_ahead.top().second]) {
    m_ahead.pop();
  }
  if (m_ahead.empty()) {
    return false;
  }
  auto const [walked, index] = m_ahead.top();
  m_ahead.pop();
  m_walked = walked;
  Point const here = cell_at(index);
  if (!is_gateway(here)) {
    m_ground.push_back(index);
  }
  for (int const across : {-1, 0, 1}) {
    for (int const down : {-1, 0, 1}) {
      Point const next{here.x + across, here.y + down};
      if (next != here && can_step(here, next)) {
        step_to(next, walked + (across != 0 && down != 0 ? k_diagonal : k_straight));
      }
    }
  }
  return true;
}

} // namespace Game::Systems
