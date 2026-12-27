#include "render/entity/wall_authoring.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>

#include "game/core/wall_walk_geometry.h"
#include "render/entity/building_decay.h"
#include "render/entity/fortification_details.h"

namespace Render::GL {

namespace WW = Game::Systems::WallWalk;

namespace {

constexpr auto k_mask_intact = k_building_state_mask_intact;
constexpr auto k_mask_broken = static_cast<BuildingStateMask>(
    static_cast<std::uint8_t>(BuildingStateMask::Damaged) |
    static_cast<std::uint8_t>(BuildingStateMask::Destroyed));

auto span_seed(std::size_t dir, int index) -> int {
  return (static_cast<int>(dir) * 101) + (index * 7) + 3;
}

constexpr std::size_t k_dir_north = 0U;
constexpr std::size_t k_dir_east = 1U;
constexpr std::size_t k_dir_south = 2U;
constexpr std::size_t k_dir_west = 3U;
constexpr std::size_t k_dir_count = WW::k_arms.size();

constexpr float k_span_length = WW::k_piece_half_length;
constexpr float k_stake_spacing = 0.25F;

constexpr float k_span_end_plank = 0.008F;
constexpr float k_span_end_seam = -0.012F;

enum class SpanKind : std::uint8_t {
  None,
  Connected,
  Open
};

using WallLayout = std::array<SpanKind, k_dir_count>;

struct SpanAxis {
  std::size_t positive{0U};
  std::size_t negative{0U};
};

constexpr std::array<SpanAxis, 2> k_span_axes{SpanAxis{k_dir_east, k_dir_west},
                                              SpanAxis{k_dir_south, k_dir_north}};

// Which ways each variant goes on, and which of its ends stand open.
auto layout_for(WallVariant variant) -> WallLayout {
  constexpr auto k_on = SpanKind::Connected;
  constexpr auto k_open = SpanKind::Open;
  constexpr auto k_none = SpanKind::None;
  switch (variant) {
  case WallVariant::End:
    return {k_none, k_on, k_none, k_open};
  case WallVariant::Straight:
    return {k_none, k_on, k_none, k_on};
  case WallVariant::Corner:
    return {k_on, k_on, k_none, k_none};
  case WallVariant::Tee:
    return {k_on, k_on, k_on, k_none};
  case WallVariant::Cross:
    return {k_on, k_on, k_on, k_on};
  case WallVariant::Isolated:
  default:
    return {k_none, k_open, k_none, k_open};
  }
}

auto is_present(const WallLayout& layout, std::size_t dir) -> bool {
  return layout[dir] != SpanKind::None;
}

// Stakes stand half a pitch either side of the node, so the row keeps one even
// rhythm straight through it and into the next cell.
constexpr int k_stakes_per_span = static_cast<int>(k_span_length / k_stake_spacing);

auto slot_offset(int slot) -> float {
  return (static_cast<float>(slot) + 0.5F) * k_stake_spacing;
}

// Only a wall that turns or ends at the node needs a post there.
auto runs_straight(const WallLayout& layout) -> bool {
  const bool east_west =
      is_present(layout, k_dir_east) && is_present(layout, k_dir_west);
  const bool north_south =
      is_present(layout, k_dir_north) && is_present(layout, k_dir_south);
  return east_west != north_south;
}

auto rail_offset(const WallGeometry& geometry) -> float {
  return geometry.stake_radius + (geometry.rail_radius * 0.85F);
}

auto junction_post_radius(const WallGeometry& geometry) -> float {
  return geometry.post_radius * 0.72F;
}

auto terminal_post_radius(const WallGeometry& geometry) -> float {
  return geometry.post_radius * 0.66F;
}

auto terminal_post_offset(const WallGeometry& geometry) -> float {
  return k_span_length - terminal_post_radius(geometry);
}

auto rail_reach(const WallLayout& layout,
                std::size_t dir,
                const WallGeometry& geometry) -> float {
  return layout[dir] == SpanKind::Open ? terminal_post_offset(geometry) : k_span_length;
}

auto point_at(std::size_t dir, float along, float lateral, float height) -> QVector3D {
  const Game::Systems::PlanarPoint forward = WW::k_arms[dir].run;
  const Game::Systems::PlanarPoint side = WW::k_arms[(dir + 1U) % k_dir_count].run;
  return {(forward.x * along) + (side.x * lateral),
          height,
          (forward.z * along) + (side.z * lateral)};
}

auto extents_at(std::size_t dir,
                float along_half,
                float height_half,
                float lateral_half) -> QVector3D {
  return WW::k_arms[dir].run.x != 0.0F
             ? QVector3D(along_half, height_half, lateral_half)
             : QVector3D(lateral_half, height_half, along_half);
}

auto alternating_stake_color(const WallPalette& palette, int index) -> QVector3D {

  const float roll =
      decay_hash((index * 29) + (palette.alternate_starts_light ? 3 : 11));
  return palette.wood_mid + (palette.wood_light - palette.wood_mid) * roll;
}

auto stake_height_variation(const WallGeometry& geometry, int index) -> float {
  if (!geometry.irregular_stakes) {
    return 0.0F;
  }
  constexpr std::array<float, 5> k_variation{-0.08F, 0.04F, -0.02F, 0.07F, -0.05F};
  return k_variation[static_cast<std::size_t>(index) % k_variation.size()];
}

auto stake_lean(const WallGeometry& geometry, int index) -> float {
  constexpr std::array<float, 5> k_lean{0.008F, -0.013F, 0.004F, -0.007F, 0.012F};
  const float lean = k_lean[static_cast<std::size_t>(index) % k_lean.size()];
  return geometry.irregular_stakes ? lean * 1.6F : lean;
}

// The four axe cuts leave a short chisel edge. The heel of each cut
// sits inside the round trunk, even when the stake leans.
void add_stake(BuildingArchetypeDesc& desc,
               const QVector3D& foot,
               const QVector3D& head,
               float radius,
               float tip,
               const QVector3D& bark,
               const QVector3D& cut,
               BuildingStateMask states,
               BuildingStateMask tip_states) {
  desc.add_cylinder(foot, head, radius, bark, states);
  const float half = radius * .72F;
  desc.add_tapered_box(head + QVector3D(0, tip * .5F - .01F, 0),
                       {half, tip * .5F + .01F, half},
                       BuildingTaper{.top_x = .22F, .top_z = .04F},
                       cut,
                       tip_states);
}

void add_snapped_stake(BuildingArchetypeDesc& desc,
                       const WallPalette& palette,
                       std::size_t dir,
                       float along,
                       float lean,
                       float radius,
                       float top,
                       BuildingStateMask states) {
  desc.add_cylinder(point_at(dir, along, 0.0F, 0.02F),
                    point_at(dir, along, lean, top),
                    radius,
                    palette.wood_mid,
                    states);
  desc.add_tapered_box(point_at(dir, along, lean + radius * .32F, top + .025F),
                       extents_at(dir, radius * .62F, .065F, radius * .42F),
                       BuildingTaper{.top_x = .16F, .top_z = 0},
                       palette.wood_light * .83F,
                       states);
}

void add_span_debris(BuildingArchetypeDesc& desc,
                     const WallPalette& palette,
                     std::size_t dir,
                     float lateral_half) {
  constexpr float along_half = k_span_length * 0.5F;
  const QVector3D center = point_at(dir, along_half, 0.0F, 0.0F);
  const QVector3D extent = extents_at(dir, along_half * 0.86F, 0.0F, lateral_half);

  BuildingPartMaterial const stone(desc, k_building_material_stone);
  add_rubble_field(desc,
                   RubbleField{.center = center,
                               .extent = extent,
                               .stone = palette.rubble,
                               .stone_dark = palette.earth_dark,
                               .chunk_scale = 0.85F,
                               .count = 5,
                               .seed = static_cast<int>(dir) * 23,
                               .states = BuildingStateMask::Damaged});
  add_rubble_field(desc,
                   RubbleField{.center = center,
                               .extent = extent * 1.15F,
                               .stone = palette.rubble,
                               .stone_dark = palette.earth_dark,
                               .chunk_scale = 1.15F,
                               .count = 11,
                               .seed = (static_cast<int>(dir) * 23) + 500,
                               .states = BuildingStateMask::Destroyed});
  {
    BuildingPartMaterial const charred(desc, k_building_material_wood);
    add_charred_beams(desc,
                      CharredBeams{.center = center,
                                   .extent = extent,
                                   .timber = palette.wood_dark * 0.45F,
                                   .length = 0.55F,
                                   .radius = 0.05F,
                                   .count = 3,
                                   .seed = (static_cast<int>(dir) * 29) + 90,
                                   .states = BuildingStateMask::Destroyed});
  }
  add_scorch_patch(desc,
                   ScorchPatch{.center = center,
                               .radius = along_half * 0.7F,
                               .count = 4,
                               .seed = (static_cast<int>(dir) * 37) + 130,
                               .states = k_mask_broken});
}

void add_span_stakes(BuildingArchetypeDesc& desc,
                     const WallPalette& palette,
                     const WallGeometry& geometry,
                     std::size_t dir,
                     bool capped) {
  const int stakes = capped ? k_stakes_per_span - 1 : k_stakes_per_span;

  for (int i = 0; i < stakes; ++i) {
    const float along = slot_offset(i);
    const float radius =
        geometry.stake_radius * (0.97F + (0.035F * static_cast<float>(i % 3)));
    const float top = geometry.stake_height + stake_height_variation(geometry, i);
    const float lean = stake_lean(geometry, i);

    const float roll = decay_hash(span_seed(dir, i));
    const bool snaps_when_damaged = roll < 0.45F;
    const bool stands_when_destroyed = roll > 0.78F;
    const BuildingStateMask upright_states =
        snaps_when_damaged ? BuildingStateMask::Normal : k_mask_intact;

    add_stake(desc,
              point_at(dir, along, 0, .02F),
              point_at(dir, along, lean, top),
              radius,
              geometry.tip_height,
              alternating_stake_color(palette, i),
              palette.wood_light * (.98F + .09F * roll),
              upright_states,
              upright_states);

    if (snaps_when_damaged) {
      add_snapped_stake(desc,
                        palette,
                        dir,
                        along,
                        lean,
                        radius,
                        top * (0.38F + (roll * 0.50F)),
                        BuildingStateMask::Damaged);
    }
    if (stands_when_destroyed) {
      add_snapped_stake(desc,
                        palette,
                        dir,
                        along,
                        lean * 2.4F,
                        radius,
                        top * (0.09F + (roll * 0.17F)),
                        BuildingStateMask::Destroyed);
    }
  }

  if (!capped) {
    return;
  }

  const float along = terminal_post_offset(geometry);
  const float radius = terminal_post_radius(geometry);
  const float top = geometry.stake_height + (geometry.post_extra_height * 0.5F);
  add_stake(desc,
            point_at(dir, along, 0, .02F),
            point_at(dir, along, 0, top),
            radius,
            geometry.tip_height,
            palette.wood_mid,
            palette.wood_light,
            k_mask_intact,
            BuildingStateMask::Normal);
  add_snapped_stake(desc,
                    palette,
                    dir,
                    along,
                    0.05F,
                    radius,
                    top * 0.20F,
                    BuildingStateMask::Destroyed);
}

void add_rails(BuildingArchetypeDesc& desc,
               const WallPalette& palette,
               const WallGeometry& geometry,
               const WallLayout& layout) {
  const float offset = rail_offset(geometry);

  for (const SpanAxis axis : k_span_axes) {
    const bool positive_present = is_present(layout, axis.positive);
    const bool negative_present = is_present(layout, axis.negative);
    if (!positive_present && !negative_present) {
      continue;
    }

    for (int side = -1; side <= 1; side += 2) {
      const std::size_t perpendicular =
          (axis.positive + (side > 0 ? 1U : 3U)) % k_dir_count;
      const float mitre = is_present(layout, perpendicular) ? offset : 0.0F;
      const float high =
          positive_present ? rail_reach(layout, axis.positive, geometry) : mitre;
      const float low =
          negative_present ? -rail_reach(layout, axis.negative, geometry) : -mitre;
      if (high - low < 1.0e-3F) {
        continue;
      }

      const float lateral = static_cast<float>(side) * offset;
      for (const float height : {geometry.lower_rail_y, geometry.upper_rail_y}) {
        const bool upper = height > geometry.lower_rail_y;
        desc.add_cylinder(point_at(axis.positive, low, lateral, height),
                          point_at(axis.positive, high, lateral, height),
                          geometry.rail_radius * 1.10F,
                          palette.wood_dark,
                          upper ? BuildingStateMask::Normal : k_mask_intact);
      }

      desc.add_cylinder(
          point_at(axis.positive, low * 0.72F, lateral * 1.7F, geometry.rail_radius),
          point_at(axis.positive, high * 0.64F, lateral * 2.3F, geometry.rail_radius),
          geometry.rail_radius * 0.92F,
          palette.wood_dark * 0.62F,
          BuildingStateMask::Destroyed);
    }
  }
}

void add_span_backing(BuildingArchetypeDesc& desc,
                      const WallPalette& palette,
                      const WallGeometry& geometry,
                      std::size_t dir,
                      float reach) {
  const float bottom = geometry.berm_height * 0.5F;
  const float top = geometry.upper_rail_y + 0.16F;
  const float half_height = (top - bottom) * 0.5F;
  const float lateral_half = geometry.stake_radius * 0.62F;
  const QVector3D plank = palette.wood_dark * 0.92F;

  BuildingPartLabel const label(desc, "span_backing");

  const float plank_start = lateral_half + 0.03F;
  const float plank_half = (reach + k_span_end_plank - plank_start) * 0.5F;
  desc.add_box(point_at(dir, plank_start + plank_half, 0.0F, bottom + half_height),
               extents_at(dir, plank_half, half_height, lateral_half),
               plank,
               k_mask_intact);

  const float seam_start = plank_start + 0.018F;
  const float seam_half = (reach + k_span_end_seam - seam_start) * 0.5F;
  for (const float seam_y :
       {bottom + (top - bottom) * 0.36F, bottom + (top - bottom) * 0.68F}) {
    desc.add_box(point_at(dir, seam_start + seam_half, 0.0F, seam_y),
                 extents_at(dir, seam_half, 0.012F, lateral_half + 0.006F),
                 palette.wood_dark * 0.62F,
                 k_mask_intact);
  }
}

void add_span_braces(BuildingArchetypeDesc& desc,
                     const WallPalette& palette,
                     const WallGeometry& geometry,
                     std::size_t dir,
                     float length) {
  const float radius = geometry.rail_radius * 0.90F;
  const float foot_lateral = std::min(geometry.berm_half_width * 1.30F - 0.06F, 0.33F);
  const float head_lateral = rail_offset(geometry) + (geometry.rail_radius * 0.6F);
  const float foot_y = geometry.berm_height * 0.55F;
  const float head_y = geometry.upper_rail_y - 0.04F;

  BuildingPartLabel const label(desc, "span_brace");
  const float along = length * 0.56F;
  for (const float side : {-1.0F, 1.0F}) {
    desc.add_cylinder(point_at(dir, along, side * foot_lateral, foot_y),
                      point_at(dir, along, side * head_lateral, head_y),
                      radius,
                      palette.wood_dark,
                      k_mask_intact);
    // Bind the strut to the rail at the crossing. Stay off the walk lane.
    const BuildingPartMaterial binding(desc, k_building_material_cloth);
    const float y = geometry.upper_rail_y;
    const float tie = geometry.rail_radius * 1.37F;
    desc.add_box(point_at(dir, along, side * head_lateral, y),
                 extents_at(dir, .043F, tie, tie),
                 palette.rope,
                 BuildingStateMask::Normal);
  }
}

void add_junction_post(BuildingArchetypeDesc& desc,
                       const WallPalette& palette,
                       const WallGeometry& geometry) {
  // The post that joins two spans is a stouter stake, not a tower.
  const float radius = junction_post_radius(geometry);
  const float top = geometry.stake_height + geometry.post_extra_height;
  add_stake(desc,
            {0, .02F, 0},
            {0, top, 0},
            radius,
            geometry.tip_height,
            palette.wood_mid,
            palette.wood_light,
            k_mask_intact,
            BuildingStateMask::Normal);

  desc.add_cylinder(QVector3D(0.0F, 0.02F, 0.0F),
                    QVector3D(0.04F, top * 0.24F, -0.03F),
                    radius * 0.94F,
                    palette.wood_dark,
                    BuildingStateMask::Destroyed);
}

void add_earth_berm(BuildingArchetypeDesc& desc,
                    const WallPalette& palette,
                    const WallGeometry& geometry,
                    const WallLayout& layout) {
  // One sloped bank of packed earth. The node is a stump of the same section,
  // so spans meeting at a corner close into a clean outer slope.
  constexpr float k_sink = 0.03F;
  constexpr float k_spread = 1.30F;
  BuildingPartMaterial const earth(desc, k_building_material_stone);
  BuildingPartLabel const label(desc, "earthwork");

  const float foot = geometry.berm_half_width * k_spread;
  const float crest = geometry.berm_half_width * 0.72F;
  const float half_height = (geometry.berm_height + k_sink) * 0.5F;
  const float center_y = (geometry.berm_height - k_sink) * 0.5F;
  const float slope = crest / foot;

  desc.add_tapered_box(QVector3D(0.0F, center_y, 0.0F),
                       QVector3D(foot, half_height, foot),
                       BuildingTaper{.top_x = slope, .top_z = slope},
                       palette.earth_light);
  for (std::size_t dir = 0; dir < k_dir_count; ++dir) {
    if (!is_present(layout, dir)) {
      continue;
    }
    constexpr float along_half = k_span_length * 0.5F;
    BuildingTaper taper;
    (WW::k_arms[dir].run.x != 0.0F ? taper.top_z : taper.top_x) = slope;
    desc.add_tapered_box(point_at(dir, along_half, 0.0F, center_y),
                         extents_at(dir, along_half, half_height, foot),
                         taper,
                         palette.earth_light);
  }
}

void add_masonry(BuildingArchetypeDesc& desc,
                 const WallPalette& palette,
                 const WallGeometry& geometry,
                 const WallLayout& layout) {
  // A curtain of dressed stone between shallow piers: a battered foot, a
  // string course at the wall walk and one even line of merlons.
  const float pier = geometry.masonry_half_width;
  const float face = pier * 0.86F;
  // Bury the footing without moving the coping, deck or battlements.
  constexpr float k_footing_depth = 0.24F;
  constexpr float k_talus = 0.75F;
  constexpr float k_pier_cope = 0.035F;
  constexpr float k_ruin = 0.58F;
  constexpr float k_merlon_half = 0.28F;
  constexpr float k_merlon_depth = 0.20F;
  constexpr float k_merlon_height = 0.42F;
  const float top = geometry.masonry_height + 0.06F;
  const float coping_top = top + 0.07F;
  const float course_y = WW::k_deck_height + 0.06F;
  const QVector3D band = wall_band_color(palette);
  const Battlement::MerlonColors merlon = wall_merlon_colors(palette);
  const QVector3D talus = (palette.wood_mid + palette.earth_light) * 0.5F;

  const BuildingPartMaterial stone(desc, k_building_material_stone);
  desc.add_tapered_box(
      QVector3D(0.0F, (k_talus - k_footing_depth) * 0.5F, 0.0F),
      QVector3D(pier + 0.05F, (k_talus + k_footing_depth) * 0.5F, pier + 0.05F),
      BuildingTaper{.top_x = pier / (pier + 0.05F), .top_z = pier / (pier + 0.05F)},
      talus);
  Fortification::add_stone_shaft(desc, 0, pier, k_talus, top, palette.wood_mid);
  desc.add_box({0, (k_talus + top * k_ruin) * .5F, 0},
               {pier, (top * k_ruin - k_talus) * .5F, pier},
               palette.wood_mid,
               BuildingStateMask::Destroyed);
  desc.add_box(QVector3D(0.0F, course_y, 0.0F),
               QVector3D(pier + 0.028F, 0.05F, pier + 0.028F),
               band,
               k_mask_intact);
  desc.add_box(QVector3D(0.0F, top + 0.035F, 0.0F),
               QVector3D(pier + k_pier_cope, 0.035F, pier + k_pier_cope),
               palette.masonry_accent,
               k_mask_intact);

  for (std::size_t dir = 0; dir < k_dir_count; ++dir) {
    if (!is_present(layout, dir)) {
      continue;
    }

    const bool along_x = WW::k_arms[dir].run.x != 0.0F;
    const float along_half = (k_span_length - pier) * 0.5F;
    const float along_center = pier + along_half;
    const float foot = face + 0.085F;
    BuildingTaper lean;
    (along_x ? lean.top_z : lean.top_x) = face / foot;
    desc.add_tapered_box(
        point_at(dir, along_center, 0.0F, (k_talus - k_footing_depth) * 0.5F),
        extents_at(dir, along_half, (k_talus + k_footing_depth) * 0.5F, foot),
        lean,
        talus);
    desc.add_box(point_at(dir, along_center, 0.0F, (k_talus + top) * 0.5F),
                 extents_at(dir, along_half, (top - k_talus) * 0.5F, face),
                 palette.wood_mid,
                 k_mask_intact);
    desc.add_box(point_at(dir, along_center, 0.0F, (k_talus + top * k_ruin) * 0.5F),
                 extents_at(dir, along_half, (top * k_ruin - k_talus) * 0.5F, face),
                 palette.wood_mid,
                 BuildingStateMask::Destroyed);
    // Recess the bands at the span end to expose a joint instead of sharing
    // the end face with the main wall.
    const float trim_half = along_half - 0.008F;
    desc.add_box(point_at(dir, pier + trim_half, 0.0F, course_y),
                 extents_at(dir, trim_half, 0.04F, face + 0.024F),
                 band,
                 k_mask_intact);
    const float cope_half = trim_half - (k_pier_cope * 0.5F);
    desc.add_box(point_at(dir, pier + k_pier_cope + cope_half, 0.0F, top + 0.035F),
                 extents_at(dir, cope_half, 0.035F, face + 0.03F),
                 palette.masonry_accent,
                 k_mask_intact);

    // One merlon to a span, so that they keep one pitch along the whole wall.
    constexpr float k_merlon_along = k_span_length * 0.5F;
    const bool survives_damage = dir >= 2U;
    Battlement::add_merlon(desc,
                           palette.crenel,
                           point_at(dir, k_merlon_along, 0.0F, coping_top),
                           extents_at(dir, k_merlon_half, 0.0F, k_merlon_depth),
                           k_merlon_height,
                           merlon,
                           survives_damage ? k_mask_intact : BuildingStateMask::Normal,
                           !along_x);
    if (!survives_damage) {
      desc.add_box(point_at(dir, k_merlon_along, 0.0F, coping_top + 0.04F),
                   extents_at(dir, k_merlon_half * 0.8F, 0.04F, k_merlon_depth * 0.8F),
                   palette.rubble,
                   BuildingStateMask::Damaged);
    }

    add_span_debris(desc, palette, dir, pier);
  }
}

void add_palisade(BuildingArchetypeDesc& desc,
                  const WallPalette& palette,
                  const WallGeometry& geometry,
                  const WallLayout& layout) {

  BuildingPartMaterial const timber(desc, k_building_material_wood);
  add_earth_berm(desc, palette, geometry, layout);

  if (!runs_straight(layout)) {
    add_junction_post(desc, palette, geometry);
  }
  add_rails(desc, palette, geometry, layout);

  for (std::size_t dir = 0; dir < k_dir_count; ++dir) {
    if (!is_present(layout, dir)) {
      continue;
    }
    const float reach = rail_reach(layout, dir, geometry);
    add_span_stakes(desc, palette, geometry, dir, layout[dir] == SpanKind::Open);
    add_span_backing(desc, palette, geometry, dir, reach);
    add_span_braces(desc, palette, geometry, dir, reach);
    add_span_debris(desc, palette, dir, rail_offset(geometry) * 1.6F);
    // One whole stake lies where the row went down.
    desc.add_cylinder(
        point_at(dir, k_span_length * 0.5F - 0.30F, 0.16F, geometry.stake_radius),
        point_at(dir, k_span_length * 0.5F + 0.30F, 0.36F, geometry.stake_radius),
        geometry.stake_radius,
        palette.wood_mid * 0.8F,
        BuildingStateMask::Destroyed);
  }
}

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

} // namespace

auto build_wall_walk_span_desc(std::string_view name_prefix,
                               const WallPalette& palette) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(name_prefix) + "_walk_span");
  desc.set_material(k_building_material_wood);
  desc.goes_on_at(0, 0.5F);
  desc.goes_on_at(0, -0.5F);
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
  add_fallen_board(desc, palette);
  return desc;
}

