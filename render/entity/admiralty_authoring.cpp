#include <QVector3D>

#include <cmath>
#include <numbers>

#include "game/units/building_body.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/classical_column.h"
#include "render/entity/lot_parts.h"
#include "render/entity/nations/carthage/building_palette.h"

namespace Render::GL {
namespace {

namespace Punic = Carthage::BuildingPalette;

constexpr float k_center = -0.50F;
constexpr float k_quay = 0.84F;
constexpr float k_deck = 6.24F;
constexpr QVector3D k_opening{0.12F, 0.11F, 0.10F};
constexpr QVector3D k_gilt{0.93F, 0.68F, 0.24F};

// The excavated island building was an elongated hexagon. Turn two wedges
// onto their sides to form its ends, keeping the long walls parallel to X.
void add_hexagon(BuildingArchetypeDesc& desc,
                 float base,
                 float height,
                 float half_length,
                 float half_depth,
                 const QVector3D& color) {
  const float y = base + height * 0.5F;
  const float end = half_depth * 0.25F;
  const float middle = half_length - 2.F * end;
  desc.add_box({k_center, y, 0.F}, {middle, height * 0.5F, half_depth}, color);
  for (const float side : {-1.F, 1.F}) {
    desc.add_tapered_box({k_center + side * (middle + end), y, 0.F},
                         {height * 0.5F, end, half_depth},
                         BuildingTaper{.top_z = 0.F},
                         color,
                         BuildingStateMask::All,
                         {0.F, 0.F, -90.F * side});
  }
}

void add_quay(LotParts& parts) {
  BuildingPartLabel const label(parts.desc(), "admiralty stair");
  parts.box(-4.58F, 3.58F, 0.F, 0.14F, -3.02F, 3.02F, Punic::k_sandstone_shade);
  parts.box(-3.30F, 3.46F, 0.14F, 0.70F, -2.94F, 2.94F, Punic::k_sandstone);
  parts.box(-3.30F, 3.52F, 0.70F, k_quay, -2.99F, 2.99F, Punic::k_plaster);
  for (int step = 0; step < 6; ++step) {
    const float i = static_cast<float>(step);
    const float x = -4.56F + 0.21F * i;
    parts.box(x, x + 0.21F, 0.14F, 0.24F + i * 0.10F, -1.32F, 1.32F, Punic::k_plaster);
  }
  for (const float z : {-2.10F, 2.10F}) {
    parts.desc().add_box({-3.88F, 0.49F, z}, {0.58F, 0.35F, 0.78F}, Punic::k_sandstone);
  }
}

// Bronze rams and painted eyes face the channel on either side of the steps.
void add_prow(BuildingArchetypeDesc& desc, float z) {
  BuildingPartLabel const label(desc, "galley prow");
  {
    BuildingPartMaterial const timber(desc, k_building_material_wood);
    desc.add_tapered_box({-3.69F, 1.21F, z},
                         {0.48F, 0.37F, 0.36F},
                         BuildingTaper{.bottom_x = 0.72F, .bottom_z = 0.54F},
                         Punic::k_wood);
    desc.add_box({-3.69F, 1.63F, z}, {0.52F, 0.05F, 0.39F}, Punic::k_oxblood);
  }
  BuildingPartMaterial const metal(desc, k_building_material_metal);
  desc.add_tapered_box({-4.24F, 1.04F, z},
                       {0.14F, 0.34F, 0.22F},
                       BuildingTaper{.top_x = 0.40F, .top_z = 0.48F},
                       Punic::k_bronze,
                       BuildingStateMask::All,
                       {0.F, 0.F, 90.F});
  // The cutwater sweeps up and curls back over the eye of the ship.
  desc.add_extrusion({{-4.03F, 1.43F},
                      {-4.24F, 1.36F},
                      {-4.43F, 1.74F},
                      {-4.48F, 2.12F},
                      {-4.37F, 2.38F},
                      {-4.09F, 2.47F},
                      {-4.03F, 2.26F},
                      {-4.23F, 2.15F},
                      {-4.20F, 1.89F}},
                     {.axis = 2, .from = z - 0.10F, .to = z + 0.10F},
                     Punic::k_bronze);
  desc.add_cylinder(
      {-4.07F, 2.35F, z - 0.15F}, {-4.07F, 2.35F, z + 0.15F}, 0.17F, k_gilt);
  for (const float side : {-1.F, 1.F}) {
    desc.add_cylinder({-3.94F, 1.36F, z + side * 0.26F},
                      {-3.94F, 1.36F, z + side * 0.36F},
                      0.14F,
                      Punic::k_plaster);
    desc.add_cylinder({-3.98F, 1.36F, z + side * 0.35F},
                      {-3.98F, 1.36F, z + side * 0.38F},
                      0.07F,
                      k_opening);
  }
}

void add_portico(BuildingArchetypeDesc& desc) {
  BuildingPartLabel const label(desc, "harbour offices");
  add_hexagon(desc, k_quay, 2.22F, 2.49F, 1.68F, Punic::k_plaster_shade);
  for (const float side : {-1.F, 1.F}) {
    for (const float x : {-1.58F, -0.50F, 0.58F}) {
      desc.add_box({x, 1.74F, side * 1.70F}, {0.32F, 0.90F, 0.04F}, k_opening);
    }
    const float z = side * 2.48F;
    for (const float offset : {-2.25F, -0.75F, 0.75F, 2.25F}) {
      const float x = k_center + offset;
      desc.add_box({x, 0.94F, z}, {0.24F, 0.10F, 0.24F}, Punic::k_sandstone);
      desc.add_axial_mesh(
          Column::shaft, {x, 1.04F, z}, {x, 2.80F, z}, 0.15F, Punic::k_plaster);
      desc.add_box({x, 2.93F, z}, {0.26F, 0.13F, 0.20F}, Punic::k_sandstone);
      for (const float scroll : {-0.20F, 0.20F}) {
        desc.add_cylinder({x + scroll, 2.94F, z},
                          {x + scroll, 2.94F, z + side * 0.25F},
                          0.13F,
                          Punic::k_plaster);
      }
    }
    desc.add_cylinder({-3.15F, k_quay, side * 1.09F},
                      {-3.15F, 2.83F, side * 1.09F},
                      0.14F,
                      Punic::k_sandstone);
    desc.add_box({-3.05F, 1.80F, side * 0.36F}, {0.06F, 0.96F, 0.34F}, Punic::k_wood);
    desc.add_cylinder(
        {-3.10F, 1.78F, side * 0.15F}, {-3.19F, 1.78F, side * 0.15F}, 0.10F, k_gilt);
    // Break the terrace wall into a low rail with flared stone piers
    // directly above the capitals of the harbour offices.
    desc.add_box(
        {k_center, 3.82F, side * 2.78F}, {2.28F, 0.18F, 0.10F}, Punic::k_sandstone);
    desc.add_box({k_center, 4.05F, side * 2.78F}, {2.35F, 0.05F, 0.14F}, Punic::k_teal);
    for (const float offset : {-2.25F, -0.75F, 0.75F, 2.25F}) {
      desc.add_tapered_box({k_center + offset, 3.94F, side * 2.78F},
                           {0.22F, 0.30F, 0.21F},
                           {.top_x = 0.72F, .top_z = 0.72F},
                           Punic::k_plaster);
    }
  }
  desc.add_box({-2.55F, 1.95F, 0.F}, {0.47F, 1.11F, 1.F}, Punic::k_plaster);
  desc.add_box({-3.13F, 2.94F, 0.F}, {0.24F, 0.11F, 1.27F}, Punic::k_teal);
  desc.add_cylinder(
      {2.16F, k_quay, 0.F}, {2.16F, 3.06F, 0.F}, 0.16F, Punic::k_sandstone);
  add_hexagon(desc, 3.06F, 0.18F, 3.76F, 2.82F, Punic::k_teal_dark);
  add_hexagon(desc, 3.24F, 0.24F, 3.96F, 2.96F, Punic::k_sandstone);
  add_hexagon(desc, 3.48F, 0.16F, 4.02F, 3.F, Punic::k_plaster);
}

auto on_ring(float i, float y, float radius) -> QVector3D {
  const float angle = i * std::numbers::pi_v<float> / 4.F;
  return {k_center + radius * std::cos(angle), y, radius * std::sin(angle)};
}

// Eight sails stretch from a bronze mast collar to the lookout's posts.
// The open bays face the water, with a clear line out over the rail.
void add_lookout_shade(LotParts& parts) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "sailcloth sunshade");
  BuildingPartMaterial const metal(desc, k_building_material_metal);
  parts.post(k_center, 0.F, 8.75F, 9.02F, 0.38F, Punic::k_bronze);
  parts.post(k_center, 0.F, 9.02F, 9.11F, 0.27F, k_gilt);
  for (int i = 0; i < 8; ++i) {
    const float bay = static_cast<float>(i);
    const auto peak = on_ring(bay + 0.5F, 8.92F, 0.34F);
    const auto eave = on_ring(bay + 0.5F, 8.05F, 2.30F);
    parts.cylinder(peak, eave, 0.070F, k_gilt);
    parts.cylinder(on_ring(bay + 0.5F, 7.96F, 1.88F),
                   on_ring(bay + 0.5F, 8.23F, 1.88F),
                   0.18F,
                   Punic::k_bronze);
    BuildingPartMaterial const cloth(desc, k_building_material_cloth);
    desc.add_cloth({.back_from = peak,
                    .back_to = on_ring(bay - 0.5F, 8.92F, 0.34F),
                    .front_from = eave,
                    .front_to = on_ring(bay - 0.5F, 8.05F, 2.30F),
                    .sag = 0.072F,
                    .droop = 0.13F,
                    .fall = 0.22F,
                    .ripple = 0.024F,
                    .folds = 2,
                    .seed = i,
                    .dyed = true},
                   i % 2 == 0 ? Punic::k_teal : Punic::k_teal_dark);
  }
}

