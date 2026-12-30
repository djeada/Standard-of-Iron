#include "render/entity/town_dress.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/classical_column.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/entity/turned_profile.h"
#include "render/frame/material_classification.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL::Dress {
namespace {

constexpr std::uint8_t k_team_slot = 0;
constexpr std::uint8_t k_wall_slot = 1;
constexpr std::uint8_t k_accent_slot = 2;

// In the shade of a room colours lose most of their light, and at its back almost all.
constexpr QVector3D k_shade{0.235F, 0.190F, 0.145F};
constexpr QVector3D k_deep_shade{0.115F, 0.092F, 0.072F};
// Dark enough for the shader to put a lamp behind it in the evening.
constexpr QVector3D k_dark{0.105F, 0.090F, 0.080F};
// How far the plaster of an end wall passes over its own face.
constexpr float k_end_wall_over = 0.004F;

auto moulding(Outline::Head head, const Outline::Moulding& of) -> BuildingOutline {
  return head == Outline::Head::Arch ? Outline::cyma(of) : Outline::cavetto(of);
}

auto heap_mesh() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("dress/heap"), [] {
        constexpr std::array<ProfileRing, 9> rings{{
            {0, .92F},
            {.10F, 1.0F},
            {.26F, .97F},
            {.44F, .86F},
            {.62F, .69F},
            {.78F, .49F},
            {.90F, .28F},
            {.97F, .12F},
            {1, .02F},
        }};
        return turned_profile(rings, 14);
      });
  return mesh;
}

} // namespace

auto roman_style() -> const Style& {
  namespace P = Roman::BuildingPalette;
  static const Style k_style{.head = Outline::Head::Arch,
                             .socle = P::k_limestone_dark,
                             .trim = P::k_marble,
                             .stone = P::k_limestone,
                             .stone_shade = P::k_limestone_shade,
                             .paving = P::k_limestone_shade,
                             .timber = P::k_cedar,
                             .timber_light = P::k_cedar_light,
                             .timber_dark = P::k_cedar_dark,
                             .tile = P::k_terracotta,
                             .tile_light = P::k_terracotta_light,
                             .tile_dark = P::k_terracotta_dark};
  return k_style;
}

auto carthage_style() -> const Style& {
  namespace P = Carthage::BuildingPalette;
  static const Style k_style{.head = Outline::Head::Battered,
                             .socle = P::k_sandstone_dark,
                             .trim = P::k_sandstone_light,
                             .stone = P::k_sandstone,
                             .stone_shade = P::k_sandstone_shade,
                             .paving = P::k_terrace,
                             .timber = P::k_wood,
                             .timber_light = P::k_wood_light,
                             .timber_dark = P::k_wood_dark,
                             .tile = P::k_brick,
                             .tile_light = P::k_sandstone,
                             .tile_dark = P::k_brick_dark};
  return k_style;
}

void add_wall(BuildingArchetypeDesc& desc,
              const Style& style,
              const Wall& wall,
              BuildingStateMask states) {
  BuildingOutline outline =
      Outline::wall(wall.x0, wall.x1, wall.foot, wall.top, wall.openings, style.head);
  if (wall.broken.from < wall.x1) {
    outline = Outline::broken_off(std::move(outline), wall.broken);
  }
  BuildingPartMaterial const plaster(desc, k_building_material_limewash);
  desc.add_palette_extrusion(outline,
                             {2, wall.face - (wall.out * wall.thickness), wall.face},
                             k_wall_slot,
                             states);
}

void add_surrounds(BuildingArchetypeDesc& desc,
                   const Style& style,
                   const Wall& wall,
                   float width,
                   BuildingStateMask states) {
  const float proud = width * 0.24F;
  const ExtrusionRun run{
      2, wall.face - (wall.out * 0.02F), wall.face + (wall.out * proud)};
  const float lip = std::min(0.008F, width * 0.20F);
  for (const Outline::Opening& opening : wall.openings) {
    const BuildingOutline frame =
        Outline::surround(opening, wall.foot, width, style.head, lip);
    if (style.head == Outline::Head::Arch) {
      BuildingPartMaterial const stone(desc, k_building_material_stone);
      desc.add_extrusion(frame, run, style.trim, states);
    } else {
      BuildingPartMaterial const paint(desc, k_building_material_limewash);
      desc.add_palette_extrusion(frame, run, k_accent_slot, states);
    }
  }
}

void add_socle(BuildingArchetypeDesc& desc,
               const Style& style,
               const Wall& wall,
               float height,
               float proud,
               BuildingStateMask states) {
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  const float round = std::min(proud, height * 0.4F);
  const float front = wall.face + (wall.out * proud);
  const float back = wall.face - (wall.out * 0.02F);
  // Its upper edge is worn round, so that no hard line cuts the wall in two.
  BuildingOutline section{
      {back, wall.foot + height}, {back, wall.foot}, {front, wall.foot}};
  const BuildingOutline edge =
      Outline::arc({front - (wall.out * round), wall.foot + height - round},
                   {wall.out * round, round},
                   0.0F,
                   90.0F,
                   4);
  section.insert(section.end(), edge.begin(), edge.end());
  float from = wall.x0;
  const auto run = [&](float to) {
    if (to - from > 0.01F) {
      desc.add_extrusion(section, {0, from, to}, style.socle, states);
    }
  };
  for (const Outline::Opening& opening : wall.openings) {
    run(opening.from);
    from = opening.to;
  }
  run(wall.x1);
}

