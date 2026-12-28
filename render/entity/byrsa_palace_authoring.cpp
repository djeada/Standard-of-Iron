#include <QVector3D>

#include "game/units/building_body.h"
#include "game/units/landmark_walk.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_lot.h"
#include "render/entity/nations/carthage/building_palette.h"

namespace Render::GL {
namespace {

// A conjectural royal residence. The flared cornices, disc and signs of Tanit
// draw on Punic architectural models and stelae. The stair faces the precinct.
namespace Stone = Carthage::BuildingPalette;
namespace Plan = Game::Units::LandmarkWalk::Palace;

constexpr QVector3D k_gold{0.95F, 0.69F, 0.23F};
constexpr QVector3D k_shadow{0.13F, 0.095F, 0.10F};

void add_podium(LotParts& parts) {
  BuildingPartLabel const label(parts.desc(), "palace stair");
  parts.box(-7.9F, 7.9F, 0.F, 0.94F, -6.F, Plan::k_landing, Stone::k_sandstone);
  parts.box(-7.9F, 7.9F, 0.94F, Plan::k_floor, -6.F, Plan::k_landing, Stone::k_plaster);
  for (const float side : {-1.F, 1.F}) {
    const float x = side * 4.8F;
    parts.box(
        x - 3.05F, x + 3.05F, 0.F, 0.94F, Plan::k_landing, 5.85F, Stone::k_sandstone);
    parts.box(x - 3.05F,
              x + 3.05F,
              0.94F,
              Plan::k_floor,
              Plan::k_landing,
              5.9F,
              Stone::k_plaster);
    parts.desc().add_box({x, 0.75F, 5.88F}, {3.F, 0.07F, 0.04F}, Stone::k_teal);
  }
  constexpr float tread = (Plan::k_front - Plan::k_landing) / Plan::k_steps;
  for (int step = 0; step < Plan::k_steps; ++step) {
    const float z = Plan::k_front - tread * static_cast<float>(step);
    parts.box(-Plan::k_stair_half,
              Plan::k_stair_half,
              0.F,
              Plan::k_floor * static_cast<float>(step + 1) / Plan::k_steps,
              z - tread,
              z,
              Stone::k_plaster);
  }
}

// The projecting lip shades a blue glazed frieze below each roof terrace.
void add_cornice(BuildingArchetypeDesc& desc,
                 float x,
                 float top,
                 float z,
                 float half_x,
                 float half_z) {
  desc.add_box(
      {x, top - 0.49F, z}, {half_x - 0.14F, 0.11F, half_z - 0.14F}, Stone::k_teal_dark);
  desc.add_tapered_box(
      {x, top - 0.26F, z},
      {half_x, 0.12F, half_z},
      {.bottom_x = 1.F - 0.14F / half_x, .bottom_z = 1.F - 0.14F / half_z},
      Stone::k_sandstone);
  desc.add_box({x, top - 0.07F, z}, {half_x, 0.07F, half_z}, Stone::k_plaster);
}

void add_column(LotParts& parts, float x, float z, float y, float top) {
  constexpr float half = Plan::k_column_half;
  parts.desc().add_box({x, y + 0.11F, z}, {half, 0.11F, half}, Stone::k_sandstone);
  parts.post(x, z, y + 0.22F, top - 0.22F, 0.17F, Stone::k_plaster);
  parts.post(x, z, top - 0.36F, top - 0.22F, 0.19F, Stone::k_teal);
  parts.desc().add_tapered_box({x, top - 0.11F, z},
                               {0.30F, 0.11F, 0.30F},
                               {.bottom_x = 0.54F, .bottom_z = 0.54F},
                               Stone::k_sandstone);
}

void add_banner(BuildingArchetypeDesc& desc, float x, float z) {
  BuildingPartLabel const label(desc, "Tanit banner");
  {
    BuildingPartMaterial const cloth(desc, k_building_material_cloth);
    desc.add_box({x, 3.16F, z}, {0.52F, 1.41F, 0.045F}, Stone::k_oxblood);
    desc.add_palette_box(
        {x, 1.90F, z + 0.06F}, {0.51F, 0.12F, 0.025F}, k_lot_team_slot);
  }
  BuildingPartMaterial const brass(desc, k_building_material_metal);
  desc.add_cylinder({x - 0.66F, 4.57F, z}, {x + 0.66F, 4.57F, z}, 0.07F, k_gold);
  desc.add_tapered_box(
      {x, 2.89F, z + 0.06F}, {0.37F, 0.41F, 0.035F}, {.top_x = 0.10F}, k_gold);
  desc.add_box({x, 3.34F, z + 0.06F}, {0.39F, 0.045F, 0.04F}, k_gold);
  desc.add_cylinder({x, 3.62F, z + 0.03F}, {x, 3.62F, z + 0.11F}, 0.19F, k_gold);
}

void add_wing(LotParts& parts, float side, bool breached) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "palace gallery");
  // The wings enclose both aisles. A line of high shutters looks over the hill.
  const float outer = side * 7.65F;
  const auto wall =
      [&](float inner, float edge, float rear, float front, const QVector3D& stone) {
        const float x = side * (inner + edge) * 0.5F;
        const float half = (edge - inner) * 0.5F;
        parts.box(
            x - half, x + half, Plan::k_floor, Plan::k_ceiling, rear, front, stone);
      };
  wall(Plan::k_hall_half, 7.65F, -5.80F, Plan::k_hall_front, Stone::k_plaster_shade);
  wall(Plan::k_gate_half + 0.15F,
       5.15F,
       Plan::k_hall_front,
       Plan::k_landing,
       Stone::k_sandstone);
  for (const float z : {-4.8F, -2.8F, -0.8F, 1.2F}) {
    desc.add_box({outer, 3.65F, z}, {0.055F, 0.69F, 0.39F}, k_shadow);
    desc.add_box({outer, 2.89F, z}, {0.14F, 0.07F, 0.51F}, Stone::k_sandstone);
    desc.add_box({side * 7.72F, 3.65F, z}, {0.03F, 0.69F, 0.035F}, Stone::k_bronze);
  }
  for (const float x : {5.27F, 6.72F}) {
    desc.add_box({side * x, 3.65F, -5.82F}, {0.36F, 0.69F, 0.04F}, k_shadow);
    desc.add_box({side * x, 2.89F, -5.84F}, {0.51F, 0.07F, 0.12F}, Stone::k_sandstone);
  }
  const float gallery = side * 3.45F;
  wall(Plan::k_stair_half, 5.15F, Plan::k_landing, 4.74F, Stone::k_plaster_shade);
  for (const float offset : {-0.62F, 0.62F}) {
    desc.add_box({gallery + offset, 3.12F, 4.76F}, {0.36F, 1.13F, 0.04F}, k_shadow);
  }
  for (const float offset : {-1.25F, 0.F, 1.25F}) {
    add_column(parts, gallery + offset, 5.35F, Plan::k_floor, Plan::k_ceiling);
  }
  add_cornice(desc, side * 4.80F, Plan::k_roof, 4.88F, 3.05F, 0.94F);
  desc.add_box(
      {side * 7.52F, 5.88F, -1.82F}, {0.12F, 0.18F, 3.83F}, Stone::k_sandstone);