auto build_wall_walk_landing_desc(std::string_view name_prefix,
                                  const WallPalette& palette) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(name_prefix) + "_walk_landing");
  desc.set_material(k_building_material_wood);
  // A hair above the boards it lies on, so that the two never show through each other.
  constexpr float k_proud = 0.012F;
  constexpr float k_half = WW::k_corner_plate * 0.5F;
  constexpr float k_top = WW::k_deck_height + k_proud;
  add_deck_boards(desc, palette, k_half, k_half, 0, WW::k_corner_plate, k_top, 5);
  desc.add_cylinder(QVector3D(0.0F, WW::k_strut_foot, 0.0F),
                    QVector3D(WW::k_corner_plate - 0.10F,
                              WW::k_deck_height - 0.10F,
                              WW::k_corner_plate - 0.10F),
                    0.065F,
                    palette.wood_dark,
                    k_mask_intact);
  add_fallen_board(desc, palette);
  return desc;
}

auto build_wall_walk_stair_desc(std::string_view name_prefix,
                                const WallPalette& palette,
                                int material,
                                int hand) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(wall_stair_name(name_prefix, hand));
  desc.set_material(material);
  const auto down = static_cast<float>(hand);
  constexpr float k_slab = 0.05F;
  // Set into the ground, so that no gap shows where it falls away.
  constexpr float k_footing = 0.40F;
  constexpr float k_nosing = 0.02F;
  constexpr float k_under_the_boards = WW::k_deck_underside - 0.02F;
  const auto pier = WW::stair_pier({}, {.x = 0.0F, .z = 1.0F}, hand);
  // Of timber it shows the boards it is made of, one darker than the next.
  const int boards = material == k_building_material_wood ? 3 : 1;
  const float half_board = pier.half_z / static_cast<float>(boards);
  for (int board = 0; board < boards; ++board) {
    const float across = static_cast<float>((2 * board) + 1 - boards) * half_board;
    desc.add_box(
        QVector3D(pier.center_x,
                  (k_under_the_boards - k_footing) * 0.5F,
                  pier.center_z + across),
        QVector3D(pier.half_x, (k_under_the_boards + k_footing) * 0.5F, half_board),
        palette.wood_mid * (0.94F - (0.09F * static_cast<float>(board % 2))),
        k_mask_intact);
  }
  for (int step = 0; step < WW::k_stair_blocks; ++step) {
    const WW::StairBlock block = WW::stair_block(step);
    const float body_top = block.top - k_slab;
    const auto tread = weathered(palette.wood_light, step + 7, .07F);
    desc.add_box(QVector3D(block.middle() * down,
                           (body_top - k_footing) * 0.5F,
                           WW::k_stair_lane),
                 QVector3D(block.half_depth(),
                           (body_top + k_footing) * 0.5F,
                           WW::k_stair_half_width - k_nosing),
                 palette.wood_mid,
                 k_mask_intact);
    desc.add_box(QVector3D((block.middle() + k_nosing * 0.5F) * down,
                           block.top - k_slab * 0.5F,
                           WW::k_stair_lane),
                 QVector3D(block.half_depth() + k_nosing * 0.5F,
                           k_slab * 0.5F,
                           WW::k_stair_half_width),
                 tread,
                 k_mask_intact);
  }
  add_fallen_board(desc, palette);
  return desc;
}

