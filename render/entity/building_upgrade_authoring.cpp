#include "render/entity/building_upgrade_authoring.h"

#include <QVector2D>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <vector>

#include "game/core/wall_walk_geometry.h"
#include "game/visuals/town_layout.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_outlines.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_lot.h"
#include "render/entity/standard_pole.h"
#include "render/entity/town_dress.h"
#include "render/entity/town_roof.h"
#include "render/frame/entity_appearance.h"

namespace Render::GL::Upgrade {
namespace {

constexpr float k_face = 0.885F;
constexpr float k_crown = 0.10F;
constexpr float k_band = 0.05F;
// The moulding between the old house and its new storey.
constexpr float k_string = 0.50F;

auto style_of(bool punic) -> const Dress::Style& {
  return punic ? Dress::carthage_style() : Dress::roman_style();
}

// A slab on two brackets before the middle of the front, behind a pierced parapet.
void add_balcony(BuildingArchetypeDesc& desc, const Dress::Style& dress) {
  BuildingPartLabel const label(desc, "balcony");
  constexpr float k_half = 0.40F;
  constexpr float k_reach = k_face + 0.25F;
  constexpr float k_top = k_string + 0.09F;
  constexpr float k_slab = 0.05F;
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  for (const float x : {-0.27F, 0.27F}) {
    desc.add_extrusion(
        Outline::corbel(k_face - 0.02F, 0.22F, k_top - k_slab - 0.20F, k_top - k_slab),
        {0, x - 0.045F, x + 0.045F},
        dress.trim);
  }
  desc.add_box({0.0F, k_top - (k_slab * 0.5F), (k_face - 0.02F + k_reach) * 0.5F},
               {k_half, k_slab * 0.5F, (k_reach - k_face + 0.02F) * 0.5F},
               dress.stone);
  constexpr float k_rail = 0.20F;
  constexpr float k_thick = 0.032F;
  const auto pierced = [&](int axis, float from, float to, float across, int gaps) {
    const float pitch = (to - from) / static_cast<float>(gaps);
    std::vector<Outline::Opening> openings;
    for (int i = 0; i < gaps; ++i) {
      const float middle = from + (pitch * (static_cast<float>(i) + 0.5F));
      openings.push_back({middle - (pitch * 0.29F),
                          middle + (pitch * 0.29F),
                          k_top + k_rail - 0.035F});
    }
    desc.add_extrusion(
        Outline::wall(from, to, k_top, k_top + k_rail, openings, dress.head),
        {axis, across - (k_thick * 0.5F), across + (k_thick * 0.5F)},
        dress.trim);
  };
  pierced(2, -k_half, k_half, k_reach - 0.03F, 6);
  for (const float side : {-1.0F, 1.0F}) {
    pierced(0, k_face, k_reach - 0.046F, side * (k_half - 0.016F), 2);
  }
  constexpr float k_handrail = 0.024F;
  desc.add_box({0.0F, k_top + k_rail + (k_handrail * 0.5F), k_reach - 0.03F},
               {k_half + 0.012F, k_handrail * 0.5F, 0.030F},
               dress.stone);
}

struct Buttress {
  QVector3D foot;
  float half{0.3F};
  // Where its crown begins.
  float top{1.0F};
  float crown{0.16F};
};

// A pier of one build with the wall it holds up: a leaning foot, a plain shaft and the
// moulding that crowns every wall of its town.
void add_buttress(BuildingArchetypeDesc& desc,
                  const Dress::Style& dress,
                  const Buttress& at) {
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  const float foot = std::min(at.top * 0.22F, 0.85F);
  constexpr float k_spread = 1.09F;
  desc.add_tapered_box(
      at.foot + QVector3D(0.0F, foot * 0.5F, 0.0F),
      {at.half * k_spread, foot * 0.5F, at.half * k_spread},
      BuildingTaper{.top_x = 1.015F / k_spread, .top_z = 1.015F / k_spread},
      dress.stone_shade);
  desc.add_palette_box(at.foot + QVector3D(0.0F, (foot + at.top) * 0.5F, 0.0F),
                       {at.half, (at.top - foot) * 0.5F, at.half},
                       k_lot_wall_slot);
  Dress::add_crown(desc,
                   dress.head,
                   {.foot = at.foot + QVector3D(0.0F, at.top, 0.0F),
                    .half_x = at.half,
                    .half_z = at.half,
                    .height = at.crown,
                    .flare = at.crown * 0.42F},
                   dress.trim);
}

} // namespace

auto build_upper_storey(bool punic) -> BuildingArchetypeDesc {
  const Dress::Style& dress = style_of(punic);
  BuildingArchetypeDesc desc("upgrade_rooms");
  constexpr float k_head = k_storey - k_crown;
  {
    BuildingPartLabel const label(desc, "walls");
    BuildingPartMaterial const plaster(desc, k_building_material_limewash);
    desc.add_palette_box({0.0F, k_storey * 0.5F, 0.0F},
                         {k_face, k_storey * 0.5F, k_face},
                         k_lot_wall_slot);
  }
  {
    BuildingPartMaterial const stone(desc, k_building_material_stone);
    Dress::add_crown(desc,
                     dress.head,
                     {.foot = {0.0F, k_string - 0.06F, 0.0F},
                      .half_x = k_face,
                      .half_z = k_face,
                      .height = 0.06F,
                      .flare = 0.030F,
                      .depth = 0.03F},
                     dress.trim);
  }
  Dress::add_corners(desc,
                     dress,
                     {.half_x = k_face,
                      .half_z = k_face,
                      .foot = k_string,
                      .left_top = k_head - k_band,
                      .right_top = k_head - k_band});
  Dress::add_band(desc,
                  {.foot = {0.0F, k_head - k_band, 0.0F},
                   .half_x = k_face,
                   .half_z = k_face,
                   .height = k_band});
  {
    BuildingPartMaterial const stone(desc, k_building_material_stone);
    Dress::add_crown(desc,
                     dress.head,
                     {.foot = {0.0F, k_head, 0.0F},
                      .half_x = k_face,
                      .half_z = k_face,
                      .height = k_crown,
                      .flare = 0.055F},
                     dress.trim);
  }

  constexpr float k_sill = 0.79F;
  constexpr float k_top = 1.10F;
  const auto window = [&](float at, float half, float out, int axis, bool shut) {
    Dress::add_window(desc,
                      dress,
                      {.at = at,
                       .half = half,
                       .sill = k_sill,
                       .top = k_top,
                       .face = out * k_face,
                       .out = out,
                       .axis = axis,
                       .frame = 0.034F,
                       .shut = shut});
  };
  BuildingPartLabel const label(desc, "windows");
  for (const float side : {-1.0F, 1.0F}) {
    window(side * 0.60F, 0.095F, 1.0F, 2, side > 0.0F);
    window(side * 0.43F, 0.100F, -1.0F, 2, side < 0.0F);
    for (const float z : {-0.46F, 0.0F, 0.46F}) {
      window(z, 0.090F, side, 0, z * side > 0.1F);
    }
  }
  // The way out to the balcony.
  Dress::add_window(desc,
                    dress,
                    {.at = 0.0F,
                     .half = 0.15F,
                     .sill = k_string + 0.10F,
                     .top = k_top + 0.02F,
                     .face = k_face,
                     .frame = 0.040F,
                     .shut = true});
  add_balcony(desc, dress);
  return desc;
}

auto build_upper_roof(bool punic) -> BuildingArchetypeDesc {
  const Dress::Style& dress = style_of(punic);
  BuildingArchetypeDesc desc("upgrade_roof");
  if (punic) {
    constexpr float k_deck = 0.02F;
    Dress::add_terrace(desc,
                       dress,
                       {.x0 = -k_face,
                        .x1 = k_face,
                        .rear = -k_face,
                        .front = k_face,
                        .deck = k_deck,
                        .top = 0.19F,
                        .crown = 0.185F,
                        .flare = 0.070F,
                        .parapet = 0.11F,
                        .band = 0.0F});
    Dress::add_flue(
        desc,
        dress,
        {.foot = {0.48F, k_deck, -0.46F}, .half = 0.085F, .top = k_punic_flue});
    // High enough for the washing to sway under it.
    Dress::add_roof_shade(
        desc,
        dress,
        {.x = -0.24F, .z = 0.0F, .half_x = 0.50F, .half_z = 0.58F, .top = 0.70F},
        k_deck);
    return desc;
  }
  constexpr float k_eave = 0.045F;
  constexpr float k_reach = 1.06F;
  constexpr float k_rise = 0.39F;
  add_pantile_roof(desc,
                   {.x0 = -k_reach,
                    .x1 = k_reach,
                    .eave_y = k_eave,
                    .front_z = k_reach,
                    .rear_z = -k_reach,
                    .rise = k_rise,
                    .tile = dress.tile,
                    .tile_light = dress.tile_light,
                    .tile_dark = dress.tile_dark});
  LotParts parts(desc);
  parts.gable(-k_face,
              k_face,
              k_eave - 0.045F,
              k_rise,
              -k_reach + 0.02F,
              k_reach - 0.02F,
              k_lot_wall_slot,
              k_building_material_limewash);
  Dress::add_flue(
      desc,
      dress,
      {.foot = {0.0F, k_eave, -0.73F}, .half = 0.085F, .top = k_roman_flue});
  return desc;
}

auto build_tower_buttresses(bool punic) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("upgrade_buttresses");
  // They stand on the plinth of the tower, on its corners.
  const float at = punic ? 0.84F : 0.76F;
  for (const float x : {-at, at}) {
    for (const float z : {-at, at}) {
      add_buttress(desc,
                   style_of(punic),
                   {.foot = {x, 0.30F, z},
                    .half = 0.22F,
                    .top = punic ? 1.24F : 1.72F,
                    .crown = 0.13F});
    }
  }
  return desc;
}