  BuildingPartLabel const tower_label(desc, "palace watchtower");
  const float tower = 6.5F * side;
  wall(5.15F, 7.85F, Plan::k_hall_front, 5.62F, Stone::k_plaster);
  if (breached) {
    desc.add_tapered_box({tower, 6.02F, 3.16F},
                         {1.11F, 0.32F, 0.91F},
                         {.top_x = 0.72F, .top_z = 0.58F},
                         Stone::k_sandstone_shade);
    return;
  }
  add_banner(desc, tower, 5.66F);
  desc.add_box({tower, 6.30F, 3.90F}, {1.19F, 0.60F, 1.71F}, Stone::k_plaster);
  for (const float offset : {-0.60F, 0.F, 0.60F}) {
    for (const float z : {2.16F, 5.64F}) {
      desc.add_box({tower + offset, 6.30F, z}, {0.14F, 0.39F, 0.055F}, k_shadow);
    }
    desc.add_box({tower + side * 1.21F, 6.30F, 3.90F + 2.F * offset},
                 {0.06F, 0.39F, 0.18F},
                 k_shadow);
  }
  add_cornice(desc, tower, 7.50F, 3.90F, 1.35F, 1.90F);
  for (const float z : {2.33F, 5.47F}) {
    for (const float offset : {-0.96F, 0.F, 0.96F}) {
      desc.add_tapered_box({tower + offset, 7.74F, z},
                           {0.28F, 0.24F, 0.27F},
                           {.top_x = 0.54F, .top_z = 0.54F},
                           Stone::k_sandstone);
    }
  }
}

