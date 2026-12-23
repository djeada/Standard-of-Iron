#pragma once

#include <QVector3D>
#include <queue>

#include <cstddef>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "pathfinding.h"

namespace Game::Systems {

// The ground around a spot in the order one walks to it. What lies over a wall,
// a river or a cliff is far away on foot however near it looks, and the far side
// of a gateway, open or shut, comes only after everything on this side. It is
// walked no further than somebody asks.
class GroundAround {
public:
  // Starts from the nearest ground there is if `centre` itself is none.
  GroundAround(Pathfinding& grid,
               const QVector3D& centre,
               Pathfinding::Passability passability);

  [[nodiscard]] auto centre() const -> const QVector3D& { return m_centre; }

  // As near on foot as it looks.
  [[nodiscard]] auto holds(const QVector3D& place) -> bool;

  // The nth nearest piece of ground, nothing once there is no more.
  [[nodiscard]] auto nth(std::size_t n) -> std::optional<QVector3D>;

  // Whether one of those pieces lies on the far side of a gateway.
  [[nodiscard]] auto is_beyond_a_gateway(const QVector3D& ground) const -> bool;

private:
  static constexpr int k_reach_cells = 128;
  static constexpr int k_side_cells = 2 * k_reach_cells + 1;

  [[nodiscard]] auto index_of(const Point& cell) const -> std::optional<std::size_t>;
  [[nodiscard]] auto cell_at(std::size_t index) const -> Point;
  [[nodiscard]] auto is_open(const Point& cell) const -> bool;
  [[nodiscard]] auto is_gateway(const Point& cell) const -> bool;
  [[nodiscard]] auto can_step(const Point& from, const Point& to) const -> bool;
  [[nodiscard]] auto is_straight_way_to(const Point& cell) const -> bool;
  void find_gateways();
  void step_to(const Point& cell, int walk);
  auto walk_on() -> bool;

  const Pathfinding& m_grid;
  Pathfinding::Passability m_passability;
  Point m_start;
  QVector3D m_centre;
  std::vector<CellRange> m_gateways;

  // How far it is to every cell within reach.
  std::vector<int> m_walk;

  using Way = std::pair<int, std::size_t>;
  std::priority_queue<Way, std::vector<Way>, std::greater<>> m_ahead;
  int m_walked{0};
  std::vector<std::size_t> m_ground;
};

} // namespace Game::Systems
