#include <QVector3D>

#include <cmath>
#include <numbers>
#include <string>

#include "game/units/building_body.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/classical_column.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/roman/building_palette.h"

namespace Render::GL {
namespace {

namespace Stone = Roman::BuildingPalette;

constexpr float k_radians = std::numbers::pi_v<float> / 180.0F;
constexpr float k_half = 2.60F;
constexpr float k_storey = 4.10F;
constexpr float k_mast_x = 2.15F;
constexpr float k_mast_z = 0.34F;
constexpr float k_mast_top = 18.74F;
constexpr QVector3D k_vault{0.16F, 0.115F, 0.09F};

using Colosseum::k_front;
using Colosseum::k_row_depth;
using Colosseum::k_row_rise;
using Colosseum::row_front;
using Colosseum::row_top;

// A pair of arches measured from the outside face, in world metres. The
// gallery over the gate turns through one more chord than the seats below it.
struct Arcade {
  BuildingArchetypeDesc& desc;
  QVector3D origin;
  float yaw{};
  float sine{std::sin(yaw * k_radians)};
  float cosine{std::cos(yaw * k_radians)};

  auto point(float x, float y, float z) const -> QVector3D {
    return origin + QVector3D(x * cosine + z * sine, y, z * cosine - x * sine);
  }

  void block(
      float x, float y, float z, const QVector3D& half, const QVector3D& color) const {
    desc.add_rotated_box(point(x, y, z), half, {0, yaw, 0}, color);
  }

  // The tapered stones meet along radii. Turning the depth axis out to X
  // lets the same stone follow both the arch and the bend of the facade.
  void arch(float x, float spring) const {
    BuildingPartLabel const label(desc, "voussoirs");
    for (int i = -4; i <= 4; ++i) {
      float const angle = 20.0F * static_cast<float>(i);
      float const radius = i == 0 ? 1.04F : 1.0F;
      desc.add_tapered_box(point(x + radius * std::sin(angle * k_radians),
                                 spring + radius * std::cos(angle * k_radians),
                                 -0.34F),
                           {i == 0 ? 0.51F : 0.46F, radius - 0.84F, 0.207F},
                           {.bottom_z = 0.73F},
                           i % 2 == 0 ? Stone::k_marble : Stone::k_limestone,
                           BuildingStateMask::All,
                           {angle, yaw + 90.0F, 0});
    }
  }

  // The orders grow lighter up the wall. A plain cushion gives way to
  // paired scrolls on the middle storey and a tall bell under the attic.
  void column(float x, float base, int level) const {
    BuildingPartLabel const label(desc, "engaged column");
    float const shaft = 0.225F - 0.021F * static_cast<float>(level);
    block(x, base + 0.43F, 0.08F, {0.29F, 0.19F, 0.24F}, Stone::k_marble_shade);
    desc.add_axial_mesh(Column::shaft,
                        point(x, base + 0.60F, 0.10F),
                        point(x, base + 3.39F, 0.10F),
                        shaft,
                        Stone::k_marble);
    float const neck = level == 2 ? 2.96F : 3.16F;
    desc.add_axial_mesh(Column::echinus,
                        point(x, base + neck, 0.10F),
                        point(x, base + 3.39F, 0.10F),
                        0.28F,
                        Stone::k_marble_shade);
    if (level == 1) {
      for (float const offset : {-0.21F, 0.21F}) {
        desc.add_cylinder(point(x + offset, base + 3.30F, 0.09F),
                          point(x + offset, base + 3.30F, 0.41F),
                          0.115F,
                          Stone::k_marble);
      }
    }
    block(x, base + 3.49F, 0.14F, {0.32F, 0.10F, 0.27F}, Stone::k_marble);
  }

  // A pair of robed figures look down on the street from the middle arcade.
  void statue(float x, float base, float side) const {
    BuildingPartLabel const label(desc, "marble figure");
    block(x, base + 0.42F, -0.46F, {0.43F, 0.18F, 0.41F}, Stone::k_marble_shade);
    desc.add_tapered_box(point(x, base + 1.27F, -0.47F),
                         {0.32F, 0.67F, 0.24F},
                         {.top_x = 0.69F, .top_z = 0.72F},
                         Stone::k_marble,
                         BuildingStateMask::All,
                         {0, yaw, 0});
    block(x, base + 2.04F, -0.47F, {0.32F, 0.16F, 0.19F}, Stone::k_marble);
    desc.add_cylinder(point(x, base + 2.17F, -0.46F),
                      point(x, base + 2.59F, -0.46F),
                      0.16F,
                      Stone::k_marble);
    desc.add_cylinder(point(x + side * 0.23F, base + 2.12F, -0.30F),
                      point(x - side * 0.24F, base + 1.55F, -0.23F),
                      0.13F,
                      Stone::k_marble_shade);
  }

