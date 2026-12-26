#include <QVector3D>

#include <cmath>
#include <numbers>
#include <string>

#include "game/units/building_body.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/nations/roman/building_palette.h"

namespace Render::GL {
namespace {

namespace Stone = Roman::BuildingPalette;

constexpr float k_radians = std::numbers::pi_v<float> / 180.0F;
constexpr float k_half = 2.60F;
constexpr float k_front = 7.0F;
constexpr float k_storey = 4.10F;
constexpr QVector3D k_vault{0.16F, 0.115F, 0.09F};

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

  void storey(int level) const {
    float const base = k_storey * static_cast<float>(level);
    float const spring = base + 2.27F;
    BuildingPartLabel const label(desc, "travertine arcade");
    block(0, base + 0.12F, -0.88F, {2.62F, 0.12F, 1.06F}, Stone::k_limestone);
    block(0, base + 2.07F, -1.21F, {2.55F, 1.83F, 0.08F}, k_vault);
    block(0, base + 3.60F, -0.48F, {2.61F, 0.27F, 0.49F}, Stone::k_limestone);
    block(0, base + 3.99F, -0.72F, {2.64F, 0.12F, 1.04F}, Stone::k_marble);
    for (float const side : {-1.0F, 1.0F}) {
      block(side * 2.38F,
            base + 1.27F,
            -0.43F,
            {0.23F, 1.03F, 0.44F},
            Stone::k_limestone);
      block(side * 2.42F,
            base + 2.82F,
            -0.45F,
            {0.19F, 0.52F, 0.46F},
            Stone::k_limestone);
      arch(side * 1.30F, spring);
    }
    block(0, base + 1.27F, -0.43F, {0.46F, 1.03F, 0.44F}, Stone::k_limestone);
    block(0, base + 2.82F, -0.45F, {0.33F, 0.52F, 0.46F}, Stone::k_limestone);

    // Share the edge column with the next bay. The order lightens as it rises.
    for (float const x : {0.0F, k_half}) {
      float const shaft = 0.225F - 0.021F * static_cast<float>(level);
      block(x, base + 0.43F, 0.08F, {0.29F, 0.19F, 0.24F}, Stone::k_marble_shade);
      desc.add_cylinder(point(x, base + 0.62F, 0.10F),
                        point(x, base + 3.39F, 0.10F),
                        shaft,
                        Stone::k_marble);
      block(x, base + 3.49F, 0.14F, {0.32F, 0.10F, 0.22F}, Stone::k_marble);
      if (level > 0) {
        block(x, base + 3.29F, 0.13F, {0.26F, 0.10F, 0.21F}, Stone::k_marble_shade);
      }
    }
  }

  void portal(float side) const {
    // Each half-arch springs from a banner pier. The innermost voussoir
    // ends on the centre line, above the working doors of the gatehouse.
    BuildingPartLabel const label(desc, "processional arch");
    block(0, 8.00F, -0.53F, {2.64F, 0.20F, 1.07F}, Stone::k_marble);
    block(-side * 1.63F, 3.80F, -0.74F, {0.97F, 4.00F, 0.76F}, Stone::k_limestone);
    block(-side * 1.63F, 7.52F, 0.10F, {1.01F, 0.28F, 0.21F}, Stone::k_marble);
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
    BuildingPartMaterial const cloth(desc, k_building_material_cloth);
    block(-side * 1.63F, 5.03F, 0.16F, {0.64F, 2.21F, 0.05F}, Stone::k_blue_accent);
    block(-side * 1.63F, 3.16F, 0.23F, {0.64F, 0.07F, 0.025F}, Stone::k_gold);
  }