void add_window(BuildingArchetypeDesc& desc,
                const Style& style,
                const Window& window,
                BuildingStateMask states) {
  const float sill = std::min(0.030F, window.frame * 0.95F);
  const Outline::Opening opening{
      window.at - window.half, window.at + window.half, window.top};
  const auto standing_out = [&](float proud) {
    return ExtrusionRun{window.axis,
                        window.face - (window.out * 0.010F),
                        window.face + (window.out * proud)};
  };
  {
    // Boards and the dark have sharp edges; only masonry is worn. They clear the
    // plaster of an end wall, which passes a little over its own face.
    constexpr float k_clear = k_end_wall_over + 0.004F;
    // The dark is no wood: that is how the night shader knows a room from a plank.
    BuildingPartMaterial const leaf(
        desc, window.shut ? k_building_material_wood : Render::k_material_unclassified);
    desc.add_extrusion(Outline::leaf(opening, window.sill, style.head),
                       standing_out(std::max(window.proud * 0.3F, k_clear)),
                       window.shut ? style.timber : k_dark,
                       states);
  }
  const BuildingOutline frame =
      Outline::surround(opening, window.sill, window.frame, style.head);
  if (style.punic()) {
    BuildingPartMaterial const paint(desc, k_building_material_limewash);
    desc.add_palette_extrusion(
        frame, standing_out(window.proud), k_accent_slot, states);
  } else {
    BuildingPartMaterial const stone(desc, k_building_material_stone);
    desc.add_extrusion(frame, standing_out(window.proud), style.trim, states);
  }
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  const float half = window.half + window.frame + (sill * 0.6F);
  const float reach = (window.proud + 0.006F) * 0.5F;
  const float across = window.face + (window.out * reach);
  // The sill stands a little over the foot of its opening, and over a floor at that
  // level.
  constexpr float k_over = 0.004F;
  const float level = window.sill + k_over - (sill * 0.5F);
  if (window.axis == 2) {
    desc.add_box(
        {window.at, level, across}, {half, sill * 0.5F, reach}, style.trim, states);
  } else {
    desc.add_box(
        {across, level, window.at}, {reach, sill * 0.5F, half}, style.trim, states);
  }
}

void add_door_head(BuildingArchetypeDesc& desc,
                   const Style& style,
                   const DoorHead& head,
                   BuildingStateMask states) {
  const float x0 = head.opening.from - head.width;
  const float x1 = head.opening.to + head.width;
  const float foot = head.opening.top + head.width;
  {
    BuildingPartMaterial const paint(desc, k_building_material_limewash);
    desc.add_palette_box({(x0 + x1) * 0.5F, foot + (head.board * 0.5F), head.face},
                         {(x1 - x0) * 0.5F, head.board * 0.5F, 0.012F},
                         k_team_slot,
                         states);
  }
  add_cornice(desc,
              style,
              {.x0 = x0 - 0.02F,
               .x1 = x1 + 0.02F,
               .face = head.face,
               .foot = foot + head.board,
               .height = head.cornice,
               .flare = 0.045F,
               .depth = 0.02F,
               .band = 0.0F},
              states);
}

void add_paving(BuildingArchetypeDesc& desc, const Style& style, const Paving& paving) {
  constexpr float k_joint = 0.005F;
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  const float half_x =
      (paving.x1 - paving.x0) * 0.5F / static_cast<float>(paving.across);
  const float half_z = (paving.z1 - paving.z0) * 0.5F / static_cast<float>(paving.deep);
  for (int i = 0; i < paving.across; ++i) {
    for (int j = 0; j < paving.deep; ++j) {
      desc.add_box(
          {paving.x0 + (half_x * static_cast<float>((2 * i) + 1)),
           (paving.foot + paving.top) * 0.5F,
           paving.z0 + (half_z * static_cast<float>((2 * j) + 1))},
          {half_x - k_joint, (paving.top - paving.foot) * 0.5F, half_z - k_joint},
          weathered(style.paving, paving.seed + (i * 7) + j, 0.025F));
    }
  }
}

