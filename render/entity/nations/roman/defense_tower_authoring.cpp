#include "render/entity/nations/roman/defense_tower_authoring.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "game/core/component.h"
#include "game/visuals/town_layout.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_battlements.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/roman/building_architecture.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/geom/primitives.h"
#include "render/math/math_utils.h"

namespace Render::GL::Roman {

using namespace defense_tower_detail;

namespace {

// A Roman watchtower: squared ashlar on a stepped foot, one marble string
// course, a plain cornice, capped merlons and a tiled roof over the lookout.
auto build_tower_desc_impl(BuildingState state) -> BuildingArchetypeDesc {
  TowerPalette const c = make_palette(QVector3D(1.0F, 1.0F, 1.0F));
  BuildingArchetypeDesc desc("roman_defense_tower");

  const bool damaged = state == BuildingState::Damaged;
  const bool destroyed = state == BuildingState::Destroyed;

  namespace Tower = Game::Visuals::Town::TowerLot;
  const float shaft_top =
      destroyed ? 1.56F : (damaged ? 2.50F : Tower::k_roman_shaft_top);
  constexpr float k_shaft_half = 0.74F;
  constexpr float k_shaft_foot = 0.52F;
  constexpr float k_crown = Tower::k_roman_crown;
  const float deck_top = shaft_top + 0.17F;

  desc.add_box(
      QVector3D(0.0F, 0.04F, 0.0F), QVector3D(1.30F, 0.04F, 1.30F), c.limestone_dark);
  desc.add_box(
      QVector3D(0.0F, 0.19F, 0.0F), QVector3D(1.16F, 0.11F, 1.16F), c.limestone);
  Battlement::add_battered_block(desc,
                                 QVector3D(0.0F, 0.30F, 0.0F),
                                 0.96F,
                                 0.96F,
                                 k_shaft_foot - 0.30F,
                                 0.96F - (k_shaft_half + 0.03F),
                                 c.limestone_shade);

  constexpr int k_courses = 6;
  const float course_height =
      (shaft_top - k_shaft_foot) / static_cast<float>(k_courses);
  for (int i = 0; i < k_courses; ++i) {
    const float y0 = k_shaft_foot + course_height * static_cast<float>(i);
    const float course_half = (i % 2) == 0 ? k_shaft_half : k_shaft_half * 0.992F;
    desc.add_box(QVector3D(0.0F, y0 + (course_height + 0.005F) * 0.5F, 0.0F),
                 QVector3D(course_half, (course_height + 0.005F) * 0.5F, course_half),
                 weathered(c.limestone, i + 31, 0.045F));
  }

  if (!destroyed) {
    const float belt = k_shaft_foot + (shaft_top - k_shaft_foot) * 0.40F;
    desc.add_box(QVector3D(0.0F, belt + 0.03F, 0.0F),
                 QVector3D(k_shaft_half + 0.035F, 0.03F, k_shaft_half + 0.035F),
                 c.marble);

    const auto slit =
        [&desc](const QVector3D& centre, const QVector3D& half, const QVector3D& col) {
          desc.add_box(centre, half, col, BuildingStateMask::All);
        };
    add_embrasures(slit,
                   belt - 0.28F,
                   k_shaft_half - 0.004F,
                   QVector3D(0.035F, 0.17F, 0.012F),
                   c.limestone_dark * 0.45F);
    add_embrasures(slit,
                   shaft_top - 0.42F,
                   k_shaft_half - 0.004F,
                   QVector3D(0.035F, 0.14F, 0.012F),
                   c.limestone_dark * 0.45F);

    // The cornice swells out of the shaft to carry the lookout.
    desc.add_tapered_box(
        QVector3D(0.0F, shaft_top + 0.01F, 0.0F),
        QVector3D(k_crown - 0.03F, 0.09F, k_crown - 0.03F),
        BuildingTaper{.bottom_x = (k_shaft_half + 0.01F) / (k_crown - 0.03F),
                      .bottom_z = (k_shaft_half + 0.01F) / (k_crown - 0.03F)},
        c.limestone);
    desc.add_box(QVector3D(0.0F, deck_top - 0.035F, 0.0F),
                 QVector3D(k_crown, 0.035F, k_crown),
                 c.marble);
    constexpr float k_wall = 0.09F;
    desc.add_box(QVector3D(0.0F, deck_top + 0.006F, 0.0F),
                 QVector3D(k_crown - k_wall * 2.0F, 0.006F, k_crown - k_wall * 2.0F),
                 c.limestone_shade);
    Battlement::add_parapet(
        desc,
        Battlement::Crenel::Capped,
        Battlement::Parapet{.center = QVector3D(0.0F, deck_top, 0.0F),
                            .half_x = k_crown,
                            .half_z = k_crown,
                            .wall_thickness = k_wall,
                            .breast_height = 0.12F,
                            .merlon_height = 0.30F,
                            .merlon_half_length = 0.23F,
                            .corner_half = Tower::k_roman.corner_half,
                            .colors = {c.limestone, c.marble},
                            .fallen = damaged ? 0b0100'0010'0101U : 0U});

    if (!damaged) {
      constexpr auto shelter = Tower::k_roman_shelter;
      constexpr float roof_y = shelter.eave;
      const float post_offset = k_crown - k_wall * 2.0F - 0.085F;
      BuildingPartMaterial const timber(desc, k_building_material_wood);
      for (const float px : {-post_offset, post_offset}) {
        for (const float pz : {-post_offset, post_offset}) {
          const float post_top = roof_y - 0.03F;
          desc.add_box(QVector3D(px, (deck_top + post_top) * 0.5F, pz),
                       QVector3D(0.07F, (post_top - deck_top) * 0.5F, 0.07F),
                       c.cedar_dark,
                       BuildingStateMask::Normal);
        }
      }
      desc.add_box(QVector3D(0.0F, shelter.bottom + 0.03F, 0.0F),
                   QVector3D(1.08F, 0.03F, 1.08F),
                   c.cedar_dark,
                   BuildingStateMask::Normal);
      add_tiled_hip_roof(desc,
                         QVector3D(0.0F, roof_y, 0.0F),
                         shelter.half,
                         shelter.half,
                         shelter.rise,
                         BuildingStateMask::Normal);
    }
  }

  if (!destroyed) {
    add_roman_aquila_relief(
        desc,
        QVector3D(0.0F, damaged ? 1.62F : 1.86F, k_shaft_half + 0.02F),
        BuildingFacadePlane::XY,
        damaged ? 0.54F : 0.68F,
        c.gold,
        c.blue_accent);
  }

  add_broken_rim(desc,
                 BrokenRim{.center = QVector3D(0.0F, shaft_top - 0.17F, 0.0F),
                           .color = c.limestone_dark,
                           .radius = k_shaft_half * 0.98F,
                           .chunk_half = 0.15F,
                           .rise = 0.13F,
                           .count = 8,
                           .seed = 353});

  add_ruin_dressing(desc,
                    RuinDressing{.extent = QVector3D(0.98F, 0.0F, 0.98F),
                                 .apron_extent = QVector3D(1.46F, 0.0F, 1.46F),
                                 .stone = c.limestone_shade,
                                 .stone_dark = c.limestone_dark,
                                 .timber = c.limestone_dark * 0.5F,
                                 .ground_y = 0.34F,
                                 .scale = 0.95F,
                                 .seed = 353});

  if (!destroyed) {
    const Motif::Setter set(desc, state);
    for (float x : {-0.47F, 0.47F}) {
      Motif::add_roman_tripod_fire(desc, set.at(x, 1.04F, 0.8F), 0.94F);
    }
  }
  return desc;
}

} // namespace

auto build_tower_desc(BuildingState state) -> BuildingArchetypeDesc {
  return build_tower_desc_impl(state);
}

} // namespace Render::GL::Roman
