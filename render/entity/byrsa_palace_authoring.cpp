#include <QVector2D>
#include <QVector3D>

#include "game/units/building_body.h"
#include "game/units/landmark_walk.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/classical_column.h"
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
constexpr float k_half = 14.0F;
constexpr float k_rear = -10.0F;
constexpr float k_wall_rear = -9.80F;
constexpr float k_runner_half = 1.80F;
constexpr float k_paving = 0.94F;

// A woven runner with saffron borders, let into the pavement. The
// coloured pieces share the exact walking plane, including the diamonds.
void add_carpet(LotParts& parts) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "woven runner");
  BuildingPartMaterial const cloth(desc, k_building_material_cloth);
  constexpr ExtrusionRun course{.axis = 1, .from = k_paving, .to = Plan::k_floor};
  constexpr float start = Plan::k_dais_front;
  constexpr float end = Plan::k_landing;
  for (const float side : {-1.F, 1.F}) {
    const float x = side * 1.65F;
    parts.box(
        x - 0.15F, x + 0.15F, k_paving, Plan::k_floor, start, end, Stone::k_saffron);
  }
  constexpr float length = (end - start) / 5.F;
  for (int i = 0; i < 5; ++i) {
    const float z = start + length * (static_cast<float>(i) + 0.5F);
    for (const float x : {-1.50F, 1.50F}) {
      for (const float dz : {-length * 0.5F, length * 0.5F}) {
        desc.add_extrusion(
            {{x, z}, {x, z + dz}, {0, z + dz}}, course, Stone::k_oxblood);
        desc.add_extrusion({{x, z}, {0, z + dz}, {0, z + dz * 0.76F}, {x * 0.76F, z}},
                           course,
                           Stone::k_saffron);
      }
    }
    const float tip = length * 0.38F;
    desc.add_extrusion({{-1.14F, z}, {0, z - tip}, {1.14F, z}, {0, z + tip}},
                       course,
                       i % 2 == 0 ? Stone::k_teal_dark : Stone::k_oxblood);
  }
}

void add_podium(LotParts& parts) {
  BuildingPartLabel const label(parts.desc(), "palace stair");
  constexpr float end = Plan::k_landing;
  parts.box(-k_half, k_half, 0.F, k_paving, k_rear, end, Stone::k_sandstone);
  parts.box(
      -k_half, -k_runner_half, k_paving, Plan::k_floor, k_rear, end, Stone::k_plaster);
  parts.box(
      k_runner_half, k_half, k_paving, Plan::k_floor, k_rear, end, Stone::k_plaster);
  parts.box(-k_runner_half,
            k_runner_half,
            k_paving,
            Plan::k_floor,
            k_rear,
            Plan::k_dais_front,
            Stone::k_plaster);
  for (const float side : {-1.F, 1.F}) {
    constexpr float half = (k_half - Plan::k_stair_half) * 0.5F;
    const float x = side * (k_half - half);
    parts.box(x - half, x + half, 0.F, k_paving, end, 9.85F, Stone::k_sandstone);
    parts.box(
        x - half, x + half, k_paving, Plan::k_floor, end, 9.93F, Stone::k_plaster);
    parts.desc().add_box(
        {x, 0.70F, 9.88F}, {half - 0.05F, 0.11F, 0.05F}, Stone::k_teal);
  }
  constexpr float tread = (Plan::k_front - end) / Plan::k_steps;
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
  add_carpet(parts);
}

// The projecting lip shades a blue glazed frieze below each roof terrace.
void add_cornice_base(BuildingArchetypeDesc& desc,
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
}

void add_cornice(BuildingArchetypeDesc& desc,
                 float x,
                 float top,
                 float z,
                 float half_x,
                 float half_z) {
  add_cornice_base(desc, x, top, z, half_x, half_z);
  desc.add_box({x, top - 0.07F, z}, {half_x, 0.07F, half_z}, Stone::k_plaster);
}

