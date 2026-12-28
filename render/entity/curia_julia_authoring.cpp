#include <QVector3D>

#include "game/units/building_body.h"
#include "game/units/landmark_walk.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/classical_column.h"
#include "render/entity/lot_parts.h"
#include "render/entity/nations/roman/building_palette.h"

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
constexpr float k_outer_half = 3.09F;

// The marble, porphyry and green stone are flush with the landings. Each
// square is cut into a central slab, a diamond and four corner stones.
void add_pavement(LotParts& parts) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "opus sectile");
  constexpr ExtrusionRun course{.axis = 1, .from = 0.58F, .to = k_floor};
  for (const float side : {-1.0F, 1.0F}) {
    desc.add_box(
        {side * 0.825F, 0.65F, -0.60F}, {0.075F, 0.07F, 3.0F}, Stone::k_limestone_dark);
  }
  for (int tile = 0; tile < 4; ++tile) {
    const float z = -2.85F + 1.50F * static_cast<float>(tile);
    const auto& stone = tile % 2 == 0 ? Stone::k_terracotta_dark : k_patina;
    desc.add_box({0, 0.65F, z}, {0.375F, 0.07F, 0.375F}, Stone::k_marble);
    for (const float x : {-0.75F, 0.75F}) {
      for (const float dz : {-0.75F, 0.75F}) {
        desc.add_extrusion(
            {{x, z}, {0, z + dz}, {x, z + dz}}, course, Stone::k_marble_shade);
      }
      desc.add_extrusion(
          {{x, z}, {x * 0.5F, z - 0.375F}, {x * 0.5F, z + 0.375F}}, course, stone);
      desc.add_extrusion(
          {{0, z + x}, {-0.375F, z + x * 0.5F}, {0.375F, z + x * 0.5F}}, course, stone);
    }
  }
}

void add_podium(LotParts& parts) {
  const BuildingPartLabel label(parts.desc(), "senate steps");
  // The stair at the back is cut into the podium, under the second lintel.
  constexpr float edge = Plan::k_door_half;
  const auto course =
      [&](float half, float bottom, float top, float rear, const QVector3D& stone) {
        parts.box(-half, -edge, bottom, top, rear, Plan::k_landing, stone);
        parts.box(edge, half, bottom, top, rear, Plan::k_landing, stone);
      };
  course(3.89F, 0.0F, 0.24F, -4.97F, Stone::k_limestone_shade);
  course(3.75F, 0.24F, 0.58F, -4.83F, Stone::k_limestone);
  course(3.81F, 0.58F, k_floor, -4.91F, Stone::k_marble);
  parts.box(
      -edge, edge, 0, 0.58F, -Plan::k_landing, Plan::k_landing, Stone::k_limestone);
  parts.box(-edge, edge, 0.58F, k_floor, -Plan::k_landing, -3.60F, Stone::k_marble);
  parts.box(-edge, edge, 0.58F, k_floor, 2.40F, Plan::k_landing, Stone::k_marble);
  add_pavement(parts);
  constexpr float tread = (Plan::k_edge - Plan::k_landing) / Plan::k_steps;
  for (int step = 0; step < Plan::k_steps; ++step) {
    const float z = Plan::k_edge - tread * static_cast<float>(step);
    const float y = k_floor * static_cast<float>(step + 1) / Plan::k_steps;
    parts.box(
        -Plan::k_stair_half, Plan::k_stair_half, 0, y, z - tread, z, Stone::k_marble);
    parts.box(
        -Plan::k_door_half, Plan::k_door_half, 0, y, -z, tread - z, Stone::k_marble);
  }
}

