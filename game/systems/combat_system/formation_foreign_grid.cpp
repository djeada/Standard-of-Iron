#include "formation_foreign_grid.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <ranges>

namespace Game::Systems::Combat {

namespace {

constexpr float k_foreign_soldier_cell = 0.75F;

// Cells far outside any map share the outermost one, so a stray position cannot
// ask for a table of billions of columns.
constexpr float k_outermost_cell = 32768.0F;

auto cell_of(float value) -> std::int32_t {
  float const cell = std::floor(value / k_foreign_soldier_cell);
  if (!(cell > -k_outermost_cell)) {
    return -static_cast<std::int32_t>(k_outermost_cell);
  }
  if (!(cell < k_outermost_cell)) {
    return static_cast<std::int32_t>(k_outermost_cell);
  }
  return static_cast<std::int32_t>(cell);
}

// Decides "closer than radius" on squares and takes the root only for the few
// that lie on the edge, where rounding could decide the other way.
class CloserThan {
public:
  explicit CloserThan(float radius)
      : m_radius(radius)
      , m_surely_inside(static_cast<double>(radius) * radius * (1.0 - k_edge))
      , m_surely_outside(static_cast<double>(radius) * radius * (1.0 + k_edge)) {}

  [[nodiscard]] auto operator()(float dx, float dz) const -> bool {
    double const squared = static_cast<double>(dx) * dx + static_cast<double>(dz) * dz;
    if (squared < m_surely_inside) {
      return true;
    }
    if (squared > m_surely_outside) {
      return false;
    }
    return static_cast<float>(std::sqrt(squared)) < m_radius;
  }

private:
  static constexpr double k_edge = 1.0e-6;
  float m_radius;
  double m_surely_inside;
  double m_surely_outside;
};

// One stable pass of a counting sort. Afterwards starts[c] is where cell c begins
// in `to` and starts[cells] is the number of entries.
template <typename Entry, typename CellOf>
void sort_into_cells(const std::vector<Entry>& from,
                     std::vector<Entry>& to,
                     std::vector<std::uint32_t>& starts,
                     std::size_t cells,
                     CellOf&& cell) {
  starts.assign(cells + 1U, 0U);
  for (auto const& entry : from) {
    ++starts[cell(entry) + 1U];
  }
  for (std::size_t c = 0; c < cells; ++c) {
    starts[c + 1U] += starts[c];
  }
  to.resize(from.size());
  for (auto const& entry : from) {
    to[starts[cell(entry)]++] = entry;
  }
  // Placing an entry moved its cell's start on to the next cell's.
  std::copy_backward(starts.begin(), starts.end() - 1, starts.end());
  starts.front() = 0U;
}

} // namespace

void ForeignSoldierGrid::clear() {
  m_fighters.clear();
  m_column_starts.clear();
}

void ForeignSoldierGrid::insert(const ForeignSoldier& soldier) {
  m_fighters.push_back(
      {.soldier = soldier, .column = cell_of(soldier.x), .row = cell_of(soldier.z)});
}

void ForeignSoldierGrid::index() {
  m_column_starts.clear();
  if (m_fighters.empty()) {
    return;
  }
  auto const [left, right] =
      std::ranges::minmax_element(m_fighters, {}, &Fighter::column);
  auto const [low, high] = std::ranges::minmax_element(m_fighters, {}, &Fighter::row);
  std::int32_t const first_column = left->column;
  std::int32_t const first_row = low->row;
  auto const columns = static_cast<std::size_t>(right->column - first_column) + 1U;
  auto const rows = static_cast<std::size_t>(high->row - first_row) + 1U;

  // Rows first, then columns: both passes keep the order of equals.
  sort_into_cells(
      m_fighters, m_sorting, m_row_starts, rows, [first_row](const Fighter& fighter) {
        return static_cast<std::size_t>(fighter.row - first_row);
      });
  sort_into_cells(m_sorting,
                  m_fighters,
                  m_column_starts,
                  columns,
                  [first_column](const Fighter& fighter) {
                    return static_cast<std::size_t>(fighter.column - first_column);
                  });
  m_first_column = first_column;
}

void ForeignSoldierGrid::gather(Engine::Core::EntityID self,
                                std::uint16_t self_slot,
                                float x,
                                float z,
                                float radius,
                                std::vector<ForeignSoldier>& out) const {
  out.clear();
  if (m_column_starts.empty()) {
    return;
  }
  auto const reach =
      static_cast<std::int32_t>(std::ceil(radius / k_foreign_soldier_cell));
  auto const last_column =
      m_first_column + static_cast<std::int32_t>(m_column_starts.size()) - 2;
  std::int32_t const column = cell_of(x);
  std::int32_t const row = cell_of(z);
  CloserThan const closer(radius);
  for (std::int32_t c = std::max(column - reach, m_first_column);
       c <= std::min(column + reach, last_column);
       ++c) {
    auto const slot = static_cast<std::size_t>(c - m_first_column);
    auto const* const end = m_fighters.data() + m_column_starts[slot + 1U];
    auto const* fighter = std::partition_point(
        m_fighters.data() + m_column_starts[slot],
        end,
        [first = row - reach](const Fighter& other) { return other.row < first; });
    for (; fighter != end && fighter->row <= row + reach; ++fighter) {
      auto const& soldier = fighter->soldier;
      bool const is_self = soldier.entity_id == self && soldier.slot_index == self_slot;
      if (!is_self && closer(soldier.x - x, soldier.z - z)) {
        out.push_back(soldier);
      }
    }
  }
}

} // namespace Game::Systems::Combat
