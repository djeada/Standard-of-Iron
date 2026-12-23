#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <utility>
#include <vector>

#include "render/geom/detail_build.h"
#include "render/geom/triple.h"

namespace Render::GL {

// The corners of a model while its coarser versions are made: where they are, which of
// them are at one place, and room for the new ones a coarser version takes.
class ModelCorners {
public:
  using Triple = InSpace::Triple;
  static constexpr auto k_none = std::numeric_limits<std::uint32_t>::max();

  // Corners at one place get one position, to the last bit, so that the simplifier sees
  // which edges belong together.
  ModelCorners(const CornerFormat& format,
               std::vector<std::uint32_t>& rows,
               std::span<const std::uint32_t> indices);

  [[nodiscard]] auto format() const -> const CornerFormat& { return m_format; }
  [[nodiscard]] auto count() const -> std::size_t {
    return m_rows.size() / m_format.words;
  }
  // Half of what the model measures from corner to corner.
  [[nodiscard]] auto model_size() const -> float { return m_size; }

  [[nodiscard]] auto positions() const -> const std::vector<Triple>& {
    return m_positions;
  }
  [[nodiscard]] auto at(std::uint32_t corner) const -> const Triple& {
    return m_positions[corner];
  }
  // The normal as long as it is, and of length one.
  [[nodiscard]] auto normal(std::uint32_t corner) const -> Triple;
  [[nodiscard]] auto facing(std::uint32_t corner) const -> Triple;
  // The first corner found where this one is.
  [[nodiscard]] auto place(std::uint32_t corner) const -> std::uint32_t {
    return m_place_of[corner];
  }
  [[nodiscard]] auto kind(std::uint32_t corner) const -> std::uint64_t;
  [[nodiscard]] auto part(std::uint32_t corner) const -> std::uint32_t {
    return m_part_of[corner];
  }
  void set_part(std::uint32_t corner, std::uint32_t part) { m_part_of[corner] = part; }

  // Of the triangle these three corners make: its normal, twice as long as its area is
  // large, the places at either end of an edge, the smaller number first, and whether
  // it lies the way the normals at its corners say.
  using Edge = std::pair<std::uint32_t, std::uint32_t>;
  [[nodiscard]] auto across(const std::uint32_t* triangle) const -> Triple;
  [[nodiscard]] auto edge(const std::uint32_t* triangle,
                          std::size_t corner) const -> Edge;
  [[nodiscard]] auto is_flat(const std::uint32_t* triangle) const -> bool;

  // For models that move: how many poses there are to look at, where a corner is in one
  // of them, and which spot of its pattern it shows.
  [[nodiscard]] auto pose_count() const -> std::size_t;
  [[nodiscard]] auto posed(std::uint32_t corner, std::size_t pose) const -> Triple;
  [[nodiscard]] auto pattern(std::uint32_t corner, std::size_t axis) const -> float;
  // Whether the same bones pull at two corners equally hard.
  [[nodiscard]] auto hang_alike(std::uint32_t a, std::uint32_t b) const -> bool {
    return pulls(a) == pulls(b);
  }

  // One like another, but somewhere else.
  auto add_like(std::uint32_t like, const Triple& at) -> std::uint32_t;
  // One like another at the place of a third, so that it moves the way that one does.
  auto add_like_at(std::uint32_t like, std::uint32_t place) -> std::uint32_t;
  // The same, once it is known to be at a place that is there already.
  void put_at(std::uint32_t corner, std::uint32_t place) { m_place_of[corner] = place; }

private:
  struct Pull {
    std::uint8_t bone{0};
    float weight{0.0F};
  };

  [[nodiscard]] auto row(std::uint32_t corner) const -> const std::uint32_t* {
    return m_rows.data() + (corner * m_format.words);
  }
  [[nodiscard]] auto triple(std::uint32_t corner, std::size_t word) const -> Triple;
  [[nodiscard]] auto pull(std::uint32_t corner, std::size_t which) const -> Pull;
  [[nodiscard]] auto pulls(std::uint32_t corner) const -> std::uint64_t;
  [[nodiscard]] auto measure(std::span<const std::uint32_t> indices) const -> float;
  void find_places(std::span<const std::uint32_t> indices);

  const CornerFormat& m_format;
  std::vector<std::uint32_t>& m_rows;
  float m_size;
  std::vector<Triple> m_positions;
  std::vector<std::uint32_t> m_place_of;
  std::vector<std::uint32_t> m_part_of;
};

} // namespace Render::GL