void add_cornice(BuildingArchetypeDesc& desc,
                 const Style& style,
                 const Cornice& cornice,
                 BuildingStateMask states) {
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  desc.add_extrusion(moulding(style.head,
                              {.face = cornice.face,
                               .out = cornice.out,
                               .foot = cornice.foot,
                               .height = cornice.height,
                               .flare = cornice.flare,
                               .depth = cornice.depth}),
                     {cornice.axis, cornice.x0, cornice.x1},
                     style.trim,
                     states);
  if (cornice.band <= 0.0F) {
    return;
  }
  BuildingPartMaterial const paint(desc, k_building_material_limewash);
  constexpr float k_proud = 0.008F;
  const float along = (cornice.x0 + cornice.x1) * 0.5F;
  const float half = (cornice.x1 - cornice.x0) * 0.5F;
  const float level = cornice.foot - (cornice.band * 0.5F);
  const bool along_x = cornice.axis == 0;
  desc.add_palette_box(along_x ? QVector3D(along, level, cornice.face)
                               : QVector3D(cornice.face, level, along),
                       along_x ? QVector3D(half, cornice.band * 0.5F, k_proud)
                               : QVector3D(k_proud, cornice.band * 0.5F, half),
                       k_accent_slot,
                       states);
}

void add_ring(BuildingArchetypeDesc& desc,
              const BuildingOutline& section,
              const QVector3D& foot,
              float half_x,
              float half_z,
              const QVector3D& color,
              BuildingStateMask states) {
  float reach = 0.0F;
  for (const QVector2D& point : section) {
    reach = std::max(reach, point.x());
  }
  for (const float side : {-1.0F, 1.0F}) {
    const auto run = [&](int axis,
                         float across,
                         float along,
                         float half,
                         float length) {
      BuildingOutline placed;
      placed.reserve(section.size());
      for (const QVector2D& point : section) {
        placed.emplace_back(across + (side * (half + point.x())), foot.y() + point.y());
      }
      desc.add_extrusion(placed,
                         {axis, along - length - reach, along + length + reach, side},
                         color,
                         states);
    };
    run(0, foot.z(), foot.x(), half_z, half_x);
    run(2, foot.x(), foot.z(), half_x, half_z);
  }
}

void add_crown(BuildingArchetypeDesc& desc,
               Outline::Head head,
               const Crown& crown,
               const QVector3D& color,
               BuildingStateMask states) {
  const BuildingOutline section =
      moulding(head,
               {.height = crown.height,
                .flare = crown.flare,
                .depth = std::min({crown.half_x, crown.half_z, crown.depth})});
  add_ring(desc, section, crown.foot, crown.half_x, crown.half_z, color, states);
}

void add_band(BuildingArchetypeDesc& desc, const Band& band, BuildingStateMask states) {
  constexpr float k_proud = 0.008F;
  constexpr float k_skin = 0.02F;
  BuildingPartMaterial const paint(desc, k_building_material_limewash);
  // Its upper edge stays under the top of the wall.
  constexpr float k_under = 0.004F;
  const float half = (band.height - k_under) * 0.5F;
  const float out_x = band.half_x + k_proud;
  const float out_z = band.half_z + k_proud;
  const QVector3D middle = band.foot + QVector3D(0.0F, half, 0.0F);
  for (const float side : {-1.0F, 1.0F}) {
    desc.add_palette_box(middle + QVector3D(0.0F, 0.0F, side * (out_z - k_skin)),
                         {out_x, half, k_skin},
                         k_accent_slot,
                         states);
    desc.add_palette_box(middle + QVector3D(side * (out_x - k_skin), 0.0F, 0.0F),
                         {k_skin, half, out_z - (2.0F * k_skin)},
                         k_accent_slot,
                         states);
  }
}

void add_blind_wall(BuildingArchetypeDesc& desc,
                    const Style& style,
                    const BlindWall& wall) {
  add_wall(desc,
           style,
           {.x0 = wall.x0,
            .x1 = wall.x1,
            .foot = wall.socle_top,
            .top = wall.top,
            .face = wall.face,
            .out = wall.out,
            .thickness = wall.relief,
            .openings = wall.bays});
  add_socle(desc,
            style,
            {.x0 = wall.x0,
             .x1 = wall.x1,
             .foot = wall.foot,
             .face = wall.face,
             .out = wall.out},
            wall.socle_top - wall.foot,
            wall.proud);
  BuildingPartMaterial const plaster(desc, k_building_material_limewash);
  desc.add_palette_box({(wall.x0 + wall.x1) * 0.5F,
                        (wall.foot + wall.top) * 0.5F,
                        wall.face - (wall.out * (wall.relief + wall.thickness) * 0.5F)},
                       {(wall.x1 - wall.x0) * 0.5F,
                        (wall.top - wall.foot) * 0.5F,
                        (wall.thickness - wall.relief) * 0.5F},
                       k_wall_slot);
}