auto build_wall_ladder_desc(std::string_view name_prefix,
                            const WallPalette& palette) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(name_prefix) + "_ladder");
  desc.set_material(k_building_material_wood);
  const float top = WW::k_deck_height;
  const float half_run = WW::k_ladder_run * 0.5F;
  const float half_width = WW::k_ladder_half_width;

  const float overshoot = 0.55F;
  const float slope = WW::k_ladder_run / top;
  const QVector3D foot(0.0F, 0.0F, -half_run);
  const QVector3D lip(0.0F, top, half_run);
  const QVector3D head(0.0F, top + overshoot, half_run + overshoot * slope);

  // Rails and rungs have to survive the distant detail cut together.
  // Both fit inside the .071 m ferrules.
  const QVector3D axis = (head - foot).normalized();
  for (float side : {-1.0F, 1.0F}) {
    const QVector3D offset(side * half_width, 0.0F, 0.0F);
    desc.add_cylinder(
        foot + offset, head + offset, 0.065F, palette.wood_mid, k_mask_intact);
    {
      BuildingPartMaterial const binding(desc, k_building_material_metal);
      for (const QVector3D& anchor : {foot + 0.115F * axis, lip, head - 0.06F * axis}) {
        desc.add_cylinder(anchor + offset - 0.055F * axis,
                          anchor + offset + 0.055F * axis,
                          0.071F,
                          palette.iron,
                          k_mask_intact);
      }
    }
    {
      BuildingPartMaterial const earth(desc, k_building_material_stone);
      desc.add_box(foot + offset + QVector3D(0, 0.015F, 0),
                   QVector3D(0.07F, 0.015F, 0.07F),
                   palette.earth_dark,
                   k_mask_intact);
    }
  }
  const int rungs = WW::k_ladder_rungs;
  for (int i = 0; i < rungs; ++i) {
    const float t = (static_cast<float>(i) + 0.75F) / static_cast<float>(rungs);
    const QVector3D at = foot + (lip - foot) * t;
    const QVector3D tone = alternating_stake_color(palette, i);
    desc.add_box(at, {half_width, 0.035F, 0.069F}, tone, k_mask_intact);
  }

  desc.add_rotated_box(QVector3D(-0.12F, 0.04F, -0.1F),
                       QVector3D(0.065F, 0.035F, 0.95F),
                       QVector3D(0.0F, 9.0F, 0.0F),
                       palette.wood_dark,
                       BuildingStateMask::Destroyed);
  desc.add_rotated_box(QVector3D(0.2F, 0.04F, 0.15F),
                       QVector3D(0.065F, 0.035F, 0.7F),
                       QVector3D(0.0F, -14.0F, 3.0F),
                       palette.wood_dark,
                       BuildingStateMask::Destroyed);
  return desc;
}

