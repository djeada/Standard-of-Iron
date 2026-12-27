#include <QVector3D>

#include "game/units/building_body.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_lot.h"
#include "render/entity/nations/carthage/building_palette.h"

namespace Render::GL {
namespace {

// A conjectural royal residence. The flared cornices, disc and signs of Tanit
// draw on Punic architectural models and stelae. The stair faces the precinct.
namespace Stone = Carthage::BuildingPalette;

constexpr float k_landing = 1.10F;
constexpr QVector3D k_gold{0.95F, 0.69F, 0.23F};
constexpr QVector3D k_shadow{0.13F, 0.095F, 0.10F};

void add_podium(LotParts& parts) {
  BuildingPartLabel const label(parts.desc(), "palace stair");
  parts.box(-7.9F, 7.9F, 0.0F, 0.10F, -2.65F, 2.65F, Stone::k_sandstone_shade);
  parts.box(-7.82F, 7.82F, 0.10F, 0.94F, -2.55F, 0.50F, Stone::k_sandstone);
  parts.box(-7.88F, 7.88F, 0.94F, k_landing, -2.62F, 0.50F, Stone::k_plaster);
  for (int step = 0; step < 9; ++step) {
    const float z = 0.50F + 0.23F * static_cast<float>(step);
    const float rise = 0.10F * static_cast<float>(9 - step);
    parts.box(-1.75F, 1.75F, 0.10F, 0.10F + rise, z, z + 0.23F, Stone::k_plaster);
  }
  for (const float side : {-1.F, 1.F}) {
    const float x = side * 4.75F;
    parts.box(x - 3.F, x + 3.F, 0.10F, 0.94F, 0.50F, 2.34F, Stone::k_sandstone);
    parts.box(x - 3.F, x + 3.F, 0.94F, k_landing, 0.50F, 2.42F, Stone::k_plaster);
    parts.desc().add_box({x, 0.75F, 2.35F}, {2.98F, 0.07F, 0.04F}, Stone::k_teal);
  }
}

// The projecting lip shades a blue glazed frieze below each roof terrace.
void add_cornice(BuildingArchetypeDesc& desc, float x, float y, float half_width) {
  desc.add_box(
      {x, y + 0.11F, -0.22F}, {half_width - 0.14F, 0.11F, 2.06F}, Stone::k_teal_dark);
  desc.add_tapered_box(
      {x, y + 0.34F, -0.22F},
      {half_width, 0.12F, 2.24F},
      BuildingTaper{.bottom_x = 1.F - 0.14F / half_width, .bottom_z = 0.92F},
      Stone::k_sandstone);
  desc.add_box({x, y + 0.53F, -0.22F}, {half_width, 0.07F, 2.24F}, Stone::k_plaster);
}

void add_column(LotParts& parts, float x, float z, float y, float top) {
  parts.desc().add_box({x, y + 0.11F, z}, {0.26F, 0.11F, 0.26F}, Stone::k_sandstone);
  parts.post(x, z, y + 0.22F, top - 0.22F, 0.17F, Stone::k_plaster);
  parts.post(x, z, top - 0.36F, top - 0.22F, 0.19F, Stone::k_teal);
  parts.desc().add_tapered_box({x, top - 0.11F, z},
                               {0.30F, 0.11F, 0.30F},
                               BuildingTaper{.bottom_x = 0.54F, .bottom_z = 0.54F},
                               Stone::k_sandstone);
}

void add_banner(BuildingArchetypeDesc& desc, float x) {
  BuildingPartLabel const label(desc, "Tanit banner");
  {
    BuildingPartMaterial const cloth(desc, k_building_material_cloth);
    desc.add_box({x, 2.76F, 1.94F}, {0.46F, 1.10F, 0.045F}, Stone::k_oxblood);
    desc.add_palette_box({x, 1.80F, 2.F}, {0.45F, 0.12F, 0.025F}, k_lot_team_slot);
  }
  BuildingPartMaterial const brass(desc, k_building_material_metal);
  desc.add_cylinder(
      {x - 0.57F, 3.86F, 1.92F}, {x + 0.57F, 3.86F, 1.92F}, 0.07F, k_gold);
  desc.add_tapered_box(
      {x, 2.59F, 2.F}, {0.32F, 0.34F, 0.035F}, BuildingTaper{.top_x = 0.10F}, k_gold);
  desc.add_box({x, 2.97F, 2.F}, {0.34F, 0.045F, 0.04F}, k_gold);
  desc.add_cylinder({x, 3.22F, 1.97F}, {x, 3.22F, 2.05F}, 0.16F, k_gold);
}

void add_wing(LotParts& parts, float side, bool breached) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "palace gallery");
  const float hall = 4.05F * side;
  const float tower = 6.62F * side;
  desc.add_box({hall, 2.30F, -1.02F}, {1.38F, 1.20F, 1.29F}, Stone::k_plaster_shade);
  for (const float offset : {-0.62F, 0.62F}) {
    desc.add_box({hall + offset, 2.09F, 0.28F}, {0.37F, 0.99F, 0.06F}, k_shadow);
    desc.add_box({hall + offset, 2.62F, -2.33F}, {0.22F, 0.43F, 0.07F}, k_shadow);
  }
  for (const float offset : {-1.08F, 0.F, 1.08F}) {
    add_column(parts, hall + offset, 1.34F, k_landing, 3.50F);
  }
  add_cornice(desc, hall, 3.50F, 1.46F);
  for (const float z : {-2.24F, 1.80F}) {
    desc.add_box({hall, 4.29F, z}, {1.44F, 0.19F, 0.13F}, Stone::k_sandstone);
  }