// Set the rosette into the paving itself. The centre, petals, ground and
// border all finish at the same height as the walkable roof of the nave.
void add_sun_terrace(BuildingArchetypeDesc& desc) {
  BuildingPartLabel const label(desc, "glazed sun terrace");
  constexpr float top = Plan::k_pavilion_top;
  constexpr float z = -2.F;
  constexpr float half = 4.65F;
  constexpr ExtrusionRun course{.axis = 1, .from = top - 0.14F, .to = top};
  add_cornice_base(desc, 0.F, top, z, 6.25F, 7.85F);
  for (const float side : {-1.F, 1.F}) {
    desc.add_box(
        {side * 5.45F, top - 0.07F, z}, {0.80F, 0.07F, 7.85F}, Stone::k_plaster);
    desc.add_box(
        {0.F, top - 0.07F, z + side * 6.25F}, {half, 0.07F, 1.60F}, Stone::k_plaster);
  }
  BuildingPartMaterial const tiles(desc, k_building_material_ceramic);
  // Mirror a single eighth of the pattern along its diagonal and the axes.
  for (const float sx : {-1.F, 1.F}) {
    for (const float sz : {-1.F, 1.F}) {
      for (const bool turn : {false, true}) {
        const auto at = [&](float u, float v) -> QVector2D {
          return {sx * (turn ? v : u), z + sz * (turn ? u : v)};
        };
        const auto a = at(1.F, 0.F);
        const auto b = at(0.71F, 0.71F);
        const auto c = at(1.40F, 0.F);
        const auto d = at(0.99F, 0.99F);
        const auto notch = at(1.92F, 0.80F);
        const auto tip = at(4.10F, 0.F);
        const auto diagonal = at(2.90F, 2.90F);
        desc.add_extrusion({{0.F, z}, a, b}, course, Stone::k_saffron);
        desc.add_extrusion({a, b, d, c}, course, Stone::k_oxblood);
        desc.add_extrusion({c, tip, notch, d}, course, Stone::k_plaster);
        desc.add_extrusion({d, notch, diagonal}, course, Stone::k_sandstone);
        desc.add_extrusion({tip, notch, diagonal, at(half, half), at(half, 0.F)},
                           course,
                           Stone::k_teal_dark);
      }
    }
  }
}

// Teal collars below flared capitals carry the roof around the central nave.
void add_column(LotParts& parts, float x, float z, float y, float top) {
  constexpr float half = Plan::k_column_half;
  parts.desc().add_box({x, y + 0.16F, z}, {half, 0.16F, half}, Stone::k_sandstone);
  parts.post(x, z, y + 0.32F, y + 0.55F, 0.42F, Stone::k_teal_dark);
  parts.desc().add_axial_mesh(
      Column::shaft, {x, y + 0.55F, z}, {x, top - 0.81F, z}, 0.36F, Stone::k_plaster);
  parts.desc().add_axial_mesh(
      Column::echinus, {x, top - 0.81F, z}, {x, top - 0.36F, z}, 0.46F, Stone::k_teal);
  parts.desc().add_tapered_box({x, top - 0.18F, z},
                               {half, 0.18F, half},
                               {.bottom_x = 0.66F, .bottom_z = 0.66F},
                               Stone::k_sandstone);
}

void add_banner(BuildingArchetypeDesc& desc, float x, float y, float z) {
  BuildingPartLabel const label(desc, "Tanit banner");
  {
    BuildingPartMaterial const cloth(desc, k_building_material_cloth);
    desc.add_box({x, y, z}, {1.04F, 2.30F, 0.055F}, Stone::k_oxblood);
    desc.add_palette_box(
        {x, y - 2.04F, z + 0.08F}, {1.0F, 0.16F, 0.03F}, k_lot_team_slot);
  }
  BuildingPartMaterial const brass(desc, k_building_material_metal);
  desc.add_cylinder(
      {x - 1.26F, y + 2.30F, z}, {x + 1.26F, y + 2.30F, z}, 0.11F, k_gold);
  desc.add_tapered_box(
      {x, y - 0.50F, z + 0.09F}, {0.72F, 0.83F, 0.045F}, {.top_x = 0.10F}, k_gold);
  desc.add_box({x, y + 0.42F, z + 0.09F}, {0.78F, 0.09F, 0.06F}, k_gold);
  desc.add_cylinder(
      {x, y + 0.96F, z + 0.05F}, {x, y + 0.96F, z + 0.16F}, 0.38F, k_gold);
}

