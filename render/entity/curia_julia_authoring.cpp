#include <QVector3D>

#include "game/units/building_body.h"
#include "game/units/landmark_walk.h"
#include "render/entity/building_outlines.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/classical_column.h"
#include "render/entity/lot_parts.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/entity/town_roof.h"

namespace Render::GL {
namespace {

namespace Stone = Roman::BuildingPalette;
namespace Plan = Game::Units::LandmarkWalk::Senate;
using Plan::k_floor;
using Plan::k_front;
using Plan::k_rear;
constexpr QVector3D k_patina{0.19F, 0.29F, 0.24F};
constexpr float k_inner_rear = k_rear + Plan::k_thickness;
constexpr float k_inner_front = k_front - Plan::k_thickness;
constexpr float k_middle = (k_rear + k_front) * 0.5F;
constexpr float k_outer_half = Plan::k_hall_half + Plan::k_thickness;
constexpr float k_frieze = 7.50F;
constexpr float k_wall_top = 12.20F;

// Four squares of opus sectile. All the pieces end at the same height as
// the marble slabs around them, including the green and porphyry inlays.
void add_pavement(LotParts& parts) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "opus sectile");
  constexpr ExtrusionRun course{.axis = 1, .from = 0.58F, .to = k_floor};
  for (const float side : {-1.0F, 1.0F}) {
    desc.add_box({side * 1.35F, 0.65F, k_middle},
                 {0.15F, 0.07F, 4.80F},
                 Stone::k_limestone_dark);
  }
  for (int tile = 0; tile < 4; ++tile) {
    const float z = k_middle - 3.60F + 2.40F * static_cast<float>(tile);
    const auto& stone = tile % 2 == 0 ? Stone::k_terracotta_dark : k_patina;
    desc.add_box({0, 0.65F, z}, {0.60F, 0.07F, 0.60F}, Stone::k_marble);
    for (const float x : {-1.20F, 1.20F}) {
      for (const float dz : {-1.20F, 1.20F}) {
        desc.add_extrusion(
            {{x, z}, {0, z + dz}, {x, z + dz}}, course, Stone::k_marble_shade);
      }
      desc.add_extrusion(
          {{x, z}, {x * 0.5F, z - 0.60F}, {x * 0.5F, z + 0.60F}}, course, stone);
      desc.add_extrusion(
          {{0, z + x}, {-0.60F, z + x * 0.5F}, {0.60F, z + x * 0.5F}}, course, stone);
    }
  }
}

void add_podium(LotParts& parts) {
  const BuildingPartLabel label(parts.desc(), "senate steps");
  constexpr float half = Plan::k_stair_half;
  constexpr float end = Plan::k_landing;
  parts.box(-half, half, 0, 0.58F, -end, end, Stone::k_limestone);
  parts.box(-half, -1.50F, 0.58F, k_floor, -end, end, Stone::k_marble);
  parts.box(1.50F, half, 0.58F, k_floor, -end, end, Stone::k_marble);
  parts.box(-1.50F, 1.50F, 0.58F, k_floor, -end, k_middle - 4.80F, Stone::k_marble);
  parts.box(-1.50F, 1.50F, 0.58F, k_floor, k_middle + 4.80F, end, Stone::k_marble);
  add_pavement(parts);
  constexpr float tread = (Plan::k_edge - end) / Plan::k_steps;
  for (int step = 0; step < Plan::k_steps; ++step) {
    const float z = Plan::k_edge - tread * static_cast<float>(step);
    const float y = k_floor * static_cast<float>(step + 1) / Plan::k_steps;
    parts.box(-half, half, 0, y, z - tread, z, Stone::k_marble);
    parts.box(-Plan::k_rear_stair_half,
              Plan::k_rear_stair_half,
              0,
              y,
              -z,
              tread - z,
              Stone::k_marble);
  }
}