void add_end_wall(BuildingArchetypeDesc& desc,
                  const Style& style,
                  const EndWall& wall) {
  // It closes the corners: the plaster passes over the ends of the walls it stands
  // between, and its socle meets theirs.
  constexpr float k_over = k_end_wall_over;
  const float middle_z = (wall.rear + wall.front) * 0.5F;
  const float half_z = ((wall.front - wall.rear) * 0.5F) + wall.thickness;
  const auto slab = [&](float from, float to, float foot, float top, float reach) {
    return std::pair{
        QVector3D((from + to) * 0.5F, (foot + top) * 0.5F, middle_z),
        QVector3D(std::abs(to - from) * 0.5F, (top - foot) * 0.5F, half_z + reach)};
  };
  {
    BuildingPartMaterial const plaster(desc, k_building_material_limewash);
    const auto [center, half] = slab(wall.face - (wall.out * wall.thickness),
                                     wall.face + (wall.out * k_over),
                                     wall.foot,
                                     wall.top,
                                     -k_over);
    desc.add_palette_box(center, half, k_wall_slot);
  }
  // At a shared corner both ends project into the joint. Set the left
  // return slightly back and down so a single course covers the seam.
  const float recess = wall.out < 0.0F ? 0.004F : 0.0F;
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  const auto [center, half] =
      slab(wall.face - (wall.out * wall.thickness * 0.5F),
           wall.face + (wall.out * std::max(wall.proud, 0.010F)),
           wall.foot,
           wall.socle_top - recess,
           (wall.proud * 0.85F) - recess);
  desc.add_box(center, half, style.socle);
}

void add_ruin(BuildingArchetypeDesc& desc, const Style& style, const Ruin& ruin) {
  const float proud = ruin.socle * 0.12F;
  const auto stump = [&](float x0, float x1, float face, float out, int seed) {
    if (x1 - x0 < ruin.stone) {
      return;
    }
    const Wall wall{.x0 = x0,
                    .x1 = x1,
                    .foot = ruin.foot,
                    .top = ruin.foot + ruin.high + 0.02F,
                    .face = face,
                    .out = out,
                    .thickness = ruin.thickness,
                    .broken = {.from = x0,
                               .low = ruin.foot + ruin.low,
                               .high = ruin.foot + ruin.high,
                               .seed = ruin.seed + seed,
                               .stone = ruin.stone}};
    add_wall(desc, style, wall);
    add_socle(desc, style, wall, ruin.socle, proud);
  };
  stump(ruin.x0, ruin.way_from, ruin.front, 1.0F, 3);
  stump(ruin.way_to, ruin.x1, ruin.front, 1.0F, 5);
  stump(ruin.x0, ruin.x1, ruin.rear, -1.0F, 7);
  for (const float side : {-1.0F, 1.0F}) {
    const float share =
        0.25F + (0.5F * decay_hash(ruin.seed + (side > 0.0F ? 11 : 13)));
    add_end_wall(desc,
                 style,
                 {.face = side > 0.0F ? ruin.x1 : ruin.x0,
                  .out = side,
                  .rear = ruin.rear + ruin.thickness,
                  .front = ruin.front - ruin.thickness,
                  .foot = ruin.foot,
                  .socle_top = ruin.foot + ruin.socle,
                  .top = ruin.foot + ruin.low + ((ruin.high - ruin.low) * share),
                  .thickness = ruin.thickness,
                  .proud = proud});
  }
}

void add_terrace(BuildingArchetypeDesc& desc, const Style& style, const Terrace& t) {
  constexpr float k_slab = 0.04F;
  const QVector3D middle((t.x0 + t.x1) * 0.5F, 0.0F, (t.rear + t.front) * 0.5F);
  const QVector3D half((t.x1 - t.x0) * 0.5F, 0.0F, (t.front - t.rear) * 0.5F);
  const float foot = t.top - t.crown;
  const bool crowned = t.ends == TerraceEnds::Crowned;
  {
    BuildingPartMaterial const stone(desc, k_building_material_stone);
    const float end = t.ends == TerraceEnds::Open ? 0.0F : 0.025F;
    desc.add_box(middle + QVector3D(0.0F, t.deck - (k_slab * 0.5F), 0.0F),
                 {half.x() - end, k_slab * 0.5F, half.z() - 0.025F},
                 style.paving);
  }
  if (crowned) {
    {
      BuildingPartMaterial const stone(desc, k_building_material_stone);
      add_crown(desc,
                style.head,
                {.foot = middle + QVector3D(0.0F, foot, 0.0F),
                 .half_x = half.x(),
                 .half_z = half.z(),
                 .height = t.crown,
                 .flare = t.flare,
                 .depth = t.parapet},
                style.trim);
    }
    if (t.band > 0.0F) {
      add_band(desc,
               {.foot = middle + QVector3D(0.0F, foot - t.band, 0.0F),
                .half_x = half.x(),
                .half_z = half.z(),
                .height = t.band});
    }
  } else {
    for (const float side : {-1.0F, 1.0F}) {
      add_cornice(desc,
                  style,
                  {.x0 = t.x0,
                   .x1 = t.x1,
                   .face = side > 0.0F ? t.front : t.rear,
                   .out = side,
                   .foot = foot,
                   .height = t.crown,
                   .flare = side > 0.0F ? t.flare : t.rear_flare,
                   .depth = t.parapet,
                   .band = t.band});
    }
  }
  if (t.ends == TerraceEnds::Walled) {
    for (const float side : {-1.0F, 1.0F}) {
      const float across = middle.x() + (side * (half.x() - (t.parapet * 0.5F)));
      {
        BuildingPartMaterial const stone(desc, k_building_material_stone);
        desc.add_box({across, (foot + t.top) * 0.5F, middle.z()},
                     {t.parapet * 0.5F, t.crown * 0.5F, half.z() - t.parapet},
                     style.trim);
      }
      BuildingPartMaterial const paint(desc, k_building_material_limewash);
      desc.add_palette_box(
          {across + (side * 0.008F), foot - (t.band * 0.5F), middle.z()},
          {t.parapet * 0.5F, t.band * 0.5F, half.z()},
          k_accent_slot);
    }
  }
  if (t.vaults <= 0) {
    return;
  }
  constexpr float k_gutter = 0.04F;
  const float bay = 2.0F * half.x() / static_cast<float>(t.vaults);
  BuildingPartMaterial const plaster(desc, k_building_material_limewash);
  for (int i = 0; i < t.vaults; ++i) {
    const float x = t.x0 + (bay * (static_cast<float>(i) + 0.5F));
    // The outer ones leave room for the parapet.
    const float outer = crowned && t.vaults > 1 && (i == 0 || i + 1 == t.vaults)
                            ? t.parapet * 0.5F
                            : 0.0F;
    const float inward = i == 0 ? outer : -outer;
    desc.add_palette_extrusion(
        Outline::heap({x + inward, t.deck - 0.004F},
                      (bay * 0.5F) - k_gutter - outer,
                      t.vault_rise),
        {2, t.rear + t.parapet + 0.01F, t.front - t.parapet - 0.01F},
        k_wall_slot);
  }
}

