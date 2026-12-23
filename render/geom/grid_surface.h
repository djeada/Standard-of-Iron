#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace Render::GL {

// A surface given as a grid of corners, such as land. It is drawn with as few triangles
// as it takes to leave every corner where it was: flat land takes two for a whole piece
// of it, and a crease as many as it had.
//
// All triangles have a right angle and are half of the next larger one. One is halved
// where it would be too far off the corners it covers, and so is the one across its
// longest side, so that no gaps open.
class GridSurface {
public:
  struct Corner {
    int column{0};
    int row{0};
  };
  // From the first to the second corner runs the longest side, in the third is the
  // right angle.
  using Triangle = std::array<Corner, 3>;

  // `piece` is a power of two: no triangle reaches beyond squares this wide.
  GridSurface(int columns, int rows, int piece)
      : m_columns(columns)
      , m_rows(rows)
      , m_piece(piece)
      , m_pieces_across((columns + piece - 2) / piece)
      , m_pieces_down((rows + piece - 2) / piece)
      , m_wide(static_cast<std::size_t>(m_pieces_across * piece) + 1U)
      , m_kept(m_wide * (static_cast<std::size_t>(m_pieces_down * piece) + 1U), 0U) {}

  // There is no surface between these two corners.
  void leave_out(const Corner& low, const Corner& high) {
    m_hole_low = low;
    m_hole_high = high;
  }

  [[nodiscard]] auto pieces_across() const -> int { return m_pieces_across; }
  [[nodiscard]] auto pieces_down() const -> int { return m_pieces_down; }

  // Finds the corners that are needed. `too_far(triangle)` tells whether a triangle is
  // too far off the corners it covers. It is only asked about triangles that lie on the
  // surface as a whole and whose halves are good enough.
  template <typename TooFar>
  void find_corners(const TooFar& too_far) {
    for (int size = 2; size <= m_piece; size *= 2) {
      halve_sides(size, too_far);
      halve_squares(size, too_far);
    }
  }

  // The triangles of one piece. All of them face up.
  template <typename Take>
  void triangles(int across, int down, const Take& take) const {
    const Corner low{across * m_piece, down * m_piece};
    const Corner high{low.column + m_piece, low.row + m_piece};
    for (const Triangle& half : halves(low, high, is_rising(across, down))) {
      descend(half, take);
    }
  }

  // The first and the last column a triangle covers in one of its rows. All its sides
  // run straight or diagonally, so both are whole.
  [[nodiscard]] static auto columns_in(const Triangle& triangle,
                                       int row) -> std::array<int, 2> {
    std::array<int, 2> span{std::numeric_limits<int>::max(),
                            std::numeric_limits<int>::min()};
    const auto take = [&span](int column) {
      span[0] = std::min(span[0], column);
      span[1] = std::max(span[1], column);
    };
    for (std::size_t i = 0; i < 3U; ++i) {
      const Corner& from = triangle[i];
      const Corner& to = triangle[(i + 1U) % 3U];
      const int down = to.row - from.row;
      if (down == 0) {
        if (from.row == row) {
          take(from.column);
          take(to.column);
        }
      } else if (row >= std::min(from.row, to.row) &&
                 row <= std::max(from.row, to.row)) {
        take(from.column + ((to.column - from.column) * (row - from.row) / down));
      }
    }
    return span;
  }

private:
  enum class Reach {
    On,
    Partly,
    Off
  };

  [[nodiscard]] auto at(int column, int row) const -> std::size_t {
    return (static_cast<std::size_t>(row) * m_wide) + static_cast<std::size_t>(column);
  }

  // Which way the longest side of the two triangles in a square runs. The squares of a
  // size take turns, so that the four around a corner meet in it or all pass it by.
  [[nodiscard]] static auto is_rising(int across, int down) -> bool {
    return ((across ^ down) & 1) == 0;
  }

  [[nodiscard]] static auto halves(const Corner& low,
                                   const Corner& high,
                                   bool rising) -> std::array<Triangle, 2> {
    const Corner across{high.column, low.row};
    const Corner below{low.column, high.row};
    return rising
               ? std::array<Triangle, 2>{{{low, high, across}, {high, low, below}}}
               : std::array<Triangle, 2>{{{across, below, high}, {below, across, low}}};
  }

  // How much of the surface there is in the box around a triangle.
  [[nodiscard]] auto reach_of(const Triangle& triangle) const -> Reach {
    const auto [left, right] =
        std::minmax({triangle[0].column, triangle[1].column, triangle[2].column});
    const auto [top, bottom] =
        std::minmax({triangle[0].row, triangle[1].row, triangle[2].row});
    if (left >= m_columns - 1 || top >= m_rows - 1 ||
        (left >= m_hole_low.column && right <= m_hole_high.column &&
         top >= m_hole_low.row && bottom <= m_hole_high.row)) {
      return Reach::Off;
    }
    const bool in_hole = left < m_hole_high.column && right > m_hole_low.column &&
                         top < m_hole_high.row && bottom > m_hole_low.row;
    return right <= m_columns - 1 && bottom <= m_rows - 1 && !in_hole ? Reach::On
                                                                      : Reach::Partly;
  }

  template <typename TooFar>
  [[nodiscard]] auto must_halve(const Triangle& triangle,
                                const TooFar& too_far) const -> bool {
    const Reach reach = reach_of(triangle);
    return reach == Reach::Partly || (reach == Reach::On && too_far(triangle));
  }