// The watchtowers have stepped merlons, with a glazed coping between them.
void add_battlements(BuildingArchetypeDesc& desc, float x) {
  BuildingPartLabel const label(desc, "stepped battlements");
  constexpr float z = Plan::k_tower_z;
  constexpr float top = Plan::k_tower_top;
  const auto merlon = [&](int axis, float at, float depth) {
    desc.add_extrusion({{at - 0.52F, top},
                        {at + 0.52F, top},
                        {at + 0.52F, top + 0.42F},
                        {at + 0.34F, top + 0.42F},
                        {at + 0.34F, top + 0.68F},
                        {at + 0.18F, top + 0.68F},
                        {at + 0.18F, top + 0.95F},
                        {at - 0.18F, top + 0.95F},
                        {at - 0.18F, top + 0.68F},
                        {at - 0.34F, top + 0.68F},
                        {at - 0.34F, top + 0.42F},
                        {at - 0.52F, top + 0.42F}},
                       {axis, depth - 0.38F, depth + 0.38F},
                       Stone::k_sandstone);
  };
  for (const float face : {-1.F, 1.F}) {
    const float end = z + face * 2.89F;
    const float side = x + face * 2.12F;
    desc.add_box({x, top + 0.12F, end}, {2.54F, 0.12F, 0.30F}, Stone::k_teal);
    desc.add_box({side, top + 0.12F, z}, {0.30F, 0.12F, 2.59F}, Stone::k_teal);
    for (const float offset : {-2.12F, -0.71F, 0.71F, 2.12F}) {
      merlon(2, x + offset, end);
    }
    for (const float offset : {-1.45F, 0.F, 1.45F}) {
      merlon(0, z + offset, side);
    }
  }
}

// Broad pylons at the head of the hill flank the recessed entrance.
void add_tower(LotParts& parts, float side, bool breached) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "palace watchtower");
  const float x = Plan::k_tower_x * side;
  constexpr float z = Plan::k_tower_z;
  constexpr float top = Plan::k_tower_top;
  parts.box(x - 2.55F,
            x + 2.55F,
            Plan::k_floor,
            Plan::k_ceiling,
            3.F,
            9.55F,
            Stone::k_plaster);
  add_cornice(desc, x, Plan::k_roof, 7.87F, 2.69F, 1.87F);
  for (const float dx : {-2.15F, 2.15F}) {
    desc.add_box({x + dx, 4.05F, 9.66F}, {0.21F, 2.95F, 0.11F}, Stone::k_sandstone);
  }
  if (breached) {
    desc.add_tapered_box({x, 8.44F, z},
                         {2.30F, 0.84F, 3.F},
                         {.top_x = 0.72F, .top_z = 0.58F},
                         Stone::k_sandstone_shade);
    return;
  }
  add_banner(desc, x, 4.04F, 9.63F);
  // Leave three open bays on every face. The four deep corner piers carry
  // both lintels, so there is a sightline through the tower from the stair.
  constexpr float sill = 8.62F;
  constexpr float lintel = 10.66F;
  constexpr float mid = (sill + lintel) * 0.5F;
  constexpr float rise = (lintel - sill) * 0.5F;
  parts.box(x - 2.40F,
            x + 2.40F,
            Plan::k_roof,
            sill - 0.16F,
            z - 3.10F,
            z + 3.10F,
            Stone::k_sandstone);
  desc.add_box({x, sill - 0.08F, z}, {2.53F, 0.08F, 3.23F}, Stone::k_teal);
  parts.box(x - 2.40F,
            x + 2.40F,
            lintel,
            top - 0.60F,
            z - 3.10F,
            z + 3.10F,
            Stone::k_sandstone);
  for (const float sz : {-1.F, 1.F}) {
    for (const float sx : {-1.F, 1.F}) {
      desc.add_box({x + sx * 2.08F, mid, z + sz * 2.66F},
                   {0.32F, rise, 0.44F},
                   Stone::k_sandstone);
      desc.add_box({x + sx * 0.69F, mid, z + sz * 2.83F},
                   {0.31F, rise, 0.27F},
                   Stone::k_plaster);
      desc.add_box({x + sx * 2.13F, mid, z + sz * 0.90F},
                   {0.27F, rise, 0.37F},
                   Stone::k_plaster);
    }
    BuildingPartMaterial const bronze(desc, k_building_material_metal);
    for (const float offset : {-1.38F, 0.F, 1.38F}) {
      desc.add_box(
          {x + offset, mid, z + sz * 2.88F}, {0.055F, rise, 0.055F}, Stone::k_bronze);
    }
  }
  add_cornice(desc, x, top, z, 2.70F, 3.40F);
  add_battlements(desc, x);
}