void add_gate(LotParts& parts) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "open royal doors");
  constexpr float back = Plan::k_hall_front;
  constexpr float front = Plan::k_landing;
  constexpr float z = (back + front) * 0.5F;
  for (const float side : {-1.F, 1.F}) {
    // The cedar leaves fold against the reveals, clear of the stair.
    {
      BuildingPartMaterial const cedar(desc, k_building_material_wood);
      desc.add_box({side * (Plan::k_gate_half + 0.10F), 3.10F, z},
                   {0.05F, 2.F, (front - back) * 0.5F},
                   Stone::k_wood);
    }
    BuildingPartMaterial const brass(desc, k_building_material_metal);
    for (const float height : {1.45F, 3.10F, 4.75F}) {
      desc.add_box({side * (Plan::k_gate_half + 0.025F), height, z},
                   {0.025F, 0.07F, 0.66F},
                   Stone::k_bronze);
    }
    desc.add_cylinder({side * (Plan::k_gate_half + 0.06F), 2.45F, z - 0.41F},
                      {side * Plan::k_gate_half, 2.45F, z - 0.41F},
                      0.13F,
                      k_gold);
  }
}

// A processional carpet leaves both side aisles open behind the columns.
void add_carpet(BuildingArchetypeDesc& desc) {
  BuildingPartLabel const label(desc, "woven runner");
  BuildingPartMaterial const cloth(desc, k_building_material_cloth);
  desc.add_box({0.F, 1.108F, -0.05F}, {1.12F, 0.008F, 3.80F}, Stone::k_oxblood);
  for (const float side : {-1.F, 1.F}) {
    desc.add_box({side, 1.12F, -0.05F}, {0.037F, 0.005F, 3.78F}, Stone::k_saffron);
  }
  for (const float z : {-2.95F, -1.50F, -0.05F, 1.40F, 2.85F}) {
    desc.add_rotated_box(
        {0.F, 1.12F, z}, {0.37F, 0.005F, 0.37F}, {0.F, 45.F, 0.F}, Stone::k_saffron);
    desc.add_rotated_box(
        {0.F, 1.13F, z}, {0.26F, 0.005F, 0.26F}, {0.F, 45.F, 0.F}, Stone::k_teal_dark);
  }
}