void add_pillar(BuildingArchetypeDesc& desc,
                const Style& style,
                const Pillar& pillar,
                BuildingStateMask states) {
  constexpr float k_neck = 0.80F;
  const float neck = pillar.half * k_neck;
  const float middle = (pillar.foot.y() + pillar.top) * 0.5F;
  {
    BuildingPartMaterial const plaster(desc, k_building_material_limewash);
    desc.add_palette_tapered_box({pillar.foot.x(), middle, pillar.foot.z()},
                                 {pillar.half, pillar.top - middle, pillar.half},
                                 BuildingTaper{.top_x = k_neck, .top_z = k_neck},
                                 k_wall_slot,
                                 states);
  }
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  if (pillar.socle > 0.0F) {
    desc.add_box(pillar.foot + QVector3D(0.0F, pillar.socle * 0.5F, 0.0F),
                 {pillar.half * 1.20F, pillar.socle * 0.5F, pillar.half * 1.20F},
                 style.socle,
                 states);
  }
  if (pillar.crown <= 0.0F) {
    return;
  }
  {
    BuildingPartMaterial const paint(desc, k_building_material_limewash);
    const float band = pillar.crown * 0.30F;
    desc.add_palette_box({pillar.foot.x(), pillar.top - band, pillar.foot.z()},
                         {neck * 1.10F, band, neck * 1.10F},
                         k_accent_slot,
                         states);
  }
  add_crown(desc,
            style.head,
            {.foot = {pillar.foot.x(), pillar.top, pillar.foot.z()},
             .half_x = neck,
             .half_z = neck,
             .height = pillar.crown,
             .flare = pillar.flare},
            style.trim,
            states);
}

void add_support(BuildingArchetypeDesc& desc,
                 const Style& style,
                 const Support& support) {
  const float r = support.radius;
  const auto at = [&](float up) {
    return support.foot + QVector3D(0.0F, up, 0.0F);
  };
  const auto slab = [&](float foot, float top, float half, const QVector3D& color) {
    desc.add_box(at((foot + top) * 0.5F), {half, (top - foot) * 0.5F, half}, color);
  };
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  slab(0.0F, r * 0.70F, r * 1.42F, style.stone);
  if (!style.punic()) {
    const float neck = support.height - (r * 1.75F);
    desc.add_axial_mesh(Column::shaft, at(r * 0.70F), at(neck), r, style.trim);
    desc.add_axial_mesh(Column::echinus,
                        at(neck),
                        at(support.height - (r * 0.75F)),
                        r * 1.32F,
                        style.trim);
    slab(support.height - (r * 0.75F), support.height, r * 1.55F, style.trim);
    return;
  }
  constexpr float k_taper = 0.84F;
  const float half = r * 1.2F;
  const float crown = r * 1.7F;
  const float neck = support.height - crown;
  desc.add_tapered_box(at(neck * 0.5F),
                       {half, neck * 0.5F, half},
                       BuildingTaper{.top_x = k_taper, .top_z = k_taper},
                       style.trim);
  add_crown(desc,
            style.head,
            {.foot = at(neck),
             .half_x = half * k_taper,
             .half_z = half * k_taper,
             .height = crown,
             .flare = r * 0.50F},
            style.trim);
}