  void storey(int level) const {
    float const base = k_storey * static_cast<float>(level);
    float const spring = base + 2.27F;
    BuildingPartLabel const label(desc, "travertine arcade");
    block(0, base + 0.12F, -0.88F, {2.62F, 0.12F, 1.06F}, Stone::k_limestone);
    block(0, base + 2.07F, -1.21F, {2.55F, 1.83F, 0.08F}, k_vault);
    block(0, base + 3.60F, -0.48F, {2.61F, 0.27F, 0.49F}, Stone::k_limestone);
    block(0, base + 3.78F, 0.05F, {2.62F, 0.09F, 0.14F}, Stone::k_limestone_shade);
    block(0, base + 3.99F, -0.72F, {2.64F, 0.12F, 1.04F}, Stone::k_marble);
    for (float const side : {-1.0F, 1.0F}) {
      block(side * 2.38F,
            base + 1.27F,
            -0.43F,
            {0.23F, 1.03F, 0.44F},
            Stone::k_limestone);
      block(side * 2.38F,
            base + 2.63F,
            -0.45F,
            {0.23F, 0.34F, 0.46F},
            Stone::k_limestone);
      block(side * 2.22F,
            base + 3.15F,
            -0.47F,
            {0.39F, 0.20F, 0.44F},
            Stone::k_limestone);
      arch(side * 1.30F, spring);
      if (level == 1) {
        statue(side * 1.30F, base, side);
      } else if (level == 2) {
        block(side * 1.30F,
              base + 0.56F,
              -0.27F,
              {0.88F, 0.32F, 0.18F},
              Stone::k_marble_shade);
        block(
            side * 1.30F, base + 0.95F, -0.27F, {0.90F, 0.07F, 0.24F}, Stone::k_marble);
      }
    }
    block(0, base + 1.27F, -0.43F, {0.46F, 1.03F, 0.44F}, Stone::k_limestone);
    desc.add_tapered_box(point(0, base + 2.82F, -0.47F),
                         {0.90F, 0.54F, 0.44F},
                         {.bottom_x = 0.32F},
                         Stone::k_limestone,
                         BuildingStateMask::All,
                         {0, yaw, 0});

    // Share the edge column with the next bay.
    column(0, base, level);
    column(k_half, base, level);
  }

  void portal(float side) const {
    // Each half-arch springs from a banner pier. The innermost voussoir
    // ends on the centre line, above the working doors of the gatehouse.
    BuildingPartLabel const label(desc, "processional arch");
    block(0, 8.00F, -0.53F, {2.64F, 0.20F, 1.07F}, Stone::k_marble);
    block(-side * 1.63F, 3.80F, -0.74F, {0.97F, 4.00F, 0.76F}, Stone::k_limestone);
    block(-side * 1.63F, 7.52F, 0.10F, {1.01F, 0.28F, 0.21F}, Stone::k_marble);
    desc.add_tapered_box(point(-side * 0.70F, 6.78F, -0.76F),
                         {1.60F, 1.09F, 0.73F},
                         {.bottom_x = 0.035F},
                         Stone::k_limestone,
                         BuildingStateMask::All,
                         {0, yaw, 0});
    for (int i = 0; i < 6; ++i) {
      float const angle = -side * (7.5F + static_cast<float>(i) * 15.F);
      desc.add_tapered_box(point(side * k_half + 3.46F * std::sin(angle * k_radians),
                                 4.7F + 3.46F * std::cos(angle * k_radians),
                                 -0.53F),
                           {0.91F, 0.24F, 0.49F},
                           {.bottom_z = 0.87F},
                           i % 2 == 0 ? Stone::k_marble : Stone::k_limestone,
                           BuildingStateMask::All,
                           {angle, yaw + 90.F, 0});
    }
    // At the back of the arcade a stone fascia faces the arena over the gate.
    block(0, 10.11F, -1.35F, {2.51F, 1.83F, 0.10F}, Stone::k_limestone);
    block(0, 11.84F, -1.49F, {2.52F, 0.10F, 0.14F}, Stone::k_marble);
    float const x = -side * 1.63F;
    desc.add_cloth({.back_from = point(x - 0.66F, 7.24F, 0.28F),
                    .back_to = point(x + 0.66F, 7.24F, 0.28F),
                    .front_from = point(x - 0.66F, 3.12F, 0.36F),
                    .front_to = point(x + 0.66F, 3.12F, 0.36F),
                    .sag = 0.0F,
                    .droop = 0.26F,
                    .fall = 0.20F,
                    .ripple = 0.06F,
                    .dyed = true},
                   Stone::k_blue_accent);
    BuildingPartMaterial const metal(desc, k_building_material_metal);
    desc.add_cylinder(point(x - 0.89F, 7.24F, 0.28F),
                      point(x + 0.89F, 7.24F, 0.28F),
                      0.07F,
                      Stone::k_gold);
    desc.add_cylinder(
        point(x, 7.60F, 0.30F), point(x, 7.60F, 0.38F), 0.25F, Stone::k_bronze);
    desc.add_cone(point(x, 7.60F, 0.38F), point(x, 7.60F, 0.53F), 0.17F, Stone::k_gold);
  }