auto build_wall_variant_desc(std::string_view name_prefix,
                             const WallPalette& palette,
                             const WallGeometry& geometry,
                             WallVariant variant) -> BuildingArchetypeDesc {
  const auto layout = layout_for(variant);
  BuildingArchetypeDesc desc(std::string(name_prefix) + "_" +
                             std::to_string(static_cast<int>(variant)));

  if (geometry.solid_masonry) {
    add_masonry(desc, palette, geometry, layout);
  } else {
    add_palisade(desc, palette, geometry, layout);
  }
  for (std::size_t dir = 0; dir < k_dir_count; ++dir) {
    if (layout[dir] == SpanKind::Connected) {
      const QVector3D end = point_at(dir, k_span_length, 0.0F, 0.0F);
      const int axis = end.x() != 0.0F ? 0 : 2;
      desc.goes_on_at(axis, end[axis]);
    }
  }

  return desc;
}

auto wall_renderer_variants()
    -> const std::array<std::pair<std::string_view, WallVariant>, 7>& {
  static const std::array<std::pair<std::string_view, WallVariant>, 7> k_variants = {{
      {"wall_segment", WallVariant::Straight},
      {"wall_segment_isolated", WallVariant::Isolated},
      {"wall_segment_end", WallVariant::End},
      {"wall_segment_straight", WallVariant::Straight},
      {"wall_segment_corner", WallVariant::Corner},
      {"wall_segment_tee", WallVariant::Tee},
      {"wall_segment_cross", WallVariant::Cross},
  }};
  return k_variants;
}

} // namespace Render::GL
