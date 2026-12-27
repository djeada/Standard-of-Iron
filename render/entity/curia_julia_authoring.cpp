#include <QVector3D>

#include "game/units/building_body.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/classical_column.h"
#include "render/entity/lot_parts.h"
#include "render/entity/nations/roman/building_palette.h"

namespace Render::GL {
namespace {

namespace Stone = Roman::BuildingPalette;
constexpr QVector3D k_shadow{0.10F, 0.085F, 0.08F};
constexpr QVector3D k_patina{0.19F, 0.29F, 0.24F};
constexpr float k_floor = 0.72F;
constexpr float k_front = 2.80F;
constexpr float k_rear = -4.54F;

void add_podium(LotParts& parts) {
  const BuildingPartLabel label(parts.desc(), "senate steps");
  parts.box(-3.89F, 3.89F, 0.0F, 0.24F, -4.97F, 3.80F, Stone::k_limestone_shade);
  parts.box(-3.75F, 3.75F, 0.24F, 0.58F, -4.83F, 3.80F, Stone::k_limestone);
  parts.box(-3.81F, 3.81F, 0.58F, k_floor, -4.91F, 3.80F, Stone::k_marble);
  for (int step = 0; step < 6; ++step) {
    const float z = 5.0F - 0.20F * static_cast<float>(step);
    parts.box(-3.43F,
              3.43F,
              0.0F,
              k_floor * static_cast<float>(step + 1) / 6.0F,
              z - 0.20F,
              z,
              Stone::k_marble);
  }
}

void add_doors(LotParts& parts) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "bronze doors");
  parts.box(-1.06F, 1.06F, k_floor, 3.64F, k_front, 2.95F, Stone::k_marble);
  parts.box(-1.17F, 1.17F, 3.64F, 3.79F, k_front, 3.04F, Stone::k_limestone);
  const BuildingPartMaterial bronze(desc, k_building_material_metal);
  parts.box(-0.88F, 0.88F, k_floor, 3.45F, 2.95F, 2.98F, k_shadow);
  for (const float side : {-1.0F, 1.0F}) {
    const float x = side * 0.44F;
    desc.add_box({x, 2.08F, 3.0F}, {0.422F, 1.33F, 0.02F}, Stone::k_bronze);
    for (const float y : {1.23F, 2.08F, 2.93F}) {
      desc.add_box({x, y, 3.04F}, {0.332F, 0.35F, 0.02F}, k_patina);
      parts.cylinder({x, y, 3.06F}, {x, y, 3.10F}, 0.077F, Stone::k_gold);
    }
  }
}

// The low Chalcidicum leaves the three windows of the tall chamber exposed.
void add_porch(LotParts& parts, bool damaged) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "chalcidicum");
  for (const float x : {-3.05F, -1.15F, 1.15F, 3.05F}) {
    constexpr float z = 3.51F;
    parts.box(x - 0.26F, x + 0.26F, k_floor, 0.90F, 3.25F, 3.77F, Stone::k_marble);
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
    parts.box(x - 0.25F, x + 0.25F, 4.00F, 4.12F, 3.26F, 3.76F, Stone::k_marble);
  }
  const float end = damaged ? 1.62F : 3.44F;
  parts.box(-3.44F, end, 4.12F, 4.29F, k_front, 3.83F, Stone::k_marble);
  parts.box(-3.38F, end - 0.06F, 4.29F, 4.49F, k_front, 3.78F, Stone::k_blue_accent);
  parts.box(-3.53F, end + 0.09F, 4.49F, 4.63F, k_front, 3.89F, Stone::k_marble);
  const BuildingPartMaterial bronze(desc, k_building_material_metal);
  for (int i = -5; i <= (damaged ? 2 : 5); ++i) {
    const float x = 0.60F * static_cast<float>(i);
    parts.cylinder({x, 4.39F, 3.78F}, {x, 4.39F, 3.81F}, 0.063F, Stone::k_gold);
  }
}

