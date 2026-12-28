#pragma once

#include <array>

#include "render/entity/turned_profile.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL::Column {

// Keep the height within the piece in V. material_detail.glsl uses the two
// ranges to distinguish carved stone from masonry without changing material IDs.
inline constexpr float k_shaft_v = -16.0F;
inline constexpr float k_moulding_v = -32.0F;

// The shaft swells very slightly above its foot and narrows at the neck.
// Both the large temple columns and the small shop fronts use this taper.
inline auto shaft() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("column/shaft"), [] {
        constexpr std::array<ProfileRing, 5> rings{{
            {0, 1},
            {.24F, 1.01F},
            {.54F, .98F},
            {.84F, .91F},
            {1, .85F},
        }};
        return turned_profile(rings, 12, true, k_shaft_v);
      });
  return mesh;
}

// A rounded moulding carries the square abacus above it.
inline auto echinus() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("column/echinus"), [] {
        constexpr std::array<ProfileRing, 8> rings{{
            {0, .66F},
            {.10F, .74F},
            {.18F, .74F},
            {.24F, .64F},
            {.36F, .65F},
            {.70F, .95F},
            {.82F, 1},
            {1, .99F},
        }};
        return turned_profile(rings, 12, true, k_moulding_v);
      });
  return mesh;
}

} // namespace Render::GL::Column
