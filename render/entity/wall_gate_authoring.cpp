#include "render/entity/wall_gate_authoring.h"

#include <QVector3D>

#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_battlements.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_outlines.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/entity/town_dress.h"

namespace Render::GL {

namespace WW = Game::Systems::WallWalk;

namespace {

constexpr auto k_mask_intact = k_building_state_mask_intact;

constexpr float k_passage_half = k_gatehouse.passage_half;
constexpr float k_tower = k_gatehouse.tower_half;
constexpr float k_tower_x = k_gatehouse.tower_offset();
constexpr float k_tower_top = k_gatehouse.tower_top;
constexpr float k_outer_edge = k_tower_x + k_tower;
constexpr float k_curtain_z = k_gatehouse.bridge_half_across;
constexpr float k_curtain_bottom = k_gatehouse.passage_top;
constexpr float k_curtain_top = k_gatehouse.bridge_top;
constexpr float k_gallery = k_curtain_top - k_curtain_bottom;
constexpr float k_ruin = 0.26F;
static_assert(k_gallery >= k_gate_leaf_height, "Raised grates must fit in the gallery");

auto head_of(const WallPalette& palette) -> Outline::Head {
  return palette.crenel == Battlement::Crenel::Rounded ? Outline::Head::Battered
                                                       : Outline::Head::Arch;
}

void add_stone_tower(BuildingArchetypeDesc& desc,
                     const WallPalette& palette,
                     float side) {
  constexpr float k_talus = 1.0F;
  constexpr float k_batter = 0.08F;
  constexpr float k_cornice = 0.42F;
  constexpr float k_flare = 0.10F;
  constexpr float k_shaft_top = k_tower_top - k_cornice;
  const float cx = side * k_tower_x;
  const QVector3D band = wall_band_color(palette);
  // Batter the front and back only. Keep the jamb plumb right down to the road.
  desc.add_tapered_box(QVector3D(cx, k_talus * 0.5F, 0.0F),
                       QVector3D(k_tower, k_talus * 0.5F, k_tower + k_batter),
                       BuildingTaper{.top_z = k_tower / (k_tower + k_batter)},
                       wall_base_color(palette));
  desc.add_box(QVector3D(cx, (k_talus + k_shaft_top) * 0.5F, 0.0F),
               QVector3D(k_tower, (k_shaft_top - k_talus) * 0.5F, k_tower),
               palette.wood_mid,
               k_mask_intact);
  desc.add_box(QVector3D(cx, k_tower_top * k_ruin * 0.5F, 0.0F),
               QVector3D(k_tower * 0.96F, k_tower_top * k_ruin * 0.5F, k_tower * 0.96F),
               palette.wood_mid,
               BuildingStateMask::Destroyed);
  // The painted course of the wall lies under its crown.
  constexpr float k_course = 0.075F * k_gate_metre;
  desc.add_box(QVector3D(cx, k_shaft_top - k_course, 0.0F),
               QVector3D(k_tower + 0.022F, k_course, k_tower + 0.022F),
               band,
               k_mask_intact);
  Dress::add_crown(desc,
                   head_of(palette),
                   {.foot = {cx, k_shaft_top, 0.0F},
                    .half_x = k_tower,
                    .half_z = k_tower,
                    .height = k_cornice,
                    .flare = k_flare},
                   palette.wood_light,
                   k_mask_intact);
  // A darker paved deck sets the pale merlons off.
  desc.add_box(QVector3D(cx, k_tower_top + 0.012F, 0.0F),
               QVector3D(k_tower + k_flare - 0.18F, 0.012F, k_tower + k_flare - 0.18F),
               palette.wood_dark,
               k_mask_intact);
  const std::uint32_t fallen = side < 0.0F ? 0b0110'0100'0010U : 0b1000'0011'0001U;
  for (const bool damaged : {false, true}) {
    Battlement::add_parapet(
        desc,
        palette.crenel,
        Battlement::Parapet{.center = QVector3D(cx, k_tower_top, 0.0F),
                            .half_x = k_tower + k_flare,
                            .half_z = k_tower + k_flare,
                            .wall_thickness = 0.09F,
                            .breast_height = 0.12F,
                            .merlon_height = 0.36F,
                            .merlon_half_length = 0.20F,
                            .corner_half = 0.17F,
                            .per_x = 2,
                            .per_z = 2,
                            .colors = wall_merlon_colors(palette),
                            .states = damaged ? BuildingStateMask::Damaged
                                              : BuildingStateMask::Normal,
                            .fallen = damaged ? fallen : 0U});
  }
}

void add_timber_tower(BuildingArchetypeDesc& desc,
                      const WallPalette& palette,
                      float side) {
  constexpr float k_boarded = k_tower - 0.05F;
  constexpr float k_post = 0.10F;
  const float cx = side * k_tower_x;

  desc.add_box(QVector3D(cx, k_tower_top * 0.5F, 0.0F),
               QVector3D(k_boarded, k_tower_top * 0.5F, k_boarded),
               palette.wood_mid,
               k_mask_intact);
  desc.add_box(QVector3D(cx, k_tower_top * k_ruin * 0.5F, 0.0F),
               QVector3D(k_boarded, k_tower_top * k_ruin * 0.5F, k_boarded),
               palette.wood_dark * 0.7F,
               BuildingStateMask::Destroyed);
  // Beams divide it into bays, and one brace stiffens each of the lower three.
  constexpr std::array<float, 5> k_beams{0.03F, 0.27F, 0.51F, 0.75F, 0.99F};
  for (const float share : k_beams) {
    desc.add_box(QVector3D(cx, k_tower_top * share, 0.0F),
                 QVector3D(k_tower, 0.07F, k_tower + 0.01F),
                 palette.wood_dark,
                 k_mask_intact);
  }
  constexpr float k_half_rise = k_tower_top * 0.12F - 0.05F;
  const float brace = std::hypot(k_boarded, k_half_rise);
  const float angle =
      std::atan2(k_half_rise, k_boarded) * 180.0F / std::numbers::pi_v<float>;
  for (const float face : {-1.0F, 1.0F}) {
    for (int bay = 0; bay < 3; ++bay) {
      const float lean = (bay % 2 == 0 ? side : -side) * angle;
      const float y = k_tower_top * (0.15F + 0.24F * bay);
      desc.add_rotated_box({cx, y, face * k_boarded},
                           {brace, .06F, .045F},
                           {0, 0, lean},
                           palette.wood_dark,
                           k_mask_intact);
      desc.add_rotated_box({cx + face * k_boarded, y, 0},
                           {.045F, .06F, brace},
                           {lean, 0, 0},
                           palette.wood_dark,
                           k_mask_intact);
    }
  }
  for (const float px : {-1.0F, 1.0F}) {
    for (const float pz : {-1.0F, 1.0F}) {
      const QVector3D foot(cx + px * (k_tower - k_post), 0.0F, pz * k_boarded);
      desc.add_cylinder(foot,
                        foot + QVector3D(0.0F, k_tower_top + 0.56F, 0.0F),
                        k_post,
                        palette.wood_dark,
                        k_mask_intact);
      desc.add_cylinder(foot,
                        foot + QVector3D(px * 0.07F, k_tower_top * 0.34F, 0.0F),
                        k_post,
                        palette.wood_dark,
                        BuildingStateMask::Destroyed);
    }
  }
  desc.add_box(QVector3D(cx, k_tower_top + 0.035F, 0.0F),
               QVector3D(k_tower + 0.06F, 0.035F, k_tower + 0.06F),
               palette.wood_light,
               k_mask_intact);
  for (const float edge : {-1.0F, 1.0F}) {
    desc.add_box(QVector3D(cx, k_tower_top + 0.24F, edge * (k_tower + 0.02F)),
                 QVector3D(k_tower + 0.04F, 0.17F, 0.03F),
                 palette.wood_mid,
                 BuildingStateMask::Normal);
    desc.add_box(QVector3D(cx + edge * (k_tower + 0.02F), k_tower_top + 0.24F, 0.0F),
                 QVector3D(0.03F, 0.17F, k_tower + 0.04F),
                 palette.wood_mid,
                 BuildingStateMask::Normal);
  }
}

// How far the opening rises over the clear way, between the springing at the jambs.
constexpr float k_vault_rise = 1.15F;

// The way over the passage from its left jamb to its right one: a low arch, or the
// straight corbelled head that Carthage builds.
auto vault_line(Outline::Head head, float grown) -> BuildingOutline {
  const float half = k_passage_half + grown;
  const float rise = k_vault_rise + grown;
  if (head == Outline::Head::Battered) {
    const float shoulder = half - (k_vault_rise * 0.72F);
    return {{-half, k_curtain_bottom},
            {-shoulder, k_curtain_bottom + rise},
            {shoulder, k_curtain_bottom + rise},
            {half, k_curtain_bottom}};
  }
  return Outline::arc({0.0F, k_curtain_bottom}, {half, rise}, 180.0F, 0.0F, 24);
}

// The room over the passage, where the raised grates hang behind two walls.
void add_stone_curtain(BuildingArchetypeDesc& desc, const WallPalette& palette) {
  constexpr float k_half_span = k_passage_half + 0.10F;
  constexpr float k_front_wall = 0.26F;
  constexpr float k_crown = 0.36F;
  const Outline::Head head = head_of(palette);
  BuildingOutline wall{{-k_half_span, k_curtain_top}, {-k_half_span, k_curtain_bottom}};
  const BuildingOutline way = vault_line(head, 0.0F);
  wall.insert(wall.end(), way.begin(), way.end());
  wall.push_back({k_half_span, k_curtain_bottom});
  wall.push_back({k_half_span, k_curtain_top});
  // A ring of dressed stones carries the wall over the way.
  constexpr float k_ring = 0.27F;
  BuildingOutline ring = vault_line(head, k_ring);
  ring.insert(ring.end(), way.rbegin(), way.rend());
  for (const float side : {-1.0F, 1.0F}) {
    desc.add_extrusion(wall,
                       {2, side * (k_curtain_z - k_front_wall), side * k_curtain_z},
                       palette.wood_mid,
                       k_mask_intact);
    desc.add_extrusion(ring,
                       {2, side * (k_curtain_z - 0.05F), side * (k_curtain_z + 0.05F)},
                       palette.wood_light,
                       k_mask_intact);
    const Outline::Moulding crown{.face = side * k_curtain_z,
                                  .out = side,
                                  .foot = k_curtain_top + 0.07F - k_crown,
                                  .height = k_crown,
                                  .flare = 0.09F,
                                  .depth = 0.20F};
    desc.add_extrusion(head == Outline::Head::Arch ? Outline::cyma(crown)
                                                   : Outline::cavetto(crown),
                       {0, -k_passage_half, k_passage_half},
                       palette.wood_light,
                       k_mask_intact);
    desc.add_box({0.0F, k_curtain_top + 0.07F - k_crown - 0.08F, side * k_curtain_z},
                 {k_passage_half, 0.08F, 0.022F},
                 wall_band_color(palette),
                 k_mask_intact);
  }
  // The floor of the walk, dark from below.
  desc.add_box(QVector3D(0.0F, k_curtain_top - 0.10F, 0.0F),
               QVector3D(k_half_span, 0.14F, k_curtain_z - k_front_wall),
               palette.wood_dark,
               k_mask_intact);
  desc.add_box(QVector3D(0.0F, k_curtain_top + 0.035F, 0.0F),
               QVector3D(k_passage_half, 0.035F, k_curtain_z - 0.01F),
               palette.wood_dark,
               k_mask_intact);

  // The merlons of the wall go on over it, a metre from one to the next.
  constexpr int k_per_side = static_cast<int>(WW::k_gatehouse.passage_half);
  constexpr float k_half = 0.28F * k_gate_metre;
  constexpr float k_depth = 0.20F * k_gate_metre;
  constexpr float k_height = 0.42F * k_gate_metre;
  for (int index = -k_per_side; index < k_per_side; ++index) {
    for (const float face : {-1.0F, 1.0F}) {
      const bool falls = decay_hash(index * 5 + static_cast<int>(face) + 41) < 0.4F;
      Battlement::add_merlon(
          desc,
          palette.crenel,
          QVector3D(k_gate_metre * (static_cast<float>(index) + 0.5F),
                    k_curtain_top + 0.07F,
                    face * (k_curtain_z - k_depth)),
          QVector3D(k_half, 0.0F, k_depth),
          k_height,
          wall_merlon_colors(palette),
          falls ? BuildingStateMask::Normal : k_mask_intact);
    }
  }
}

void add_timber_curtain(BuildingArchetypeDesc& desc, const WallPalette& palette) {
  constexpr float k_half_length = k_passage_half + 0.05F;
  constexpr int k_boards = 14;
  constexpr float k_board = 2.0F * k_half_length / k_boards;
  for (int i = 0; i < k_boards; ++i) {
    const float x = -k_half_length + k_board * (static_cast<float>(i) + 0.5F);
    desc.add_box(QVector3D(x, (k_curtain_bottom + k_curtain_top) * 0.5F, 0.0F),
                 QVector3D(k_board * 0.485F, k_gallery * 0.5F, k_curtain_z - 0.05F),
                 weathered(palette.wood_mid, i, 0.10F),
                 k_mask_intact);
  }
  desc.add_box(QVector3D(0.0F, (k_curtain_bottom + k_curtain_top) * 0.5F, 0.0F),
               QVector3D(k_half_length, k_gallery * 0.5F - 0.02F, k_curtain_z - 0.07F),
               palette.wood_dark * 0.7F,
               k_mask_intact);
  for (const float y : {k_curtain_bottom + 0.09F, k_curtain_top - 0.09F}) {
    desc.add_box(QVector3D(0.0F, y, 0.0F),
                 QVector3D(k_half_length, 0.09F, k_curtain_z),
                 palette.wood_dark,
                 k_mask_intact);
  }
  desc.add_box(QVector3D(0.0F, k_curtain_top + 0.03F, 0.0F),
               QVector3D(k_half_length, 0.03F, k_curtain_z + 0.05F),
               palette.wood_light,
               k_mask_intact);
  for (const float face : {-1.0F, 1.0F}) {
    desc.add_box(QVector3D(0.0F, k_curtain_top + 0.23F, face * (k_curtain_z + 0.02F)),
                 QVector3D(k_half_length, 0.17F, 0.025F),
                 palette.wood_mid,
                 BuildingStateMask::Normal);
    for (int post = -2; post <= 2; ++post) {
      desc.add_box(QVector3D(static_cast<float>(post) * k_passage_half * 0.45F,
                             k_curtain_top + 0.24F,
                             face * (k_curtain_z + 0.05F)),
                   QVector3D(0.05F, 0.24F, 0.03F),
                   palette.wood_dark,
                   BuildingStateMask::Normal);
    }
  }
}

// Arrow slits stand tall and dark in a splayed frame of the nation's own shape.
void add_openings(BuildingArchetypeDesc& desc, const WallPalette& palette, bool stone) {
  const float setback = stone ? 0.0F : 0.05F;
  const auto trim = stone ? palette.wood_light : palette.wood_dark;
  const Outline::Head head = head_of(palette);
  const auto slit = [&](float x, float y, float face_z, float half_height) {
    constexpr float k_half = 0.075F;
    const Outline::Opening way{x - k_half, x + k_half, y + half_height};
    const float foot = y - half_height;
    for (const float face : {-1.0F, 1.0F}) {
      const float z = face * (face_z - setback);
      desc.add_extrusion(Outline::surround(way, foot, 0.075F, head),
                         {2, z - (face * 0.02F), z + (face * 0.035F)},
                         trim,
                         k_mask_intact);
      desc.add_extrusion(Outline::leaf(way, foot, head),
                         {2, z - (face * 0.02F), z + (face * 0.006F)},
                         palette.wood_dark * 0.30F,
                         k_mask_intact);
    }
  };
  for (const float side : {-1.0F, 1.0F}) {
    const float x = side * k_tower_x;
    if (stone) {
      slit(x, k_curtain_bottom + 0.35F, k_tower, 0.42F);
      slit(x, k_curtain_top - 0.10F, k_tower, 0.42F);
    } else {
      slit(x + side * .36F, k_tower_top * .61F, k_tower, .19F);
      slit(x, (k_curtain_top + k_tower_top) * .5F, k_tower, .26F);
    }
  }
  if (!stone) {
    for (const float share : {-0.82F, -0.55F, 0.55F, 0.82F}) {
      slit(k_passage_half * share,
           k_curtain_bottom + k_gallery * 0.55F,
           k_curtain_z,
           0.20F);
    }
  }
}

// The sign of the city over the middle of the way. On a stone gate a block of its own
// carries it up through the parapet, and the crown of the wall goes round that.
void add_gate_crest(BuildingArchetypeDesc& desc,
                    const WallPalette& palette,
                    std::string_view nation,
                    bool stone) {
  const bool roman = nation.starts_with("roman");
  if (!roman && !nation.starts_with("carthage")) {
    return;
  }
  BuildingPartLabel const label(desc, "gate_crest");
  constexpr float k_foot = k_curtain_bottom + k_vault_rise + 0.25F;
  constexpr float k_head = k_curtain_top + 0.46F;
  constexpr float k_half = 0.80F;
  constexpr float k_half_depth = 0.12F;
  const float middle =
      stone ? (k_foot + k_head) * 0.5F : (k_curtain_bottom + k_curtain_top) * 0.5F;
  for (const float side : {-1.0F, 1.0F}) {
    float face = k_curtain_z;
    if (stone) {
      face += 0.13F;
      const float z = side * (face - k_half_depth);
      desc.add_box({0.0F, middle, z},
                   {k_half, (k_head - k_foot) * 0.5F, k_half_depth},
                   palette.wood_mid,
                   k_mask_intact);
      Dress::add_crown(desc,
                       head_of(palette),
                       {.foot = {0.0F, k_head, z},
                        .half_x = k_half,
                        .half_z = k_half_depth,
                        .height = 0.17F,
                        .flare = 0.06F},
                       palette.wood_light,
                       k_mask_intact);
    }
    const QVector3D sign(0.0F, middle, side * (face + 0.012F));
    if (roman) {
      add_roman_aquila_relief(desc,
                              sign,
                              BuildingFacadePlane::XY,
                              1.12F,
                              Roman::BuildingPalette::k_gold,
                              Roman::BuildingPalette::k_blue_light * 0.80F,
                              k_mask_intact,
                              side);
    } else {
      add_punic_tanit_relief(desc,
                             sign,
                             BuildingFacadePlane::XY,
                             0.86F,
                             Carthage::BuildingPalette::k_saffron,
                             Carthage::BuildingPalette::k_teal_dark,
                             k_mask_intact,
                             side);
    }
  }
}

void add_gate_debris(BuildingArchetypeDesc& desc, const WallPalette& palette) {
  desc.set_material(k_building_material_stone);
  add_rubble_field(desc,
                   RubbleField{.extent = QVector3D(k_outer_edge, 0, k_tower + .16F),
                               .stone = palette.rubble,
                               .stone_dark = palette.earth_dark,
                               .ring_bias = k_tower_x / k_outer_edge,
                               .count = 7,
                               .seed = 73,
                               .states = BuildingStateMask::Damaged});
  add_rubble_field(desc,
                   RubbleField{.extent = QVector3D(k_outer_edge, 0.0F, 0.80F),
                               .stone = palette.rubble,
                               .stone_dark = palette.earth_dark,
                               .chunk_scale = 1.4F,
                               .count = 16,
                               .seed = 313,
                               .states = BuildingStateMask::Destroyed});
  add_scorch_patch(desc,
                   ScorchPatch{.radius = k_passage_half * 1.3F,
                               .count = 5,
                               .seed = 407,
                               .states = BuildingStateMask::Destroyed});
  desc.set_material(k_building_material_wood);
  add_charred_beams(desc,
                    CharredBeams{.extent = QVector3D(k_passage_half, 0.0F, 0.35F),
                                 .timber = palette.wood_dark * 0.45F,
                                 .length = 0.8F,
                                 .count = 6,
                                 .seed = 209,
                                 .states = BuildingStateMask::Destroyed});
}

} // namespace

auto build_wall_gate_desc(std::string_view name_prefix,
                          const WallPalette& palette,
                          const WallGeometry& geometry) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(name_prefix) + "_gate");
  const bool stone = geometry.solid_masonry;
  desc.set_material(stone ? k_building_material_stone : k_building_material_wood);
  for (float side : {-1.F, 1.F}) {
    if (stone) {
      add_stone_tower(desc, palette, side);
    } else {
      add_timber_tower(desc, palette, side);
    }
  }
  if (stone) {
    add_stone_curtain(desc, palette);
  } else {
    add_timber_curtain(desc, palette);
  }
  add_openings(desc, palette, stone);
  add_gate_crest(desc, palette, name_prefix, stone);
  add_gate_debris(desc, palette);
  return desc;
}