void add_wing(LotParts& parts, float side, bool breached) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "palace gallery");
  const auto wall =
      [&](float inner, float edge, float rear, float front, const QVector3D& stone) {
        const float x = side * (inner + edge) * 0.5F;
        const float half = (edge - inner) * 0.5F;
        parts.box(
            x - half, x + half, Plan::k_floor, Plan::k_ceiling, rear, front, stone);
      };
  wall(Plan::k_hall_half,
       13.75F,
       k_wall_rear,
       Plan::k_hall_front,
       Stone::k_plaster_shade);
  wall(Plan::k_gate_half + 0.25F, 8.70F, Plan::k_hall_front, 5.F, Stone::k_sandstone);
  wall(Plan::k_stair_half, 8.70F, 5.F, Plan::k_landing, Stone::k_sandstone);
  for (int i = 0; i < 6; ++i) {
    const float z = -8.65F + static_cast<float>(i) * 2.10F;
    desc.add_box({side * 13.77F, 4.57F, z}, {0.06F, 1.14F, 0.55F}, k_shadow);
    desc.add_box({side * 13.81F, 3.32F, z}, {0.17F, 0.11F, 0.80F}, Stone::k_sandstone);
    desc.add_box({side * 13.84F, 4.57F, z}, {0.04F, 1.14F, 0.06F}, Stone::k_bronze);
  }
  for (const float x : {9.90F, 12.35F}) {
    desc.add_box({side * x, 4.57F, -9.82F}, {0.56F, 1.14F, 0.05F}, k_shadow);
    desc.add_box({side * x, 3.32F, -9.84F}, {0.79F, 0.11F, 0.12F}, Stone::k_sandstone);
  }
  // Twin galleries project to the sides of the stair below the guard towers.
  const float gallery = side * 6.35F;
  wall(Plan::k_stair_half, 8.70F, Plan::k_landing, 8.08F, Stone::k_plaster_shade);
  for (const float offset : {-0.88F, 0.88F}) {
    desc.add_box({gallery + offset, 4.05F, 8.10F}, {0.62F, 2.12F, 0.05F}, k_shadow);
  }
  for (const float offset : {-1.75F, 0.F, 1.75F}) {
    add_column(parts, gallery + offset, 9.22F, Plan::k_floor, Plan::k_ceiling);
  }
  add_cornice(desc, side * 6.28F, Plan::k_roof, 7.87F, 2.28F, 1.87F);
  desc.add_box(
      {side * 13.53F, 7.95F, -3.32F}, {0.20F, 0.35F, 6.10F}, Stone::k_sandstone);
  add_tower(parts, side, breached);
}

// The cedar leaves fold into the deep reveals on either side of the stair.
void add_gate(LotParts& parts) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "open royal doors");
  constexpr float z = (Plan::k_hall_front + Plan::k_landing) * 0.5F;
  for (const float side : {-1.F, 1.F}) {
    {
      BuildingPartMaterial const cedar(desc, k_building_material_wood);
      desc.add_box({side * (Plan::k_gate_half + 0.17F), 4.05F, z},
                   {0.08F, 2.95F, 1.47F},
                   Stone::k_wood);
    }
    add_column(parts, side * 3.50F, 5.50F, Plan::k_floor, Plan::k_ceiling);
    BuildingPartMaterial const brass(desc, k_building_material_metal);
    for (const float height : {1.65F, 4.05F, 6.45F}) {
      desc.add_box({side * (Plan::k_gate_half + 0.045F), height, z},
                   {0.045F, 0.12F, 1.42F},
                   Stone::k_bronze);
    }
    desc.add_cylinder({side * (Plan::k_gate_half + 0.10F), 2.70F, z - 1.0F},
                      {side * Plan::k_gate_half, 2.70F, z - 1.0F},
                      0.21F,
                      k_gold);
  }
}