// Both bronze leaves lie open against the outer wall.
void add_portal(LotParts& parts, float face, float outward) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "bronze doors");
  constexpr float edge = Plan::k_door_half;
  constexpr float width = k_outer_half - edge;
  constexpr float lintel = Plan::k_lintel;
  const float wall = face - outward * Plan::k_thickness * 0.5F;
  const float frame = face + outward * 0.07F;
  desc.add_box({0, (lintel + 4.63F) * 0.5F, wall},
               {edge, (4.63F - lintel) * 0.5F, Plan::k_thickness * 0.5F},
               Stone::k_limestone);
  for (const float direction : {-1.0F, 1.0F}) {
    const float z = wall + direction * (Plan::k_thickness * 0.5F + 0.07F);
    desc.add_box({0, lintel + 0.11F, z}, {edge + 0.18F, 0.11F, 0.07F}, Stone::k_marble);
    desc.add_box(
        {0, lintel + 0.29F, z}, {edge + 0.30F, 0.07F, 0.14F}, Stone::k_limestone);
    for (const float side : {-1.0F, 1.0F}) {
      desc.add_box({side * (edge + 0.09F), (k_floor + lintel) * 0.5F, z},
                   {0.09F, (lintel - k_floor) * 0.5F, 0.07F},
                   Stone::k_marble);
    }
    const BuildingPartMaterial bronze(desc, k_building_material_metal);
    for (int i = -3; i <= 3; ++i) {
      const float x = 0.29F * static_cast<float>(i);
      parts.cylinder({x, lintel + 0.11F, z + direction * 0.07F},
                     {x, lintel + 0.11F, z + direction * 0.10F},
                     0.06F,
                     Stone::k_gold);
    }
  }
  for (const float side : {-1.0F, 1.0F}) {
    desc.add_box({side * (edge + width * 0.5F), (k_floor + 4.63F) * 0.5F, wall},
                 {width * 0.5F, (4.63F - k_floor) * 0.5F, Plan::k_thickness * 0.5F},
                 Stone::k_limestone);
    const BuildingPartMaterial bronze(desc, k_building_material_metal);
    const float x = side * (edge + 0.64F);
    desc.add_box({x, 2.08F, frame}, {0.44F, 1.33F, 0.07F}, Stone::k_bronze);
    for (const float y : {1.23F, 2.08F, 2.93F}) {
      desc.add_box({x, y, frame + outward * 0.09F}, {0.35F, 0.35F, 0.02F}, k_patina);
      parts.cylinder({x, y, frame + outward * 0.11F},
                     {x, y, frame + outward * 0.15F},
                     0.077F,
                     Stone::k_gold);
    }
  }
}

// The low Chalcidicum leaves the three windows of the tall chamber exposed.
void add_porch(LotParts& parts, bool damaged) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "chalcidicum");
  for (const float x : {-Plan::k_column_x[1],
                        -Plan::k_column_x[0],
                        Plan::k_column_x[0],
                        Plan::k_column_x[1]}) {
    constexpr float z = Plan::k_column_z;
    constexpr float half = Plan::k_column_half;
    parts.box(x - half, x + half, k_floor, 0.90F, z - half, z + half, Stone::k_marble);
    parts.post(x, z, 0.90F, 1.04F, 0.22F, Stone::k_marble_shade);
    if (damaged && x > 2.0F) {
      parts.post(x, z, 1.04F, 1.88F, 0.17F, Stone::k_marble);
      parts.cylinder(
          {1.60F, 0.90F, 3.20F}, {2.85F, 0.90F, 3.45F}, 0.18F, Stone::k_marble);
      continue;
    }
    // Let the shaft reach through the mouldings, which drop out at distance.
    desc.add_axial_mesh(
        Column::shaft, {x, 0.90F, z}, {x, 4.00F, z}, 0.17F, Stone::k_marble);
    desc.add_axial_mesh(
        Column::echinus, {x, 3.79F, z}, {x, 4.00F, z}, 0.24F, Stone::k_limestone);
    parts.box(x - 0.25F,
              x + 0.25F,
              4.00F,
              Plan::k_porch_ceiling,
              z - 0.25F,
              z + 0.25F,
              Stone::k_marble);
  }
  const float end = damaged ? 1.62F : 3.44F;
  parts.box(-3.44F, end, Plan::k_porch_ceiling, 4.29F, k_front, 3.83F, Stone::k_marble);
  parts.box(-3.38F, end - 0.06F, 4.29F, 4.49F, k_front, 3.78F, Stone::k_blue_accent);
  parts.box(-3.53F, end + 0.09F, 4.49F, 4.63F, k_front, 3.89F, Stone::k_marble);
  const BuildingPartMaterial bronze(desc, k_building_material_metal);
  for (int i = -5; i <= (damaged ? 2 : 5); ++i) {
    const float x = 0.60F * static_cast<float>(i);
    parts.cylinder({x, 4.39F, 3.78F}, {x, 4.39F, 3.81F}, 0.063F, Stone::k_gold);
  }
}