void add_throne(LotParts& parts) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "royal dais");
  parts.box(-Plan::k_dais_half,
            Plan::k_dais_half,
            Plan::k_floor,
            1.42F,
            Plan::k_hall_rear,
            Plan::k_dais_front,
            Stone::k_sandstone);
  parts.box(-1.22F, 1.22F, 1.42F, 1.59F, Plan::k_hall_rear, -4.01F, Stone::k_plaster);
  {
    BuildingPartMaterial const cedar(desc, k_building_material_wood);
    desc.add_box({0.F, 1.84F, -4.73F}, {0.61F, 0.25F, 0.43F}, Stone::k_wood_dark);
    desc.add_box({0.F, 2.81F, -5.10F}, {0.61F, 0.72F, 0.06F}, Stone::k_wood);
  }
  {
    BuildingPartMaterial const cloth(desc, k_building_material_cloth);
    desc.add_box({0.F, 2.15F, -4.70F}, {0.49F, 0.06F, 0.35F}, Stone::k_oxblood);
    desc.add_box({0.F, 2.81F, -5.02F}, {0.43F, 0.58F, 0.04F}, Stone::k_oxblood);
  }
  BuildingPartMaterial const brass(desc, k_building_material_metal);
  for (const float x : {-0.55F, 0.55F}) {
    desc.add_box({x, 2.31F, -4.70F}, {0.06F, 0.22F, 0.36F}, Stone::k_bronze);
    parts.post(x, -5.04F, 2.09F, 3.71F, 0.079F, k_gold);
  }
  desc.add_box({0.F, 3.53F, -5.04F}, {0.62F, 0.07F, 0.08F}, k_gold);
  desc.add_cylinder({0.F, 4.29F, -5.5F}, {0.F, 4.29F, -5.38F}, 0.42F, k_gold);
}

// The freestanding crest on the roof is repeated in relief above the hill.
void add_winged_sun(BuildingArchetypeDesc& desc, float y, float z) {
  BuildingPartLabel const crest(desc, "winged sun");
  BuildingPartMaterial const brass(desc, k_building_material_metal);
  desc.add_cylinder({0.F, y, z - 0.16F}, {0.F, y, z + 0.16F}, 0.72F, k_gold);
  for (const float side : {-1.F, 1.F}) {
    for (int feather = 0; feather < 4; ++feather) {
      const float i = static_cast<float>(feather);
      const float span = 0.93F - 0.11F * i;
      desc.add_rotated_box({side * (span + 0.44F), y + 0.10F - 0.20F * i, z},
                           {span, 0.11F, 0.085F},
                           {0.F, 0.F, side * 17.F},
                           feather % 2 == 0 ? Stone::k_bronze : k_gold);
    }
  }
}

void add_audience_hall(LotParts& parts) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "audience hall");
  // Light falls through the grilles flanking the throne. The jambs stand
  // on the back of the podium, beyond the last pair of columns.
  constexpr float rear = Plan::k_hall_rear;
  parts.box(
      -2.70F, 2.70F, Plan::k_floor, Plan::k_ceiling, -5.8F, rear, Stone::k_teal_dark);
  add_winged_sun(desc, 3.15F, -5.83F);
  for (const float y : {1.56F, 4.64F}) {
    desc.add_box({0.F, y, -5.85F}, {2.70F, 0.055F, 0.055F}, Stone::k_sandstone);
  }
  for (const float side : {-1.F, 1.F}) {
    for (const float z : Plan::k_column_z) {
      add_column(parts, side * Plan::k_column_x, z, Plan::k_floor, Plan::k_ceiling);
    }
    const float x = side * 3.5F;
    desc.add_box({x, 1.73F, -5.65F}, {0.8F, 0.63F, 0.15F}, Stone::k_sandstone);
    desc.add_box({x, 4.8F, -5.65F}, {0.8F, 0.30F, 0.15F}, Stone::k_sandstone);
    for (const float offset : {-0.60F, 0.F, 0.60F}) {
      desc.add_box({x + offset, 3.43F, -5.65F}, {0.05F, 1.07F, 0.08F}, Stone::k_bronze);
    }
    for (const float y : {2.89F, 3.43F, 3.97F}) {
      desc.add_box({x, y, -5.65F}, {0.80F, 0.045F, 0.07F}, Stone::k_bronze);
    }
    add_banner(desc, side * 1.84F, rear + 0.04F);
    for (const float y : {1.36F, 4.84F}) {
      desc.add_box(
          {side * Plan::k_hall_half, y, -1.55F}, {0.035F, 0.22F, 3.95F}, Stone::k_teal);
    }
  }
  // Gilt bands on the soffit mark each bay of the colonnade.
  {
    BuildingPartMaterial const brass(desc, k_building_material_metal);
    constexpr float y = Plan::k_ceiling - 0.006F;
    for (const float side : {-1.F, 1.F}) {
      desc.add_box({side * Plan::k_column_x, y, -1.55F},
                   {0.09F, 0.008F, 3.95F},
                   Stone::k_bronze);
    }
    for (const float z : Plan::k_column_z) {
      desc.add_box({0.F, y, z}, {Plan::k_hall_half, 0.008F, 0.09F}, Stone::k_bronze);
    }
  }
  add_carpet(desc);
  add_throne(parts);
  add_cornice(desc, 0.F, Plan::k_roof, -1.03F, 7.88F, 4.97F);
}

