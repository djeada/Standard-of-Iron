#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "render/geom/triple.h"

namespace Render::GL {

// The triangles of a model, sorted by where they are, to find out whether a point lies
// on the surface they make up.
class DetailSurface {
public:
  using Triple = InSpace::Triple;
  struct Piece {
    std::array<Triple, 3> at{};
    std::uint32_t part{0};
  };

  // Whatever is no further off than `reach` counts as being on the surface.
  DetailSurface(std::vector<Piece> pieces, float reach);

  // Whether any triangle of that part passes by the point.
  [[nodiscard]] auto passes_by(const Triple& point, std::uint32_t part) const -> bool;

private:
  struct Entry {
    std::uint64_t cell{0};
    std::uint32_t piece{0};
  };

  [[nodiscard]] auto step(float along) const -> std::int64_t;
  static auto cell_of(std::int64_t x, std::int64_t y, std::int64_t z) -> std::uint64_t;

  std::vector<Piece> m_pieces;
  std::vector<Entry> m_entries;
  float m_reach;
  float m_cell{1.0F};
};

} // namespace Render::GL