void add_throne(LotParts& parts) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "royal dais");
  for (int step = 0; step < 3; ++step) {
    const float i = static_cast<float>(step);
    const float half = Plan::k_dais_half - 0.32F * i;
    const float base = Plan::k_floor + i * 0.18F;
    parts.box(-half,
              half,
              base,
              base + 0.18F,
              Plan::k_hall_rear,
              Plan::k_dais_front - i * 0.32F,
              step == 1 ? Stone::k_teal_dark : Stone::k_sandstone);
  }
  {
    BuildingPartMaterial const cedar(desc, k_building_material_wood);
    desc.add_box({0.F, 1.89F, -8.20F}, {0.61F, 0.25F, 0.43F}, Stone::k_wood_dark);
    desc.add_box({0.F, 2.86F, -8.57F}, {0.61F, 0.72F, 0.06F}, Stone::k_wood);
  }
  {
    BuildingPartMaterial const cloth(desc, k_building_material_cloth);
    desc.add_box({0.F, 2.20F, -8.17F}, {0.49F, 0.06F, 0.35F}, Stone::k_oxblood);
    desc.add_box({0.F, 2.86F, -8.49F}, {0.43F, 0.58F, 0.04F}, Stone::k_oxblood);
  }
  BuildingPartMaterial const brass(desc, k_building_material_metal);
  for (const float x : {-0.55F, 0.55F}) {
    desc.add_box({x, 2.36F, -8.17F}, {0.06F, 0.22F, 0.36F}, Stone::k_bronze);
    parts.post(x, -8.51F, 2.14F, 3.76F, 0.079F, k_gold);
  }
  desc.add_box({0.F, 3.58F, -8.51F}, {0.62F, 0.07F, 0.08F}, k_gold);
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

// Light falls through the grilles on either side of the royal seat.
void add_throne_wall(LotParts& parts) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "audience hall");
  constexpr float rear = Plan::k_hall_rear;
  parts.box(
      -5.F, 5.F, Plan::k_floor, Plan::k_ceiling, k_wall_rear, rear, Stone::k_teal_dark);
  add_winged_sun(desc, 5.26F, rear + 0.12F);
  add_winged_sun(desc, 4.05F, -9.83F);
  for (const float side : {-1.F, 1.F}) {
    add_banner(desc, side * 3.42F, 4.04F, rear + 0.08F);
    const float x = side * 6.80F;
    desc.add_box({x, 1.84F, -9.55F}, {1.80F, 0.74F, 0.25F}, Stone::k_sandstone);
    desc.add_box({x, 6.60F, -9.55F}, {1.80F, 0.40F, 0.25F}, Stone::k_sandstone);
    for (const float offset : {-1.35F, -0.45F, 0.45F, 1.35F}) {
      desc.add_box({x + offset, 4.39F, -9.55F}, {0.07F, 1.81F, 0.10F}, Stone::k_bronze);
    }
    for (const float y : {3.48F, 4.39F, 5.30F}) {
      desc.add_box({x, y, -9.55F}, {1.80F, 0.06F, 0.08F}, Stone::k_bronze);
    }
  }
  add_throne(parts);
}

void add_audience_hall(LotParts& parts) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "audience hall");
  constexpr float centre = (Plan::k_hall_front + Plan::k_hall_rear) * 0.5F;
  constexpr float length = (Plan::k_hall_front - Plan::k_hall_rear) * 0.5F;
  for (const float side : {-1.F, 1.F}) {
    for (const float z : Plan::k_column_z) {
      add_column(parts, side * Plan::k_column_x, z, Plan::k_floor, Plan::k_ceiling);
      const BuildingPartMaterial brass(desc, k_building_material_metal);
      desc.add_box({side * 6.80F, Plan::k_ceiling - 0.04F, z},
                   {1.80F, 0.04F, 0.11F},
                   Stone::k_bronze);
    }
    for (const float y : {1.50F, 6.60F}) {
      desc.add_box({side * Plan::k_hall_half, y, centre},
                   {0.055F, 0.36F, length},
                   Stone::k_teal);
    }
    for (const float z : {-5.95F, -2.85F, 0.25F}) {
      desc.add_box({side * 8.53F, 4.05F, z}, {0.07F, 1.92F, 1.25F}, Stone::k_sandstone);
      desc.add_box({side * 8.40F, 4.05F, z}, {0.06F, 1.70F, 1.04F}, Stone::k_teal_dark);
      const BuildingPartMaterial brass(desc, k_building_material_metal);
      parts.cylinder({side * 8.34F, 4.40F, z}, {side * 8.20F, 4.40F, z}, 0.64F, k_gold);
    }
    // Leave the central span open to the full height of the pavilion.
    add_cornice(desc, side * 9.F, Plan::k_roof, -2.F, 5.F, 8.F);
  }
  add_cornice(desc, 0.F, Plan::k_roof, 4.50F, 4.F, 1.50F);
  add_cornice(desc, 0.F, Plan::k_roof, -9.65F, 4.F, 0.35F);
  add_throne_wall(parts);
}