// The doors open flat against the exterior beside each passage.
void add_portal(LotParts& parts, float face, float outward) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "bronze doors");
  constexpr float edge = Plan::k_door_half;
  constexpr float lintel = Plan::k_lintel;
  constexpr float thick = Plan::k_thickness * 0.5F;
  const float wall = face - outward * thick;
  const float frame = face + outward * 0.10F;
  desc.add_box({0, (lintel + k_frieze) * 0.5F, wall},
               {edge, (k_frieze - lintel) * 0.5F, thick},
               Stone::k_limestone);
  for (const float direction : {-1.0F, 1.0F}) {
    const float z = wall + direction * (thick + 0.10F);
    desc.add_box({0, lintel + 0.17F, z}, {edge + 0.30F, 0.17F, 0.10F}, Stone::k_marble);
    desc.add_box(
        {0, lintel + 0.45F, z}, {edge + 0.52F, 0.11F, 0.20F}, Stone::k_limestone);
    for (const float side : {-1.0F, 1.0F}) {
      desc.add_box({side * (edge + 0.15F), (k_floor + lintel) * 0.5F, z},
                   {0.15F, (lintel - k_floor) * 0.5F, 0.10F},
                   Stone::k_marble);
    }
    const BuildingPartMaterial bronze(desc, k_building_material_metal);
    for (int i = -4; i <= 4; ++i) {
      const float x = 0.52F * static_cast<float>(i);
      parts.cylinder({x, lintel + 0.17F, z + direction * 0.10F},
                     {x, lintel + 0.17F, z + direction * 0.15F},
                     0.10F,
                     Stone::k_gold);
    }
  }
  for (const float side : {-1.0F, 1.0F}) {
    desc.add_box(
        {side * (edge + k_outer_half) * 0.5F, (k_floor + k_frieze) * 0.5F, wall},
        {(k_outer_half - edge) * 0.5F, (k_frieze - k_floor) * 0.5F, thick},
        Stone::k_limestone);
    const BuildingPartMaterial bronze(desc, k_building_material_metal);
    const float x = side * (edge + 1.35F);
    desc.add_box({x, 3.16F, frame}, {1.03F, 2.39F, 0.10F}, Stone::k_bronze);
    for (const float y : {1.60F, 3.16F, 4.72F}) {
      desc.add_box({x, y, frame + outward * 0.13F}, {0.87F, 0.69F, 0.03F}, k_patina);
      parts.cylinder({x, y, frame + outward * 0.16F},
                     {x, y, frame + outward * 0.24F},
                     0.22F,
                     Stone::k_gold);
    }
  }
}

