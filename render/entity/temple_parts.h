#pragma once

#include <QVector3D>

#include "render/entity/building_archetype_desc.h"

namespace Render::GL::TempleParts {

inline auto height_scale(BuildingState state) -> float {
  if (state == BuildingState::Destroyed) {
    return .42F;
  }
  return state == BuildingState::Damaged ? .74F : 1.F;
}

// Both sanctuaries stand on the same courses. Their width, coping level
// and local stone vary. The upper course ends on the walkable surface.
inline void podium(BuildingArchetypeDesc& desc,
                   float top,
                   float half_z,
                   const QVector3D& foot,
                   const QVector3D& lower,
                   const QVector3D& upper,
                   const QVector3D& coping,
                   const QVector3D& paving) {
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  desc.add_box({0, .055F, 0}, {1.38F, .055F, half_z + .11F}, foot);
  desc.add_box({0, .195F, 0}, {1.33F, .085F, half_z + .06F}, lower);
  desc.add_box({0, .345F, 0}, {1.29F, .065F, half_z + .02F}, upper);
  desc.add_box({0, .428F, 0}, {1.25F, .030F, half_z - .02F}, coping);
  desc.add_box({0, top - .026F, 0}, {1.30F, .014F, half_z + .03F}, paving);
  desc.add_box({0, top - .008F, 0}, {1.27F, .008F, half_z}, paving);
}

struct Door {
  float face;
  float width;
  float height;
  QVector3D stone;
  QVector3D shadow;
  QVector3D leaf;
  QVector3D strap;
  int material;
};

// Frame the doors rather than covering them with a solid slab of stone.
// The double leaves face -X. The sill meets the two shallow threshold steps.
inline void doorway(BuildingArchetypeDesc& desc, float floor, const Door& door) {
  constexpr auto intact = k_building_state_mask_intact;
  float const half = door.width * .5F;
  float const height = door.height - .052F;
  float const middle = floor + .052F + height * .5F;
  float const x = door.face;
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  desc.add_box(
      {x + .016F, middle, 0}, {.020F, height * .5F, half}, door.shadow, intact);
  desc.add_box({x, floor + door.height + .025F, 0},
               {.045F, .025F, half + .11F},
               door.stone,
               intact);
  for (float side : {-1.F, 1.F}) {
    desc.add_box({x, middle, side * (half + .034F)},
                 {.035F, height * .5F, .034F},
                 door.stone,
                 intact);
    float const z = side * half * .5F;
    {
      BuildingPartMaterial const leaf(desc, door.material);
      desc.add_box({x - .012F, middle, z},
                   {.015F, height * .49F, half * .48F},
                   door.leaf,
                   intact);
    }
    BuildingPartMaterial const metal(desc, k_building_material_metal);
    for (float t : {-.39F, 0.F, .39F}) {
      float const y = middle + height * t;
      desc.add_box({x - .032F, y, z},
                   {.006F, .014F, half * .46F},
                   door.strap,
                   intact);
    }
    desc.add_box({x - .040F, middle, side * .024F},
                 {.005F, height * .49F, .012F},
                 door.strap,
                 intact);
    desc.add_cylinder({x - .036F, middle, side * .074F},
                      {x - .064F, middle, side * .074F},
                      .024F,
                      door.strap * 1.18F,
                      intact);
  }
  desc.add_box(
      {x - .05F, floor + .039F, 0}, {.05F, .013F, half + .06F}, door.stone, intact);
  desc.add_box(
      {x - .08F, floor + .013F, 0}, {.08F, .013F, half + .08F}, door.stone, intact);
}

} // namespace Render::GL::TempleParts
