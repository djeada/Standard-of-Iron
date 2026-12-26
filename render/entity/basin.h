#pragma once

#include <array>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/turned_profile.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL::Basin {

// A splayed foot, straight shaft and projecting coping with worn edges.
// The inner wall runs well below the waterline, even in a dry ruin.
inline auto curb() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("basin/curb"), [] {
        constexpr std::array<ProfileRing, 11> rings{{
            {0, .96F},    {.10F, .96F}, {.16F, .91F}, {.75F, .91F},
            {.80F, .93F}, {.84F, 1},    {.96F, 1},    {1, .97F},
            {1, .795F},   {.95F, .76F}, {.26F, .76F},
        }};
        return turned_profile(rings, 16);
      });
  return mesh;
}

// Tapered tubs for the dyer and the well rope. Both have a rolled rim.
inline auto tub() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("basin/tub"), [] {
        constexpr std::array<ProfileRing, 8> rings{{
            {0, .73F}, {.09F, .78F}, {.83F, .92F}, {.86F, 1},
            {.96F, 1}, {1, .94F},    {.98F, .80F}, {.22F, .65F},
        }};
        return turned_profile(rings, 12);
      });
  return mesh;
}

// Six sides are enough for the fine cords and threads of running water.
inline auto strand() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("basin/strand"), [] {
        constexpr std::array<ProfileRing, 2> rings{{{0, 1}, {1, 1}}};
        return turned_profile(rings, 6);
      });
  return mesh;
}

// Seat a thin surface just inside the wall. The smooth metal finish already
// used for still water picks up the sun without a separate transparent pass.
inline void fill(BuildingArchetypeDesc& desc,
                 const QVector3D& level,
                 float outer_radius,
                 const QVector3D& color,
                 BuildingStateMask states = k_building_state_mask_intact) {
  BuildingPartMaterial const liquid(desc, k_building_material_metal);
  desc.add_cylinder(level - QVector3D(0, outer_radius * .06F, 0),
                    level,
                    outer_radius * .83F,
                    color,
                    states);
}

inline void add_pail(BuildingArchetypeDesc& desc,
                     const QVector3D& knot,
                     float radius,
                     const QVector3D& wood,
                     const QVector3D& rope) {
  constexpr auto normal = BuildingStateMask::Normal;
  BuildingPartMaterial const timber(desc, k_building_material_wood);
  QVector3D const lip = knot - QVector3D(0, 1.16F * radius, 0);
  desc.add_axial_mesh(
      tub, lip - QVector3D(0, 1.48F * radius, 0), lip, radius, wood, normal);
  for (float side : {-1.F, 1.F}) {
    desc.add_axial_mesh(strand,
                        knot,
                        lip + QVector3D(side * .90F, -.14F, 0) * radius,
                        .083F * radius,
                        rope,
                        normal);
  }
}

} // namespace Render::GL::Basin