// A deep, eight-column porch with a continuous red frieze. The broad centre
// bay lines up with both portals and the aisle between the benches.
void add_porch(LotParts& parts, bool damaged) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "chalcidicum");
  constexpr float z = Plan::k_column_z;
  constexpr float half = Plan::k_column_half;
  for (const float side : {-1.0F, 1.0F}) {
    for (const float offset : Plan::k_column_x) {
      const float x = side * offset;
      desc.add_box({x, 0.86F, z}, {half, 0.14F, half}, Stone::k_marble);
      parts.post(x, z, 1.0F, 1.22F, 0.41F, Stone::k_marble_shade);
      if (damaged && x > 7.0F) {
        parts.post(x, z, 1.22F, 2.40F, 0.32F, Stone::k_marble);
        parts.cylinder(
            {6.35F, 1.04F, 5.32F}, {8.20F, 1.04F, 5.84F}, 0.32F, Stone::k_marble);
        continue;
      }
      desc.add_axial_mesh(
          Column::shaft, {x, 1.0F, z}, {x, 6.30F, z}, 0.32F, Stone::k_marble);
      desc.add_axial_mesh(
          Column::echinus, {x, 5.91F, z}, {x, 6.30F, z}, half, Stone::k_limestone);
      desc.add_box({x, 6.40F, z}, {half, 0.10F, half}, Stone::k_marble);
    }
  }
  const float end = damaged ? 6.62F : 8.60F;
  parts.box(-8.60F, end, Plan::k_porch_ceiling, 6.80F, k_front, 7.12F, Stone::k_marble);
  parts.box(-8.50F, end - 0.10F, 6.80F, 7.22F, k_front, 7.02F, Stone::k_blue_accent);
  parts.box(-8.75F, end + 0.15F, 7.22F, k_frieze, k_front, 7.20F, Stone::k_marble);
  // Tuck the high edge under the clerestory sills. The two raking returns
  // close the gap between the courses of tiles and the flat marble cornice.
  constexpr float rise = 0.45F;
  for (const float x : {-8.48F, end - 0.12F}) {
    desc.add_extrusion(
        {{k_front, k_frieze}, {7.12F, k_frieze}, {k_front, k_frieze + rise}},
        {.axis = 0, .from = x - 0.12F, .to = x + 0.12F},
        Stone::k_limestone);
  }
  add_pantile_roof(desc,
                   {.x0 = -8.70F,
                    .x1 = end + 0.10F,
                    .eave_y = k_frieze,
                    .front_z = 7.22F,
                    .rear_z = k_front,
                    .rise = rise,
                    .tile = Stone::k_terracotta,
                    .tile_light = Stone::k_terracotta_light,
                    .tile_dark = Stone::k_terracotta_dark,
                    .cover_pitch = 0.60F,
                    .scale = 2.5F,
                    .lean_to = true});
  const BuildingPartMaterial bronze(desc, k_building_material_metal);
  for (int i = -9; i <= (damaged ? 7 : 9); ++i) {
    const float x = 0.88F * static_cast<float>(i);
    parts.cylinder({x, 7.01F, 7.02F}, {x, 7.01F, 7.09F}, 0.125F, Stone::k_gold);
  }
}

// Three tall, open windows above the porch and on each return. Stone piers
// carry the roof between the grilles, admitting daylight above the benches.
void add_clerestory(LotParts& parts, bool along_z, float wall, bool damaged) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "clerestory");
  const float half = along_z ? (k_inner_front - k_inner_rear) * 0.5F : k_outer_half;
  constexpr float thick = Plan::k_thickness * 0.5F;
  const float pitch = half * 0.60F;
  const float opening = pitch * 0.31F;
  const auto block = [&](float u,
                         float y,
                         float width,
                         float height,
                         float depth,
                         const QVector3D& stone) {
    if (along_z) {
      desc.add_box({wall, y, k_middle + u}, {depth, height, width}, stone);
    } else {
      desc.add_box({u, y, wall}, {width, height, depth}, stone);
    }
  };
  block(0, 7.65F, half, 0.15F, thick + 0.12F, Stone::k_marble);
  block(0, 8.0F, half, 0.20F, thick, Stone::k_marble_shade);
  block(0, 11.85F, half, 0.35F, thick, Stone::k_limestone);
  for (const float side : {-1.0F, 1.0F}) {
    block(side * pitch * 0.5F,
          9.85F,
          pitch * 0.5F - opening,
          1.65F,
          thick,
          Stone::k_limestone);
    block(side * (half + pitch + opening) * 0.5F,
          9.85F,
          (half - pitch - opening) * 0.5F,
          1.65F,
          thick,
          Stone::k_limestone);
  }
  for (const float u : {-pitch, 0.0F, pitch}) {
    block(u, 8.17F, opening + 0.19F, 0.10F, thick + 0.14F, Stone::k_marble);
    block(u, 11.56F, opening + 0.22F, 0.12F, thick + 0.10F, Stone::k_marble);
    if (damaged && u > 0) {
      continue;
    }
    const BuildingPartMaterial metal(desc, k_building_material_metal);
    for (const float offset : {-0.5F, 0.0F, 0.5F}) {
      block(u + offset * opening, 9.85F, 0.045F, 1.65F, 0.055F, k_patina);
    }
    for (const float y : {9.0F, 9.85F, 10.70F}) {
      block(u, y, opening, 0.045F, 0.04F, Stone::k_bronze);
    }
  }
}

