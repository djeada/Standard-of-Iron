#include "render/entity/nations/carthage/barracks_authoring.h"

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>

#include "game/core/component.h"
#include "game/visuals/team_colors.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_battlements.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_state.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/frame/render_archetype.h"
#include "render/geom/primitives.h"
#include "render/math/math_utils.h"

namespace Render::GL::Carthage {

using namespace barracks_detail;

namespace {

constexpr std::uint8_t k_team_slot = 0;

constexpr auto k_mask_intact = k_building_state_mask_intact;
constexpr auto k_mask_normal = BuildingStateMask::Normal;

constexpr float k_pi = 3.14159265F;
const QVector3D k_tyrian_cloth =
    (BuildingPalette::k_indigo + BuildingPalette::k_oxblood) * 0.30F;

namespace Lot = Game::Visuals::Town::PunicBarracksLot;

constexpr float k_keep_hx = Lot::k_keep_half_x;
constexpr float k_keep_z0 = Lot::k_keep_rear;
constexpr float k_keep_z1 = Lot::k_keep_front;
constexpr float k_keep_plinth_top = 0.62F;
constexpr float k_keep_ashlar_top = 1.45F;

constexpr float k_tower_r = 0.34F;
constexpr float k_tower_top = 2.30F;

constexpr float k_donjon_hx = Lot::k_donjon_half_x;
constexpr float k_donjon_z0 = Lot::k_donjon_rear;
constexpr float k_donjon_z1 = Lot::k_donjon_front;
constexpr float k_donjon_top = Lot::k_donjon_top;

constexpr float k_gate_hx = Lot::k_gate_half_x;
constexpr float k_gate_z0 = k_keep_z1;
constexpr float k_gate_z1 = Lot::k_gate_front;
constexpr float k_gate_arch_y = 1.42F;
constexpr float k_gate_top = Lot::k_gate_top;

struct Heights {
  float keep;
  float tower;
  float donjon;
  float gate;
  bool destroyed;
  bool damaged;
};

auto heights_for(BuildingState state) -> Heights {
  switch (state) {
  case BuildingState::Damaged:
    return {1.74F, 1.96F, 2.46F, 2.00F, false, true};
  case BuildingState::Destroyed:
    return {0.72F, 0.88F, 0.0F, 0.92F, true, false};
  case BuildingState::Normal:
  default:
    return {k_keep_top, k_tower_top, k_donjon_top, k_gate_top, false, false};
  }
}

inline auto mid(float a, float b) -> float {
  return (a + b) * 0.5F;
}
inline auto half(float a, float b) -> float {
  return (b - a) * 0.5F;
}

void add_platform(BuildingArchetypeDesc& desc, const CarthagePalette& c) {
  desc.add_box(
      QVector3D(0.0F, 0.05F, 0.0F), QVector3D(1.92F, 0.05F, 1.62F), c.stone_dark);
  desc.add_box(
      QVector3D(0.0F, 0.12F, 0.0F), QVector3D(1.84F, 0.04F, 1.54F), c.sandstone_dark);
  desc.add_box(
      QVector3D(0.0F, 0.18F, 0.0F), QVector3D(1.78F, 0.04F, 1.48F), c.sandstone);

  desc.add_box(
      QVector3D(0.0F, 0.056F, 1.68F), QVector3D(0.86F, 0.04F, 0.20F), c.stone_dark);
  desc.add_box(QVector3D(0.0F, 0.13F, 1.52F),
               QVector3D(0.72F, 0.04F, 0.16F),
               c.sandstone_dark,
               k_mask_intact);

  desc.add_box(QVector3D(0.0F, 0.20F, 1.38F),
               QVector3D(0.60F, 0.04F, 0.12F),
               c.sandstone,
               k_mask_intact);

  desc.add_box(QVector3D(0.0F, k_platform_top + 0.004F, 1.10F),
               QVector3D(1.46F, 0.004F, 0.40F),
               c.sandstone_dark,
               k_mask_intact);
}

constexpr float k_merlon_half = 0.105F;
constexpr float k_merlon_depth = 0.05F;
constexpr float k_merlon_height = 0.24F;
constexpr float k_cornice = 0.15F;
constexpr float k_flare = 0.06F;

// One rounded merlon, the same on every roof line of the fort.
void add_merlon(BuildingArchetypeDesc& desc,
                const CarthagePalette& c,
                const QVector3D& foot,
                bool along_z,
                BuildingStateMask states) {
  Battlement::add_merlon(desc,
                         Battlement::Crenel::Rounded,
                         foot,
                         along_z ? QVector3D(k_merlon_depth, 0.0F, k_merlon_half)
                                 : QVector3D(k_merlon_half, 0.0F, k_merlon_depth),
                         k_merlon_height,
                         {c.sandstone_light, c.sandstone_light},
                         states,
                         along_z);
}

// A gorge cornice whose fillet tops out at `top`, and the pale roof inside it.
void add_roof_line(BuildingArchetypeDesc& desc,
                   const CarthagePalette& c,
                   float cx,
                   float cz,
                   float hx,
                   float hz,
                   float top) {
  Battlement::add_cavetto_cornice(desc,
                                  QVector3D(cx, top - k_cornice, cz),
                                  hx,
                                  hz,
                                  k_cornice,
                                  k_flare,
                                  c.plaster,
                                  c.sandstone_light,
                                  k_mask_intact);
  desc.add_box(QVector3D(cx, top + 0.008F, cz),
               QVector3D(hx - 0.04F, 0.008F, hz - 0.04F),
               c.plaster_shade,
               k_mask_intact);
}

void add_slit_z_face(BuildingArchetypeDesc& desc,
                     const CarthagePalette& c,
                     float x,
                     float y,
                     float z,
                     float outward) {
  desc.add_box(QVector3D(x, y, z + outward * 0.012F),
               QVector3D(0.03F, 0.15F, 0.015F),
               c.shadow,
               k_mask_intact);
}

void add_slit_x_face(BuildingArchetypeDesc& desc,
                     const CarthagePalette& c,
                     float x,
                     float y,
                     float z,
                     float outward) {
  desc.add_box(QVector3D(x + outward * 0.012F, y, z),
               QVector3D(0.015F, 0.15F, 0.03F),
               c.shadow,
               k_mask_intact);
}

void add_keep(BuildingArchetypeDesc& desc, const CarthagePalette& c, const Heights& h) {
  BuildingPartMaterial const masonry(desc, k_building_material_stone);
  const float cz = mid(k_keep_z0, k_keep_z1);
  const float hz = half(k_keep_z0, k_keep_z1);

  desc.add_box(QVector3D(0.0F, mid(k_platform_top, 0.42F), cz),
               QVector3D(k_keep_hx + 0.11F, half(k_platform_top, 0.42F), hz + 0.11F),
               c.stone_dark);
  desc.add_box(
      QVector3D(0.0F, mid(0.42F, k_keep_plinth_top), cz),
      QVector3D(k_keep_hx + 0.055F, half(0.42F, k_keep_plinth_top), hz + 0.055F),
      c.sandstone_dark);

  const float ashlar_top = std::min(h.keep, k_keep_ashlar_top);
  desc.add_box(QVector3D(0.0F, mid(k_keep_plinth_top, ashlar_top), cz),
               QVector3D(k_keep_hx, half(k_keep_plinth_top, ashlar_top), hz),
               c.sandstone);
  if (h.destroyed) {
    for (const float px : {-1.00F, -0.40F, 0.40F, 1.00F}) {
      desc.add_box(QVector3D(px, mid(k_keep_plinth_top, h.keep + 0.10F), k_keep_z1),
                   QVector3D(0.06F, half(k_keep_plinth_top, h.keep + 0.10F), 0.03F),
                   c.wood_dark,
                   BuildingStateMask::Destroyed);
    }
    return;
  }

  desc.add_box(
      QVector3D(0.0F, mid(k_keep_ashlar_top, h.keep), cz),
      QVector3D(k_keep_hx - 0.01F, half(k_keep_ashlar_top, h.keep), hz - 0.01F),
      c.plaster,
      k_mask_intact);
  desc.add_box(QVector3D(0.0F, k_keep_ashlar_top + 0.05F, cz),
               QVector3D(k_keep_hx + 0.008F, 0.022F, hz + 0.008F),
               BuildingPalette::k_teal,
               k_mask_intact);
  desc.add_box(QVector3D(0.0F, k_keep_ashlar_top + 0.012F, cz),
               QVector3D(k_keep_hx + 0.02F, 0.012F, hz + 0.02F),
               c.sandstone_dark,
               k_mask_intact);
  add_roof_line(desc, c, 0.0F, cz, k_keep_hx, hz, h.keep + 0.02F);

  for (const float px : {-1.00F, -0.40F, 0.40F, 1.00F}) {
    for (const float side : {-1.0F, 1.0F}) {
      const float z = side > 0.0F ? k_keep_z1 : k_keep_z0;
      desc.add_box(
          QVector3D(px, mid(k_keep_plinth_top, h.keep - 0.13F), z + side * 0.025F),
          QVector3D(0.06F, half(k_keep_plinth_top, h.keep - 0.13F), 0.025F),
          c.sandstone,
          k_mask_intact);
    }
  }
  for (const float pz : {-0.95F, -0.42F, 0.10F}) {
    for (const float side : {-1.0F, 1.0F}) {
      desc.add_box(QVector3D(side * (k_keep_hx + 0.025F),
                             mid(k_keep_plinth_top, h.keep - 0.13F),
                             pz),
                   QVector3D(0.025F, half(k_keep_plinth_top, h.keep - 0.13F), 0.06F),
                   c.sandstone,
                   k_mask_intact);
    }
  }
  for (const float course_y : {0.90F, 1.18F}) {
    desc.add_box(QVector3D(0.0F, course_y, cz),
                 QVector3D(k_keep_hx + 0.008F, 0.006F, hz + 0.008F),
                 c.sandstone_dark * 0.92F,
                 k_mask_normal);
  }

  add_slit_z_face(desc, c, -0.70F, 1.20F, k_keep_z0, -1.0F);
  add_slit_z_face(desc, c, 0.0F, 1.20F, k_keep_z0, -1.0F);
  add_slit_z_face(desc, c, 0.70F, 1.20F, k_keep_z0, -1.0F);
  add_slit_z_face(desc, c, -0.70F, 1.20F, k_keep_z1, 1.0F);
  add_slit_z_face(desc, c, 0.70F, 1.20F, k_keep_z1, 1.0F);
  for (const float sz : {-0.70F, -0.16F}) {
    add_slit_x_face(desc, c, -k_keep_hx, 1.20F, sz, -1.0F);
    add_slit_x_face(desc, c, k_keep_hx, 1.20F, sz, 1.0F);
  }

  // Towers hold the corners and the gatehouse the middle of the front, so
  // the curtain between them carries only a few merlons.
  const float merlon_foot = h.keep + 0.02F;
  const float edge = k_flare - k_merlon_depth;
  for (const float mx : {-0.76F, 0.76F}) {
    add_merlon(desc, c, {mx, merlon_foot, k_keep_z1 + edge}, false, k_mask_intact);
    add_merlon(desc,
               c,
               {mx, merlon_foot, k_keep_z0 - edge},
               false,
               mx < 0.0F ? k_mask_normal : k_mask_intact);
  }
  int seed = 11;
  for (const float mz : {-0.86F, -0.42F, 0.02F}) {
    for (const float side : {-1.0F, 1.0F}) {
      add_merlon(desc,
                 c,
                 {side * (k_keep_hx + edge), merlon_foot, mz},
                 true,
                 (seed++ % 3 == 0) ? k_mask_normal : k_mask_intact);
    }
  }
}

void add_towers(BuildingArchetypeDesc& desc,
                const CarthagePalette& c,
                const Heights& h) {
  const std::array<QVector3D, 4> corners{QVector3D(-k_keep_hx, 0.0F, k_keep_z0),
                                         QVector3D(k_keep_hx, 0.0F, k_keep_z0),
                                         QVector3D(-k_keep_hx, 0.0F, k_keep_z1),
                                         QVector3D(k_keep_hx, 0.0F, k_keep_z1)};
  int seed = 31;
  for (const QVector3D& corner : corners) {
    const float x = corner.x();
    const float z = corner.z();
    const bool front = z > 0.0F;
    const float top = h.tower + (front ? 0.0F : 0.06F);

    const float base_half = k_tower_r + 0.10F;
    const float lower_half = k_tower_r + 0.04F;
    const float upper_half = k_tower_r;
    const float lower_top = std::min(k_keep_ashlar_top, top);
    desc.add_box(
        QVector3D(x, mid(k_platform_top, k_keep_plinth_top), z),
        QVector3D(base_half, half(k_platform_top, k_keep_plinth_top), base_half),
        c.stone_dark);
    desc.add_box(QVector3D(x, mid(k_keep_plinth_top, lower_top), z),
                 QVector3D(lower_half, half(k_keep_plinth_top, lower_top), lower_half),
                 c.sandstone);
    if (top > lower_top) {
      desc.add_box(QVector3D(x, mid(lower_top, top), z),
                   QVector3D(upper_half, half(lower_top, top), upper_half),
                   c.plaster);
    }
    if (h.destroyed) {
      const float stub = 0.11F + (front ? 0.07F : 0.0F);
      desc.add_rotated_box(QVector3D(x, top + stub, z),
                           QVector3D(upper_half - 0.12F, stub, upper_half - 0.10F),
                           QVector3D(0.0F, 14.0F, 0.0F),
                           c.sandstone_dark,
                           BuildingStateMask::Destroyed);
      ++seed;
      continue;
    }

    desc.add_box(QVector3D(x, k_keep_ashlar_top + 0.05F, z),
                 QVector3D(lower_half + 0.008F, 0.05F, lower_half + 0.008F),
                 BuildingPalette::k_teal,
                 k_mask_intact);
    const float crown = top + 0.05F;
    add_roof_line(desc, c, x, z, upper_half, upper_half, crown);
    Battlement::add_parapet(
        desc,
        Battlement::Crenel::Rounded,
        Battlement::Parapet{
            .center = QVector3D(x, crown, z),
            .half_x = upper_half + k_flare,
            .half_z = upper_half + k_flare,
            .wall_thickness = k_merlon_depth,
            .breast_height = 0.05F,
            .merlon_height = k_merlon_height,
            .corner_half = k_merlon_half,
            .per_x = 0,
            .per_z = 0,
            .colors = {c.sandstone_light, c.sandstone_light},
            .states = k_mask_intact,
            .fallen = h.damaged ? (1U << (static_cast<unsigned>(seed) % 4U)) : 0U});

    const float slit_x = x + (x > 0.0F ? 1.0F : -1.0F) * (lower_half + 0.004F);
    desc.add_box(QVector3D(slit_x, 1.20F, z),
                 QVector3D(0.02F, 0.15F, 0.03F),
                 c.shadow,
                 k_mask_intact);
    const float slit_z = z + (front ? 1.0F : -1.0F) * (lower_half + 0.004F);
    desc.add_box(QVector3D(x, 1.20F, slit_z),
                 QVector3D(0.03F, 0.15F, 0.02F),
                 c.shadow,
                 k_mask_intact);

    seed += 9;
  }
}

void add_donjon(BuildingArchetypeDesc& desc,
                const CarthagePalette& c,
                const Heights& h) {
  if (h.destroyed) {
    return;
  }
  const float cz = mid(k_donjon_z0, k_donjon_z1);
  const float hz = half(k_donjon_z0, k_donjon_z1);
  const float base_y = k_keep_top - 0.02F;
  const float top = h.donjon;
  const float band_y = base_y + (top - base_y) * 0.55F;

  desc.add_box(QVector3D(0.0F, mid(base_y, band_y), cz),
               QVector3D(k_donjon_hx, half(base_y, band_y), hz),
               c.sandstone,
               k_mask_intact);
  desc.add_box(QVector3D(0.0F, mid(band_y, top), cz),
               QVector3D(k_donjon_hx - 0.01F, half(band_y, top), hz - 0.01F),
               c.plaster,
               k_mask_intact);
  desc.add_box(QVector3D(0.0F, band_y + 0.03F, cz),
               QVector3D(k_donjon_hx + 0.012F, 0.025F, hz + 0.012F),
               BuildingPalette::k_teal,
               k_mask_intact);
  add_roof_line(desc, c, 0.0F, cz, k_donjon_hx, hz, top);
  Battlement::add_parapet(
      desc,
      Battlement::Crenel::Rounded,
      Battlement::Parapet{.center = QVector3D(0.0F, top, cz),
                          .half_x = k_donjon_hx + k_flare,
                          .half_z = hz + k_flare,
                          .wall_thickness = k_merlon_depth,
                          .breast_height = 0.05F,
                          .merlon_height = k_merlon_height,
                          .merlon_half_length = k_merlon_half,
                          .corner_half = k_merlon_half,
                          .per_x = 1,
                          .per_z = 1,
                          .colors = {c.sandstone_light, c.sandstone_light},
                          .states = k_mask_intact,
                          .fallen = h.damaged ? 0b0010'0100'0010U : 0U});

  add_slit_z_face(desc, c, -0.28F, base_y + 0.40F, k_donjon_z1, 1.0F);
  add_slit_z_face(desc, c, 0.28F, base_y + 0.40F, k_donjon_z1, 1.0F);
  add_slit_x_face(desc, c, -k_donjon_hx, base_y + 0.40F, cz, -1.0F);
  add_slit_x_face(desc, c, k_donjon_hx, base_y + 0.40F, cz, 1.0F);

  add_punic_tanit_relief(
      desc,
      QVector3D(0.0F, mid(base_y, top) - 0.02F, k_donjon_z1 + 0.012F),
      BuildingFacadePlane::XY,
      0.34F,
      c.bronze,
      c.brick_dark,
      k_mask_intact);
}

void add_gatehouse(BuildingArchetypeDesc& desc,
                   const CarthagePalette& c,
                   const Heights& h) {
  const float cz = mid(k_gate_z0, k_gate_z1);
  const float hz = half(k_gate_z0, k_gate_z1);
  const float pier_top = h.destroyed ? h.gate : h.gate - 0.02F;

  for (const float side : {-1.0F, 1.0F}) {
    const float px = side * mid(0.30F, k_gate_hx);
    desc.add_box(QVector3D(px, mid(k_platform_top, pier_top), cz),
                 QVector3D(half(0.30F, k_gate_hx), half(k_platform_top, pier_top), hz),
                 c.sandstone);
    desc.add_box(QVector3D(px, mid(k_platform_top, 0.50F), cz),
                 QVector3D(half(0.30F, k_gate_hx) + 0.03F,
                           half(k_platform_top, 0.50F),
                           hz + 0.03F),
                 c.stone_dark);
    desc.add_box(QVector3D(side * (k_gate_hx - 0.05F),
                           mid(k_platform_top, pier_top - 0.05F),
                           k_gate_z1 + 0.02F),
                 QVector3D(0.05F, half(k_platform_top, pier_top - 0.05F), 0.025F),
                 c.sandstone_dark);
  }

  desc.add_box(QVector3D(0.0F, mid(k_platform_top, 1.14F), 0.96F),
               QVector3D(0.30F, half(k_platform_top, 1.14F), 0.035F),
               c.wood_dark);
  desc.add_box(QVector3D(0.0F, mid(k_platform_top, 1.14F), 0.99F),
               QVector3D(0.006F, half(k_platform_top, 1.14F), 0.01F),
               c.shadow);
  for (const float sy : {0.40F, 0.72F, 1.04F}) {
    desc.add_box(QVector3D(0.0F, sy, 0.998F),
                 QVector3D(0.29F, 0.022F, 0.008F),
                 c.bronze,
                 k_mask_intact);
  }

  if (h.destroyed) {
    return;
  }

  desc.add_box(QVector3D(0.0F, mid(k_gate_arch_y, h.gate), cz),
               QVector3D(k_gate_hx - 0.02F, half(k_gate_arch_y, h.gate), hz - 0.02F),
               c.sandstone,
               k_mask_intact);
  desc.add_cylinder(QVector3D(0.0F, k_gate_arch_y, k_gate_z0 + 0.02F),
                    QVector3D(0.0F, k_gate_arch_y, k_gate_z1 + 0.005F),
                    0.31F,
                    c.sandstone_dark,
                    k_mask_intact);
  desc.add_cylinder(QVector3D(0.0F, k_gate_arch_y, k_gate_z1 - 0.06F),
                    QVector3D(0.0F, k_gate_arch_y, k_gate_z1 + 0.012F),
                    0.345F,
                    c.stone_dark,
                    k_mask_intact);

  desc.add_box(QVector3D(0.0F, k_gate_arch_y + 0.36F, k_gate_z1 + 0.026F),
               QVector3D(0.06F, 0.07F, 0.02F),
               c.brick_dark,
               k_mask_intact);

  add_roof_line(desc, c, 0.0F, cz, k_gate_hx, hz, h.gate);
  desc.add_box(QVector3D(0.0F, k_keep_ashlar_top + 0.05F, cz),
               QVector3D(k_gate_hx + 0.012F, 0.03F, hz + 0.012F),
               BuildingPalette::k_teal,
               k_mask_intact);

  add_punic_tanit_relief(desc,
                         QVector3D(0.0F, h.gate - 0.36F, k_gate_z1 + 0.012F),
                         BuildingFacadePlane::XY,
                         0.30F,
                         c.bronze,
                         c.brick_dark,
                         k_mask_intact);

  for (const float mx : {-1.0F, 0.0F, 1.0F}) {
    add_merlon(desc,
               c,
               {mx * (k_gate_hx + k_flare - k_merlon_half),
                h.gate,
                k_gate_z1 + k_flare - k_merlon_depth},
               false,
               (mx == 0.0F) ? k_mask_normal : k_mask_intact);
  }

  const float awn_top_y = k_gate_arch_y - 0.02F;
  const float awn_top_z = k_gate_z1 + 0.01F;
  const float awn_low_y = 1.26F;
  const float awn_low_z = 1.50F;
  const float run = awn_low_z - awn_top_z;
  const float drop = awn_top_y - awn_low_y;
  const float tilt_deg = std::atan2(drop, run) * 180.0F / k_pi;
  const float len = std::sqrt(run * run + drop * drop);
  desc.add_rotated_box(
      QVector3D(0.0F, mid(awn_top_y, awn_low_y), mid(awn_top_z, awn_low_z)),
      QVector3D(0.52F, 0.012F, len * 0.5F),
      QVector3D(tilt_deg, 0.0F, 0.0F),
      k_tyrian_cloth,
      k_mask_normal);
  for (const float stripe_x : {-0.36F, 0.0F, 0.36F}) {
    desc.add_rotated_box(QVector3D(stripe_x,
                                   mid(awn_top_y, awn_low_y) + 0.012F,
                                   mid(awn_top_z, awn_low_z)),
                         QVector3D(0.05F, 0.006F, len * 0.5F - 0.01F),
                         QVector3D(tilt_deg, 0.0F, 0.0F),
                         c.saffron,
                         k_mask_normal);
  }
  desc.add_palette_box(QVector3D(0.0F, awn_low_y - 0.06F, awn_low_z),
                       QVector3D(0.52F, 0.06F, 0.008F),
                       k_team_slot,
                       k_mask_normal);
  desc.add_box(QVector3D(0.0F, awn_low_y - 0.125F, awn_low_z),
               QVector3D(0.52F, 0.012F, 0.010F),
               c.bronze,
               k_mask_normal);
  for (const float px : {-0.50F, 0.50F}) {
    desc.add_cylinder(QVector3D(px, k_platform_top, awn_low_z - 0.02F),
                      QVector3D(px, awn_low_y + 0.02F, awn_low_z - 0.02F),
                      0.022F,
                      c.bronze,
                      k_mask_normal);
    desc.add_box(QVector3D(px, k_platform_top + 0.03F, awn_low_z - 0.02F),
                 QVector3D(0.06F, 0.03F, 0.06F),
                 c.stone_dark,
                 k_mask_normal);
  }
}

void add_drill_yard(BuildingArchetypeDesc& desc,
                    const CarthagePalette& c,
                    const Heights& h) {
  const float rack_x = -0.95F;
  const float rack_z = 1.12F;
  for (const float dx : {-0.30F, 0.30F}) {
    desc.add_box(QVector3D(rack_x + dx, mid(k_platform_top, 1.06F), rack_z),
                 QVector3D(0.03F, half(k_platform_top, 1.06F), 0.03F),
                 c.wood_dark,
                 k_mask_intact);
  }

  desc.add_box(QVector3D(rack_x, 1.08F, rack_z),
               QVector3D(0.34F, 0.02F, 0.03F),
               c.wood_dark,
               k_mask_intact);
  desc.add_box(QVector3D(rack_x, k_platform_top + 0.06F, rack_z + 0.10F),
               QVector3D(0.34F, 0.02F, 0.08F),
               c.wood_dark,
               k_mask_intact);
  for (const float dx : {-0.24F, -0.14F, -0.04F, 0.06F, 0.16F, 0.26F}) {
    desc.add_cylinder(QVector3D(rack_x + dx, k_platform_top, rack_z + 0.18F),
                      QVector3D(rack_x + dx, k_platform_top + 1.75F, rack_z - 0.04F),
                      0.012F,
                      c.wood,
                      k_mask_normal);
    desc.add_cone(QVector3D(rack_x + dx, k_platform_top + 1.75F, rack_z - 0.04F),
                  QVector3D(rack_x + dx, k_platform_top + 1.98F, rack_z - 0.07F),
                  0.022F,
                  c.bronze,
                  k_mask_normal);
  }

  const float lean = 16.0F * k_pi / 180.0F;
  int i = 0;
  for (const float sx : {0.72F, 0.98F, 1.24F}) {
    const float r = 0.17F;
    const float cy = k_platform_top + r * std::cos(lean) + 0.005F;
    const float cz = 1.02F + static_cast<float>(i) * 0.02F;
    const QVector3D axis(0.0F, std::sin(lean), std::cos(lean));
    const QVector3D center(sx, cy, cz);
    desc.add_cylinder(
        center - axis * 0.018F, center + axis * 0.018F, r, c.wood_dark, k_mask_normal);
    desc.add_palette_cylinder(center + axis * 0.018F,
                              center + axis * 0.030F,
                              r - 0.012F,
                              k_team_slot,
                              k_mask_normal);
    desc.add_cylinder(center + axis * 0.030F,
                      center + axis * 0.040F,
                      r * 0.55F,
                      c.bronze,
                      k_mask_normal);
    desc.add_cylinder(center + axis * 0.040F,
                      center + axis * 0.058F,
                      r * 0.16F,
                      c.bronze,
                      k_mask_normal);
    ++i;
  }

  const float post_x = 0.62F;
  const float post_z = 1.40F;
  desc.add_cylinder(
      QVector3D(post_x, k_platform_top, post_z),
      QVector3D(post_x, k_platform_top + (h.destroyed ? 0.50F : 1.42F), post_z),
      0.05F,
      c.wood);
  desc.add_box(QVector3D(post_x, k_platform_top + 0.03F, post_z),
               QVector3D(0.12F, 0.03F, 0.12F),
               c.stone_dark);
  desc.add_box(QVector3D(post_x + 0.16F, k_platform_top + 1.36F, post_z),
               QVector3D(0.18F, 0.02F, 0.02F),
               c.wood_dark,
               k_mask_intact);
  desc.add_cylinder(QVector3D(post_x + 0.30F, k_platform_top + 1.36F, post_z),
                    QVector3D(post_x + 0.30F, k_platform_top + 1.08F, post_z),
                    0.008F,
                    c.sack * 0.7F,
                    k_mask_normal);
  desc.add_box(QVector3D(post_x + 0.30F, k_platform_top + 0.90F, post_z),
               QVector3D(0.09F, 0.19F, 0.09F),
               c.sack,
               k_mask_normal);

  desc.add_box(QVector3D(post_x + 0.30F, k_platform_top + 1.10F, post_z),
               QVector3D(0.05F, 0.02F, 0.05F),
               c.wood_dark,
               k_mask_normal);

  desc.add_box(QVector3D(-1.50F, k_platform_top + 0.11F, 1.10F),
               QVector3D(0.11F, 0.11F, 0.26F),
               c.stone_dark,
               k_mask_intact);
  desc.add_box(QVector3D(-1.50F, k_platform_top + 0.20F, 1.10F),
               QVector3D(0.085F, 0.012F, 0.235F),
               QVector3D(0.28F, 0.40F, 0.46F),
               k_mask_intact);
}

void add_roof_canopy(BuildingArchetypeDesc& desc,
                     const CarthagePalette& c,
                     const Heights& h) {
  if (h.destroyed || h.damaged) {
    return;
  }
  const float deck_y = h.keep + 0.03F;
  const float cx = 0.78F;
  const float cz = 0.06F;
  const float hx = 0.30F;
  const float hz = 0.36F;
  const float post_top = deck_y + 0.46F;
  for (const float sx : {-hx, hx}) {
    for (const float sz : {-hz, hz}) {
      desc.add_cylinder(QVector3D(cx + sx, deck_y, cz + sz),
                        QVector3D(cx + sx, post_top, cz + sz),
                        0.018F,
                        c.wood,
                        k_mask_normal);
    }
  }
  desc.add_box(QVector3D(cx, post_top + 0.01F, cz),
               QVector3D(hx + 0.05F, 0.010F, hz + 0.05F),
               k_tyrian_cloth,
               k_mask_normal);
  for (const float sz : {-0.22F, 0.0F, 0.22F}) {
    desc.add_box(QVector3D(cx, post_top + 0.022F, cz + sz),
                 QVector3D(hx + 0.04F, 0.004F, 0.05F),
                 c.saffron,
                 k_mask_normal);
  }
  desc.add_palette_box(QVector3D(cx, post_top - 0.04F, cz + hz + 0.05F),
                       QVector3D(hx + 0.05F, 0.04F, 0.006F),
                       k_team_slot,
                       k_mask_normal);
  desc.add_box(QVector3D(cx + 0.02F, deck_y + 0.06F, cz - 0.05F),
               QVector3D(0.16F, 0.06F, 0.12F),
               c.sack,
               k_mask_normal);
}

auto build_barracks_desc_impl(BuildingState state) -> BuildingArchetypeDesc {
  CarthagePalette const c = make_palette(QVector3D(1.0F, 1.0F, 1.0F));
  BuildingArchetypeDesc desc("carthage_barracks");
  const Heights h = heights_for(state);

  add_platform(desc, c);
  add_keep(desc, c, h);
  add_towers(desc, c, h);
  add_donjon(desc, c, h);
  add_gatehouse(desc, c, h);
  if (state == BuildingState::Normal) {
    // Watch fires burn on the two towers that flank the gate.
    const Motif::Setter set(desc, state);
    for (const float side : {-1.0F, 1.0F}) {
      Motif::add_punic_incense_stand(
          desc, set.at(side * k_keep_hx, k_keep_z1, h.tower + 0.2F), 1.25F);
    }
  }
  add_drill_yard(desc, c, h);
  add_roof_canopy(desc, c, h);
  if (state == BuildingState::Normal) {
    desc.add_box(QVector3D(k_oven_vent.x(), k_keep_top + 0.10F, k_oven_vent.z()),
                 QVector3D(0.15F, 0.08F, 0.15F),
                 c.plaster_shade,
                 BuildingStateMask::Normal);
    desc.add_cylinder(QVector3D(k_oven_vent.x(), k_keep_top + 0.18F, k_oven_vent.z()),
                      QVector3D(k_oven_vent.x(), k_keep_top + 0.28F, k_oven_vent.z()),
                      0.07F,
                      c.brick_dark,
                      BuildingStateMask::Normal);
  }

  if (state == BuildingState::Damaged) {
    add_rubble_field(desc,
                     RubbleField{.center = QVector3D(0.0F, k_platform_top, 1.15F),
                                 .extent = QVector3D(1.1F, 0.0F, 0.28F),
                                 .stone = c.sandstone_dark,
                                 .stone_dark = c.stone_dark,
                                 .chunk_scale = 0.8F,
                                 .count = 6,
                                 .seed = 487,
                                 .states = BuildingStateMask::Damaged});
  }

  add_ruin_dressing(desc,
                    RuinDressing{.extent = QVector3D(1.46F, 0.0F, 1.28F),
                                 .stone = c.sandstone_dark,
                                 .stone_dark = c.stone_dark,
                                 .timber = c.wood_dark,
                                 .ground_y = k_platform_top,
                                 .scale = 1.25F,
                                 .seed = 487});

  {

    const Motif::Setter set(desc, state);
    for (const float side : {-1.0F, 1.0F}) {
      Motif::add_punic_incense_stand(desc, set.at(side * 0.45F, 1.74F, 0.4F), 1.05F);
    }
  }
  return desc;
}

} // namespace

auto build_barracks_desc(BuildingState state) -> BuildingArchetypeDesc {
  return build_barracks_desc_impl(state);
}

auto build_barracks_grounds_desc(BuildingState) -> BuildingArchetypeDesc {
  CarthagePalette const c = make_palette(QVector3D(1.0F, 1.0F, 1.0F));
  BuildingArchetypeDesc desc("carthage_barracks_grounds");
  add_barracks_grounds(desc,
                       k_grounds,
                       BarracksGroundsStyle{.stone = c.sandstone,
                                            .stone_dark = c.stone_dark,
                                            .timber = c.wood,
                                            .timber_dark = c.wood_dark,
                                            .roof = c.saffron,
                                            .roof_dark = c.oxblood,
                                            .team_cloth = c.indigo});
  return desc;
}

} // namespace Render::GL::Carthage
