#include "render/entity/nations/carthage/home_authoring.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "game/core/component.h"
#include "game/visuals/town_layout.h"
#include "render/entity/basin.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_facade_depth.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_state.h"
#include "render/entity/garden_herbs.h"
#include "render/entity/home_activity.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/pottery.h"
#include "render/math/math_utils.h"

namespace Render::GL::Carthage {

using namespace home_detail;

namespace {

constexpr std::uint8_t k_home_team_slot = 0;
constexpr std::uint8_t k_home_roof_slot = 1;

using Game::Visuals::Town::Block;
using Game::Visuals::Town::terrace_traits;
using Game::Visuals::Town::TerraceTraits;
namespace TerraceLot = Game::Visuals::Town::TerraceLot;

// What the lot does not say: only how it looks.
struct CarthageHomeTraits {
  bool stepped_parapet{false};
  bool roof_planters{false};
  QVector3D awning{BuildingPalette::k_teal};
};

auto carthage_home_traits(int variant) -> CarthageHomeTraits {
  switch (variant) {
  case 3:
    return {.stepped_parapet = true, .awning = BuildingPalette::k_indigo};
  case 4:
    return {.awning = BuildingPalette::k_saffron};
  case 5:
    return {.roof_planters = true};
  default:
    return {};
  }
}

// A plastered room on the deck, under a lid of stone that reaches out over its walls.
void add_roof_room(BuildingArchetypeDesc& desc,
                   const Block& room,
                   float deck,
                   float lid,
                   const CarthagePalette& c) {
  constexpr float k_eaves = 0.03F;
  float const walls = (room.top - lid) * 0.5F;
  desc.add_box(QVector3D(room.x, deck + walls, room.z),
               QVector3D(room.half_x - k_eaves, walls + 0.005F, room.half_z - k_eaves),
               c.plaster,
               k_building_state_mask_intact);
  desc.add_box(QVector3D(room.x, deck + room.top - (lid * 0.5F), room.z),
               QVector3D(room.half_x, lid * 0.5F, room.half_z),
               c.stone_light,
               k_building_state_mask_intact);
}

// Bars laid across the light well, so that nobody steps into it.
void add_well_lattice(BuildingArchetypeDesc& desc, float deck, const QVector3D& wood) {
  BuildingPartLabel const label(desc, "light_well_lattice");
  BuildingPartMaterial const timber(desc, k_building_material_wood);
  constexpr auto well = TerraceLot::k_light_well;
  constexpr int k_bars = 7;
  constexpr float k_half = 0.011F;
  float const top = deck + well.top - k_half;
  for (int bar = 0; bar < k_bars; ++bar) {
    float const share = (static_cast<float>(bar) + 0.5F) / k_bars;
    desc.add_box(
        QVector3D(well.x + (well.half_x * ((2.0F * share) - 1.0F)), top, well.z),
        QVector3D(k_half, k_half, well.half_z + 0.02F),
        wood,
        k_building_state_mask_intact);
  }
  for (float const side : {-0.5F, 0.5F}) {
    desc.add_box(
        QVector3D(well.x, top - (1.6F * k_half), well.z + (side * well.half_z)),
        QVector3D(well.half_x + 0.02F, 0.8F * k_half, 1.4F * k_half),
        wood * 0.9F,
        k_building_state_mask_intact);
  }
}

auto build_home_desc_impl(BuildingState state, int variant) -> BuildingArchetypeDesc {
  CarthagePalette const c = make_palette(QVector3D(1.0F, 1.0F, 1.0F));
  CarthageHomeTraits const looks = carthage_home_traits(variant);
  TerraceTraits const lot = terrace_traits(variant);
  using Feature = TerraceTraits::Feature;
  float const wall_height = lot.wall_height;
  float height_multiplier = 1.0F;

  if (state == BuildingState::Damaged) {
    height_multiplier = 0.7F;
  } else if (state == BuildingState::Destroyed) {
    height_multiplier = 0.4F;
  }

  BuildingArchetypeDesc desc(variant == 0
                                 ? "carthage_home"
                                 : "carthage_home_variant_" + std::to_string(variant));

  constexpr float k_front_wall_face = TerraceLot::k_walls;

  desc.add_box(
      QVector3D(0.0F, 0.06F, 0.0F), QVector3D(1.14F, 0.06F, 1.14F), c.stone_dark);
  desc.add_box(
      QVector3D(0.0F, 0.14F, 0.0F), QVector3D(1.06F, 0.02F, 1.06F), c.stone_base);
  desc.add_box(
      QVector3D(0.0F, 0.18F, 0.0F), QVector3D(1.00F, 0.02F, 1.00F), c.stone_light);

  float const wall_cy = wall_height * 0.5F * height_multiplier + 0.20F;
  float const wall_hy = wall_height * 0.5F * height_multiplier;
  desc.set_material(k_building_material_limewash);
  desc.add_box(
      QVector3D(0.0F, wall_cy, -0.92F), QVector3D(0.88F, wall_hy, 0.10F), c.plaster);
  desc.add_box(
      QVector3D(0.0F, wall_cy, 0.92F), QVector3D(0.88F, wall_hy, 0.10F), c.plaster);
  desc.add_box(
      QVector3D(-0.92F, wall_cy, 0.0F), QVector3D(0.10F, wall_hy, 0.82F), c.plaster);
  desc.add_box(
      QVector3D(0.92F, wall_cy, 0.0F), QVector3D(0.10F, wall_hy, 0.82F), c.plaster);
  desc.set_material(0);

  for (const float side : {-1.0F, 1.0F}) {
    desc.add_box(QVector3D(0.0F, 0.28F, side * 0.92F),
                 QVector3D(0.90F, 0.06F, 0.12F),
                 c.stone_base,
                 k_building_state_mask_intact);
    desc.add_box(QVector3D(side * 0.92F, 0.28F, 0.0F),
                 QVector3D(0.12F, 0.06F, 0.86F),
                 c.stone_base,
                 k_building_state_mask_intact);
  }

  const float stringcourse_y = 0.20F + wall_height * height_multiplier - 0.12F;
  for (const float side : {-1.0F, 1.0F}) {
    desc.add_box(QVector3D(0.0F, stringcourse_y, side * k_front_wall_face),
                 QVector3D(0.90F, 0.036F, BuildingDepth::k_inlay),
                 BuildingPalette::k_teal,
                 k_building_state_mask_intact);
    desc.add_box(QVector3D(side * k_front_wall_face, stringcourse_y, 0.0F),
                 QVector3D(BuildingDepth::k_inlay, 0.036F, 0.90F),
                 BuildingPalette::k_teal,
                 k_building_state_mask_intact);
  }

  float const post_hy = wall_height * 0.5F * height_multiplier;
  float const post_cy = post_hy + 0.20F;
  for (float const px : {-0.96F, 0.96F}) {
    for (float const pz : {-0.96F, 0.96F}) {
      desc.add_box(QVector3D(px, post_cy, pz),
                   QVector3D(0.08F, post_hy + 0.04F, 0.08F),
                   c.stone_light,
                   k_building_state_mask_intact);

      desc.add_box(QVector3D(px, post_cy + post_hy + 0.06F, pz),
                   QVector3D(0.10F, 0.03F, 0.10F),
                   c.stone_dark,
                   k_building_state_mask_intact);
    }
  }

  float const deck = wall_height * height_multiplier + TerraceLot::k_deck_line;
  float const roof_y = deck - 0.05F;
  if (lot.feature == Feature::LightWell) {
    BuildingPartLabel const label(desc, "light_well_roof");
    constexpr auto well = TerraceLot::k_light_well;
    constexpr float k_well_x0 = well.x - well.half_x;
    constexpr float k_well_x1 = well.x + well.half_x;
    constexpr float k_well_z0 = well.z - well.half_z;
    constexpr float k_well_z1 = well.z + well.half_z;
    desc.add_palette_box(QVector3D(0.0F, roof_y, (-1.02F + k_well_z0) * 0.5F),
                         QVector3D(1.02F, 0.05F, (k_well_z0 + 1.02F) * 0.5F),
                         k_home_roof_slot,
                         k_building_state_mask_intact);
    desc.add_palette_box(QVector3D(0.0F, roof_y + 0.0004F, (k_well_z1 + 1.02F) * 0.5F),
                         QVector3D(1.02F, 0.05F, (1.02F - k_well_z1) * 0.5F),
                         k_home_roof_slot,
                         k_building_state_mask_intact);
    float const mid_z = (k_well_z0 + k_well_z1) * 0.5F;
    float const half_z = (k_well_z1 - k_well_z0) * 0.5F;
    desc.add_palette_box(
        QVector3D((-1.02F + k_well_x0) * 0.5F, roof_y + 0.0008F, mid_z),
        QVector3D((k_well_x0 + 1.02F) * 0.5F, 0.05F, half_z),
        k_home_roof_slot,
        k_building_state_mask_intact);
    desc.add_palette_box(QVector3D((k_well_x1 + 1.02F) * 0.5F, roof_y + 0.0012F, mid_z),
                         QVector3D((1.02F - k_well_x1) * 0.5F, 0.05F, half_z),
                         k_home_roof_slot,
                         k_building_state_mask_intact);
    float const lip_y = roof_y + 0.0695F;
    float const mid_x = (k_well_x0 + k_well_x1) * 0.5F;
    float const half_x = (k_well_x1 - k_well_x0) * 0.5F;
    for (float const side : {-1.0F, 1.0F}) {
      desc.add_box(QVector3D(mid_x, lip_y, mid_z + side * (half_z + 0.026F)),
                   QVector3D(half_x + 0.052F, 0.018F, 0.026F),
                   c.stone_light,
                   k_building_state_mask_intact);
      desc.add_box(QVector3D(mid_x + side * (half_x + 0.026F), lip_y - 0.001F, mid_z),
                   QVector3D(0.025F, 0.017F, half_z - 0.001F),
                   c.stone_light,
                   k_building_state_mask_intact);
    }
    desc.add_box(QVector3D(mid_x, 0.235F, mid_z),
                 QVector3D(half_x, 0.02F, half_z),
                 QVector3D(0.36F, 0.29F, 0.20F),
                 k_building_state_mask_intact);
    add_well_lattice(desc, deck, c.wood);
    {
      BuildingPartLabel const pot_label(desc, "roof_cypress_pot");
      QVector3D const pot(0.62F, roof_y + 0.05F, 0.62F);
      add_pottery(desc,
                  VesselForm::Planter,
                  pot,
                  pot + QVector3D(0, .152F, 0),
                  .115F,
                  {.68F, .40F, .25F},
                  {.30F, .22F, .14F},
                  k_building_state_mask_intact);
    }
  } else {
    desc.add_palette_box(QVector3D(0.0F, roof_y, 0.0F),
                         QVector3D(1.02F, 0.05F, 1.02F),
                         k_home_roof_slot,
                         k_building_state_mask_intact);
  }

  const float parapet_y = roof_y + 0.13F;
  for (const float side : {-1.0F, 1.0F}) {
    desc.add_box(QVector3D(0.0F, parapet_y, side * 0.96F),
                 QVector3D(1.00F, 0.10F, 0.055F),
                 c.plaster,
                 k_building_state_mask_intact);
    desc.add_box(QVector3D(side * 0.96F, parapet_y, 0.0F),
                 QVector3D(0.055F, 0.10F, 0.90F),
                 c.plaster,
                 k_building_state_mask_intact);
    desc.add_box(QVector3D(0.0F, parapet_y + 0.11F, side * 0.96F),
                 QVector3D(1.02F, 0.016F, 0.065F),
                 c.stone_light,
                 k_building_state_mask_intact);

    desc.add_box(QVector3D(side * 0.96F, parapet_y + 0.11F, 0.0F),
                 QVector3D(0.065F, 0.016F, 0.895F),
                 c.stone_light,
                 k_building_state_mask_intact);
  }

  {
    BuildingPartLabel const label(desc, "front_door");
    add_facade_box(desc,
                   FacadeBox{.normal = FacadeNormal::PlusZ,
                             .surface = k_front_wall_face,
                             .layer = BuildingDepth::k_inlay,
                             .thickness = 0.10F,
                             .center = QVector3D(0.0F, 0.44F, 0.0F),
                             .half_size = QVector3D(0.32F, 0.44F, 0.0F)},
                   c.wood_dark);
  }
  {
    BuildingPartLabel const label(desc, "front_door_lintel");
    add_facade_box(desc,
                   FacadeBox{.normal = FacadeNormal::PlusZ,
                             .surface = k_front_wall_face,
                             .layer = BuildingDepth::k_trim,
                             .thickness = 0.10F,
                             .center = QVector3D(0.0F, 0.92F, 0.0F),
                             .half_size = QVector3D(0.36F, 0.05F, 0.0F)},
                   c.stone_light,
                   BuildingStateMask::All);
  }

  for (const float side : {-1.0F, 1.0F}) {
    BuildingPartLabel const label(desc, "front_door_jamb");
    add_facade_box(desc,
                   FacadeBox{.normal = FacadeNormal::PlusZ,
                             .surface = k_front_wall_face,
                             .layer = BuildingDepth::k_trim,
                             .thickness = 0.09F,
                             .center = QVector3D(side * 0.34F, 0.535F, 0.0F),
                             .half_size = QVector3D(0.04F, 0.335F, 0.0F)},
                   c.stone_light,
                   k_building_state_mask_intact);
  }

  {
    // The back of the house looks onto the lane through two painted lights.
    BuildingPartLabel const label(desc, "rear_lights");
    constexpr float k_half_w = 0.12F;
    constexpr float k_half_h = 0.15F;
    constexpr float k_frame = 0.03F;
    constexpr QVector3D k_dark{0.105F, 0.090F, 0.080F};
    const float mid_y = 0.20F + (wall_height * 0.52F);
    const auto piece = [&](float x,
                           float y,
                           float half_x,
                           float half_y,
                           float layer,
                           const QVector3D& color) {
      add_facade_box(desc,
                     FacadeBox{.normal = FacadeNormal::MinusZ,
                               .surface = -k_front_wall_face,
                               .layer = layer,
                               .thickness = 0.06F,
                               .center = QVector3D(x, y, 0.0F),
                               .half_size = QVector3D(half_x, half_y, 0.0F)},
                     color,
                     BuildingStateMask::Normal);
    };
    for (const float x : {-0.46F, 0.46F}) {
      piece(x, mid_y, k_half_w, k_half_h, BuildingDepth::k_inlay, k_dark);
      piece(x, mid_y, 0.012F, k_half_h, BuildingDepth::k_panel, c.wood_dark);
      piece(x, mid_y, k_half_w, 0.012F, BuildingDepth::k_panel, c.wood_dark);
      for (const float side : {-1.0F, 1.0F}) {
        piece(x,
              mid_y + (side * (k_half_h + (k_frame * 0.5F))),
              k_half_w + k_frame,
              k_frame * 0.5F,
              BuildingDepth::k_trim,
              BuildingPalette::k_teal);
        piece(x + (side * (k_half_w + (k_frame * 0.5F))),
              mid_y,
              k_frame * 0.5F,
              k_half_h,
              BuildingDepth::k_trim - 0.006F,
              BuildingPalette::k_teal);
      }
    }
  }

  desc.add_box(
      QVector3D(0.0F, 0.10F, 1.06F), QVector3D(0.40F, 0.04F, 0.14F), c.stone_light);
  desc.add_box(
      QVector3D(0.0F, 0.16F, 1.02F), QVector3D(0.36F, 0.02F, 0.10F), c.stone_base);

  for (float const xw : {-1.025F, 1.025F}) {
    desc.add_box(QVector3D(xw, 0.58F, -0.32F),
                 QVector3D(0.015F, 0.22F, 0.06F),
                 c.wood_dark,
                 k_building_state_mask_intact);
    desc.add_box(QVector3D(xw, 0.58F, 0.32F),
                 QVector3D(0.015F, 0.22F, 0.06F),
                 c.wood_dark,
                 k_building_state_mask_intact);

    desc.add_box(QVector3D(xw, 0.82F, -0.32F),
                 QVector3D(0.02F, 0.03F, 0.09F),
                 c.stone_light,
                 k_building_state_mask_intact);
    desc.add_box(QVector3D(xw, 0.82F, 0.32F),
                 QVector3D(0.02F, 0.03F, 0.09F),
                 c.stone_light,
                 k_building_state_mask_intact);
  }

  desc.add_box(QVector3D(0.0F, 0.21F, 0.0F),
               QVector3D(0.62F, 0.005F, 0.62F),
               c.stone_dark,
               k_building_state_mask_intact);
  desc.add_cylinder(QVector3D(0.0F, 0.22F, 0.0F),
                    QVector3D(0.0F, 0.38F, 0.0F),
                    0.18F,
                    c.stone_light,
                    k_building_state_mask_intact);
  desc.add_box(QVector3D(0.0F, 0.39F, 0.0F),
               QVector3D(0.22F, 0.02F, 0.22F),
               c.stone_base,
               k_building_state_mask_intact);

  desc.add_cylinder(QVector3D(0.0F, 0.24F, 0.0F),
                    QVector3D(0.0F, 0.25F, 0.0F),
                    0.14F,
                    QVector3D(0.25F, 0.42F, 0.55F),
                    k_building_state_mask_intact);

  constexpr auto stair_head = TerraceLot::k_stair_head;
  add_roof_room(desc, stair_head, deck, 0.05F, c);
  desc.add_box(QVector3D(stair_head.x, roof_y + 0.19F, -0.214F),
               QVector3D(0.075F, 0.14F, 0.008F),
               c.wood_dark,
               k_building_state_mask_intact);
  // Keep the frame within the cloth, even on a half-terrace or a light well.
  Block const shade = lot.shade();
  {
    BuildingPartLabel const label(desc, "terrace_posts");
    BuildingPartMaterial const timber(desc, k_building_material_wood);
    for (const float out : {-0.35F, 0.35F}) {
      for (const float side : {-1.0F, 1.0F}) {
        float const x = shade.x + out;
        float const post_z = shade.z + side * (shade.half_z - 0.036F);
        desc.add_cylinder(QVector3D(x, deck, post_z),
                          QVector3D(x, deck + 0.43F, post_z),
                          0.025F,
                          c.wood,
                          BuildingStateMask::Normal);
      }
    }
  }
  if (looks.stepped_parapet) {
    BuildingPartLabel const label(desc, "stepped_parapet");
    float const cap_top = deck + TerraceLot::k_parapet;
    for (int i = 0; i < 7; ++i) {
      float const along = -0.84F + 0.28F * static_cast<float>(i);
      float const tall = (i % 2 == 0) ? 0.070F : 0.045F;
      for (float const side : {-1.0F, 1.0F}) {
        desc.add_box(QVector3D(along, cap_top + 0.001F + tall, side * 0.96F),
                     QVector3D(0.062F, tall, 0.048F),
                     weathered(c.plaster, i * 2 + (side < 0.0F ? 0 : 1)),
                     k_building_state_mask_intact);
        if (std::abs(along) < 0.80F) {
          desc.add_box(QVector3D(side * 0.96F, cap_top + 0.0015F + tall, along),
                       QVector3D(0.047F, tall - 0.0005F, 0.061F),
                       weathered(c.plaster, i * 2 + 31 + (side < 0.0F ? 0 : 1)),
                       k_building_state_mask_intact);
        }
      }
    }
  }
  if (lot.feature == Feature::Cistern) {
    BuildingPartLabel const label(desc, "roof_cistern");
    constexpr auto cistern = TerraceLot::k_cistern;
    QVector3D const base(cistern.x, deck, cistern.z);
    QVector3D const brim(cistern.x, deck + cistern.top, cistern.z);
    BuildingPartMaterial const stone(desc, k_building_material_stone);
    desc.add_axial_mesh(Basin::curb,
                        base,
                        brim,
                        cistern.half_x,
                        c.stone_light,
                        k_building_state_mask_intact);
    Basin::fill(desc,
                brim - QVector3D(0.0F, cistern.top * 0.26F, 0.0F),
                cistern.half_x,
                BuildingPalette::k_teal_dark);
  }
  if (looks.roof_planters) {
    BuildingPartLabel const label(desc, "roof_planters");
    for (int pot = 0; pot < 4; ++pot) {
      QVector3D const base(
          -0.75F + 0.5F * static_cast<float>(pot), roof_y + 0.05F, 0.78F);
      add_pottery(desc,
                  VesselForm::Planter,
                  base,
                  base + QVector3D(0, .11F, 0),
                  .065F,
                  {.66F, .42F, .27F},
                  {.30F, .22F, .14F},
                  k_building_state_mask_intact);
      BuildingPartMaterial const plant(desc, k_building_material_plant);
      desc.add_axial_mesh(
          garden_herbs,
          base + QVector3D(0.0F, 0.088F, 0.0F),
          base + QVector3D(0.0F, 0.26F + 0.04F * static_cast<float>(pot % 2), 0.0F),
          0.085F,
          QVector3D(0.26F + 0.03F * static_cast<float>(pot % 3), 0.43F, 0.18F),
          k_building_state_mask_intact);
    }
  }
  if (lot.feature == Feature::UpperRoom) {
    BuildingPartLabel const label(desc, "terrace_upper_room");
    constexpr auto room = TerraceLot::k_upper_room;
    add_roof_room(desc, room, deck, 0.07F, c);
    desc.add_box(QVector3D(room.x, roof_y + 0.32F, -0.175F),
                 QVector3D(0.12F, 0.21F, 0.012F),
                 c.wood_dark,
                 k_building_state_mask_intact);
  }
  float const shade_top = deck + shade.top;
  if (lot.pergola) {
    BuildingPartLabel const label(desc, "terrace_pergola");
    BuildingPartMaterial const timber(desc, k_building_material_wood);
    for (float const out : {-0.37F, 0.37F}) {
      desc.add_box(QVector3D(shade.x + out, shade_top - 0.065F, shade.z),
                   QVector3D(0.030F, 0.027F, shade.half_z),
                   c.wood_dark,
                   BuildingStateMask::Normal);
    }
    for (int slat = 0; slat < 10; ++slat) {
      desc.add_box(QVector3D(shade.x, shade_top - 0.020F, -0.49F + slat * 0.09F),
                   QVector3D(shade.half_x, 0.020F, 0.025F),
                   c.wood,
                   BuildingStateMask::Normal);
    }
  } else {
    BuildingPartLabel const label(desc, "terrace_awning");
    const BuildingPartMaterial cloth(desc, k_building_material_cloth);
    float const front = shade.z + shade.half_z - 0.01F;
    float const half_strip = shade.half_x / 5.0F;
    for (int i = -2; i <= 2; ++i) {
      const float x = shade.x + static_cast<float>(i) * 2.0F * half_strip;
      const auto tint = i % 2 == 0 ? looks.awning : BuildingPalette::k_sandstone_light;
      desc.add_box({x, shade_top - 0.017F, shade.z},
                   {half_strip, 0.017F, shade.half_z},
                   tint,
                   BuildingStateMask::Normal);
      desc.add_box({x, shade_top - 0.068F, front},
                   {half_strip, 0.037F, 0.013F},
                   tint,
                   BuildingStateMask::Normal);
    }
    desc.add_box({shade.x, shade_top - 0.105F, front},
                 {shade.half_x + 0.004F, 0.012F, 0.017F},
                 BuildingPalette::k_saffron,
                 BuildingStateMask::Normal);
  }

  desc.add_box(QVector3D(0.0F, 0.52F, -0.94F),
               QVector3D(0.22F, 0.28F, 0.02F),
               c.stone_dark,
               k_building_state_mask_intact);
  desc.add_box(QVector3D(0.0F, 0.82F, -0.94F),
               QVector3D(0.26F, 0.04F, 0.03F),
               c.stone_light,
               k_building_state_mask_intact);

  {

    BuildingPartLabel const label(desc, "front_door_team_panel");
    add_facade_palette_box(desc,
                           FacadeBox{.normal = FacadeNormal::PlusZ,
                                     .surface = k_front_wall_face,
                                     .layer = BuildingDepth::k_panel,
                                     .thickness = 0.05F,
                                     .center = QVector3D(0.0F, 0.76F, 0.0F),
                                     .half_size = QVector3D(0.30F, 0.10F, 0.0F)},
                           k_home_team_slot,
                           BuildingStateMask::All);
  }

  for (float side : {-1.0F, 1.0F}) {
    desc.add_box({side * 0.147F, 0.417F, 1.035F},
                 {0.135F, 0.229F, 0.009F},
                 c.wood,
                 k_building_state_mask_intact);
    desc.add_box({side * 0.34F, 0.816F, 1.066F},
                 {0.048F, 0.05F, 0.016F},
                 BuildingPalette::k_teal,
                 k_building_state_mask_intact);
  }
  desc.add_box({0, 0.666F, 1.05F},
               {0.304F, 0.014F, 0.012F},
               c.bronze,
               k_building_state_mask_intact);
  add_punic_tanit_relief(desc,
                         QVector3D(1.025F, 0.80F, 0.0F),
                         BuildingFacadePlane::ZY,
                         0.28F,
                         c.bronze,
                         c.stone_dark);
  add_door_fittings(desc, 1.044F, .135F, c.wood_dark, c.bronze);
  // Project rainwater away from the limewash and the entrance steps.
  {
    BuildingPartLabel const label(desc, "terrace_spouts");
    BuildingPartMaterial const clay(desc, k_building_material_ceramic);
    for (float x : {-.78F, .78F}) {
      QVector3D const mouth(x, deck - .025F, 1.125F);
      desc.add_cylinder({x, deck + .012F, .94F},
                        mouth,
                        .044F,
                        c.tile_red,
                        k_building_state_mask_intact);
      desc.add_cylinder(mouth - QVector3D(0, -.002F, .012F),
                        mouth + QVector3D(0, -.001F, .005F),
                        .049F,
                        BuildingPalette::k_tile_dark,
                        k_building_state_mask_intact);
      desc.add_cylinder(mouth,
                        mouth + QVector3D(0, -.002F, .008F),
                        .033F,
                        c.wood_dark * .31F,
                        k_building_state_mask_intact);
    }
  }
  add_home_yard(desc,
                HomeYardStyle{.plinth_half = 1.14F,
                              .wall_half = 1.04F,
                              .door_half_width = 0.40F,
                              .vent = QVector3D(0.48F, roof_y + 0.58F, -0.46F),
                              .chimney_base_y = roof_y + 0.42F,
                              .clay_oven_chimney = true,
                              .stone = c.stone_base,
                              .clay = BuildingPalette::k_tile_red,
                              .clay_dark = BuildingPalette::k_tile_dark,
                              .chimney = c.stone_light,
                              .seed = 7 + variant * 19,
                              .wall_foot_y = 0.20F,
                              .wall_face = 1.04F,
                              .wall_foot_door_gap = 0.36F,
                              .wall_foot = c.stone_dark * 0.95F});

  add_ruin_dressing(desc,
                    RuinDressing{.extent = QVector3D(0.94F, 0.0F, 0.94F),
                                 .stone = c.stone_base,
                                 .stone_dark = c.stone_dark,
                                 .timber = c.stone_dark * 0.5F,
                                 .ground_y = 0.2F,
                                 .scale = 1.0F,
                                 .seed = 137});

  {
    const Motif::Setter set(desc, state);
    Motif::add_plinth(
        desc, -1.04F, 1.04F, -1.04F, 1.04F, 0.10F, 0.13F, Motif::Carthage::k_basalt);
    Motif::add_punic_incense_stand(
        desc, set.at(variant % 2 == 0 ? 0.86F : -0.64F, 1.10F, 0.4F), 1.05F);
  }
  return desc;
}

} // namespace

auto build_home_desc(BuildingState state, int variant) -> BuildingArchetypeDesc {
  return build_home_desc_impl(state, variant);
}

} // namespace Render::GL::Carthage