// Portraits of magistrates between the outer pilasters, inside the edge of
// the podium. Each corbel carries a marble bust against a dark arched field.
void add_portrait(LotParts& parts, float side, float z, bool broken) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "magistrate portrait");
  const Outline::Opening niche{z - 0.88F, z + 0.88F, 6.34F};
  desc.add_extrusion(Outline::leaf(niche, 2.30F, Outline::Head::Arch),
                     {.axis = 0, .from = side * 7.90F, .to = side * 7.98F},
                     Stone::k_terracotta_dark);
  desc.add_extrusion(Outline::surround(niche, 2.30F, 0.15F, Outline::Head::Arch),
                     {.axis = 0, .from = side * 7.91F, .to = side * 8.14F},
                     Stone::k_marble);
  desc.add_extrusion(Outline::corbel(side * 7.90F, side * 0.62F, 1.80F, 2.30F),
                     {.axis = 2, .from = z - 0.50F, .to = z + 0.50F},
                     Stone::k_limestone);
  const float x = side * 8.24F;
  desc.add_box({x, 2.41F, z}, {0.37F, 0.11F, 1.09F}, Stone::k_marble);
  desc.add_tapered_box({x, 3.12F, z},
                       {0.26F, 0.60F, 0.43F},
                       {.top_x = 0.70F, .top_z = 0.54F},
                       Stone::k_limestone);
  if (broken) {
    return;
  }
  desc.add_tapered_box(
      {x, 4.03F, z}, {0.30F, 0.31F, 0.70F}, {.bottom_z = 0.36F}, Stone::k_marble);
  desc.add_tapered_box(
      {x, 4.50F, z}, {0.30F, 0.16F, 0.70F}, {.top_z = 0.32F}, Stone::k_marble);
  parts.post(x, z, 4.66F, 5.38F, 0.31F, Stone::k_marble);
  parts.post(x - side * 0.03F, z, 5.29F, 5.48F, 0.35F, Stone::k_marble_shade);
}

void add_chamber(LotParts& parts, bool damaged) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "curia walls");
  add_portal(parts, k_front, 1.0F);
  add_portal(parts, k_rear, -1.0F);
  add_clerestory(parts, false, k_front - Plan::k_thickness * 0.5F, damaged);
  add_clerestory(parts, false, k_rear + Plan::k_thickness * 0.5F, damaged);
  for (const float side : {-1.0F, 1.0F}) {
    const float wall = side * (k_outer_half + Plan::k_hall_half) * 0.5F;
    desc.add_box({wall, (k_floor + k_frieze) * 0.5F, k_middle},
                 {Plan::k_thickness * 0.5F,
                  (k_frieze - k_floor) * 0.5F,
                  (k_inner_front - k_inner_rear) * 0.5F},
                 Stone::k_limestone);
    add_clerestory(parts, true, wall, damaged);
    // The pilasters on both faces divide the bays of the side walls.
    for (const float offset : {-4.59F, -1.53F, 1.53F, 4.59F}) {
      const float z = k_middle + offset;
      const float x = side * 8.16F;
      desc.add_box({x, 1.02F, z}, {0.55F, 0.30F, 0.58F}, Stone::k_marble_shade);
      desc.add_box({x, 6.52F, z}, {0.36F, 5.20F, 0.40F}, Stone::k_marble);
      desc.add_box({x, 11.96F, z}, {0.54F, 0.24F, 0.55F}, Stone::k_limestone);
      desc.add_box({side * 7.20F, 4.11F, z}, {0.10F, 3.39F, 0.16F}, Stone::k_marble);
    }
    for (const float offset : {-3.06F, 0.0F, 3.06F}) {
      const float z = k_middle + offset;
      desc.add_box(
          {side * 7.86F, 4.11F, z}, {0.06F, 2.98F, 1.06F}, Stone::k_marble_shade);
      add_portrait(parts, side, z, damaged && offset > 0);
      desc.add_box(
          {side * 7.25F, 4.65F, z}, {0.05F, 2.35F, 1.26F}, Stone::k_blue_accent);
      desc.add_box(
          {side * 7.17F, 4.65F, z}, {0.03F, 2.10F, 1.04F}, Stone::k_terracotta_dark);
      const BuildingPartMaterial bronze(desc, k_building_material_metal);
      parts.cylinder(
          {side * 7.14F, 5.12F, z}, {side * 7.03F, 5.12F, z}, 0.65F, Stone::k_bronze);
      parts.cylinder(
          {side * 7.03F, 5.12F, z}, {side * 6.90F, 5.12F, z}, 0.38F, Stone::k_gold);
    }
  }
}

