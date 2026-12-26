#pragma once

#include <algorithm>
#include <array>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/turned_profile.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL::Basin {

// The outer dimensions include the coping. Keep the centre open above the
// floor so the waterline stays below the rim and the basin can stand dry.
inline void add_trough(BuildingArchetypeDesc& desc,
                       const QVector3D& base_center,
                       const QVector3D& half_extent,
                       const QVector3D& stone,
                       const QVector3D& water,
                       BuildingStateMask states = k_building_state_mask_intact,
                       float wall = 0.F) {
  const float x = half_extent.x();
  const float z = half_extent.z();
  const float height = half_extent.y() * 2.F;
  const float rim = wall > 0.F ? wall : std::min(x, z) * .26F;
  const auto box = [&](float dx,
                       float dz,
                       float low,
                       float high,
                       float hx,
                       float hz,
                       const QVector3D& color) {
    desc.add_box(base_center + QVector3D(dx, height * (low + high) * .5F, dz),
                 {hx, height * (high - low) * .5F, hz},
                 color,
                 states);
  };
  BuildingPartMaterial const masonry(desc, k_building_material_stone);
  const float inset = rim * .22F;
  box(0, 0, 0, .48F, x - inset, z - inset, stone * .84F);
  const auto frame = [&](float low, float high, float lip, const QVector3D& color) {
    const float half = (rim - lip) * .5F;
    for (float side : {-1.F, 1.F}) {
      box(side * (x - lip - half), 0, low, high, half, z - lip, color);
      box(0, side * (z - lip - half), low, high, x - rim, half, color);
    }
  };
  frame(.48F, .83F, inset, stone);
  frame(.83F, 1.F, 0.F, stone * 1.16F);
  if ((states & k_building_state_mask_intact) != BuildingStateMask::None) {
    BuildingPartMaterial const liquid(desc, k_building_material_metal);
    desc.add_box(base_center + QVector3D(0, height * .71F, 0),
                 {x - rim, height * .05F, z - rim},
                 water,
                 states & k_building_state_mask_intact);
  }
}

// A splayed foot, straight shaft and projecting coping with worn edges.
// The inner wall runs well below the waterline, even in a dry ruin.
inline auto curb() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("basin/curb"), [] {
        constexpr std::array<ProfileRing, 11> rings{{
            {0, .96F},
            {.10F, .96F},
            {.16F, .91F},
            {.75F, .91F},
            {.80F, .93F},
            {.84F, 1},
            {.96F, 1},
            {1, .97F},
            {1, .795F},
            {.95F, .76F},
            {.26F, .76F},
        }};
        return turned_profile(rings, 16);
      });
  return mesh;
}

// Tapered tubs for the dyer and the well rope. Both have a rolled rim.
inline auto tub() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("basin/tub"), [] {
        constexpr std::array<ProfileRing, 8> rings{{
            {0, .73F},
            {.09F, .78F},
            {.83F, .92F},
            {.86F, 1},
            {.96F, 1},
            {1, .94F},
            {.98F, .80F},
            {.22F, .65F},
        }};
        return turned_profile(rings, 12);
      });
  return mesh;
}

// Six sides are enough for the fine cords and threads of running water.
inline auto strand() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("basin/strand"), [] {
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
