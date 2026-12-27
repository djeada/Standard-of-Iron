#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <vector>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_outlines.h"
#include "render/entity/town_dress.h"
#include "render/entity/turned_profile.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL::Basin {

// The wall of a trough from its foot to a coping that is broader than itself, measured
// outwards from its outer face.
inline auto wall_section(float height, float wall, float lip) -> BuildingOutline {
  const float coping = std::min(wall * .5F, height * .2F);
  const float shoulder = height - coping;
  const float worn = std::min(lip, coping) * .4F;
  BuildingOutline section{{-wall, 0},
                          {lip, 0},
                          {lip, coping * .9F},
                          {0, coping * 1.5F},
                          {0, shoulder - coping * .6F},
                          {lip, shoulder}};
  const BuildingOutline edge =
      Outline::arc({lip - worn, height - worn}, {worn, worn}, 0, 90, 4);
  section.insert(section.end(), edge.begin(), edge.end());
  section.push_back({-wall - worn, height});
  section.push_back({-wall - worn, shoulder});
  section.push_back({-wall, shoulder - coping * .25F});
  return section;
}

// What a surface of water does, as basin_water.glsl reads it.
enum class Water : std::uint8_t {
  Still,
  Struck,
  Falling
};

// A flat sheet from the middle to its edge. The second coordinate runs from 1 in the
// middle to 0 at the wall, or the other way where a stream strikes it.
template <Water Doing, int Sides>
auto surface() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("basin/water",
                   (static_cast<std::uint64_t>(Doing) * 256U) + std::uint64_t{Sides}),
      [] {
        constexpr auto k_doing = static_cast<float>(Doing);
        constexpr float k_middle = Doing == Water::Still ? 1.0F : 0.0F;
        constexpr float k_reach = Sides == 4 ? std::numbers::sqrt2_v<float> : 1.0F;
        std::vector<Vertex> vertices{{{0, 0, 0}, {0, 1, 0}, {k_doing, k_middle}}};
        std::vector<unsigned> indices;
        for (unsigned i = 0; i < Sides; ++i) {
          const float turn = (static_cast<float>(i) + 0.5F) * 2.0F *
                             std::numbers::pi_v<float> / static_cast<float>(Sides);
          vertices.push_back({{std::cos(turn) * k_reach, 0, std::sin(turn) * k_reach},
                              {0, 1, 0},
                              {k_doing, 1.0F - k_middle}});
          indices.insert(indices.end(), {0, ((i + 1) % Sides) + 1, i + 1});
        }
        return std::make_unique<Mesh>(vertices, indices);
      });
  return mesh;
}

// A stream of water, a little narrower where it lands.
inline auto stream() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("basin/stream"), [] {
        constexpr std::array<ProfileRing, 2> rings{{{0, 1}, {1, .93F}}};
        const auto pipe = turned_profile(rings, 8);
        std::vector<Vertex> vertices = pipe->get_vertices();
        for (Vertex& vertex : vertices) {
          vertex.tex_coord[0] = static_cast<float>(Water::Falling);
        }
        return std::make_unique<Mesh>(vertices, pipe->get_indices());
      });
  return mesh;
}

// The sheet reaches a little into the walls. One sees through it to the floor.
inline void add_pool(BuildingArchetypeDesc& desc,
                     const QVector3D& middle,
                     float half_x,
                     float half_z,
                     const QVector3D& floor,
                     BuildingStateMask states = k_building_state_mask_intact) {
  desc.add_water(surface<Water::Still, 4>,
                 middle,
                 half_x + .004F,
                 half_z + .004F,
                 floor,
                 states & k_building_state_mask_intact);
}

// The same in a round curb, bowl or tub that is this wide on the outside.
inline void add_round_pool(BuildingArchetypeDesc& desc,
                           const QVector3D& middle,
                           float outer_radius,
                           const QVector3D& floor,
                           BuildingStateMask states = k_building_state_mask_intact) {
  const float radius = outer_radius * .83F;
  desc.add_water(surface<Water::Still, 20>, middle, radius, radius, floor, states);
}

// Rings that spread on a pool from where the water is stirred.
inline void add_rings(BuildingArchetypeDesc& desc,
                      const QVector3D& middle,
                      float reach,
                      const QVector3D& floor,
                      BuildingStateMask states = BuildingStateMask::Normal) {
  desc.add_water(surface<Water::Struck, 20>,
                 middle + QVector3D(0, .004F, 0),
                 reach,
                 reach,
                 floor,
                 states);
}

// It leaves the spout level, bends down and breaks into rings on the pool.
inline void add_fall(BuildingArchetypeDesc& desc,
                     const QVector3D& spout,
                     const QVector3D& landing,
                     float radius,
                     const QVector3D& floor,
                     BuildingStateMask states = BuildingStateMask::Normal) {
  constexpr int k_pieces = 5;
  const auto at = [&](int piece) {
    const float t = static_cast<float>(piece) / static_cast<float>(k_pieces);
    const QVector3D way = (landing - spout) * t;
    return spout + QVector3D(way.x(), way.y() * t, way.z());
  };
  BuildingPartMaterial const liquid(desc, k_building_material_water);
  for (int piece = 0; piece < k_pieces; ++piece) {
    desc.add_axial_mesh(stream,
                        at(piece),
                        at(piece + 1),
                        radius * (1.0F - (.05F * static_cast<float>(piece))),
                        floor,
                        states);
  }
  add_rings(desc, landing, radius * 6.0F, floor, states);
}

// How high the water stands in a trough of this height.
constexpr auto waterline(float height) -> float {
  return height * .76F;
}

// The outer dimensions include the coping. The centre stays open above the floor, so
// that the waterline lies below the rim and the basin can stand dry.
inline void add_trough(BuildingArchetypeDesc& desc,
                       const QVector3D& base_center,
                       const QVector3D& half_extent,
                       const QVector3D& stone,
                       BuildingStateMask states = k_building_state_mask_intact,
                       float wall = 0.F) {
  const float height = half_extent.y() * 2.F;
  const float across = std::min(half_extent.x(), half_extent.z());
  const float rim = wall > 0.F ? wall : across * .26F;
  const float lip = rim * .3F;
  const float x = half_extent.x() - lip;
  const float z = half_extent.z() - lip;
  const QVector3D floor = stone * .62F;
  {
    BuildingPartMaterial const masonry(desc, k_building_material_stone);
    Dress::add_ring(
        desc, wall_section(height, rim, lip), base_center, x, z, stone, states);
    desc.add_box(base_center + QVector3D(0, height * .24F, 0),
                 {x - rim, height * .24F, z - rim},
                 floor,
                 states);
  }
  if ((states & k_building_state_mask_intact) != BuildingStateMask::None) {
    add_pool(desc,
             base_center + QVector3D(0, waterline(height), 0),
             x - rim,
             z - rim,
             floor,
             states);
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

// Six sides are enough for fine cords.
inline auto strand() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("basin/strand"), [] {
        constexpr std::array<ProfileRing, 2> rings{{{0, 1}, {1, 1}}};
        return turned_profile(rings, 6);
      });
  return mesh;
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