// Three high windows on each side let the daylight reach the benches. The
// stone sill projects on both faces, with bronze bars set back in the opening.
void add_clerestory(LotParts& parts, bool along_z, float wall, bool damaged) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "clerestory");
  const float half = along_z ? (k_inner_front - k_inner_rear) * 0.5F : k_outer_half;
  const float thick =
      along_z ? (k_outer_half - Plan::k_hall_half) * 0.5F : Plan::k_thickness * 0.5F;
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
  block(0, 4.725F, half, 0.095F, thick + 0.07F, Stone::k_marble);
  block(0, 4.95F, half, 0.13F, thick, Stone::k_marble_shade);
  block(0, 7.565F, half, 0.225F, thick, Stone::k_limestone);
  for (const float side : {-1.0F, 1.0F}) {
    block(side * 0.89F, 6.21F, 0.30F, 1.13F, thick, Stone::k_limestone);
    block(side * (half + 2.37F) * 0.5F,
          6.21F,
          (half - 2.37F) * 0.5F,
          1.13F,
          thick,
          Stone::k_limestone);
  }
  for (const float u : {-1.78F, 0.0F, 1.78F}) {
    block(u, 5.06F, 0.73F, 0.07F, thick + 0.10F, Stone::k_marble);
    if (damaged && u > 0) {
      continue;
    }
    const BuildingPartMaterial metal(desc, k_building_material_metal);
    for (const float offset : {-0.20F, 0.20F}) {
      block(u + offset, 6.21F, 0.026F, 1.13F, 0.036F, k_patina);
    }
    for (const float y : {5.64F, 6.21F, 6.78F}) {
      block(u, y, 0.59F, 0.026F, 0.025F, Stone::k_bronze);
    }
  }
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
    desc.add_box({wall, (k_floor + 4.63F) * 0.5F, k_middle},
                 {(k_outer_half - Plan::k_hall_half) * 0.5F,
                  (4.63F - k_floor) * 0.5F,
                  (k_inner_front - k_inner_rear) * 0.5F},
                 Stone::k_limestone);
    add_clerestory(parts, true, wall, damaged);
    // Four great buttresses frame the quieter side elevations.
    for (const float z : {-4.10F, 2.34F}) {
      const float x = side * 3.28F;
      desc.add_box({x, 0.92F, z}, {0.42F, 0.20F, 0.65F}, Stone::k_marble_shade);
      desc.add_box({x, 4.30F, z}, {0.32F, 3.18F, 0.55F}, Stone::k_marble);
      desc.add_box({x, 7.635F, z}, {0.41F, 0.155F, 0.63F}, Stone::k_limestone);
    }
    for (int slab = 0; slab < 4; ++slab) {
      const float z = -2.83F + static_cast<float>(slab) * 1.30F;
      desc.add_box(
          {side * 3.12F, 2.61F, z}, {0.03F, 1.53F, 0.63F}, Stone::k_marble_shade);
    }
    // Painted panels between the marble pilasters behind the senators.
    for (const float z : {-2.65F, k_middle, 0.91F}) {
      const float x = side * (Plan::k_hall_half - 0.03F);
      desc.add_box({x, 2.98F, z}, {0.03F, 1.35F, 0.82F}, Stone::k_blue_accent);
      desc.add_box({x - side * 0.04F, 2.98F, z},
                   {0.02F, 1.18F, 0.66F},
                   Stone::k_terracotta_dark);
      const BuildingPartMaterial bronze(desc, k_building_material_metal);
      parts.cylinder(
          {x, 3.42F, z}, {x - side * 0.10F, 3.42F, z}, 0.36F, Stone::k_bronze);
      parts.cylinder({x, 3.42F, z}, {x - side * 0.14F, 3.42F, z}, 0.15F, Stone::k_gold);
    }
    for (const float offset : {-2.67F, -0.89F, 0.89F, 2.67F}) {
      const float x = side * (Plan::k_hall_half - 0.06F);
      desc.add_box(
          {x, 2.61F, k_middle + offset}, {0.06F, 1.89F, 0.09F}, Stone::k_marble);
      desc.add_box(
          {x, 4.55F, k_middle + offset}, {0.12F, 0.08F, 0.18F}, Stone::k_marble_shade);
    }
  }
}