// Eagle standards on the Forum facade and behind the magistrates.
void add_standards(LotParts& parts, float face, float offset) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "senate standards");
  const float z = face + 0.09F;
  for (const float side : {-1.0F, 1.0F}) {
    const float x = side * offset;
    const BuildingPartMaterial cloth(desc, k_building_material_cloth);
    desc.add_box({x, 4.25F, z}, {0.96F, 1.97F, 0.05F}, Stone::k_blue_accent);
    const BuildingPartMaterial bronze(desc, k_building_material_metal);
    parts.cylinder(
        {x - 1.13F, 6.22F, z}, {x + 1.13F, 6.22F, z}, 0.09F, Stone::k_bronze);
    desc.add_box({x, 2.52F, z + 0.07F}, {0.96F, 0.07F, 0.02F}, Stone::k_gold);
    for (const float wing : {-1.0F, 1.0F}) {
      desc.add_rotated_box({x + wing * 0.40F, 4.57F, z + 0.09F},
                           {0.42F, 0.16F, 0.04F},
                           {0, 0, wing * 26.0F},
                           Stone::k_gold);
    }
    desc.add_tapered_box({x, 4.29F, z + 0.12F},
                         {0.24F, 0.48F, 0.07F},
                         {.bottom_x = 0.38F},
                         Stone::k_gold);
    desc.add_box({x + 0.06F, 4.83F, z + 0.12F}, {0.17F, 0.11F, 0.06F}, Stone::k_gold);
  }
}

// The magistrates' folding seats face the Forum, one on either side of
// the passage to the rear stair.
void add_curule_seat(LotParts& parts, float x, float z, float y) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "curule seat");
  const BuildingPartMaterial bronze(desc, k_building_material_metal);
  for (const float offset : {-0.18F, 0.18F}) {
    for (const float side : {-1.0F, 1.0F}) {
      parts.cylinder({x + side * 0.28F, y, z + offset},
                     {x - side * 0.28F, y + 0.40F, z + offset},
                     0.042F,
                     Stone::k_bronze);
    }
  }
  parts.cylinder(
      {x, y + 0.20F, z - 0.25F}, {x, y + 0.20F, z + 0.25F}, 0.074F, Stone::k_gold);
  desc.add_box({x, y + 0.42F, z}, {0.36F, 0.04F, 0.23F}, Stone::k_gold);
  const BuildingPartMaterial cloth(desc, k_building_material_cloth);
  desc.add_box({x, y + 0.50F, z}, {0.32F, 0.04F, 0.21F}, Stone::k_blue_accent);
}

