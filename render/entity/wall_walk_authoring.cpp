#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>

#include "game/core/wall_walk_geometry.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_outlines.h"
#include "render/entity/wall_authoring.h"

namespace Render::GL {

namespace WW = Game::Systems::WallWalk;

namespace {

constexpr auto k_mask_intact = k_building_state_mask_intact;
const QVector3D k_store_door{0.36F, 0.24F, 0.15F};

void add_deck_boards(BuildingArchetypeDesc& desc,
                     const WallPalette& palette,
                     float x,
                     float half,
                     float inner,
                     float outer,
                     float top,
                     int count) {
  const float pitch = (outer - inner) / static_cast<float>(count);
  constexpr float k_half = WW::k_deck_thickness * .5F;
  for (int i = 0; i < count; ++i) {
    const float z = inner + pitch * (static_cast<float>(i) + .5F);
    const auto tone = (i % 2 == 0) ? palette.wood_light : palette.wood_mid * 1.08F;
    desc.add_box(
        {x, top - k_half, z}, {half, k_half, pitch * .48F}, tone, k_mask_intact);
  }
}

void add_fallen_board(BuildingArchetypeDesc& desc, const WallPalette& palette) {
  desc.add_rotated_box(QVector3D(0.05F, 0.04F, 0.55F),
                       QVector3D(0.42F, 0.025F, 0.06F),
                       QVector3D(0.0F, 17.0F, 6.0F),
                       palette.wood_dark,
                       BuildingStateMask::Destroyed);
}

// Where the stone of the wall ends on the town side, and where its walk begins.
constexpr float k_wall_face = 0.42F;
constexpr float k_slab_height = 0.13F;
constexpr float k_corbel_half_width = 0.13F;

// Dressed slabs with a rounded edge over the town, carried by corbels. An arch between
// two corbels hides how thin the slabs are.
void add_stone_walk(BuildingArchetypeDesc& desc, const WallPalette& palette) {
  constexpr float k_top = WW::k_deck_height;
  constexpr float k_outer = WW::k_deck_outer_edge;
  constexpr float k_fascia_back = k_outer - 0.24F;
  constexpr float k_fascia_front = k_outer - 0.05F;
  constexpr float k_fascia_foot = k_top - 0.52F;
  constexpr float k_under_slab = k_top - k_slab_height;
  BuildingOutline slab{{WW::k_deck_inner_edge, k_under_slab},
                       {WW::k_deck_inner_edge, k_top}};
  constexpr float k_round = k_slab_height * 0.5F;
  const BuildingOutline edge = Outline::arc(
      {k_outer - k_round, k_top - k_round}, {k_round, k_round}, 90.0F, -90.0F, 6);
  slab.insert(slab.end(), edge.begin(), edge.end());
  desc.add_extrusion(slab, {0, -0.5F, 0.5F}, palette.wood_light, k_mask_intact);

  // Half a corbel at either end, so that a whole one stands where two spans meet.
  constexpr float k_clear = 0.5F - k_corbel_half_width;
  const std::array openings{
      Outline::Opening{.from = -k_clear, .to = k_clear, .top = k_under_slab - 0.09F}};
  desc.add_extrusion(
      Outline::wall(
          -0.5F, 0.5F, k_fascia_foot, k_under_slab, openings, Outline::Head::Arch),
      {2, k_fascia_back, k_fascia_front},
      palette.wood_mid,
      k_mask_intact);
  const BuildingOutline corbel = Outline::corbel(
      k_wall_face, k_fascia_front - k_wall_face, WW::k_strut_foot, k_under_slab);
  for (const float side : {-1.0F, 1.0F}) {
    desc.add_extrusion(
        corbel, {0, side * 0.5F, side * k_clear}, palette.wood_mid, k_mask_intact);
  }
}

void add_timber_walk(BuildingArchetypeDesc& desc, const WallPalette& palette) {
  const float top = WW::k_deck_height;
  const float inner = WW::k_deck_inner_edge;
  const float outer = WW::k_deck_outer_edge;
  add_deck_boards(desc, palette, 0, .5F, inner, outer, top, 4);
  desc.add_box(QVector3D(0.0F, top - 0.11F, outer - 0.03F),
               QVector3D(0.5F, 0.05F, 0.035F),
               palette.wood_dark,
               k_mask_intact);
  desc.add_box(QVector3D(0.0F, top - 0.10F, inner + 0.02F),
               QVector3D(0.5F, 0.045F, 0.03F),
               palette.wood_dark,
               k_mask_intact);
  desc.add_box(QVector3D(0.0F, top - 0.11F, (inner + outer) * 0.5F),
               QVector3D(0.04F, 0.045F, (outer - inner) * 0.5F + 0.02F),
               palette.wood_mid,
               k_mask_intact);
  // The walk hangs on struts off the wall, so that the lane beneath it stays free.
  desc.add_cylinder(QVector3D(0.0F, WW::k_strut_foot, inner),
                    QVector3D(0.0F, top - 0.12F, outer - 0.08F),
                    0.065F,
                    palette.wood_dark,
                    k_mask_intact);
}

// The steps as one block, seen from the side: `x` runs away from the landing.
auto stair_section(float foot, float nosing) -> BuildingOutline {
  BuildingOutline section{{WW::k_landing_from, foot}, {WW::k_stair_foot, foot}};
  for (int step = 0; step < WW::k_stair_blocks; ++step) {
    const WW::StairBlock block = WW::stair_block(step);
    // Every tread ends in a soft lip that throws a thin shadow on the riser.
    if (nosing > 0.0F) {
      section.push_back({block.lower_edge, block.top - 0.060F});
      section.push_back({block.lower_edge + nosing, block.top - 0.045F});
      section.push_back({block.lower_edge + nosing, block.top - 0.018F});
      section.push_back({block.lower_edge + (nosing * 0.35F), block.top});
    } else {
      section.push_back({block.lower_edge, block.top});
    }
    if (step + 1 < WW::k_stair_blocks) {
      section.push_back({block.upper_edge, block.top});
    }
  }
  section.push_back({WW::k_landing_from, WW::k_deck_height});
  return section;
}

// Runs along the wall from the landing down to the foot of the stair, so far above the
// lips of its steps.
auto raking_section(float above,
                    float thickness,
                    float from,
                    float to) -> BuildingOutline {
  constexpr float k_slope = WW::k_tread_rise / WW::k_tread_depth;
  constexpr float k_level = WW::k_deck_height;
  // The line over the lips meets the landing here.
  constexpr float k_knee = WW::k_landing_to + WW::k_tread_depth;
  const auto line = [&](float x) {
    return (x <= k_knee ? k_level : k_level - ((x - k_knee) * k_slope)) + above;
  };
  BuildingOutline section{{from, line(from)}, {k_knee, line(k_knee)}, {to, line(to)}};
  if (thickness > 0.0F) {
    section.push_back({to, line(to) - thickness});
    section.push_back({k_knee, line(k_knee) - thickness});
    section.push_back({from, line(from) - thickness});
  }
  return section;
}

auto turned(BuildingOutline section, float hand) -> BuildingOutline {
  for (QVector2D& point : section) {
    point.setX(point.x() * hand);
  }
  return section;
}

// A flight of one build with the wall: broad steps behind a low raking kerb, and under
// their upper half the door of a store.
void add_stone_stair(BuildingArchetypeDesc& desc,
                     const WallPalette& palette,
                     float hand) {
  // Set into the ground, so that no gap shows where it falls away.
  constexpr float k_footing = 0.40F;
  constexpr float k_inner = WW::k_deck_outer_edge;
  constexpr float k_outer = WW::k_stair_lane + WW::k_stair_half_width;
  constexpr float k_kerb = 0.13F;
  constexpr float k_kerb_above = 0.11F;
  constexpr float k_kerb_end = WW::k_stair_foot - 0.02F;

  desc.add_extrusion(turned(stair_section(-k_footing, 0.022F), hand),
                     {2, k_inner, k_outer - k_kerb},
                     palette.wood_mid,
                     k_mask_intact);

  // The wall of the stair towards the town, cut open for the door.
  constexpr Outline::Opening k_door{.from = 0.02F, .to = 1.02F, .top = 1.92F};
  const BuildingOutline way = Outline::leaf(k_door,
                                            -k_footing,
                                            palette.crenel == Battlement::Crenel::Capped
                                                ? Outline::Head::Arch
                                                : Outline::Head::Battered);
  BuildingOutline flank{{k_kerb_end, -k_footing}};
  flank.insert(flank.end(), way.rbegin(), way.rend());
  flank.push_back({WW::k_landing_from, -k_footing});
  const BuildingOutline crest =
      raking_section(k_kerb_above, 0.0F, WW::k_landing_from, k_kerb_end);
  flank.insert(flank.end(), crest.begin(), crest.end());
  desc.add_extrusion(turned(flank, hand),
                     {2, k_outer - k_kerb, k_outer},
                     palette.wood_mid,
                     k_mask_intact);
  // The base course of the wall goes on round the foot of the stair.
  {
    constexpr float k_base = 0.75F;
    constexpr float k_proud = 0.03F;
    const QVector3D base = wall_base_color(palette);
    const auto course = [&](const BuildingOutline& section) {
      desc.add_extrusion(turned(section, hand),
                         {2, k_outer - k_kerb, k_outer + k_proud},
                         base,
                         k_mask_intact);
    };
    course({{WW::k_landing_from - k_proud, -k_footing},
            {k_door.from, -k_footing},
            {k_door.from, k_base},
            {WW::k_landing_from - k_proud, k_base}});
    // Where the flight comes down lower than the course, the course ends at the kerb.
    constexpr float k_slope = WW::k_tread_rise / WW::k_tread_depth;
    constexpr float k_meets = WW::k_landing_to + WW::k_tread_depth +
                              ((WW::k_deck_height + k_kerb_above - k_base) / k_slope);
    course({{k_door.to, -k_footing},
            {k_kerb_end, -k_footing},
            {k_kerb_end, crest.back().y() - 0.02F},
            {k_meets - 0.03F, k_base},
            {k_door.to, k_base}});
  }
  // A pale coping lies on the kerb and turns down with it.
  desc.add_extrusion(
      turned(raking_section(
                 k_kerb_above + 0.06F, 0.075F, WW::k_landing_from, k_kerb_end + 0.02F),
             hand),
      {2, k_outer - k_kerb - 0.02F, k_outer + 0.02F},
      palette.wood_light,
      k_mask_intact);

  // The door stands back in the dark of its frame.
  const float middle = (k_door.from + k_door.to) * 0.5F * hand;
  const float half = (k_door.to - k_door.from) * 0.5F;
  BuildingPartMaterial const timber(desc, k_building_material_wood);
  constexpr int k_planks = 4;
  const float plank = 2.0F * half / static_cast<float>(k_planks);
  for (int i = 0; i < k_planks; ++i) {
    const float x = middle - half + (plank * (static_cast<float>(i) + 0.5F));
    desc.add_box(QVector3D(x, (k_door.top - 0.05F) * 0.5F, k_outer - k_kerb + 0.012F),
                 QVector3D((plank * 0.5F) - 0.006F, (k_door.top + 0.05F) * 0.5F, 0.02F),
                 weathered(k_store_door, i + 3, 0.10F),
                 k_mask_intact);
  }
  for (const float y : {0.42F, 1.36F}) {
    desc.add_box(QVector3D(middle, y, k_outer - k_kerb + 0.038F),
                 QVector3D(half, 0.065F, 0.014F),
                 k_store_door * 0.72F,
                 k_mask_intact);
  }
}

// Upright boards side by side, each as high as `top` says at its middle.
template <typename Top>
void add_boarding(BuildingArchetypeDesc& desc,
                  const WallPalette& palette,
                  float from,
                  float to,
                  ExtrusionRun across,
                  float hand,
                  Top top) {
  // Set into the ground, so that no gap shows where it falls away.
  constexpr float k_footing = 0.40F;
  const int boards = std::max(1, static_cast<int>(std::lround((to - from) / 0.28F)));
  const float half = (to - from) * 0.5F / static_cast<float>(boards);
  for (int i = 0; i < boards; ++i) {
    const float x = from + (half * static_cast<float>((2 * i) + 1));
    const float head = top(x);
    const int grain = static_cast<int>(std::lround((x + across.from) * 23.0F));
    desc.add_box(
        {x * hand, (head - k_footing) * 0.5F, (across.from + across.to) * 0.5F},
        {half, (head + k_footing) * 0.5F, (across.to - across.from) * 0.5F},
        weathered(palette.wood_mid, grain, 0.13F),
        k_mask_intact);
  }
}

// Framed and braced like the towers of a timber gate: upright boards rise with the
// steps, and the treads are housed in two strings.
void add_timber_stair(BuildingArchetypeDesc& desc,
                      const WallPalette& palette,
                      float hand) {
  constexpr float k_inner = WW::k_deck_outer_edge;
  constexpr float k_outer = WW::k_stair_lane + WW::k_stair_half_width;
  constexpr float k_string = 0.07F;
  constexpr float k_board = 0.06F;
  constexpr float k_face = k_outer - k_string - 0.01F;
  for (int step = 0; step < WW::k_stair_blocks; ++step) {
    const WW::StairBlock block = WW::stair_block(step);
    add_boarding(desc,
                 palette,
                 block.upper_edge,
                 block.lower_edge,
                 {2, k_inner + 0.01F, k_face},
                 hand,
                 [&](float) { return block.top - k_board; });
    // A lip over the riser, but for the landing: the last step lies level with it.
    const float lip = step + 1 < WW::k_stair_blocks ? 0.03F : 0.0F;
    const float half = block.half_depth() + (lip * 0.5F);
    desc.add_box({(block.middle() + (lip * 0.5F)) * hand,
                  block.top - (k_board * 0.5F),
                  (k_inner + k_face) * 0.5F},
                 {half, k_board * 0.5F, (k_face - k_inner) * 0.5F},
                 weathered(palette.wood_light, step + 7, 0.09F),
                 k_mask_intact);
  }

  const auto string = [&](float from, float inner, float outer) {
    desc.add_extrusion(
        turned(raking_section(0.07F, 0.36F, from, WW::k_stair_foot - 0.04F), hand),
        {2, inner, outer},
        palette.wood_dark,
        k_mask_intact);
  };
  string(WW::k_landing_to, k_inner, k_inner + 0.05F);
  string(WW::k_landing_from, k_face, k_outer);

  // The frame under the string: posts, a rail at half height and a brace in every bay.
  constexpr float k_post = 0.075F;
  constexpr float k_rail = 1.70F;
  constexpr float k_slope = WW::k_tread_rise / WW::k_tread_depth;
  constexpr float k_knee = WW::k_landing_to + WW::k_tread_depth;
  const auto under_string = [&](float x) {
    return WW::k_deck_height - 0.20F - (std::max(0.0F, x - k_knee) * k_slope);
  };
  constexpr std::array k_posts{WW::k_landing_from + k_post, 0.86F, 2.22F};
  const auto beam = [&](float from, float to, float y, float half) {
    desc.add_box({(from + to) * 0.5F * hand, y, (k_face + k_outer) * 0.5F},
                 {(to - from) * 0.5F, half, (k_outer - k_face) * 0.5F - 0.012F},
                 palette.wood_dark,
                 k_mask_intact);
  };
  for (const float x : k_posts) {
    const float top = under_string(x);
    desc.add_box({x * hand, (top - 0.40F) * 0.5F, (k_face + k_outer) * 0.5F},
                 {k_post, (top + 0.40F) * 0.5F, (k_outer - k_face) * 0.5F - 0.004F},
                 palette.wood_dark,
                 k_mask_intact);
  }
  beam(WW::k_landing_from + 0.02F,
       k_knee + ((WW::k_deck_height - 0.20F - k_rail) / k_slope),
       k_rail,
       0.06F);
  beam(WW::k_landing_from + 0.02F, WW::k_stair_foot - 0.30F, 0.05F, 0.08F);
  const auto brace = [&](float x0, float y0, float x1, float y1) {
    const float run = x1 - x0;
    const float rise = y1 - y0;
    desc.add_rotated_box(
        {(x0 + x1) * 0.5F * hand, (y0 + y1) * 0.5F, (k_face + k_outer) * 0.5F},
        {std::hypot(run, rise) * 0.5F, 0.055F, (k_outer - k_face) * 0.5F - 0.018F},
        {0.0F, 0.0F, std::atan2(rise, run) * hand * 180.0F / std::numbers::pi_v<float>},
        palette.wood_dark,
        k_mask_intact);
  };
  brace(k_posts[0], 0.10F, k_posts[1], k_rail);
  brace(k_posts[0], WW::k_deck_height - 0.30F, k_posts[1], k_rail);
  brace(k_posts[1], k_rail, k_posts[2], 0.10F);
}

} // namespace

auto build_wall_walk_span_desc(std::string_view name_prefix,
                               const WallPalette& palette,
                               bool masonry) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(name_prefix) + "_walk_span");
  desc.set_material(masonry ? k_building_material_stone : k_building_material_wood);
  desc.goes_on_at(0, 0.5F);
  desc.goes_on_at(0, -0.5F);
  if (masonry) {
    add_stone_walk(desc, palette);
  } else {
    add_timber_walk(desc, palette);
  }
  add_fallen_board(desc, palette);
  return desc;
}

