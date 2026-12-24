#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace Render::GL {

class ModelCorners;

struct Trimmed {
  std::vector<std::uint32_t> triangles;
  // What they cover without the facets left out.
  float area{0.0F};
};

// Leaves out the bevels of a part and the rims of its slabs where they are too narrow
// to be seen. The faces they joined grow until they meet, each still in its own plane.
// Nothing if there are none, or if they make up too much of the part.
[[nodiscard]] auto without_narrow_facets(ModelCorners& corners,
                                         const std::vector<std::uint32_t>& triangles,
                                         float error) -> std::optional<Trimmed>;

} // namespace Render::GL
