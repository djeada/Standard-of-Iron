#include "render/geom/detail_surface.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

namespace Render::GL {

using namespace InSpace;

namespace {

// How far a point is from the nearest one of a triangle, squared.
auto distance_squared(const Triple& point, const std::array<Triple, 3>& at) -> float {
  const Triple ab = minus(at[1], at[0]);
  const Triple ac = minus(at[2], at[0]);
  const Triple normal = cross(ab, ac);
  const float twice = dot(normal, normal);
  if (twice > 0.0F) {
    const Triple from = minus(point, at[0]);
    const float towards_c = dot(cross(ab, from), normal);
    const float towards_b = dot(cross(from, ac), normal);
    if (towards_b >= 0.0F && towards_c >= 0.0F && towards_b + towards_c <= twice) {
      const float above = dot(from, normal);
      return above * above / twice;
    }
  }
  float nearest = std::numeric_limits<float>::max();
  for (std::size_t i = 0; i < 3U; ++i) {
    const Triple edge = minus(at[(i + 1U) % 3U], at[i]);
    const Triple from = minus(point, at[i]);
    const float size = dot(edge, edge);
    const float along =
        size > 0.0F ? std::clamp(dot(from, edge) / size, 0.0F, 1.0F) : 0.0F;
    const Triple off = minus(from, times(edge, along));
    nearest = std::min(nearest, dot(off, off));
  }
  return nearest;
}

struct Box {
  Triple low;
  Triple high;
};

auto box_of(const std::array<Triple, 3>& at) -> Box {
  Box box{.low = at[0], .high = at[0]};
  for (std::size_t axis = 0; axis < 3U; ++axis) {
    box.low[axis] = std::min({at[0][axis], at[1][axis], at[2][axis]});
    box.high[axis] = std::max({at[0][axis], at[1][axis], at[2][axis]});
  }
  return box;
}

} // namespace

DetailSurface::DetailSurface(std::vector<Piece> pieces, float reach)
    : m_pieces(std::move(pieces))
    , m_reach(reach) {
  float extent = 0.0F;
  for (const Piece& piece : m_pieces) {
    const Box box = box_of(piece.at);
    const Triple size = minus(box.high, box.low);
    extent += std::max({size[0], size[1], size[2]});
  }
  // As large as most triangles, so that few of them lie in many cells.
  m_cell =
      std::max({2.0F * reach,
                extent / static_cast<float>(std::max<std::size_t>(m_pieces.size(), 1U)),
                1.0e-6F});
  for (std::size_t i = 0; i < m_pieces.size(); ++i) {
    const Box box = box_of(m_pieces[i].at);
    for (std::int64_t x = step(box.low[0] - reach); x <= step(box.high[0] + reach);
         ++x) {
      for (std::int64_t y = step(box.low[1] - reach); y <= step(box.high[1] + reach);
           ++y) {
        for (std::int64_t z = step(box.low[2] - reach); z <= step(box.high[2] + reach);
             ++z) {
          m_entries.push_back(
              {.cell = cell_of(x, y, z), .piece = static_cast<std::uint32_t>(i)});
        }
      }
    }
  }
  std::sort(m_entries.begin(), m_entries.end(), [](const Entry& a, const Entry& b) {
    return a.cell < b.cell;
  });
}

auto DetailSurface::passes_by(const Triple& point, std::uint32_t part) const -> bool {
  const std::uint64_t cell = cell_of(step(point[0]), step(point[1]), step(point[2]));
  auto entry = std::lower_bound(
      m_entries.begin(),
      m_entries.end(),
      cell,
      [](const Entry& at, std::uint64_t wanted) { return at.cell < wanted; });
  for (; entry != m_entries.end() && entry->cell == cell; ++entry) {
    const Piece& piece = m_pieces[entry->piece];
    if (piece.part == part && distance_squared(point, piece.at) <= m_reach * m_reach) {
      return true;
    }
  }
  return false;
}

auto DetailSurface::step(float along) const -> std::int64_t {
  return static_cast<std::int64_t>(std::floor(along / m_cell));
}

auto DetailSurface::cell_of(std::int64_t x,
                            std::int64_t y,
                            std::int64_t z) -> std::uint64_t {
  constexpr std::uint64_t k_mask = (std::uint64_t{1} << 21U) - 1U;
  return ((static_cast<std::uint64_t>(x) & k_mask) << 42U) |
         ((static_cast<std::uint64_t>(y) & k_mask) << 21U) |
         (static_cast<std::uint64_t>(z) & k_mask);
}

} // namespace Render::GL