void add_benches(LotParts& parts, bool ruined) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "senate benches");
  constexpr float width = Plan::k_hall_half - Plan::k_aisle_half;
  constexpr float pitch = width / 5.0F;
  constexpr float start = Plan::k_bench_rear + 1.20F;
  constexpr float half = (Plan::k_bench_front - start) * 0.5F;
  constexpr float middle = start + half;
  for (const float side : {-1.0F, 1.0F}) {
    const float seat = side * (Plan::k_aisle_half + width * 0.5F);
    desc.add_box({seat, k_floor + 0.15F, start - 0.60F},
                 {width * 0.5F, 0.15F, 0.60F},
                 Stone::k_marble_shade);
    if (!ruined) {
      for (const float offset : {-1.30F, 0.0F, 1.30F}) {
        add_curule_seat(parts, seat + offset, start - 0.60F, k_floor + 0.30F);
      }
    }
    for (int row = 0; row < 5; ++row) {
      const float level = static_cast<float>(row);
      const float x = side * (Plan::k_aisle_half + (level + 0.5F) * pitch);
      const float rise = 0.18F + level * 0.29F;
      desc.add_box({x, k_floor + rise * 0.5F, middle},
                   {pitch * 0.5F, rise * 0.5F, half},
                   Stone::k_marble);
      if (ruined) {
        continue;
      }
      const BuildingPartMaterial wood(desc, k_building_material_wood);
      for (const float z : {-2.55F, -0.85F, 0.85F, 2.55F}) {
        desc.add_box({x, k_floor + rise + 0.18F, middle + z},
                     {0.18F, 0.18F, 0.065F},
                     Stone::k_cedar_dark);
      }
      desc.add_box({x, k_floor + rise + 0.41F, middle},
                   {0.23F, 0.05F, half - 0.06F},
                   Stone::k_cedar);
    }
  }
}

void add_coffers(LotParts& parts) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "coffered ceiling");
  const BuildingPartMaterial wood(desc, k_building_material_wood);
  constexpr float half = (k_inner_front - k_inner_rear) * 0.5F;
  constexpr float y = (Plan::k_ceiling + k_wall_top) * 0.5F;
  constexpr float depth = (k_wall_top - Plan::k_ceiling) * 0.5F;
  for (const float x : {-6.0F, -3.60F, -1.20F, 1.20F, 3.60F, 6.0F}) {
    desc.add_box({x, y, k_middle}, {0.13F, depth, half}, Stone::k_cedar_dark);
  }
  for (int i = -2; i <= 2; ++i) {
    const float z = k_middle + static_cast<float>(i) * 2.0F;
    desc.add_box({0, y, z}, {Plan::k_hall_half, depth - 0.01F, 0.13F}, Stone::k_cedar);
  }
}