auto build_wall_walk_landing_desc(std::string_view name_prefix,
                                  const WallPalette& palette,
                                  bool masonry) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(name_prefix) + "_walk_landing");
  desc.set_material(masonry ? k_building_material_stone : k_building_material_wood);
  // A hair above the walk it lies on, so that the two never show through each other.
  constexpr float k_proud = 0.012F;
  constexpr float k_half = WW::k_corner_plate * 0.5F;
  constexpr float k_top = WW::k_deck_height + k_proud;
  if (masonry) {
    constexpr float k_slab_half = (k_slab_height + (2.0F * k_proud)) * 0.5F;
    desc.add_box(QVector3D(k_half, k_top - k_slab_half, k_half),
                 QVector3D(k_half, k_slab_half, k_half),
                 palette.wood_light,
                 k_mask_intact);
    // One heavy corbel grows out of the corner under it.
    constexpr float k_rise = k_top - (2.0F * k_slab_half) - WW::k_strut_foot;
    constexpr float k_reach = (WW::k_corner_plate - 0.06F - k_wall_face) * 0.5F;
    desc.add_tapered_box(QVector3D(k_wall_face + k_reach,
                                   WW::k_strut_foot + (k_rise * 0.5F),
                                   k_wall_face + k_reach),
                         QVector3D(k_reach, k_rise * 0.5F, k_reach),
                         BuildingTaper{.bottom_x = 0.10F, .bottom_z = 0.10F},
                         palette.wood_mid,
                         k_mask_intact);
  } else {
    add_deck_boards(desc, palette, k_half, k_half, 0, WW::k_corner_plate, k_top, 5);
    desc.add_cylinder(QVector3D(0.0F, WW::k_strut_foot, 0.0F),
                      QVector3D(WW::k_corner_plate - 0.10F,
                                WW::k_deck_height - 0.10F,
                                WW::k_corner_plate - 0.10F),
                      0.065F,
                      palette.wood_dark,
                      k_mask_intact);
  }
  add_fallen_board(desc, palette);
  return desc;
}