  void attic() const {
    BuildingPartLabel const label(desc, "attic and velarium sockets");
    block(0, 13.79F, -0.74F, {2.61F, 1.49F, 0.75F}, Stone::k_limestone);
    block(0, 15.43F, -0.62F, {2.65F, 0.15F, 1.04F}, Stone::k_marble);
    block(0, 15.69F, -0.64F, {2.62F, 0.11F, 0.81F}, Stone::k_marble_shade);
    block(-1.30F, 13.88F, 0.03F, {0.48F, 0.67F, 0.04F}, k_vault);
    block(-1.30F, 14.62F, 0.09F, {0.63F, 0.07F, 0.12F}, Stone::k_marble);
    for (float const x : {0.0F, k_half}) {
      block(x, 13.79F, 0.08F, {0.20F, 1.49F, 0.12F}, Stone::k_marble);
    }
    {
      BuildingPartMaterial const bronze(desc, k_building_material_metal);
      desc.add_cylinder(point(1.30F, 13.85F, 0.01F),
                        point(1.30F, 13.85F, 0.14F),
                        0.55F,
                        Stone::k_bronze);
      desc.add_cone(point(1.30F, 13.85F, 0.14F),
                    point(1.30F, 13.85F, 0.32F),
                    0.40F,
                    Stone::k_gold);
    }
    for (float const x : {-2.15F, 2.15F}) {
      block(x, 14.95F, 0.24F, {0.14F, 0.15F, 0.27F}, Stone::k_marble);
      BuildingPartMaterial const wood(desc, k_building_material_wood);
      desc.add_cylinder(point(x, 15.10F, 0.34F),
                        point(x, 17.28F, 0.34F),
                        0.079F,
                        Stone::k_cedar_dark);
    }
  }
};

// Shade the upper seats in the stretches between entrances. The cloth
// narrows towards the arena, where a rope holds its lower hem.
void add_velarium(BuildingArchetypeDesc& desc, float turn) {
  BuildingPartLabel const label(desc, "velarium");
  float const slope = std::tan(0.5F * turn * k_radians);
  float const hem = 2.52F - 6.0F * slope;
  {
    BuildingPartMaterial const cloth(desc, k_building_material_cloth);
    desc.add_tapered_box({0, 15.91F, 4.01F},
                         {2.52F, 3.09F, 0.052F},
                         {.bottom_x = hem / 2.52F},
                         Stone::k_marble,
                         BuildingStateMask::All,
                         {76.0F, 0, 0});
    desc.add_tapered_box({0, 16.0F, 4.0F},
                         {0.51F, 3.07F, 0.03F},
                         {.bottom_x = hem / 2.52F},
                         Stone::k_blue_accent,
                         BuildingStateMask::All,
                         {76.F, 0, 0});
  }
  BuildingPartMaterial const rope(desc, k_building_material_wood);
  for (float const side : {-1.F, 1.F}) {
    desc.add_cylinder({side * 2.15F, 17.22F, 7.34F},
                      {side * hem, 15.17F, 1.02F},
                      0.046F,
                      Stone::k_rope);
  }
  desc.add_cylinder({-hem, 15.17F, 1.02F}, {hem, 15.17F, 1.02F}, 0.08F, Stone::k_cedar);
}

void add_seats(BuildingArchetypeDesc& desc,
               const ColosseumBay& bay,
               BuildingState state) {
  BuildingPartLabel const label(desc, "cavea");
  float const slope = std::tan(0.5F * bay.turn * k_radians);
  int const rows = state == BuildingState::Destroyed ? 4 : 16;
  for (int row = 0; row < rows; ++row) {
    // A fan of terraces contracts towards the arena. The taller parapets
    // separate the three seating bands and protect the sand at the bottom.
    float const z = -6.62F + 0.75F * static_cast<float>(row);
    float const half = k_half - (k_front - z - 0.375F) * slope + 0.04F;
    float const y = 1.36F + 0.586F * static_cast<float>(row);
    bool const parapet = row == 0 || row == 5 || row == 11;
    desc.add_box({0, (y - 0.38F) * 0.5F, z},
                 {half, (y + 0.38F) * 0.5F, 0.375F},
                 parapet ? Stone::k_limestone_shade : Stone::k_marble_shade);
    desc.add_box({0, y + 0.07F, z - 0.035F},
                 {half + 0.015F, 0.07F, 0.40F},
                 parapet ? Stone::k_marble : Stone::k_limestone);
    if (parapet) {
      desc.add_box(
          {0, y + 0.31F, z - 0.34F}, {half - 0.04F, 0.17F, 0.065F}, Stone::k_marble);
    }
  }
  if (state == BuildingState::Destroyed) {
    return;
  }
  BuildingPartLabel const gallery(desc, "upper ambulatory");
  desc.add_box({0, 5.26F, 5.08F}, {2.486F, 5.66F, 0.64F}, Stone::k_limestone);
  desc.add_box({0, 11.60F, 5.16F}, {2.45F, 0.68F, 0.33F}, k_vault);
  for (float const x : {-1.20F, 1.20F}) {
    desc.add_cylinder({x, 10.92F, 4.58F}, {x, 12.28F, 4.58F}, 0.15F, Stone::k_marble);
  }
  desc.add_box({0, 12.40F, 5.02F}, {2.50F, 0.12F, 0.68F}, Stone::k_marble);
}

} // namespace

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
      if (bay.gate_side == 0) {
        add_velarium(desc, bay.turn);
      }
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
        bridge.attic();
      }
    }
  }
  desc.scale_uniformly(1.0F /
                       Game::Units::building_spawn_scale("marketplace").horizontal);
  return desc;
}

} // namespace Render::GL