// A gilded Victory on the ridge, flanked by spearmen on the two corners.
void add_roof_statues(LotParts& parts) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "winged victory");
  const BuildingPartMaterial metal(desc, k_building_material_metal);
  constexpr float z = k_front + 0.22F;
  desc.add_box({0, 15.43F, z}, {0.48F, 0.30F, 0.40F}, Stone::k_bronze);
  desc.add_tapered_box({0, 16.50F, z},
                       {0.40F, 0.77F, 0.28F},
                       {.top_x = 0.50F, .top_z = 0.65F},
                       Stone::k_gold);
  parts.post(0, z, 16.82F, 17.31F, 0.22F, Stone::k_gold);
  parts.post(0, z, 17.31F, 17.68F, 0.17F, Stone::k_gold);
  parts.cylinder({0, 17.09F, z}, {0.56F, 17.55F, z + 0.55F}, 0.09F, Stone::k_gold);
  parts.cylinder({0, 17.09F, z}, {-0.42F, 16.65F, z + 0.54F}, 0.09F, Stone::k_gold);
  for (const float side : {-1.0F, 1.0F}) {
    // The primaries spread out behind the shoulders, clear of the arms.
    desc.add_extrusion({{side * 0.13F, 16.74F},
                        {side * 0.54F, 17.58F},
                        {side * 1.02F, 17.72F},
                        {side * 1.78F, 18.18F},
                        {side * 1.58F, 17.72F},
                        {side * 1.17F, 17.45F},
                        {side * 1.64F, 17.58F},
                        {side * 1.33F, 17.19F},
                        {side * 0.95F, 17.06F},
                        {side * 1.40F, 17.09F},
                        {side * 1.06F, 16.80F},
                        {side * 0.17F, 16.48F}},
                       {.axis = 2, .from = z - 0.32F, .to = z - 0.10F},
                       Stone::k_gold);
    const float x = side * 8.04F;
    desc.add_box({x, 13.20F, z}, {0.45F, 0.25F, 0.38F}, Stone::k_bronze);
    desc.add_tapered_box(
        {x, 14.06F, z}, {0.30F, 0.61F, 0.25F}, {.top_x = 0.62F}, Stone::k_gold);
    parts.post(x, z, 14.67F, 15.01F, 0.17F, Stone::k_gold);
    parts.post(x + 0.40F * side, z, 13.45F, 15.54F, 0.05F, Stone::k_gold);
    desc.add_cone({x + 0.40F * side, 15.54F, z},
                  {x + 0.40F * side, 15.93F, z},
                  0.11F,
                  Stone::k_gold);
    const float shield = x - side * 0.23F;
    parts.cylinder(
        {shield, 14.14F, z + 0.10F}, {shield, 14.14F, z + 0.24F}, 0.42F, k_patina);
    desc.add_cone(
        {shield, 14.14F, z + 0.24F}, {shield, 14.14F, z + 0.39F}, 0.29F, Stone::k_gold);
    parts.cylinder(
        {x, 14.45F, z}, {x + 0.40F * side, 14.55F, z}, 0.085F, Stone::k_gold);
  }
  // A bronze shield and two branches of gilded laurel in the pediment.
  parts.cylinder({0, 13.90F, 5.04F}, {0, 13.90F, 5.22F}, 0.83F, Stone::k_bronze);
  parts.cylinder({0, 13.90F, 5.22F}, {0, 13.90F, 5.29F}, 0.65F, k_patina);
  parts.cylinder({0, 13.90F, 5.29F}, {0, 13.90F, 5.40F}, 0.33F, Stone::k_gold);
  for (const float side : {-1.0F, 1.0F}) {
    parts.cylinder({side * 0.72F, 13.64F, 5.14F},
                   {side * 5.50F, 13.05F, 5.14F},
                   0.07F,
                   Stone::k_bronze);
    for (int i = 0; i < 7; ++i) {
      const float t = static_cast<float>(i);
      const float x = side * (1.22F + 0.63F * t);
      const float y = 13.58F - t * 0.078F;
      for (const float leaf : {-1.0F, 1.0F}) {
        desc.add_tapered_box({x, y + leaf * (0.25F - 0.02F * t), 5.14F},
                             {0.13F, 0.43F - 0.024F * t, 0.055F},
                             {.bottom_x = 0.56F, .top_x = 0.0F},
                             Stone::k_gold,
                             BuildingStateMask::All,
                             {0, 0, side * (leaf * 45.0F - 90.0F)});
      }
    }
  }
}