auto build_wall_walk_stair_desc(std::string_view name_prefix,
                                const WallPalette& palette,
                                bool masonry,
                                int hand) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(wall_stair_name(name_prefix, hand));
  desc.set_material(masonry ? k_building_material_stone : k_building_material_wood);
  // What fills the room between the stair and the wall, up to the walk.
  constexpr float k_footing = 0.40F;
  constexpr float k_under_the_walk = WW::k_deck_height - k_slab_height;
  const auto pier = WW::stair_pier({}, {.x = 0.0F, .z = 1.0F}, hand);
  const float turn = static_cast<float>(hand);
  if (masonry) {
    desc.add_box({pier.center_x, (k_under_the_walk - k_footing) * 0.5F, pier.center_z},
                 {pier.half_x, (k_under_the_walk + k_footing) * 0.5F, pier.half_z},
                 palette.wood_mid,
                 k_mask_intact);
  } else {
    add_boarding(desc,
                 palette,
                 (pier.center_x * turn) - pier.half_x,
                 (pier.center_x * turn) + pier.half_x,
                 {2, pier.center_z - pier.half_z, pier.center_z + pier.half_z},
                 turn,
                 [&](float) { return k_under_the_walk; });
  }
  if (masonry) {
    add_stone_stair(desc, palette, turn);
  } else {
    add_timber_stair(desc, palette, turn);
  }
  add_fallen_board(desc, palette);
  return desc;
}

} // namespace Render::GL