  // The squares of `size`: is the middle of the diagonal needed? The triangles it
  // halves have their right angles in the other two corners.
  template <typename TooFar>
  void halve_squares(int size, const TooFar& too_far) {
    const int half = size / 2;
    for (int down = 0; down < m_pieces_down * m_piece / size; ++down) {
      for (int across = 0; across < m_pieces_across * m_piece / size; ++across) {
        const Corner low{across * size, down * size};
        const auto pair =
            halves(low, {low.column + size, low.row + size}, is_rising(across, down));
        std::uint8_t& middle = m_kept[at(low.column + half, low.row + half)];
        if (middle == 0U &&
            (must_halve(pair[0], too_far) || must_halve(pair[1], too_far))) {
          middle = 1U;
        }
        if (middle != 0U && size < m_piece) {
          m_kept[at(pair[0][2].column, pair[0][2].row)] = 1U;
          m_kept[at(pair[1][2].column, pair[1][2].row)] = 1U;
        }
      }
    }
  }

  // The sides of the squares of `size`: is their middle needed? The triangles beside
  // one have their right angles in the middles of the two squares.
  template <typename TooFar>
  void halve_sides(int size, const TooFar& too_far) {
    const int half = size / 2;
    const int right = m_pieces_across * m_piece;
    const int bottom = m_pieces_down * m_piece;
    const auto side = [&](const Corner& a, const Corner& b, int over, int up) {
      const Corner middle{(a.column + b.column) / 2, (a.row + b.row) / 2};
      std::uint8_t& needed = m_kept[at(middle.column, middle.row)];
      const std::array<Corner, 2> squares{{{middle.column + over, middle.row + up},
                                           {middle.column - over, middle.row - up}}};
      const auto exists = [&](const Corner& corner) {
        return corner.column >= 0 && corner.row >= 0 && corner.column <= right &&
               corner.row <= bottom;
      };
      for (const Corner& square : squares) {
        if (needed == 0U && exists(square) && must_halve({a, b, square}, too_far)) {
          needed = 1U;
        }
      }
      for (const Corner& square : squares) {
        if (needed != 0U && exists(square)) {
          m_kept[at(square.column, square.row)] = 1U;
        }
      }
    };
    for (int row = 0; row <= bottom; row += size) {
      for (int column = 0; column < right; column += size) {
        side({column, row}, {column + size, row}, 0, half);
      }
    }
    for (int row = 0; row < bottom; row += size) {
      for (int column = 0; column <= right; column += size) {
        side({column, row}, {column, row + size}, half, 0);
      }
    }
  }

  template <typename Take>
  void descend(const Triangle& triangle, const Take& take) const {
    const auto& [a, b, c] = triangle;
    const Corner middle{(a.column + b.column) / 2, (a.row + b.row) / 2};
    const bool has_middle = (a.column + b.column) % 2 == 0 && (a.row + b.row) % 2 == 0;
    if (has_middle && m_kept[at(middle.column, middle.row)] != 0U) {
      descend({c, a, middle}, take);
      descend({b, c, middle}, take);
    } else if (reach_of(triangle) == Reach::On) {
      take(triangle);
    }
  }

  int m_columns;
  int m_rows;
  int m_piece;
  int m_pieces_across;
  int m_pieces_down;
  Corner m_hole_low;
  Corner m_hole_high;
  std::size_t m_wide;
  std::vector<std::uint8_t> m_kept;
};

// What a surface is like in one corner: its height, and whatever else it is painted by.
using SurfaceValues = std::array<float, 8>;

// Whether a triangle, drawn instead of the corners it covers, would be further off any
// of them than `allowed`. It looks at every `step`th corner. `place_of(corner)` says
// where a corner is on the map, `values_of(corner)` what the surface is like there.
template <typename PlaceOf, typename ValuesOf>
[[nodiscard]] auto strays_from_grid(const GridSurface::Triangle& triangle,
                                    int step,
                                    const PlaceOf& place_of,
                                    const ValuesOf& values_of,
                                    const SurfaceValues& allowed) -> bool {
  using Corner = GridSurface::Corner;
  const std::array<float, 2> origin = place_of(triangle[0]);
  const std::array<float, 2> second = place_of(triangle[1]);
  const std::array<float, 2> third = place_of(triangle[2]);
  const float x1 = second[0] - origin[0];
  const float z1 = second[1] - origin[1];
  const float x2 = third[0] - origin[0];
  const float z2 = third[1] - origin[1];
  const float inverse = 1.0F / (x1 * z2 - x2 * z1);
  const SurfaceValues base = values_of(triangle[0]);
  const SurfaceValues at_second = values_of(triangle[1]);
  const SurfaceValues at_third = values_of(triangle[2]);
  SurfaceValues along_x{};
  SurfaceValues along_z{};
  for (std::size_t i = 0; i < base.size(); ++i) {
    const float rise1 = at_second[i] - base[i];
    const float rise2 = at_third[i] - base[i];
    along_x[i] = (rise1 * z2 - rise2 * z1) * inverse;
    along_z[i] = (rise2 * x1 - rise1 * x2) * inverse;
  }

  const auto [top, bottom] =
      std::minmax({triangle[0].row, triangle[1].row, triangle[2].row});
  const auto up_to_step = [step](int value) {
    return (value + step - 1) / step * step;
  };
  for (int row = up_to_step(top); row <= bottom; row += step) {
    const auto [first, last] = GridSurface::columns_in(triangle, row);
    for (int column = up_to_step(first); column <= last; column += step) {
      const Corner corner{column, row};
      const std::array<float, 2> place = place_of(corner);
      const SurfaceValues& there = values_of(corner);
      const float dx = place[0] - origin[0];
      const float dz = place[1] - origin[1];
      bool strays = false;
      for (std::size_t i = 0; i < there.size(); ++i) {
        const float off = base[i] + along_x[i] * dx + along_z[i] * dz - there[i];
        strays |= off > allowed[i] || off < -allowed[i];
      }
      if (strays) {
        return true;
      }
    }
  }
  return false;
}

} // namespace Render::GL
