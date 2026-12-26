#pragma once

#include <QVector3D>

#include "render/entity/building_ornaments.h"

namespace Render::GL::Garrison {

// Coordinates are taken at the front of the threshold. Sink the backing and
// jambs into the wall so they also meet a battered shaft above the door.
inline void add_door(BuildingArchetypeDesc& desc,
                     const QVector3D& foot,
                     float half_width,
                     float height,
                     const QVector3D& stone,
                     const QVector3D& wood,
                     const QVector3D& bronze) {
  constexpr auto intact = k_building_state_mask_intact;
  BuildingPartLabel const label(desc, "guard_door");
  const float mid = height * .5F;
  const float jamb = half_width * .15F;
  {
    BuildingPartMaterial const masonry(desc, k_building_material_stone);
    for (float side : {-1.F, 1.F}) {
      desc.add_box(foot + QVector3D(side * (half_width + jamb), mid, -.03F),
                   {jamb, mid, .072F},
                   stone,
                   intact);
    }
    desc.add_box(foot + QVector3D(0, height + jamb, -.025F),
                 {half_width + 3.F * jamb, jamb, .08F},
                 stone * 1.07F,
                 intact);
  }
  {
    BuildingPartMaterial const timber(desc, k_building_material_wood);
    desc.add_box(foot + QVector3D(0, mid, -.047F),
                 {half_width, mid, .054F},
                 wood * .45F,
                 intact);
    for (int i = 0; i < 6; ++i) {
      desc.add_box(foot + QVector3D((i - 2.5F) * half_width / 3.F, mid, .013F),
                   {half_width * .15F, mid, .008F},
                   weathered(wood, i + 21, .14F),
                   intact);
    }
  }
  BuildingPartMaterial const metal(desc, k_building_material_metal);
  for (float side : {-1.F, 1.F}) {
    for (float level : {.21F, .79F}) {
      desc.add_box(foot + QVector3D(side * half_width * .58F, height * level, .025F),
                   {half_width * .42F, height * .024F, .007F},
                   bronze * .78F,
                   intact);
    }
    auto const pin = foot + QVector3D(side * half_width * .2F, mid, .018F);
    desc.add_cylinder(
        pin, pin + QVector3D(0, 0, .034F), half_width * .10F, bronze, intact);
  }
}

// A framed opening in either a side wall or an end wall.
struct Window {
  float half_width;
  float half_height;
  QVector3D shadow;
  QVector3D sill;
  QVector3D lintel;

  void add(BuildingArchetypeDesc& desc,
           const QVector3D& at,
           BuildingFacadePlane plane,
           float outward) const {
    const auto box =
        [&](float y, float offset, float w, float h, float d, const QVector3D& color) {
          desc.add_box(Detail::facade_point(at, plane, 0, y, offset, outward),
                       Detail::facade_scale(plane, w, h, d),
                       color,
                       k_building_state_mask_intact);
        };
    box(0, .012F, half_width, half_height, .015F, shadow);
    box(-half_height - .02F, .022F, half_width + .03F, .02F, .022F, sill);
    box(half_height + .02F, .018F, half_width + .02F, .02F, .018F, lintel);
  }
};

} // namespace Render::GL::Garrison