// A pair of eagle standards behind the magistrates.
void add_standards(LotParts& parts) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "senate standards");
  constexpr float z = k_inner_rear + 0.07F;
  for (const float side : {-1.0F, 1.0F}) {
    const float x = side * (Plan::k_hall_half + Plan::k_aisle_half) * 0.5F;
    const BuildingPartMaterial cloth(desc, k_building_material_cloth);
    desc.add_box({x, 3.10F, z}, {0.48F, 1.14F, 0.045F}, Stone::k_blue_accent);
    const BuildingPartMaterial bronze(desc, k_building_material_metal);
    parts.cylinder(
        {x - 0.61F, 4.24F, z}, {x + 0.61F, 4.24F, z}, 0.056F, Stone::k_bronze);
    desc.add_box({x, 2.10F, z + 0.05F}, {0.48F, 0.04F, 0.02F}, Stone::k_gold);
    for (const float wing : {-1.0F, 1.0F}) {
      desc.add_rotated_box({x + wing * 0.20F, 3.22F, z + 0.07F},
                           {0.21F, 0.08F, 0.02F},
                           {0, 0, wing * 26.0F},
                           Stone::k_gold);
    }
    desc.add_tapered_box({x, 3.08F, z + 0.08F},
                         {0.12F, 0.24F, 0.03F},
                         {.bottom_x = 0.38F},
                         Stone::k_gold);
    desc.add_box({x + 0.03F, 3.35F, z + 0.08F}, {0.085F, 0.055F, 0.03F}, Stone::k_gold);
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
  constexpr float pitch = width / 3.0F;
  constexpr float start = Plan::k_bench_rear + 1.20F;
  constexpr float half = (Plan::k_bench_front - start) * 0.5F;
  constexpr float middle = start + half;
  for (const float side : {-1.0F, 1.0F}) {
    const float seat = side * (Plan::k_aisle_half + width * 0.5F);
    desc.add_box({seat, k_floor + 0.15F, start - 0.60F},
                 {width * 0.5F, 0.15F, 0.60F},
                 Stone::k_marble_shade);
    if (!ruined) {
      add_curule_seat(parts, seat, start - 0.60F, k_floor + 0.30F);
    }
    for (int row = 0; row < 3; ++row) {
      const float level = static_cast<float>(row);
      const float x = side * (Plan::k_aisle_half + (level + 0.5F) * pitch);
      const float rise = 0.13F + level * 0.22F;
      desc.add_box({x, k_floor + rise * 0.5F, middle},
                   {pitch * 0.5F, rise * 0.5F, half},
                   Stone::k_marble);
      if (ruined) {
        continue;
      }
      const BuildingPartMaterial wood(desc, k_building_material_wood);
      for (const float z : {-1.80F, -0.60F, 0.60F, 1.80F}) {
        desc.add_box({x, k_floor + rise + 0.13F, middle + z},
                     {0.13F, 0.13F, 0.05F},
                     Stone::k_cedar_dark);
      }
      desc.add_box({x, k_floor + rise + 0.30F, middle},
                   {0.17F, 0.04F, half - 0.06F},
                   Stone::k_cedar);
    }
  }
}

void add_coffers(LotParts& parts) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "coffered ceiling");
  const BuildingPartMaterial wood(desc, k_building_material_wood);
  constexpr float half = (k_inner_front - k_inner_rear) * 0.5F;
  constexpr float y = (Plan::k_ceiling + 7.79F) * 0.5F;
  constexpr float depth = (7.79F - Plan::k_ceiling) * 0.5F;
  for (const float x : {-1.80F, -0.60F, 0.60F, 1.80F}) {
    desc.add_box({x, y, k_middle}, {0.07F, depth, half}, Stone::k_cedar_dark);
  }
  for (int i = -2; i <= 2; ++i) {
    const float z = k_middle + static_cast<float>(i) * 1.12F;
    desc.add_box({0, y, z}, {Plan::k_hall_half, depth - 0.01F, 0.07F}, Stone::k_cedar);
  }
}