void add_yard_wall(BuildingArchetypeDesc& desc,
                   const Style& style,
                   const YardWall& wall) {
  const float head = wall.half * 0.78F;
  const float coping = wall.half * 0.66F;
  const float base = wall.half * 1.18F;
  const float shoulder = wall.broken ? wall.top : wall.top - coping;
  const float socle = std::min(wall.half, shoulder * 0.5F);
  const auto at = [&](float out, float up) {
    return QVector2D(wall.across + out, up);
  };
  const ExtrusionRun run{wall.axis, wall.from, wall.to};
  {
    BuildingPartMaterial const plaster(desc, k_building_material_limewash);
    desc.add_palette_extrusion({at(-wall.half, 0.0F),
                                at(wall.half, 0.0F),
                                at(head, shoulder),
                                at(-head, shoulder)},
                               run,
                               k_wall_slot);
  }
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  desc.add_extrusion({at(-base, 0.0F),
                      at(base, 0.0F),
                      at(base, socle * 0.82F),
                      at(wall.half, socle),
                      at(-wall.half, socle),
                      at(-base, socle * 0.82F)},
                     run,
                     style.socle);
  if (!wall.broken) {
    desc.add_extrusion(
        Outline::heap(at(0.0F, shoulder), head * 1.38F, coping), run, style.trim);
  }
}

void add_flue(BuildingArchetypeDesc& desc, const Style& style, const Flue& flue) {
  constexpr QVector3D k_soot{0.15F, 0.12F, 0.10F};
  const float walls = flue.top - flue.crown;
  const QVector3D& foot = flue.foot;
  {
    BuildingPartMaterial const plaster(desc, k_building_material_limewash);
    desc.add_palette_box({foot.x(), (foot.y() + walls) * 0.5F, foot.z()},
                         {flue.half, (walls - foot.y()) * 0.5F, flue.half},
                         k_wall_slot);
  }
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  add_crown(desc,
            style.head,
            {.foot = {foot.x(), walls, foot.z()},
             .half_x = flue.half,
             .half_z = flue.half,
             .height = flue.crown,
             .flare = flue.flare},
            style.trim);
  const float mouth = flue.half * 0.58F;
  desc.add_box({foot.x(), flue.top - 0.002F, foot.z()}, {mouth, 0.008F, mouth}, k_soot);
}

void add_footing(BuildingArchetypeDesc& desc,
                 const Style& style,
                 const Footing& footing) {
  constexpr float k_worn = 0.016F;
  constexpr float k_batter = 0.014F;
  constexpr float k_deep = 0.20F;
  const float upper = footing.walls + 0.040F;
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  const auto course = [&](float half, float foot, float top, const QVector3D& color) {
    const float height = top - foot;
    BuildingOutline section{{-k_deep, height}, {-k_deep, 0.0F}, {0.0F, 0.0F}};
    const BuildingOutline edge = Outline::arc(
        {-k_batter - k_worn, height - k_worn}, {k_worn, k_worn}, 0.0F, 90.0F, 4);
    section.insert(section.end(), edge.begin(), edge.end());
    add_ring(desc, section, {0.0F, foot, 0.0F}, half, half, color);
  };
  course(footing.half, 0.0F, footing.step, style.stone_shade);
  course(upper, footing.step - 0.004F, footing.top, style.socle);
  // The floor, for whoever looks in from above.
  const float inside = footing.walls - 0.06F;
  desc.add_box(
      {0.0F, footing.top - 0.015F, 0.0F}, {inside, 0.012F, inside}, style.paving);

  constexpr float k_cheek = 0.17F;
  constexpr float k_tread = 0.075F;
  const float front = footing.half + 0.040F;
  const float rise = footing.top / 3.0F;
  float back = footing.walls;
  for (int i = 0; i < 2; ++i) {
    const auto down = static_cast<float>(i);
    const float reach = front + 0.025F + (k_tread * 1.8F * down);
    const float level = footing.top - (rise * (down + 1.0F));
    desc.add_box({0.0F, level * 0.5F, (back + reach) * 0.5F},
                 {footing.way + (0.004F * down), level * 0.5F, (reach - back) * 0.5F},
                 style.trim);
    back = reach;
  }
  const float head = footing.top + 0.06F;
  BuildingOutline cheek{
      {footing.walls - 0.02F, head}, {footing.walls - 0.02F, 0.0F}, {front, 0.0F}};
  const BuildingOutline edge =
      Outline::arc({front - 0.03F, head - 0.03F}, {0.03F, 0.03F}, 0.0F, 90.0F, 4);
  cheek.insert(cheek.end(), edge.begin(), edge.end());
  for (const float side : {-1.0F, 1.0F}) {
    const float inner = side * footing.way;
    const float outer = side * (footing.way + k_cheek);
    desc.add_extrusion(
        cheek, {0, std::min(inner, outer), std::max(inner, outer)}, style.stone);
  }
  Motif::add_fire_bowl(desc,
                       {-(footing.way + (k_cheek * 0.5F)), head, front - 0.095F},
                       style.punic(),
                       0.86F);
}