  // The gates interrupt the rigging. Twin gilded eagles, one on either
  // half of the bridge, mark the entrances from inside the arena as well.
  void gate_finial(float side) const {
    BuildingPartLabel const label(desc, "gate eagles");
    float const x = -side * 0.70F;
    block(x, 15.98F, -0.62F, {0.92F, 0.18F, 0.72F}, Stone::k_marble);
    block(x, 16.51F, -0.62F, {0.73F, 0.35F, 0.54F}, Stone::k_terracotta_dark);
    block(x, 16.96F, -0.62F, {0.84F, 0.10F, 0.64F}, Stone::k_marble);
    BuildingPartMaterial const metal(desc, k_building_material_metal);
    desc.add_tapered_box(point(x, 17.62F, -0.62F),
                         {0.36F, 0.56F, 0.29F},
                         {.bottom_x = 0.58F, .bottom_z = 0.72F},
                         Stone::k_bronze,
                         BuildingStateMask::All,
                         {0, yaw, 0});
    for (float const wing : {-1.0F, 1.0F}) {
      // Lean about the local depth axis before turning with the facade.
      desc.add_tapered_box(point(x + wing * 0.85F, 18.24F, -0.70F),
                           {0.14F, 0.92F, 0.38F},
                           {.bottom_z = 0.34F},
                           Stone::k_gold,
                           BuildingStateMask::All,
                           {-wing * 57.0F, yaw - 90.0F, 0});
    }
    block(x, 18.27F, -0.57F, {0.23F, 0.18F, 0.21F}, Stone::k_gold);
    desc.add_cone(point(x, 18.28F, -0.39F),
                  point(x + side * 0.26F, 18.18F, -0.10F),
                  0.13F,
                  Stone::k_gold);
  }

  void shield(float x, float z, float outward) const {
    BuildingPartMaterial const bronze(desc, k_building_material_metal);
    auto const face = point(x, 13.85F, z + 0.13F * outward);
    desc.add_cylinder(point(x, 13.85F, z), face, 0.55F, Stone::k_bronze);
    desc.add_cone(face, point(x, 13.85F, z + 0.31F * outward), 0.40F, Stone::k_gold);
  }