// A shaded loggia above the great hall gives the palace its stepped skyline.
void add_pavilion(LotParts& parts, bool intact) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "upper pavilion");
  parts.box(-1.97F, 1.97F, Plan::k_roof, 8.40F, -4.34F, 1.34F, Stone::k_teal_dark);
  for (const float z : {-5.12F, 2.12F}) {
    for (const float x : {-2.61F, -0.95F, 0.95F, 2.61F}) {
      add_column(parts, x, z, Plan::k_roof, 8.40F);
    }
    desc.add_box({0.F, 5.91F, z}, {2.86F, 0.21F, 0.13F}, Stone::k_sandstone_shade);
  }
  for (const float x : {-2.61F, 2.61F}) {
    for (const float z : {-3.31F, -1.5F, 0.31F}) {
      add_column(parts, x, z, Plan::k_roof, 8.40F);
    }
  }
  add_cornice(desc, 0.F, 9.F, -1.50F, 3.10F, 4.15F);
  if (!intact) {
    return;
  }
  desc.add_box({0.F, 9.18F, 1.68F}, {2.38F, 0.18F, 0.39F}, Stone::k_sandstone);
  add_winged_sun(desc, 9.94F, 1.68F);
}

void add_ruin(LotParts& parts) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "fallen court");
  parts.box(
      -7.72F, 7.72F, Plan::k_floor, 1.68F, -5.80F, -5.12F, Stone::k_sandstone_shade);
  for (const float side : {-1.F, 1.F}) {
    desc.add_box(
        {6.5F * side, 1.54F, 3.90F}, {1.18F, 0.44F, 1.76F}, Stone::k_sandstone);
    for (const float z : Plan::k_column_z) {
      const float top = 2.F + side * 0.40F + 0.15F * z;
      parts.post(
          side * Plan::k_column_x, z, Plan::k_floor, top, 0.17F, Stone::k_plaster);
    }
    desc.add_rotated_box({side * 4.50F, 1.36F, -0.60F},
                         {1.88F, 0.25F, 0.27F},
                         {0.F, side * 38.F, 0.F},
                         Stone::k_teal_dark);
    desc.add_tapered_box({side * 2.16F, 1.56F, 3.10F},
                         {0.59F, 0.46F, 0.67F},
                         {.top_x = 0.80F, .top_z = 0.62F},
                         Stone::k_sandstone);
  }
}

} // namespace

auto build_byrsa_palace_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("carthage_byrsa_palace_0");
  desc.set_material(k_building_material_stone);
  LotParts parts(desc);
  add_podium(parts);
  if (state == BuildingState::Destroyed) {
    add_ruin(parts);
  } else {
    add_wing(parts, -1.F, false);
    add_wing(parts, 1.F, state == BuildingState::Damaged);
    add_gate(parts);
    add_audience_hall(parts);
    add_pavilion(parts, state == BuildingState::Normal);
  }
  desc.scale_uniformly(1.F /
                       Game::Units::building_spawn_scale("marketplace").horizontal);
  return desc;
}

} // namespace Render::GL