void add_corners(BuildingArchetypeDesc& desc,
                 const Style& style,
                 const Corners& corners) {
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  // They end under the top of the walls they stand on.
  constexpr float k_under = 0.003F;
  const float half = (corners.width + corners.proud) * 0.5F;
  const float at_x = corners.half_x + corners.proud - half;
  const float at_z = corners.half_z + corners.proud - half;
  for (const float side : {-1.0F, 1.0F}) {
    const float height =
        (side < 0.0F ? corners.left_top : corners.right_top) - corners.foot - k_under;
    for (const float front : {-1.0F, 1.0F}) {
      desc.add_box({corners.middle.x() + (side * at_x),
                    corners.foot + (height * 0.5F),
                    corners.middle.y() + (front * at_z)},
                   {half, height * 0.5F, half},
                   style.trim);
    }
  }
}

void add_roof_room(BuildingArchetypeDesc& desc,
                   const Style& style,
                   const Game::Visuals::Town::Block& room,
                   float deck,
                   float door) {
  constexpr float k_in = 0.045F;
  constexpr float k_crown = 0.10F;
  const float walls = room.top - k_crown;
  const float half_x = room.half_x - k_in;
  const float half_z = room.half_z - k_in;
  {
    BuildingPartMaterial const plaster(desc, k_building_material_limewash);
    desc.add_palette_box({room.x, deck + (walls * 0.5F), room.z},
                         {half_x, walls * 0.5F, half_z},
                         k_wall_slot);
  }
  {
    BuildingPartMaterial const stone(desc, k_building_material_stone);
    add_crown(desc,
              style.head,
              {.foot = {room.x, deck + walls, room.z},
               .half_x = half_x,
               .half_z = half_z,
               .height = k_crown,
               .flare = k_in - 0.006F},
              style.trim);
  }
  add_window(desc,
             style,
             {.at = room.x + door,
              .half = 0.10F,
              .sill = deck,
              .top = deck + std::min(0.36F, walls - 0.05F),
              .face = room.z + half_z,
              .frame = 0.030F,
              .proud = 0.018F,
              .shut = true});
}

void add_roof_shade(BuildingArchetypeDesc& desc,
                    const Style& style,
                    const Game::Visuals::Town::Block& shade,
                    float deck) {
  // It is tied above where it hangs, and its middle hangs at the top of the shade.
  const float high = deck + shade.top + 0.055F;
  const Awning awning{
      .x0 = shade.x - shade.half_x + 0.02F,
      .x1 = shade.x + shade.half_x - 0.02F,
      .back = {shade.z - shade.half_z + 0.02F, high},
      .front = {shade.z + shade.half_z - 0.03F, high - 0.045F},
      .sag = 0.075F,
      .fall = 0.055F,
      .seed = static_cast<int>(
          std::lround(std::abs((shade.x * 37.0F) + (shade.z * 91.0F) + deck) * 10.0F)),
      .dyed = true};
  {
    BuildingPartLabel const label(desc, "shade");
    add_awning(desc, awning);
  }
  BuildingPartLabel const label(desc, "shade_posts");
  add_awning_poles(desc, style, awning, deck, true);
}

void add_room(BuildingArchetypeDesc& desc, const Room& room) {
  BuildingPartMaterial const plaster(desc, k_building_material_limewash);
  constexpr float k_skin = 0.012F;
  const float back = room.front - (room.out * room.depth);
  const float middle_x = (room.x0 + room.x1) * 0.5F;
  const float half_x = (room.x1 - room.x0) * 0.5F;
  const float middle_y = (room.foot + room.top) * 0.5F;
  const float half_y = (room.top - room.foot) * 0.5F;
  const float middle_z = (room.front + back) * 0.5F;
  if (!room.through) {
    desc.add_box({middle_x, middle_y, back}, {half_x, half_y, k_skin}, k_deep_shade);
  }
  for (const float side : {-1.0F, 1.0F}) {
    desc.add_box({middle_x + (side * half_x), middle_y, middle_z},
                 {k_skin, half_y, room.depth * 0.5F},
                 k_shade);
  }
  desc.add_box({middle_x, room.foot + 0.004F, middle_z},
               {half_x, 0.004F, room.depth * 0.5F},
               k_shade * 1.35F);
  desc.add_box({middle_x, room.top, middle_z},
               {half_x, k_skin, room.depth * 0.5F},
               k_deep_shade);
}

void add_plank_door(BuildingArchetypeDesc& desc,
                    const Outline::Opening& opening,
                    float foot,
                    float z,
                    float out,
                    const QVector3D& timber,
                    int seed,
                    BuildingStateMask states) {
  BuildingPartMaterial const wood(desc, k_building_material_wood);
  const float width = opening.to - opening.from;
  const int planks = std::max(3, static_cast<int>(std::lround(width / 0.10F)));
  const float plank = width / static_cast<float>(planks);
  const float height = opening.top - foot;
  for (int i = 0; i < planks; ++i) {
    desc.add_box({opening.from + (plank * (static_cast<float>(i) + 0.5F)),
                  foot + (height * 0.5F),
                  z},
                 {(plank * 0.5F) - 0.003F, height * 0.5F, 0.012F},
                 weathered(timber, seed + i, 0.07F),
                 states);
  }
  for (const float share : {0.20F, 0.74F}) {
    desc.add_box({(opening.from + opening.to) * 0.5F,
                  foot + (height * share),
                  z + (out * 0.018F)},
                 {width * 0.5F, height * 0.045F, 0.010F},
                 timber * 0.70F,
                 states);
  }
}

