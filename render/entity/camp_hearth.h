#pragma once

#include <QVector3D>

#include <array>
#include <cmath>
#include <string>

#include "render/entity/basin.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/nation_motifs.h"

namespace Render::GL::Camp {

inline auto cauldron() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("camp/cauldron"), [] {
        constexpr std::array<ProfileRing, 11> rings{{
            {0, .21F},
            {.07F, .54F},
            {.25F, .86F},
            {.48F, 1},
            {.68F, .99F},
            {.86F, .87F},
            {.93F, .95F},
            {1, .94F},
            {1, .80F},
            {.86F, .77F},
            {.46F, .84F},
        }};
        return turned_profile(rings, 12);
      });
  return mesh;
}

// The kerb round a fire, worn round on both sides.
inline auto hearth_kerb() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("camp/kerb"), [] {
        constexpr std::array<ProfileRing, 8> rings{{
            {0, 1},
            {.55F, .99F},
            {.86F, .95F},
            {1, .88F},
            {.96F, .80F},
            {.70F, .75F},
            {.10F, .73F},
            {.05F, .02F},
        }};
        return turned_profile(rings, 18);
      });
  return mesh;
}

// A wood fire in its kerb.
inline void add_fire_ring(BuildingArchetypeDesc& desc,
                          const QVector3D& center,
                          float ring_radius,
                          const QVector3D& stone,
                          const QVector3D& wood) {
  constexpr auto intact = k_building_state_mask_intact;
  const float scale = ring_radius / .42F;
  const auto at = [&](float y) {
    return center + QVector3D(0, y * scale, 0);
  };
  {
    BuildingPartMaterial const masonry(desc, k_building_material_stone);
    desc.add_axial_mesh(hearth_kerb, center, at(.13F), ring_radius * 1.22F, stone);
    desc.add_cylinder(center, at(.035F), .40F * scale, {.20F, .18F, .17F});
  }
  {
    BuildingPartMaterial const timber(desc, k_building_material_wood);
    for (int log = 0; log < 4; ++log) {
      const float angle = static_cast<float>(log) * .785F;
      const QVector3D d =
          QVector3D(std::cos(angle), 0, std::sin(angle)) * (.26F * scale);
      desc.add_cylinder(at(.07F) - d,
                        at(.12F) + d,
                        .045F * scale,
                        weathered(wood, log, .10F) * .7F,
                        intact);
    }
    desc.add_fire({.at = at(.11F), .radius = .23F * scale});
  }
}

// All the parts rest on the same patch of ground. Scale the ring, the fuel
// and the tripod together so the flame reaches the pot in either camp.
inline void add_hearth(BuildingArchetypeDesc& desc,
                       const QVector3D& center,
                       float ring_radius,
                       const QVector3D& stone,
                       const QVector3D& wood) {
  constexpr auto intact = k_building_state_mask_intact;
  constexpr auto normal = BuildingStateMask::Normal;
  constexpr QVector3D iron(.25F, .24F, .23F);
  const float scale = ring_radius / .42F;
  const auto at = [&](float y) {
    return center + QVector3D(0, y * scale, 0);
  };
  add_fire_ring(desc, center, ring_radius, stone, wood);
  BuildingPartMaterial const metal(desc, k_building_material_metal);
  const auto apex = at(1.25F);
  for (int leg = 0; leg < 3; ++leg) {
    const float angle = static_cast<float>(leg) * 2.094F + .3F;
    const QVector3D d = QVector3D(std::cos(angle), 0, std::sin(angle)) * (.62F * scale);
    desc.add_cylinder(center + d, apex, .02F * scale, iron, intact);
  }
  desc.add_axial_mesh(cauldron, at(.52F), at(.84F), .20F * scale, iron * .76F, normal);
  desc.add_cylinder(at(.70F), at(.72F), .184F * scale, {.18F, .105F, .085F}, normal);
  // A bent iron bail takes the weight on opposite sides below the rolled lip.
  auto const wire = [&](const QVector3D& start, const QVector3D& end) {
    desc.add_axial_mesh(Basin::strand, start, end, .010F * scale, iron, normal);
  };
  wire(apex, at(1.02F));
  for (float side : {-1.F, 1.F}) {
    const auto reach = QVector3D(.153F, 0, .12F) * (side * scale);
    auto const elbow = at(.953F) + reach * .79F;
    wire(at(1.02F), elbow);
    wire(elbow, at(.76F) + reach);
  }
}

} // namespace Render::GL::Camp