  BuildingPartLabel const tower_label(desc, "palace watchtower");
  desc.add_box({tower, 2.54F, -0.22F}, {1.19F, 1.44F, 2.14F}, Stone::k_plaster);
  if (breached) {
    desc.add_tapered_box({tower, 4.32F, -1.39F},
                         {1.11F, 0.34F, 0.91F},
                         BuildingTaper{.top_x = 0.72F, .top_z = 0.58F},
                         Stone::k_sandstone_shade);
    return;
  }
  add_banner(desc, tower);
  desc.add_box({tower, 4.08F, -0.22F}, {1.23F, 0.10F, 2.20F}, Stone::k_sandstone);
  desc.add_box({tower, 4.96F, -0.22F}, {1.04F, 0.78F, 2.02F}, Stone::k_plaster);
  for (const float offset : {-0.54F, 0.F, 0.54F}) {
    for (const float z : {-2.26F, 1.82F}) {
      desc.add_box({tower + offset, 5.F, z}, {0.14F, 0.44F, 0.055F}, k_shadow);
    }
    desc.add_box({tower + side * 1.06F, 5.F, 2.F * offset - 0.22F},
                 {0.06F, 0.44F, 0.18F},
                 k_shadow);
  }
  add_cornice(desc, tower, 5.74F, 1.25F);
  for (const float z : {-2.15F, 1.71F}) {
    for (const float offset : {-0.90F, 0.F, 0.90F}) {
      desc.add_tapered_box({tower + offset, 6.58F, z},
                           {0.28F, 0.24F, 0.27F},
                           BuildingTaper{.top_x = 0.54F, .top_z = 0.54F},
                           Stone::k_sandstone);
    }
  }
}