void add_chamber(LotParts& parts, bool damaged) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "curia walls");
  parts.box(-3.09F, 3.09F, k_floor, 4.63F, k_rear, k_front, Stone::k_limestone);
  parts.box(-3.12F, 3.12F, 4.63F, 4.82F, -4.58F, 2.97F, Stone::k_marble);
  parts.box(-3.09F, 3.09F, 4.82F, 7.79F, k_rear, 2.60F, Stone::k_marble_shade);
  // Four great buttresses frame the quieter side elevations.
  for (const float side : {-1.0F, 1.0F}) {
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
    desc.add_box({side * 3.12F, 6.23F, -0.88F}, {0.03F, 1.08F, 0.59F}, k_shadow);
    desc.add_box({side * 3.20F, 5.07F, -0.88F}, {0.11F, 0.08F, 0.71F}, Stone::k_marble);
    desc.add_box({side * 3.18F, 6.23F, -0.88F}, {0.03F, 1.08F, 0.04F}, k_patina);
    desc.add_box({side * 1.89F, 1.87F, -4.58F}, {0.66F, 1.15F, 0.04F}, Stone::k_marble);
    desc.add_box({side * 1.89F, 1.87F, -4.65F}, {0.53F, 1.15F, 0.03F}, k_patina);
    desc.add_box({side * 1.89F, 3.11F, -4.65F}, {0.75F, 0.09F, 0.11F}, Stone::k_marble);
  }
  desc.add_box({0, 6.21F, -4.57F}, {0.59F, 1.13F, 0.03F}, k_shadow);
  desc.add_box({0, 6.21F, -4.63F}, {0.04F, 1.13F, 0.03F}, k_patina);
  desc.add_box({0, 5.01F, -4.66F}, {0.74F, 0.07F, 0.12F}, Stone::k_marble);
  for (const float y : {5.64F, 6.21F, 6.78F}) {
    desc.add_box({0, y, -4.68F}, {0.59F, 0.026F, 0.02F}, Stone::k_bronze);
  }
  // Recess the panes behind the stucco piers and their projecting marble sills.
  parts.box(-3.09F, 3.09F, 4.82F, 5.08F, 2.60F, k_front, Stone::k_limestone);
  parts.box(-3.09F, 3.09F, 7.34F, 7.79F, 2.60F, k_front, Stone::k_limestone);
  for (const float pier : {-2.67F, -0.89F, 0.89F, 2.67F}) {
    desc.add_box({pier, 6.21F, 2.70F}, {0.30F, 1.13F, 0.10F}, Stone::k_limestone);
  }
  for (const float x : {-1.78F, 0.0F, 1.78F}) {
    desc.add_box({x, 6.21F, 2.62F}, {0.59F, 1.13F, 0.02F}, k_shadow);
    desc.add_box({x, 5.06F, 2.84F}, {0.73F, 0.07F, 0.08F}, Stone::k_marble);
    if (damaged && x > 0.0F) {
      continue;
    }
    for (const float offset : {-0.20F, 0.20F}) {
      desc.add_box({x + offset, 6.21F, 2.67F}, {0.026F, 1.13F, 0.03F}, k_patina);
    }
    for (const float y : {5.64F, 6.21F, 6.78F}) {
      desc.add_box({x, y, 2.72F}, {0.59F, 0.026F, 0.02F}, Stone::k_bronze);
    }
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
  parts.box(-3.09F, 3.09F, k_floor, 3.11F, k_rear, -4.06F, Stone::k_limestone_shade);
  parts.box(-2.87F, -0.65F, 3.11F, 4.20F, -4.49F, -4.13F, Stone::k_marble_shade);
  for (const float side : {-1.0F, 1.0F}) {
    const float height = side < 0.0F ? 2.27F : 1.28F;
    parts.box(side * 2.90F - 0.19F,
              side * 2.90F + 0.19F,
              k_floor,
              height,
              -4.06F,
              2.58F,
              Stone::k_limestone);
    for (int row = 0; row < 3; ++row) {
      const float level = static_cast<float>(row);
      const float x = side * (1.29F + level * 0.56F);
      desc.add_box({x, k_floor + 0.11F + level * 0.11F, -0.87F},
                   {0.28F, 0.11F + level * 0.11F, 2.54F},
                   Stone::k_marble);
    }
    parts.post(side * 3.05F, 3.51F, k_floor, height, 0.17F, Stone::k_marble);
    desc.add_rotated_box({side * 1.2F, 0.92F, 2.43F},
                         {1.44F, 0.20F, 0.18F},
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
  if (state == BuildingState::Destroyed) {
    add_ruin(parts);
  } else {
    const bool damaged = state == BuildingState::Damaged;
    add_chamber(parts, damaged);
    add_doors(parts);
    add_porch(parts, damaged);
    add_roof(parts, damaged);
  }
  constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
  desc.scale_uniformly(1.0F / scale.horizontal);
  return desc;
}

} // namespace Render::GL