void add_watch(LotParts& parts, bool intact) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "admiral's lookout");
  parts.post(k_center, 0.F, 3.64F, 3.90F, 1.87F, Punic::k_sandstone_shade);
  parts.post(k_center, 0.F, 3.90F, 5.80F, 1.67F, Punic::k_plaster);
  parts.post(k_center, 0.F, 5.80F, 5.99F, 1.92F, Punic::k_teal_dark);
  parts.post(k_center, 0.F, 5.99F, k_deck, 2.24F, Punic::k_sandstone);
  for (int i = 0; i < 8; ++i) {
    const float bay = static_cast<float>(i);
    const QVector3D angle{0.F, -45.F * bay, 0.F};
    desc.add_rotated_box(
        on_ring(bay, 4.96F, 1.66F), {0.08F, 0.47F, 0.24F}, angle, k_opening);
    desc.add_rotated_box(
        on_ring(bay, 4.42F, 1.74F), {0.17F, 0.07F, 0.33F}, angle, Punic::k_sandstone);
    // Corbels project from the drum to carry the outer gallery.
    const float post = bay + 0.5F;
    desc.add_tapered_box(on_ring(post, 5.75F, 1.80F),
                         {0.34F, 0.24F, 0.16F},
                         {.bottom_x = 0.64F},
                         Punic::k_sandstone,
                         BuildingStateMask::All,
                         {0.F, -45.F * post, 0.F});
    if (!intact && i > 4) {
      continue;
    }
    // Centre an opening over the entrance for the trumpet.
    parts.cylinder(on_ring(post, k_deck, 1.88F),
                   on_ring(post, 7.96F, 1.88F),
                   0.13F,
                   Punic::k_plaster);
    if (intact || i < 4) {
      parts.cylinder(on_ring(post, 6.72F, 1.88F),
                     on_ring(post + 1.F, 6.72F, 1.88F),
                     0.06F,
                     Punic::k_wood);
    }
  }
  if (intact) {
    add_lookout_shade(parts);
  }
}