void add_heap(BuildingArchetypeDesc& desc,
              const QVector3D& foot,
              float radius,
              float height,
              const QVector3D& color) {
  BuildingPartMaterial const plant(desc, k_building_material_plant);
  desc.add_axial_mesh(
      heap_mesh, foot, foot + QVector3D(0.0F, height, 0.0F), radius, color);
}

void add_straw(BuildingArchetypeDesc& desc,
               const QVector3D& middle,
               const QVector2D& half,
               const QVector3D& color,
               int seed) {
  constexpr int k_points = 18;
  BuildingOutline patch;
  for (int i = 0; i < k_points; ++i) {
    const float angle = 2.0F * std::numbers::pi_v<float> * static_cast<float>(i) /
                        static_cast<float>(k_points);
    const float ragged = 0.80F + (0.28F * decay_hash((seed * 31) + i));
    patch.emplace_back(middle.x() + (half.x() * ragged * std::cos(angle)),
                       middle.z() + (half.y() * ragged * std::sin(angle)));
  }
  BuildingPartMaterial const plant(desc, k_building_material_plant);
  desc.add_extrusion(patch, {1, middle.y(), middle.y() + 0.007F}, color);
}

auto awning_sheet(const Awning& awning) -> BuildingSheet {
  const float width = awning.x1 - awning.x0;
  // Tied by hand: no two corners hang at the same height.
  const auto uneven = [&](int corner) {
    return (decay_hash((awning.seed * 5) + corner) - 0.5F) * 0.045F *
           std::min(1.0F, width);
  };
  return {.back_from = {awning.x0, awning.back.y(), awning.back.x()},
          .back_to = {awning.x1, awning.back.y(), awning.back.x()},
          .front_from = {awning.x0, awning.front.y() + uneven(1), awning.front.x()},
          .front_to = {awning.x1, awning.front.y() + uneven(2), awning.front.x()},
          .sag = awning.sag,
          .droop = awning.sag * 0.55F,
          .fall = awning.fall,
          .ripple = std::min(0.014F, awning.sag * 0.20F),
          .folds = std::max(2, static_cast<int>(std::lround(width / 0.22F))),
          .ties = awning.ties,
          .seed = awning.seed,
          .dyed = awning.dyed};
}

void add_awning(BuildingArchetypeDesc& desc,
                const Awning& awning,
                BuildingStateMask states) {
  desc.add_palette_cloth(awning_sheet(awning), awning.cloth_slot, states);
}

void add_tent_pole(BuildingArchetypeDesc& desc,
                   const Style& style,
                   const TentPole& pole,
                   BuildingStateMask states) {
  const QVector3D lean(pole.lean.x(), 0.0F, pole.lean.y());
  const QVector3D foot = QVector3D(pole.tie.x(), pole.ground, pole.tie.z()) + lean;
  const QVector3D way = (pole.tie - foot).normalized();
  {
    BuildingPartMaterial const wood(desc, k_building_material_wood);
    desc.add_axial_mesh(rough_pole_mesh,
                        foot,
                        pole.tie + (way * pole.radius * 2.6F),
                        pole.radius,
                        style.timber_dark,
                        states);
  }
  BuildingPartMaterial const rope(desc, k_building_material_cloth);
  constexpr QVector3D k_rope{0.62F, 0.45F, 0.24F};
  desc.add_axial_mesh(lashing_mesh,
                      pole.tie - (way * pole.radius * 1.9F),
                      pole.tie + (way * pole.radius * 0.9F),
                      pole.radius * 1.28F,
                      k_rope,
                      states);
}

void add_awning_poles(BuildingArchetypeDesc& desc,
                      const Style& style,
                      const Awning& awning,
                      float ground,
                      bool behind,
                      BuildingStateMask states) {
  const BuildingSheet sheet = awning_sheet(awning);
  const float out = awning.front.x() > awning.back.x() ? 1.0F : -1.0F;
  // The front poles are drawn outwards by their own weight.
  for (const QVector3D& tie : building_sheet_ties(sheet)) {
    const float aside = tie.x() > (awning.x0 + awning.x1) * 0.5F ? 1.0F : -1.0F;
    add_tent_pole(
        desc,
        style,
        {.tie = tie, .ground = ground, .lean = {aside * 0.018F, out * 0.022F}},
        states);
  }
  if (!behind) {
    return;
  }
  for (const QVector3D& tie : {sheet.back_from, sheet.back_to}) {
    add_tent_pole(desc, style, {.tie = tie, .ground = ground}, states);
  }
}

} // namespace Render::GL::Dress