// They stand out a hand's breadth, so that whoever walks along the tower does not walk
// through them.
auto build_gate_buttresses(bool punic, bool stone) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("upgrade_gate");
  constexpr auto const& gate = Game::Systems::WallWalk::k_gatehouse;
  constexpr float k_half = 0.34F;
  constexpr float k_z = gate.tower_half + 0.09F - k_half;
  for (const float side : {-1.0F, 1.0F}) {
    for (const float front : {-1.0F, 1.0F}) {
      add_buttress(desc,
                   style_of(punic),
                   {.foot = {side * gate.tower_offset(), 0.0F, front * k_z},
                    .half = k_half,
                    .top = gate.tower_top * (stone ? 0.62F : 0.52F),
                    .crown = 0.22F});
    }
  }
  return desc;
}

auto build_wall_buttress(bool punic, bool stone) -> BuildingArchetypeDesc {
  namespace Walk = Game::Systems::WallWalk;
  BuildingArchetypeDesc desc("upgrade_pier");
  // It ends under the walk, which stays as wide as it was.
  constexpr float k_crown_height = 0.20F;
  add_buttress(desc,
               style_of(punic),
               {.half = stone ? Walk::k_half_thickness + 0.075F : 0.34F,
                .top = Walk::k_deck_underside - k_crown_height - 0.04F,
                .crown = k_crown_height});
  return desc;
}