auto build_wall_gate_leaf_desc(std::string_view name_prefix,
                               const WallPalette& palette) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(name_prefix) + "_gate_leaf");
  desc.set_material(k_building_material_wood);
  constexpr int k_bars = 11;
  constexpr float k_pitch = 2.0F * k_passage_half / k_bars;
  constexpr float k_shoe = 0.20F;
  for (int bar = 0; bar < k_bars; ++bar) {
    const float roll = decay_hash((bar * 17) + 5);
    const float x = -k_passage_half + k_pitch * (static_cast<float>(bar) + 0.5F);
    const BuildingStateMask states =
        roll < 0.3F ? BuildingStateMask::Normal : BuildingStateMask::All;
    desc.add_box(QVector3D(x, (k_shoe + k_gate_leaf_height) * 0.5F, 0.0F),
                 QVector3D(0.055F, (k_gate_leaf_height - k_shoe) * 0.5F, 0.045F),
                 palette.wood_mid + (palette.wood_light - palette.wood_mid) * roll,
                 states);
    BuildingPartMaterial const iron(desc, k_building_material_metal);
    desc.add_tapered_box(QVector3D(x, k_shoe * 0.5F, 0.0F),
                         QVector3D(0.065F, k_shoe * 0.5F, 0.055F),
                         BuildingTaper{.bottom_x = 0.15F, .bottom_z = 0.15F},
                         palette.iron,
                         states);
    // The iron socket overlaps the wood, within the depth of the moving rails.
    desc.add_box({x, k_shoe + .031F, 0}, {.066F, .042F, .054F}, palette.iron, states);
  }
  constexpr std::array<float, 4> k_rails{0.16F, 0.42F, 0.68F, 0.94F};
  for (const float share : k_rails) {
    desc.add_box(QVector3D(0.0F, k_gate_leaf_height * share, 0.0F),
                 QVector3D(k_passage_half, 0.055F, 0.060F),
                 palette.wood_dark);
  }
  return desc;
}

} // namespace Render::GL
