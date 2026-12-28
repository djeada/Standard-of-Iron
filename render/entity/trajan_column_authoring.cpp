#include <QVector3D>

#include <cmath>
#include <numbers>

#include "game/units/building_body.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/lot_parts.h"
#include "render/entity/nations/roman/building_palette.h"

namespace Render::GL {
namespace {
namespace Stone = Roman::BuildingPalette;

void pedestal(LotParts& parts) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "marble pedestal");
  for (int step = 0; step < 3; ++step) {
    float const half = 2.2F - static_cast<float>(step) * 0.20F;
    float const y = 0.18F * static_cast<float>(step);
    parts.box(-half, half, y, y + 0.18F, -half, half, Stone::k_marble_shade);
  }
  desc.add_box({0, 1.66F, 0}, {1.56F, 1.12F, 1.56F}, Stone::k_limestone);
  desc.add_box({0, 2.88F, 0}, {1.81F, 0.10F, 1.81F}, Stone::k_marble);
  parts.post(0, 0, 2.98F, 3.19F, 1.37F, Stone::k_marble_shade);
  parts.post(0, 0, 3.19F, 3.39F, 1.18F, Stone::k_marble);

  // The door to the spiral stair, with a bronze tablet above it.
  BuildingPartMaterial const bronze(desc, k_building_material_metal);
  desc.add_box({0, 1.33F, 1.58F}, {0.41F, 0.79F, 0.04F}, Stone::k_limestone_dark);
  desc.add_box({0, 2.45F, 1.58F}, {0.94F, 0.22F, 0.04F}, Stone::k_bronze);
  for (float side : {-1.F, 1.F}) {
    for (float z : {-0.84F, 0.F, 0.84F}) {
      parts.cylinder(
          {1.56F * side, 1.64F, z}, {1.64F * side, 1.64F, z}, 0.39F, Stone::k_bronze);
      parts.cylinder(
          {1.64F * side, 1.64F, z}, {1.71F * side, 1.64F, z}, 0.12F, Stone::k_gold);
    }
  }
}

// A continuous helix links the changing scenes on the drums. Standards,
// shields and marching files stand out in shallow relief above its lip.
void relief(LotParts& parts, bool damaged) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "spiral frieze");
  constexpr int facets = 16;
  constexpr int turns = 11;
  constexpr float pitch = 0.86F;
  auto const point = [](int i, float y, float radius) {
    float const a = 2.0F * std::numbers::pi_v<float> * static_cast<float>(i) / facets;
    return QVector3D(radius * std::sin(a), y, radius * std::cos(a));
  };
  for (int i = 0; i < facets * turns; ++i) {
    if (damaged && ((i + 2) % 23 < 4)) {
      continue;
    }
    float const y = 3.44F + pitch * static_cast<float>(i) / facets;
    parts.cylinder(point(i, y, 0.97F),
                   point(i + 1, y + pitch / facets, 0.97F),
                   0.045F,
                   Stone::k_marble_shade);
    if (i % 5 == 0) {
      parts.cylinder(point(i, y + 0.10F, 0.98F),
                     point(i, y + 0.69F, 0.98F),
                     0.034F,
                     Stone::k_limestone_shade);
      parts.cylinder(point(i, y + 0.57F, 0.97F),
                     point(i, y + 0.57F, 1.04F),
                     0.105F,
                     Stone::k_marble);
    } else {
      parts.cylinder(point(i, y + 0.14F, 0.96F),
                     point(i, y + 0.59F, 0.97F),
                     0.085F,
                     Stone::k_marble_shade);
      parts.cylinder(point(i, y + 0.34F, 0.98F),
                     point(i, y + 0.34F, 1.07F),
                     0.148F,
                     Stone::k_marble);
    }
  }
}

void crown(LotParts& parts, bool damaged) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "bronze emperor");
  parts.post(0, 0, 13.58F, 13.78F, 1.12F, Stone::k_marble_shade);
  parts.post(0, 0, 13.78F, 14.02F, 1.27F, Stone::k_marble);
  desc.add_box({0, 14.14F, 0}, {1.31F, 0.12F, 1.31F}, Stone::k_limestone);
  parts.post(0, 0, 14.26F, 14.84F, 0.72F, Stone::k_marble);
  BuildingPartMaterial const bronze(desc, k_building_material_metal);
  constexpr QVector3D patina{0.20F, 0.32F, 0.27F};
  for (float side : {-1.F, 1.F}) {
    parts.post(side * 0.19F, side * 0.10F, 14.84F, 15.55F, 0.125F, patina);
  }
  desc.add_tapered_box(
      {0, 15.76F, 0}, {0.43F, 0.43F, 0.31F}, {.top_x = 0.71F, .top_z = 0.69F}, patina);
  desc.add_box({0, 16.30F, 0}, {0.39F, 0.25F, 0.24F}, Stone::k_bronze);
  parts.post(0, 0, 16.52F, 16.96F, 0.185F, patina);
  parts.post(0, 0, 16.84F, 16.93F, 0.22F, Stone::k_gold);
  parts.cylinder({-0.31F, 16.39F, 0.18F}, {0.35F, 15.74F, 0.29F}, 0.14F, patina);
  if (!damaged) {
    parts.cylinder({0.33F, 16.40F, 0}, {0.79F, 16.49F, 0.43F}, 0.12F, patina);
    parts.post(0.79F, 0.43F, 14.86F, 17.18F, 0.05F, Stone::k_gold);
  }
}
} // namespace

auto build_trajan_column_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("roman_trajan_column_0");
  desc.set_material(k_building_material_stone);
  LotParts parts(desc);
  pedestal(parts);
  if (state == BuildingState::Destroyed) {
    parts.post(0, 0, 3.39F, 4.12F, 0.97F, Stone::k_marble_shade);
    parts.cylinder({-0.57F, 4.27F, 0}, {0.54F, 4.62F, 0}, 0.63F, Stone::k_limestone);
  } else {
    bool const damaged = state == BuildingState::Damaged;
    parts.post(0, 0, 3.39F, 13.58F, 0.97F, Stone::k_marble);
    relief(parts, damaged);
    crown(parts, damaged);
  }
  constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
  desc.scale_uniformly(1.0F / scale.horizontal);
  return desc;
}
} // namespace Render::GL