// The roof lantern is open to the nave below. A second colonnade shelters
// the tall windows and throws a deep shadow behind the crest on the roof.
void add_pavilion(LotParts& parts, bool intact) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "upper pavilion");
  constexpr float low = Plan::k_roof;
  constexpr float high = Plan::k_pavilion_top - 0.60F;
  for (const float z : {-9.55F, 3.25F}) {
    desc.add_box({0, 10.10F, z}, {4.50F, 2.50F, 0.25F}, Stone::k_teal_dark);
    for (const float y : {8.20F, 12.0F}) {
      desc.add_box({0, y, z}, {4.63F, 0.10F, 0.32F}, Stone::k_sandstone);
    }
  }
  for (const float side : {-1.F, 1.F}) {
    const float x = side * 4.25F;
    desc.add_box({x, 8.20F, -3.15F}, {0.25F, 0.60F, 6.15F}, Stone::k_teal_dark);
    desc.add_box({x, 12.0F, -3.15F}, {0.25F, 0.60F, 6.15F}, Stone::k_teal_dark);
    for (const float z : Plan::k_column_z) {
      desc.add_box({x, 10.10F, z}, {0.25F, 1.30F, 0.65F}, Stone::k_teal_dark);
      add_column(parts, side * 5.50F, z, low, high);
    }
    add_column(parts, side * 5.50F, -9.14F, low, high);
    add_banner(desc, side * 3.28F, 10.08F, 3.62F);
  }
  for (const float z : Plan::k_column_z) {
    const BuildingPartMaterial wood(desc, k_building_material_wood);
    desc.add_box({0, high - 0.10F, z}, {4.F, 0.10F, 0.14F}, Stone::k_wood_dark);
  }
  for (const float x : {-5.50F, -3.30F, -1.10F, 1.10F, 3.30F, 5.50F}) {
    add_column(parts, x, 5.10F, low, high);
  }
  add_sun_terrace(desc);
  // Sunlit roof terrace with a low rim, a blue coping and corner finials.
  for (const float side : {-1.F, 1.F}) {
    desc.add_box(
        {side * 5.75F, 13.43F, -2.F}, {0.17F, 0.23F, 7.52F}, Stone::k_sandstone);
    desc.add_box({side * 5.75F, 13.72F, -2.F}, {0.21F, 0.06F, 7.52F}, Stone::k_teal);
    const float end = -2.F + side * 7.35F;
    desc.add_box({0.F, 13.43F, end}, {5.58F, 0.23F, 0.17F}, Stone::k_sandstone);
    desc.add_box({0.F, 13.72F, end}, {5.54F, 0.06F, 0.21F}, Stone::k_teal);
    for (const float x : {-5.75F, 5.75F}) {
      desc.add_tapered_box({x, 13.78F, end},
                           {0.44F, 0.58F, 0.44F},
                           {.top_x = 0.55F, .top_z = 0.55F},
                           Stone::k_sandstone);
      parts.post(x, end, 14.36F, 14.58F, 0.18F, k_gold);
    }
  }
  if (intact) {
    desc.add_box({0.F, 13.52F, 4.65F}, {3.25F, 0.32F, 0.48F}, Stone::k_sandstone);
    add_winged_sun(desc, 14.45F, 4.65F);
    add_winged_sun(desc, 10.20F, 3.64F);
  }
}

void add_ruin(LotParts& parts) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "fallen court");
  parts.box(-13.75F,
            13.75F,
            Plan::k_floor,
            2.40F,
            k_wall_rear,
            -8.80F,
            Stone::k_sandstone_shade);
  for (const float side : {-1.F, 1.F}) {
    desc.add_box({Plan::k_tower_x * side, 2.20F, Plan::k_tower_z},
                 {2.42F, 1.10F, 3.10F},
                 Stone::k_sandstone);
    for (const float z : Plan::k_column_z) {
      const float top = 3.F + side * 0.50F + 0.14F * z;
      parts.post(
          side * Plan::k_column_x, z, Plan::k_floor, top, 0.34F, Stone::k_plaster);
    }
    desc.add_rotated_box({side * 8.F, 1.55F, -1.F},
                         {3.50F, 0.45F, 0.55F},
                         {0.F, side * 38.F, 0.F},
                         Stone::k_teal_dark);
    desc.add_tapered_box({side * 5.10F, 1.95F, 5.60F},
                         {1.20F, 0.85F, 1.30F},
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