void add_signals(LotParts& parts) {
  auto& desc = parts.desc();
  // Appian describes a trumpeter relaying orders to the ships below.
  {
    BuildingPartLabel const label(desc, "harbour trumpet");
    BuildingPartMaterial const brass(desc, k_building_material_metal);
    parts.post(-2.F, 0.F, k_deck, 7.04F, 0.095F, Punic::k_bronze);
    parts.cylinder({-1.10F, 6.84F, 0.F}, {-2.46F, 7.18F, 0.F}, 0.07F, k_gilt);
    desc.add_cone({-3.20F, 7.365F, 0.F}, {-2.F, 7.065F, 0.F}, 0.34F, k_gilt);
    parts.cylinder({-3.19F, 7.36F, 0.F}, {-3.22F, 7.37F, 0.F}, 0.28F, k_opening);
  }
  BuildingPartLabel const label(desc, "signal mast");
  {
    BuildingPartMaterial const timber(desc, k_building_material_wood);
    parts.post(k_center, 0.F, 8.72F, 10.44F, 0.095F, Punic::k_wood_dark);
    parts.cylinder(
        {k_center, 10.19F, -1.63F}, {k_center, 10.19F, 1.63F}, 0.085F, Punic::k_wood);
    for (const float side : {-1.F, 1.F}) {
      parts.cylinder({k_center, 10.19F, side * 0.64F},
                     {k_center, 9.08F, side * 0.15F},
                     0.032F,
                     Punic::k_rope);
    }
  }
  BuildingPartMaterial const cloth(desc, k_building_material_cloth);
  for (const float side : {-1.F, 1.F}) {
    desc.add_tapered_box({k_center, 9.51F, side * 1.08F},
                         {0.045F, 0.68F, 0.47F},
                         BuildingTaper{.bottom_z = 0.F},
                         side > 0.F ? Punic::k_oxblood : k_gilt);
  }
}

} // namespace

auto build_admiralty_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("carthage_admiralty_0");
  desc.set_material(k_building_material_stone);
  LotParts parts(desc);
  add_quay(parts);
  if (state == BuildingState::Destroyed) {
    add_hexagon(desc, k_quay, 0.56F, 2.49F, 1.68F, Punic::k_sandstone_shade);
    add_prow(desc, -2.10F);
    for (const float x : {-2.75F, -1.25F, 0.25F, 1.75F}) {
      parts.post(x, 2.48F, k_quay, 1.64F + x * 0.21F, 0.15F, Punic::k_plaster);
    }
    parts.cylinder(
        {-2.65F, 1.F, -2.44F}, {0.56F, 1.F, -2.44F}, 0.16F, Punic::k_plaster);
  } else {
    add_portico(desc);
    add_prow(desc, -2.10F);
    if (state == BuildingState::Normal) {
      add_prow(desc, 2.10F);
      add_signals(parts);
    }
    add_watch(parts, state == BuildingState::Normal);
  }
  desc.scale_uniformly(1.F / Game::Units::building_spawn_scale("temple").horizontal);
  return desc;
}

} // namespace Render::GL