void add_gate(LotParts& parts) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "royal doors");
  parts.box(-2.67F, 2.67F, k_landing, 4.58F, -2.39F, 0.14F, Stone::k_plaster);
  parts.box(-1.37F, 1.37F, k_landing, 4.11F, 0.14F, 0.24F, k_shadow);
  for (const float side : {-1.F, 1.F}) {
    const float x = side * 2.08F;
    desc.add_box({x, 2.90F, -2.40F}, {0.30F, 0.61F, 0.055F}, k_shadow);
    desc.add_tapered_box({x, 2.84F, 0.92F},
                         {0.60F, 1.74F, 0.88F},
                         BuildingTaper{.top_x = 0.76F, .top_z = 0.80F},
                         Stone::k_sandstone);
    {
      BuildingPartMaterial const cedar(desc, k_building_material_wood);
      desc.add_box({side * 0.63F, 2.53F, 0.28F}, {0.61F, 1.43F, 0.06F}, Stone::k_wood);
    }
    BuildingPartMaterial const brass(desc, k_building_material_metal);
    for (const float height : {1.43F, 2.48F, 3.61F}) {
      desc.add_box(
          {side * 0.63F, height, 0.37F}, {0.59F, 0.06F, 0.04F}, Stone::k_bronze);
    }
    desc.add_cylinder(
        {side * 0.25F, 2.48F, 0.40F}, {side * 0.25F, 2.48F, 0.52F}, 0.13F, k_gold);
  }
  parts.box(-1.78F, 1.78F, 4.11F, 4.58F, 0.14F, 1.47F, Stone::k_teal);
  add_cornice(desc, 0.F, 4.58F, 2.77F);
}

void add_audience_hall(LotParts& parts, bool intact) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "audience hall");
  parts.box(-1.94F, 1.94F, 5.18F, 7.66F, -1.38F, 0.44F, Stone::k_teal_dark);
  for (const float z : {-1.98F, 1.37F}) {
    for (const float x : {-2.12F, -0.95F, 0.95F, 2.12F}) {
      add_column(parts, x, z, 5.18F, 7.66F);
    }
    desc.add_box({0.F, 5.38F, z}, {2.36F, 0.20F, 0.13F}, Stone::k_sandstone_shade);
  }
  add_cornice(desc, 0.F, 7.66F, 2.54F);
  if (!intact) {
    return;
  }
  // The disc and spreading wings read from the foot of the hill and from the sea.
  BuildingPartLabel const crest(desc, "winged sun");
  desc.add_box({0.F, 8.44F, -0.22F}, {2.38F, 0.18F, 1.91F}, Stone::k_sandstone);
  BuildingPartMaterial const brass(desc, k_building_material_metal);
  desc.add_cylinder({0.F, 9.16F, -0.38F}, {0.F, 9.16F, -0.06F}, 0.72F, k_gold);
  for (const float side : {-1.F, 1.F}) {
    for (int feather = 0; feather < 4; ++feather) {
      const float i = static_cast<float>(feather);
      const float span = 0.93F - 0.11F * i;
      desc.add_rotated_box({side * (span + 0.44F), 9.30F - 0.20F * i, -0.22F},
                           {span, 0.11F, 0.085F},
                           {0.F, 0.F, side * 17.F},
                           feather % 2 == 0 ? Stone::k_bronze : k_gold);
    }
  }
}

void add_ruin(LotParts& parts) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "fallen court");
  parts.box(-7.72F, 7.72F, k_landing, 1.68F, -2.36F, -1.66F, Stone::k_sandstone_shade);
  for (const float side : {-1.F, 1.F}) {
    const float x = 6.62F * side;
    desc.add_box({x, 1.54F, 0.10F}, {1.08F, 0.44F, 1.76F}, Stone::k_sandstone);
    parts.post(
        side * 3.F, 1.34F, k_landing, 2.F + side * 0.40F, 0.17F, Stone::k_plaster);
    desc.add_rotated_box({side * 4.50F, 1.32F, 0.60F},
                         {0.88F, 0.25F, 0.27F},
                         {0.F, side * 38.F, 0.F},
                         Stone::k_teal_dark);
    desc.add_tapered_box({side * 1.96F, 1.56F, -0.37F},
                         {0.59F, 0.46F, 1.04F},
                         BuildingTaper{.top_x = 0.80F, .top_z = 0.62F},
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
    add_audience_hall(parts, state == BuildingState::Normal);
  }
  desc.scale_uniformly(1.F /
                       Game::Units::building_spawn_scale("marketplace").horizontal);
  return desc;
}

} // namespace Render::GL
