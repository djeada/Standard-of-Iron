#pragma once

#include <array>

#include "render/entity/turned_profile.h"
#include "render/geom/mesh.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL::BarracksFlagRenderer {

// Shod below and drawn in towards its head.
inline auto standard_pole() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("standard/pole"), [] {
        constexpr std::array<ProfileRing, 5> rings{
            {{0, 1.3F}, {.035F, 1.3F}, {.045F, 1}, {.985F, .80F}, {1, .80F}}};
        return turned_profile(rings, 10);
      });
  return mesh;
}

inline auto standard_head() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("standard/head"), [] {
        constexpr std::array<ProfileRing, 10> rings{{
            {0, .74F},
            {.05F, .92F},
            {.11F, .92F},
            {.17F, .50F},
            {.27F, .42F},
            {.34F, .62F},
            {.45F, 1},
            {.60F, .88F},
            {.80F, .48F},
            {1, .03F},
        }};
        return turned_profile(rings, 10);
      });
  return mesh;
}

inline auto standard_crossbar() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("standard/crossbar"), [] {
        constexpr std::array<ProfileRing, 8> rings{{
            {0, .30F},
            {.012F, .92F},
            {.030F, 1},
            {.055F, .56F},
            {.945F, .56F},
            {.970F, 1},
            {.988F, .92F},
            {1, .30F},
        }};
        return turned_profile(rings, 8);
      });
  return mesh;
}

} // namespace Render::GL::BarracksFlagRenderer