auto build_standard(bool punic) -> BuildingArchetypeDesc {
  namespace Pole = BarracksFlagRenderer;
  const Dress::Style& dress = style_of(punic);
  BuildingArchetypeDesc desc("upgrade_standard");
  constexpr float k_height = 2.75F;
  constexpr float k_radius = 0.045F;
  constexpr float k_bar = k_height - (2.0F * k_radius);
  constexpr float k_bar_z = k_radius * 1.2F;
  constexpr float k_half = 0.36F;
  {
    BuildingPartMaterial const wood(desc, k_building_material_wood);
    desc.add_axial_mesh(Pole::standard_pole,
                        {0.0F, 0.0F, 0.0F},
                        {0.0F, k_height, 0.0F},
                        k_radius,
                        dress.timber);
    desc.add_axial_mesh(Pole::standard_crossbar,
                        {-k_half * 1.14F, k_bar, k_bar_z},
                        {k_half * 1.14F, k_bar, k_bar_z},
                        k_radius * 0.95F,
                        dress.timber);
  }
  {
    BuildingPartMaterial const metal(desc, k_building_material_metal);
    desc.add_axial_mesh(Pole::standard_head,
                        {0.0F, k_height - k_radius, 0.0F},
                        {0.0F, k_height + (k_radius * 7.0F), 0.0F},
                        k_radius * 1.7F,
                        k_gilt);
  }
  // The owner's cloth hangs from the bar, with a woven border over its hem.
  constexpr float k_front = k_bar_z + 0.035F;
  constexpr float k_foot = k_bar - 0.98F;
  desc.add_palette_cloth({.back_from = {-k_half, k_bar, k_front},
                          .back_to = {k_half, k_bar, k_front},
                          .front_from = {-k_half * 0.97F, k_foot, k_front + 0.02F},
                          .front_to = {k_half * 0.97F, k_foot, k_front + 0.02F},
                          .sag = 0.0F,
                          .droop = 0.0F,
                          .fall = 0.15F,
                          .ripple = 0.030F,
                          .folds = 2,
                          .seed = 73,
                          .dyed = true},
                         k_lot_team_slot);
  return desc;
}

} // namespace Render::GL::Upgrade