void add_roof(LotParts& parts, bool damaged) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "senate pediments");
  parts.box(-8.75F, 8.75F, k_wall_top, 12.45F, -7.0F, 4.80F, Stone::k_limestone_shade);
  parts.box(-8.95F, 8.95F, 12.45F, 12.78F, -7.20F, 5.0F, Stone::k_marble);
  desc.add_tapered_box({0, 13.98F, k_middle},
                       {8.80F, 1.20F, 6.18F},
                       {.top_x = 0.0F},
                       Stone::k_limestone);
  for (const float side : {-1.0F, 1.0F}) {
    const QVector3D pitch(0.0F, 0.0F, -side * 15.1F);
    const float x = side * Plan::k_roof_half * 0.5F;
    for (const float z : {-7.40F, 5.20F}) {
      desc.add_rotated_box(
          {x, 14.0F, z}, {4.61F, 0.19F, 0.12F}, pitch, Stone::k_marble);
    }
    const BuildingPartMaterial tiles(desc, k_building_material_ceramic);
    // Each course laps over the next. The caps span their joints, ending
    // at a row of moulded antefixes just clear of the marble drip.
    constexpr int courses = 8;
    for (int i = 0; i < courses; ++i) {
      const float t = (static_cast<float>(i) + 0.5F) / courses;
      desc.add_rotated_box({side * Plan::k_roof_half * t,
                            Plan::k_eave + Plan::k_rise * (1.0F - t) - 0.07F,
                            k_middle},
                           {0.61F, 0.08F, 6.22F},
                           {0, 0, -side * 12.6F},
                           weathered(Stone::k_terracotta, i + 17, 0.08F));
    }
    for (int i = 0; i < 25; ++i) {
      const float z = k_middle - 6.0F + 0.50F * static_cast<float>(i);
      parts.cylinder({side * Plan::k_roof_half, Plan::k_eave, z},
                     {0.0F, Plan::k_eave + Plan::k_rise, z},
                     0.065F,
                     weathered(Stone::k_terracotta_light, i + 35, 0.065F));
      if (i % 3 == 0) {
        parts.cylinder({side * 8.80F, 12.99F, z},
                       {side * 8.94F, 12.99F, z},
                       0.21F,
                       Stone::k_terracotta_dark);
        desc.add_cone({side * 8.94F, 12.99F, z},
                      {side * 9.00F, 12.99F, z},
                      0.15F,
                      Stone::k_terracotta_light);
      }
    }
  }
  const BuildingPartMaterial tiles(desc, k_building_material_ceramic);
  parts.cylinder(
      {0, 15.28F, -7.45F}, {0, 15.28F, 5.25F}, 0.20F, Stone::k_terracotta_dark);
  if (!damaged) {
    add_roof_statues(parts);
  }
}

void add_ruin(LotParts& parts) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "exposed senate benches");
  parts.box(-k_outer_half,
            -Plan::k_door_half,
            k_floor,
            4.50F,
            k_rear,
            k_inner_rear,
            Stone::k_limestone_shade);
  parts.box(-7.40F, -3.10F, 4.50F, 6.0F, -6.65F, -6.25F, Stone::k_marble_shade);
  for (const float side : {-1.0F, 1.0F}) {
    const float height = side < 0.0F ? 3.87F : 2.28F;
    const float wall = side * (k_outer_half + Plan::k_hall_half) * 0.5F;
    parts.box(wall - 0.25F,
              wall + 0.25F,
              k_floor,
              height,
              k_inner_rear,
              k_inner_front,
              Stone::k_limestone);
    for (const float x : Plan::k_column_x) {
      parts.post(side * x,
                 Plan::k_column_z,
                 k_floor,
                 height + 0.12F * x,
                 0.32F,
                 Stone::k_marble);
    }
    desc.add_rotated_box({side * 5.95F, 1.02F, 4.43F},
                         {1.94F, 0.30F, 0.32F},
                         {0, side * 22.0F, 0},
                         Stone::k_limestone_shade);
  }
}

} // namespace

auto build_curia_julia_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("roman_curia_julia_0");
  desc.set_material(k_building_material_stone);
  LotParts parts(desc);
  add_podium(parts);
  add_benches(parts, state == BuildingState::Destroyed);
  if (state == BuildingState::Destroyed) {
    add_ruin(parts);
  } else {
    const bool damaged = state == BuildingState::Damaged;
    add_chamber(parts, damaged);
    add_porch(parts, damaged);
    if (!damaged) {
      add_standards(parts, k_inner_rear, 4.98F);
      add_standards(parts, k_front, 6.35F);
    }
    add_coffers(parts);
    add_roof(parts, damaged);
  }
  constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
  desc.scale_uniformly(1.0F / scale.horizontal);
  return desc;
}

} // namespace Render::GL