  void attic(float gate_side = 0.0F) const {
    BuildingPartLabel const label(desc, "attic and velarium sockets");
    // Alternate shields with open windows into the upper portico.
    block(0, 12.75F, -0.74F, {2.61F, 0.45F, 0.75F}, Stone::k_limestone);
    block(0, 14.91F, -0.74F, {2.61F, 0.37F, 0.75F}, Stone::k_limestone);
    block(-2.20F, 13.87F, -0.74F, {0.41F, 0.67F, 0.75F}, Stone::k_limestone);
    block(0.90F, 13.87F, -0.74F, {1.71F, 0.67F, 0.75F}, Stone::k_limestone);
    block(0, 15.43F, -0.62F, {2.65F, 0.15F, 1.04F}, Stone::k_marble);
    block(0, 15.69F, -0.64F, {2.62F, 0.11F, 0.81F}, Stone::k_marble_shade);
    block(-1.30F, 13.15F, 0.09F, {0.63F, 0.07F, 0.12F}, Stone::k_marble);
    block(-1.30F, 14.62F, 0.09F, {0.63F, 0.07F, 0.12F}, Stone::k_marble);
    for (float const x : {0.0F, k_half}) {
      block(x, 13.79F, 0.08F, {0.20F, 1.49F, 0.12F}, Stone::k_marble);
    }
    shield(1.30F, 0.01F, 1.0F);
    if (gate_side != 0.0F) {
      // A matching shield faces the sand above the gatehouse. The painted
      // field ends just short of the open window to its left.
      block(0, 13.85F, -1.52F, {0.75F, 0.75F, 0.07F}, Stone::k_marble);
      block(0, 13.85F, -1.60F, {0.68F, 0.68F, 0.055F}, Stone::k_terracotta_dark);
      shield(0, -1.64F, -1.0F);
      gate_finial(gate_side);
      return;
    }
    for (float const x : {-k_mast_x, k_mast_x}) {
      block(x, 14.95F, 0.24F, {0.14F, 0.15F, 0.27F}, Stone::k_marble);
      BuildingPartMaterial const wood(desc, k_building_material_wood);
      desc.add_cylinder(point(x, 15.10F, k_mast_z),
                        point(x, k_mast_top, k_mast_z),
                        0.079F,
                        Stone::k_cedar_dark);
    }
  }
};

// The rigging follows the narrowing wedge. Shorter red sails flank the
// gates and a second bank of red shades the steeper turns of the oval.
void add_velarium(BuildingArchetypeDesc& desc, const ColosseumBay& bay) {
  BuildingPartLabel const label(desc, "velarium");
  bool const at_gate = bay.gate_side != 0;
  bool const turn = bay.turn > k_colosseum_bays.front().turn;
  auto const spar = Colosseum::velarium_spar(bay);
  float const z = spar.z();
  float const height = spar.y();
  float const hem = 2.52F - (k_front - z) * std::tan(0.5F * bay.turn * k_radians);
  float constexpr rail = k_front + k_mast_z;
  BuildingSheet const sail{.back_from = {-2.52F, 17.22F, rail},
                           .back_to = {2.52F, 17.22F, rail},
                           .front_from = {-hem, height, z},
                           .front_to = {hem, height, z},
                           .sag = 0.48F,
                           .droop = 0.34F,
                           .fall = 0.30F,
                           .ripple = 0.09F,
                           .folds = 5,
                           .seed = at_gate ? bay.gate_side + 2 : (turn ? 4 : 0),
                           .dyed = at_gate || turn};
  desc.add_cloth(sail, Stone::k_blue_accent);
  BuildingPartMaterial const rope(desc, k_building_material_wood);
  desc.add_cylinder(sail.back_from, sail.back_to, 0.075F, Stone::k_cedar_dark);
  desc.add_cylinder(sail.back_from, sail.front_from, 0.046F, Stone::k_rope);
  desc.add_cylinder(sail.back_to, sail.front_to, 0.046F, Stone::k_rope);
  desc.add_cylinder(sail.front_from, sail.front_to, 0.08F, Stone::k_cedar);
  // Carry the inner spar from the mastheads above the belly of the cloth.
  for (float const side : {-1.0F, 1.0F}) {
    desc.add_cylinder({side * k_mast_x, k_mast_top - 0.12F, rail},
                      {side * hem, height, z},
                      0.055F,
                      Stone::k_rope);
  }
}

// Each bench is two treads high. Draw the flight as one continuous section
// above the benches, with the underside buried in the supporting masonry.
void add_flight(BuildingArchetypeDesc& desc, int first, int last) {
  BuildingPartLabel const label(desc, "radial stair");
  BuildingOutline steps;
  steps.emplace_back(row_front(first), row_top(first) - 0.36F);
  for (int row = first; row <= last; ++row) {
    float const z = row_front(row);
    float const y = row_top(row) + 0.04F;
    steps.emplace_back(z, y);
    steps.emplace_back(z + k_row_depth * 0.5F, y);
    steps.emplace_back(z + k_row_depth * 0.5F, y + k_row_rise * 0.5F);
    steps.emplace_back(z + k_row_depth, y + k_row_rise * 0.5F);
  }
  steps.emplace_back(row_front(last + 1), row_top(last) - 0.36F);
  desc.add_extrusion(
      steps, {.axis = 0, .from = -0.46F, .to = 0.46F}, Stone::k_limestone_shade);
}

// The aisle runs level under the middle seats. The recessed arch lies
// entirely inside the stand, clear of the street entrances.
void add_vomitorium(BuildingArchetypeDesc& desc) {
  BuildingPartLabel const label(desc, "vomitorium");
  float const floor = row_top(5);
  float const cap = row_top(9);
  float const spring = cap - 0.92F;
  desc.add_box({0, floor - 0.10F, (row_front(6) + row_front(10)) * 0.5F},
               {0.76F, 0.10F, 2.0F * k_row_depth},
               Stone::k_limestone_shade);
  desc.add_box({0, (floor + cap) * 0.5F, row_front(10) - 0.10F},
               {0.74F, (cap - floor) * 0.5F, 0.06F},
               k_vault);

  BuildingOutline arch{{-0.94F, cap}, {-0.94F, floor}, {-0.68F, floor}};
  for (int i = -5; i <= 5; ++i) {
    float const angle = static_cast<float>(i) * 18.0F * k_radians;
    arch.emplace_back(0.68F * std::sin(angle), spring + 0.68F * std::cos(angle));
  }
  arch.emplace_back(0.68F, floor);
  arch.emplace_back(0.94F, floor);
  arch.emplace_back(0.94F, cap);
  desc.add_extrusion(arch,
                     {.axis = 2, .from = row_front(9) - 0.09F, .to = row_front(10)},
                     Stone::k_marble);
  desc.add_box(
      {0, cap + 0.08F, row_front(9) - 0.03F}, {1.02F, 0.08F, 0.16F}, Stone::k_marble);
}

void add_gallery(BuildingArchetypeDesc& desc, BuildingState state) {
  BuildingPartLabel const gallery(desc, "upper ambulatory");
  float const eave = state == BuildingState::Normal ? 15.15F : 12.28F;
  constexpr float k_foot = -0.40F;
  desc.add_box({0, (Colosseum::k_gallery_floor + k_foot) * 0.5F, 5.08F},
               {2.486F, (Colosseum::k_gallery_floor - k_foot) * 0.5F, 0.64F},
               Stone::k_limestone);
  for (float const x : {0.0F, 2.40F}) {
    desc.add_axial_mesh(
        Column::shaft, {x, 10.92F, 4.58F}, {x, eave, 4.58F}, 0.18F, Stone::k_marble);
    desc.add_axial_mesh(Column::echinus,
                        {x, eave - 0.25F, 4.58F},
                        {x, eave, 4.58F},
                        0.28F,
                        Stone::k_marble_shade);
  }
  desc.add_box({0, eave + 0.14F, 5.02F}, {2.50F, 0.14F, 0.80F}, Stone::k_marble);
}

// A thin gilt wreath sits on the bronze rim, facing the sand.
void add_wreathed_boss(BuildingArchetypeDesc& desc,
                       const QVector3D& face,
                       float radius,
                       float thickness,
                       float rise) {
  BuildingPartMaterial const metal(desc, k_building_material_metal);
  desc.add_cylinder(face + QVector3D(0, 0, thickness), face, radius, Stone::k_bronze);
  desc.add_cone(face, face - QVector3D(0, 0, rise), 0.70F * radius, Stone::k_gold);
  // The leaf tips reach 0.458 in the motif, leaving a narrow bronze border.
  Detail::add_laurel_wreath(desc,
                            face + QVector3D(0, 0, 0.005F),
                            BuildingFacadePlane::XY,
                            radius / 0.48F,
                            0.10F * radius,
                            0.40F,
                            Stone::k_gold,
                            BuildingStateMask::All,
                            -1.0F);
}

// Set the grilles into the foot of the podium. At the ends of each run a
// bronze boss marks the way back out to the street.
void add_podium(BuildingArchetypeDesc& desc, float half, bool at_gate) {
  BuildingPartLabel const label(desc, "arena podium");
  desc.add_box({0, 0.12F, -6.94F}, {half, 0.12F, 0.13F}, Stone::k_limestone);
  desc.add_box({0, 1.21F, -6.96F}, {half, 0.07F, 0.10F}, Stone::k_marble);
  if (at_gate) {
    add_wreathed_boss(desc, {0, 0.70F, -7.05F}, 0.40F, 0.06F, 0.06F);
    return;
  }

  // The bars end in a splayed sill and lintel, just behind the jambs.
  for (float const x : {-0.695F, 0.695F}) {
    desc.add_box({x, 0.70F, -7.0F}, {0.055F, 0.32F, 0.06F}, Stone::k_limestone);
  }
  desc.add_tapered_box({0, 0.31F, -7.0F},
                       {0.81F, 0.07F, 0.09F},
                       {.top_x = 0.93F, .top_z = 0.75F},
                       Stone::k_marble_shade);
  desc.add_tapered_box({0, 1.08F, -7.0F},
                       {0.81F, 0.06F, 0.068F},
                       {.bottom_x = 0.93F, .bottom_z = 0.90F},
                       Stone::k_marble);
  BuildingPartMaterial const metal(desc, k_building_material_metal);
  desc.add_box({0, 0.70F, -7.0F}, {0.64F, 0.32F, 0.015F}, k_vault);
  for (int i = -2; i <= 2; ++i) {
    float const x = 0.22F * static_cast<float>(i);
    desc.add_box({x, 0.70F, -7.025F}, {0.026F, 0.34F, 0.022F}, Stone::k_bronze);
  }
}

// Dress the side the fighters see. The cloth hangs clear of the grilles, with
// paired standards and braziers flanking the gate.
void add_arena_colours(BuildingArchetypeDesc& desc, float half, int gate_side) {
  BuildingPartLabel const label(desc, "podium swags");
  float const pin = half - 0.16F;
  desc.add_cloth({.back_from = {pin, 1.76F, -7.09F},
                  .back_to = {-pin, 1.76F, -7.09F},
                  .front_from = {pin, 1.48F, -7.14F},
                  .front_to = {-pin, 1.48F, -7.14F},
                  .sag = 0.0F,
                  .droop = 0.23F,
                  .fall = 0.08F,
                  .ripple = 0.035F,
                  .folds = 6,
                  .seed = gate_side + 3,
                  .dyed = true},
                 Motif::Rome::k_oxblood);
  BuildingPartMaterial const metal(desc, k_building_material_metal);
  for (float const x : {-pin, pin}) {
    desc.add_cylinder({x, 1.76F, -7.00F}, {x, 1.76F, -7.14F}, 0.09F, Stone::k_gold);
  }
  if (gate_side == 0) {
    return;
  }

  // Both feet occupy the first bench, leaving the central flight clear.
  BuildingPartLabel const standard(desc, "arena standard");
  auto const bar = Colosseum::standard_bar(gate_side);
  float const x = bar.x();
  float const z = bar.z() + 0.10F;
  Motif::add_roman_tripod_fire(desc, {-x, row_top(0), z}, 3.15F);
  desc.add_cylinder({x, row_top(0), z}, {x, 4.65F, z}, 0.085F, Stone::k_bronze);
  desc.add_cone({x, 4.65F, z}, {x, 5.12F, z}, 0.16F, Stone::k_gold);
  desc.add_cylinder({x - 0.74F, bar.y(), bar.z()},
                    {x + 0.74F, bar.y(), bar.z()},
                    0.065F,
                    Stone::k_gold);
  desc.add_cloth({.back_from = {x + 0.54F, bar.y(), bar.z() - 0.01F},
                  .back_to = {x - 0.54F, bar.y(), bar.z() - 0.01F},
                  .front_from = {x + 0.50F, 2.36F, z - 0.20F},
                  .front_to = {x - 0.50F, 2.36F, z - 0.20F},
                  .sag = 0.0F,
                  .droop = 0.14F,
                  .fall = 0.15F,
                  .ripple = 0.06F,
                  .seed = gate_side + 7,
                  .dyed = true},
                 Motif::Rome::k_oxblood);
  add_roman_aquila_relief(desc,
                          {x, 4.05F, z - 0.08F},
                          BuildingFacadePlane::XY,
                          1.0F,
                          Stone::k_gold,
                          Motif::Rome::k_oxblood,
                          BuildingStateMask::Normal,
                          -1.0F);
}

// Along the back of a tier, on both sides of the aisle, runs a bench as high as a
// man's shins: a slab of marble over a course that lies in its shadow.
void add_benches(BuildingArchetypeDesc& desc, int row, float half) {
  BuildingPartLabel const label(desc, "bench");
  float const aisle = Colosseum::aisle_half_width(row);
  float const back = row_front(row) + k_row_depth;
  float const front = row_front(row) + Colosseum::k_bench_front;
  float const top = row_top(row) + k_row_rise * 0.5F;
  for (float const side : {-1.0F, 1.0F}) {
    float const x = side * (half + aisle) * 0.5F;
    float const width = (half - aisle) * 0.5F;
    desc.add_box({x, top - 0.16F, (front + 0.05F + back) * 0.5F},
                 {width - 0.02F, 0.13F, (back - front - 0.05F) * 0.5F},
                 Stone::k_limestone_shade);
    desc.add_box({x, top - 0.03F, (front + back) * 0.5F},
                 {width, 0.03F, (back - front) * 0.5F},
                 row < 5 ? Stone::k_marble : Stone::k_limestone);
  }
}

void add_seats(BuildingArchetypeDesc& desc,
               const ColosseumBay& bay,
               BuildingState state) {
  BuildingPartLabel const label(desc, "cavea");
  int const rows = state == BuildingState::Destroyed ? 4 : 16;
  for (int row = 0; row < rows; ++row) {
    // A fan of terraces contracts towards the arena. Split the middle four
    // benches so that the aisle meets a real opening beneath the upper bank.
    float const z = row_front(row) + k_row_depth * 0.5F;
    float const half = Colosseum::bench_half_width(row, bay.turn);
    float const y = row_top(row) - 0.14F;
    bool const parapet = row == 0 || row == 5 || row == 11;
    auto const tier = [&](float x, float width) {
      desc.add_box({x, (y - 0.38F) * 0.5F, z},
                   {width, (y + 0.38F) * 0.5F, k_row_depth * 0.5F},
                   parapet ? Stone::k_limestone_shade : Stone::k_marble_shade);
      desc.add_box({x, y + 0.07F, z - 0.035F},
                   {width + 0.015F, 0.07F, 0.40F},
                   parapet || row < 5 ? Stone::k_marble : Stone::k_limestone);
    };
    if (Colosseum::has_stair(row)) {
      tier(0, half);
    } else {
      for (float const side : {-1.0F, 1.0F}) {
        tier(side * (half + 0.74F) * 0.5F, (half - 0.74F) * 0.5F);
      }
    }
    if (row < rows - 1) {
      add_benches(desc, row, half - 0.03F);
    }
    if (row == 0) {
      // The podium courses end at the parapet, inset from the seat block.
      add_podium(desc, half - 0.04F, bay.gate_side != 0);
      desc.add_box(
          {0, y + 0.31F, z - 0.34F}, {half - 0.04F, 0.17F, 0.065F}, Stone::k_marble);
      if (state == BuildingState::Normal) {
        add_arena_colours(desc, half - 0.04F, bay.gate_side);
      }
    } else if (parapet) {
      for (float const side : {-1.0F, 1.0F}) {
        desc.add_box({side * (half + 0.5F) * 0.5F, y + 0.31F, z - 0.34F},
                     {(half - 0.5F) * 0.5F, 0.17F, 0.065F},
                     Stone::k_marble);
      }
    }
  }
  if (state == BuildingState::Destroyed) {
    return;
  }
  add_flight(desc, 0, 4);
  add_vomitorium(desc);
  add_flight(desc, 10, 15);
  add_gallery(desc, state);
}

// Doors to the street, shut while the games are on, seen from both sides.
void add_carcer_doors(BuildingArchetypeDesc& desc, float wall_front, float wall_back) {
  constexpr float k_leaf = 1.80F;
  constexpr float k_top = 4.60F;
  constexpr int k_planks = 4;
  for (float const side : {-1.0F, 1.0F}) {
    float const face = side < 0.0F ? wall_front : wall_back;
    {
      BuildingPartLabel const label(desc, "carcer doors");
      BuildingPartMaterial const wood(desc, k_building_material_wood);
      float const plank = k_leaf / static_cast<float>(k_planks);
      for (int i = -k_planks; i < k_planks; ++i) {
        desc.add_box({(static_cast<float>(i) + 0.5F) * plank, k_top * 0.5F, face},
                     {plank * 0.47F, k_top * 0.5F, 0.09F},
                     i % 2 == 0 ? Stone::k_cedar : Stone::k_cedar_dark);
      }
    }
    for (float const x : {-1.0F, 1.0F}) {
      desc.add_box({x * (k_leaf + 0.20F), k_top * 0.5F, face},
                   {0.20F, k_top * 0.5F, 0.17F},
                   Stone::k_limestone_shade);
    }
    // The two lintels end short of each other within the wall.
    desc.add_box({0, k_top + 0.24F, face + side * 0.02F},
                 {k_leaf + 0.52F, 0.24F, 0.19F},
                 Stone::k_limestone_shade);
    BuildingPartLabel const label(desc, "door bands");
    BuildingPartMaterial const metal(desc, k_building_material_metal);
    for (float const y : {0.75F, 2.30F, 3.85F}) {
      desc.add_box(
          {0, y, face + side * 0.10F}, {k_leaf, 0.09F, 0.04F}, Stone::k_bronze);
      for (int i = -k_planks; i < k_planks; ++i) {
        float const x = (static_cast<float>(i) + 0.5F) * k_leaf / k_planks;
        desc.add_cone({x, y, face + side * 0.13F},
                      {x, y, face + side * 0.21F},
                      0.08F,
                      Stone::k_gold);
      }
    }
  }
}

} // namespace

auto Colosseum::bench_half_width(int row, float turn) -> float {
  return k_half - (k_front - row_front(row + 1)) * std::tan(0.5F * turn * k_radians) +
         0.04F;
}

auto build_colosseum_carcer_desc(BuildingState /*state*/) -> BuildingArchetypeDesc {
  constexpr float k_wall_half = 3.44F;
  constexpr float k_spring = 4.70F;
  constexpr float k_inner = 1.10F;
  constexpr float k_front_of_wall = 3.32F;
  constexpr float k_back_of_wall = 3.70F;
  constexpr QVector3D k_sooted{0.30F, 0.225F, 0.17F};
  BuildingArchetypeDesc desc{std::string(k_colosseum_carcer)};
  desc.set_material(k_building_material_stone);
  {
    BuildingPartLabel const label(desc, "carcer walls");
    BuildingOutline arch{{-k_wall_half, 0.0F}, {k_wall_half, 0.0F}};
    for (int i = 0; i <= 12; ++i) {
      float const angle = static_cast<float>(i) * 15.0F * k_radians;
      arch.emplace_back(k_wall_half * std::cos(angle),
                        k_spring + (k_wall_half * std::sin(angle)));
    }
    float const core = 0.5F * (k_front_of_wall + k_back_of_wall);
    desc.add_extrusion(
        arch, {.axis = 2, .from = k_front_of_wall, .to = core}, k_sooted);
    desc.add_extrusion(
        arch, {.axis = 2, .from = core, .to = k_back_of_wall}, Stone::k_limestone);
    for (float const side : {-1.0F, 1.0F}) {
      desc.add_box({side * 3.26F, 3.70F, 0.5F * (k_inner + k_front_of_wall)},
                   {0.22F, 3.70F, 0.5F * (k_front_of_wall - k_inner)},
                   k_sooted);
      desc.add_box({side * 3.02F, 0.34F, 0.5F * (k_inner + k_front_of_wall)},
                   {0.05F, 0.34F, 0.5F * (k_front_of_wall - k_inner)},
                   Motif::Rome::k_oxblood);
    }
    desc.add_box({0, 7.25F, 0.5F * (k_inner + k_front_of_wall)},
                 {k_wall_half, 0.25F, 0.5F * (k_front_of_wall - k_inner) + 0.1F},
                 k_vault);
  }
  add_carcer_doors(desc, k_front_of_wall, k_back_of_wall);
  {
    BuildingPartLabel const label(desc, "gorgon boss");
    add_wreathed_boss(desc, {0, 5.75F, k_front_of_wall - 0.10F}, 0.52F, 0.10F, 0.20F);
  }
  for (float const side : {-1.0F, 1.0F}) {
    Motif::add_roman_tripod_fire(desc, {side * 2.48F, 0.0F, 2.55F}, 3.50F);
  }
  desc.scale_uniformly(1.0F / Game::Units::building_spawn_scale("wall_gate").vertical);
  return desc;
}

auto build_colosseum_desc(BuildingState state,
                          const ColosseumBay& bay) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(bay.prefix) + "0");
  desc.set_material(k_building_material_stone);
  add_seats(desc, bay, state);
  Arcade const face{desc, {0, 0, k_front}};
  face.storey(0);
  if (state != BuildingState::Destroyed) {
    face.storey(1);
    face.storey(2);
    if (state == BuildingState::Normal) {
      face.attic();
      add_velarium(desc, bay);
    }
    if (bay.gate_side != 0) {
      float const side = static_cast<float>(bay.gate_side);
      float const yaw = side * bay.turn;
      Arcade const bridge{desc,
                          {side * k_half * (1.0F + std::cos(yaw * k_radians)),
                           0,
                           k_front - k_half * std::sin(bay.turn * k_radians)},
                          yaw};
      // The gate still opens and closes below this balcony. Its face stands
      // forward of the gate towers and the two half-spans meet on the axis.
      bridge.portal(side);
      bridge.storey(2);
      if (state == BuildingState::Normal) {
        bridge.attic(side);
      }
    }
  }
  desc.scale_uniformly(1.0F /
                       Game::Units::building_spawn_scale("marketplace").horizontal);
  return desc;
}

} // namespace Render::GL
