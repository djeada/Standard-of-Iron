#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "turned_box.h"

namespace Game::Systems {

// The same ground in fewer boxes: those that lie end to end on one line become one, so
// that nobody looks for a way through the seams of a wall.
[[nodiscard]] auto
joined_end_to_end(std::vector<TurnedBox> boxes) -> std::vector<TurnedBox>;

// Boxes that stand still, found by the ground they cover. A city holds thousands and
// a walker meets the few that stand near him.
class BoxField {
public:
  void build(std::vector<TurnedBox> boxes, float cell_size);

  [[nodiscard]] auto boxes() const noexcept -> const std::vector<TurnedBox>& {
    return m_boxes;
  }

  // Calls visit(index) once for every box whose bounds meet the rectangle that reaches
  // so far from its middle.
  template <typename Visit>
  void for_each_within(PlanarPoint middle,
                       float reach_x,
                       float reach_z,
                       Visit&& visit) const {
    Cells const cells = cells_about(middle, reach_x, reach_z);
    for (int row = cells.first_row; row <= cells.last_row; ++row) {
      for (int col = cells.first_col; col <= cells.last_col; ++col) {
        auto const cell = cell_index(col, row);
        for (std::uint32_t at = m_cell_start[cell]; at < m_cell_start[cell + 1U];
             ++at) {
          std::uint32_t const index = m_refs[at];
          auto const& box = m_boxes[index];
          if (std::abs(box.center_x - middle.x) <= box.bounds_half_x() + reach_x &&
              std::abs(box.center_z - middle.z) <= box.bounds_half_z() + reach_z &&
              is_first_look_at(box, cells, col, row)) {
            visit(index);
          }
        }
      }
    }
  }

  // The same for every box nearer than `reach` to the place.
  template <typename Visit>
  void for_each_near(PlanarPoint place, float reach, Visit&& visit) const {
    for_each_within(place, reach, reach, [&](std::uint32_t index) {
      if (m_boxes[index].distance_to(place) < reach) {
        visit(index);
      }
    });
  }

  // Adds the same boxes to `boxes`, in the order they were built from.
  void gather_near(PlanarPoint place, float reach, std::vector<TurnedBox>& boxes) const;

private:
  struct Cells {
    int first_col{0};
    int last_col{-1};
    int first_row{0};
    int last_row{-1};
  };

  [[nodiscard]] auto
  cells_about(PlanarPoint place, float reach_x, float reach_z) const -> Cells;
  [[nodiscard]] auto cells_of(const TurnedBox& box) const -> Cells {
    return cells_about({.x = box.center_x, .z = box.center_z},
                       box.bounds_half_x(),
                       box.bounds_half_z());
  }
  // A box that covers several of the cells looked at counts in the first of them.
  [[nodiscard]] auto is_first_look_at(const TurnedBox& box,
                                      const Cells& looked_at,
                                      int col,
                                      int row) const -> bool {
    Cells const covered = cells_of(box);
    return col == std::max(covered.first_col, looked_at.first_col) &&
           row == std::max(covered.first_row, looked_at.first_row);
  }
  [[nodiscard]] auto cell_index(int col, int row) const noexcept -> std::size_t {
    return (static_cast<std::size_t>(row) * static_cast<std::size_t>(m_cols)) +
           static_cast<std::size_t>(col);
  }

  std::vector<TurnedBox> m_boxes;
  // The boxes of cell n are m_refs[m_cell_start[n]] up to m_refs[m_cell_start[n + 1]].
  std::vector<std::uint32_t> m_cell_start;
  std::vector<std::uint32_t> m_refs;
  PlanarPoint m_origin;
  float m_cell_size{1.0F};
  int m_cols{0};
  int m_rows{0};
};

} // namespace Game::Systems