// Octavian's denarius (RIC I 266) shows a winged Victory on the ridge,
// spearmen at the corners and a relief between the two slopes.
void add_roof_statues(LotParts& parts) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "winged victory");
  const BuildingPartMaterial metal(desc, k_building_material_metal);
  desc.add_box({0, 9.32F, 2.93F}, {0.23F, 0.16F, 0.23F}, Stone::k_bronze);
  desc.add_tapered_box({0, 9.87F, 2.93F},
                       {0.21F, 0.39F, 0.14F},
                       {.top_x = 0.50F, .top_z = 0.65F},
                       Stone::k_gold);
  parts.post(0, 2.93F, 10.02F, 10.30F, 0.115F, Stone::k_gold);
  parts.post(0, 2.95F, 10.30F, 10.48F, 0.085F, Stone::k_gold);
  parts.cylinder({0, 10.19F, 3.00F}, {0.28F, 10.42F, 3.23F}, 0.045F, Stone::k_gold);
  parts.cylinder({0, 10.19F, 3.00F}, {-0.21F, 9.97F, 3.20F}, 0.045F, Stone::k_gold);
  for (const float side : {-1.0F, 1.0F}) {
    desc.add_tapered_box({side * 0.31F, 10.28F, 2.86F},
                         {0.15F, 0.42F, 0.05F},
                         {.bottom_x = 0.36F},
                         Stone::k_gold,
                         BuildingStateMask::All,
                         {0, 0, -side * 46.0F});

    const float x = side * 3.42F;
    desc.add_box({x, 8.32F, 2.93F}, {0.23F, 0.14F, 0.21F}, Stone::k_bronze);
    desc.add_tapered_box(
        {x, 8.79F, 2.93F}, {0.15F, 0.33F, 0.12F}, {.top_x = 0.62F}, Stone::k_gold);
    parts.post(x, 2.93F, 9.12F, 9.29F, 0.085F, Stone::k_gold);
    parts.post(x + 0.18F * side, 2.93F, 8.46F, 9.53F, 0.027F, Stone::k_gold);
    parts.cylinder(
        {x, 8.98F, 2.93F}, {x + 0.18F * side, 9.04F, 2.93F}, 0.043F, Stone::k_gold);

    desc.add_tapered_box({side * 0.95F, 8.31F, 3.09F},
                         {0.53F, 0.16F, 0.05F},
                         {.top_x = 0.64F},
                         Stone::k_bronze);
    parts.post(side * 0.55F, 3.08F, 8.37F, 8.62F, 0.084F, Stone::k_bronze);
  }
  desc.add_tapered_box(
      {0, 8.41F, 3.08F}, {0.21F, 0.27F, 0.08F}, {.top_x = 0.62F}, Stone::k_bronze);
  parts.post(0, 3.08F, 8.68F, 8.85F, 0.092F, Stone::k_bronze);
}

void add_roof(LotParts& parts, bool damaged) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "senate pediments");
  parts.box(-3.73F, 3.73F, 7.79F, 7.93F, -4.84F, 3.04F, Stone::k_limestone_shade);
  parts.box(-3.83F, 3.83F, 7.93F, 8.11F, -4.94F, 3.14F, Stone::k_marble);
  desc.add_tapered_box(
      {0, 8.63F, -0.90F}, {3.70F, 0.52F, 3.94F}, {.top_x = 0.0F}, Stone::k_limestone);
  for (const float side : {-1.0F, 1.0F}) {
    const QVector3D pitch(0.0F, 0.0F, -side * 15.7F);
    for (const float z : {-4.92F, 3.12F}) {
      desc.add_rotated_box(
          {side * 1.91F, 8.66F, z}, {1.99F, 0.12F, 0.056F}, pitch, Stone::k_marble);
    }
    const BuildingPartMaterial tiles(desc, k_building_material_ceramic);
    desc.add_rotated_box({side * 1.91F, 8.68F, -0.90F},
                         {1.99F, 0.10F, 4.01F},
                         pitch,
                         Stone::k_terracotta);
    for (int i = 0; i < 20; ++i) {
      const float z = -4.70F + 0.40F * static_cast<float>(i);
      parts.cylinder({side * 3.81F, 8.25F, z},
                     {0.0F, 9.32F, z},
                     0.042F,
                     Stone::k_terracotta_light);
    }
  }
  const BuildingPartMaterial tiles(desc, k_building_material_ceramic);
  parts.cylinder(
      {0, 9.31F, -4.96F}, {0, 9.31F, 3.18F}, 0.14F, Stone::k_terracotta_dark);
  if (!damaged) {
    add_roof_statues(parts);
  }
}

void add_ruin(LotParts& parts) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "exposed senate benches");
  parts.box(-3.09F,
            -Plan::k_door_half,
            k_floor,
            3.11F,
            k_rear,
            -4.06F,
            Stone::k_limestone_shade);
  parts.box(-2.87F, -1.05F, 3.11F, 4.20F, -4.49F, -4.13F, Stone::k_marble_shade);
  for (const float side : {-1.0F, 1.0F}) {
    const float height = side < 0.0F ? 2.27F : 1.28F;
    parts.box(side * 2.90F - 0.19F,
              side * 2.90F + 0.19F,
              k_floor,
              height,
              -4.06F,
              2.58F,
              Stone::k_limestone);
    parts.post(side * Plan::k_column_x[1],
               Plan::k_column_z,
               k_floor,
               height,
               0.17F,
               Stone::k_marble);
    desc.add_rotated_box({side * 1.95F, 0.92F, 2.43F},
                         {0.94F, 0.20F, 0.18F},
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
      add_standards(parts);
    }
    add_coffers(parts);
    add_roof(parts, damaged);
  }
  constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
  desc.scale_uniformly(1.0F / scale.horizontal);
  return desc;
}

} // namespace Render::GL
