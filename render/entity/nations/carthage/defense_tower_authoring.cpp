#include "render/entity/nations/carthage/defense_tower_authoring.h"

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
#include "render/entity/garrison_facade.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/geom/primitives.h"
#include "render/math/math_utils.h"

namespace Render::GL::Carthage {

using namespace defense_tower_detail;

namespace {

// A Punic watchtower: a whitewashed shaft leaning in over a sandstone foot,
// a glazed band, an Egyptian gorge cornice and a crown of rounded merlons.
constexpr float k_foot_y = 0.30F;
constexpr float k_foot_half = 0.94F;
constexpr float k_batter = 0.113F;
constexpr float k_dado_top = 0.92F;

auto half_at(float y) -> float {
  return k_foot_half - (y - k_foot_y) * k_batter;
}

void add_shaft(BuildingArchetypeDesc& desc,
               float low,
               float high,
               const QVector3D& color) {
  const float lean = half_at(high) / half_at(low);
  desc.add_tapered_box(QVector3D(0.0F, (low + high) * 0.5F, 0.0F),
                       QVector3D(half_at(low), (high - low) * 0.5F, half_at(low)),
                       BuildingTaper{.top_x = lean, .top_z = lean},
                       color);
}

auto build_tower_desc_impl(BuildingState state) -> BuildingArchetypeDesc {
  TowerPalette const c = make_palette(QVector3D(1.0F, 1.0F, 1.0F));
  BuildingArchetypeDesc desc("carthage_defense_tower");

  const bool damaged = state == BuildingState::Damaged;
  const bool destroyed = state == BuildingState::Destroyed;
  namespace Tower = Game::Visuals::Town::TowerLot;
  const float shaft_top =
      destroyed ? 1.16F : (damaged ? 1.92F : Tower::k_punic_shaft_top);
  constexpr float k_cornice = Tower::k_punic_cornice;
  const float deck_top = shaft_top + k_cornice + 0.07F;

  desc.add_box(
      QVector3D(0.0F, 0.04F, 0.0F), QVector3D(1.24F, 0.04F, 1.24F), c.stone_dark);
  desc.add_box(
      QVector3D(0.0F, 0.19F, 0.0F), QVector3D(1.10F, 0.11F, 1.10F), c.stone_base);

  add_shaft(desc, k_foot_y, k_dado_top, c.stone_base);
  add_shaft(desc, k_dado_top, shaft_top, c.stone_light);

  if (!destroyed) {
    Garrison::add_door(desc,
                       {0, k_foot_y, k_foot_half + .008F},
                       .21F,
                       .69F,
                       c.stone_base,
                       c.wood,
                       c.bronze);
    // The sign of Tanit hangs on an upright pier, clear of the leaning wall.
    const float pier_face = half_at(k_dado_top) + 0.012F;
    constexpr float k_pier_depth = 0.20F;
    desc.add_box(
        QVector3D(0.0F, (k_dado_top + shaft_top) * 0.5F, pier_face - k_pier_depth),
        QVector3D(0.47F, (shaft_top - k_dado_top) * 0.5F, k_pier_depth),
        c.stone_light);
    add_punic_tanit_relief(desc,
                           QVector3D(0.0F, damaged ? 1.42F : 1.58F, pier_face),
                           BuildingFacadePlane::XY,
                           damaged ? 0.58F : 0.72F,
                           BuildingPalette::k_saffron,
                           BuildingPalette::k_teal_dark);

    // Slits lie back against the batter on the three plain faces.
    const float slit_y = damaged ? 1.22F : 1.36F;
    const float tilt = std::atan(k_batter) * 180.0F / std::numbers::pi_v<float>;
    const float reach = half_at(slit_y) + 0.004F;
    const QVector3D dark = c.brick_dark * 0.5F;
    desc.add_rotated_box(
        {0.0F, slit_y, -reach}, {0.05F, 0.19F, 0.008F}, {tilt, 0, 0}, dark);
    for (const float side : {-1.0F, 1.0F}) {
      desc.add_rotated_box({side * reach, slit_y, 0.0F},
                           {0.008F, 0.19F, 0.05F},
                           {0, 0, side * tilt},
                           dark);
    }

    // A projecting sill sits under each slit, clear of the leaning face.
    const float sill = slit_y - .216F;
    const float edge = half_at(sill) + .008F;
    desc.add_box({0, sill, -edge}, {.096F, .025F, .033F}, c.stone_base);
    for (float side : {-1.F, 1.F}) {
      desc.add_box({side * edge, sill, 0}, {.033F, .025F, .096F}, c.stone_base);
    }

    const float band_low = shaft_top - 0.26F;
    desc.add_box(
        QVector3D(0.0F, band_low + 0.115F, 0.0F),
        QVector3D(half_at(band_low) + 0.008F, 0.115F, half_at(band_low) + 0.008F),
        BuildingPalette::k_teal);
    desc.add_box(
        QVector3D(0.0F, shaft_top - 0.012F, 0.0F),
        QVector3D(half_at(band_low) + 0.02F, 0.022F, half_at(band_low) + 0.02F),
        BuildingPalette::k_saffron);

    constexpr float k_flare = 0.19F;
    const float crown = half_at(shaft_top) + k_flare;
    Battlement::add_cavetto_cornice(desc,
                                    QVector3D(0.0F, shaft_top, 0.0F),
                                    half_at(shaft_top),
                                    half_at(shaft_top),
                                    k_cornice,
                                    k_flare,
                                    c.stone_light);
    constexpr float k_wall = 0.085F;
    desc.add_box(QVector3D(0.0F, deck_top - 0.035F, 0.0F),
                 QVector3D(crown - k_wall * 2.0F, 0.035F, crown - k_wall * 2.0F),
                 c.stone_base);
    Battlement::add_parapet(
        desc,
        Battlement::Crenel::Rounded,
        Battlement::Parapet{.center = QVector3D(0.0F, shaft_top + k_cornice, 0.0F),
                            .half_x = crown,
                            .half_z = crown,
                            .wall_thickness = k_wall,
                            .breast_height = 0.13F,
                            .merlon_height = 0.27F,
                            .merlon_half_length = 0.21F,
                            .corner_half = Tower::k_punic.corner_half,
                            .colors = {c.stone_light, c.stone_light},
                            .fallen = damaged ? 0b0010'0100'1001U : 0U});
    {
      BuildingPartMaterial const timber(desc, k_building_material_wood);
      desc.add_cylinder({0.0F, deck_top, 0.0F},
                        {0.0F, (damaged ? 2.50F : 2.94F) + 0.03F, 0.0F},
                        0.07F,
                        c.wood_dark);
    }
  }

  add_broken_rim(desc,
                 BrokenRim{.center = QVector3D(0.0F, shaft_top - 0.10F, 0.0F),
                           .color = c.stone_light,
                           .radius = half_at(shaft_top) * 0.86F,
                           .chunk_half = 0.14F,
                           .rise = 0.13F,
                           .count = 7,
                           .seed = 397});

  add_ruin_dressing(desc,
                    RuinDressing{.extent = QVector3D(0.98F, 0.0F, 0.98F),
                                 .apron_extent = QVector3D(1.46F, 0.0F, 1.46F),
                                 .stone = c.stone_base,
                                 .stone_dark = c.stone_dark,
                                 .timber = c.wood_dark,
                                 .ground_y = 0.34F,
                                 .scale = 0.95F,
                                 .seed = 397});

  if (!destroyed) {
    const Motif::Setter set(desc, state);
    for (float x : {-0.47F, 0.47F}) {
      Motif::add_punic_incense_stand(desc, set.at(x, 1.02F, 0.8F), 0.94F);
    }
    if (!damaged) {
      for (float corner : {-0.58F, 0.58F}) {
        Motif::add_punic_incense_stand(desc, {corner, deck_top, corner}, 0.94F);
      }
    }
  }
  return desc;
}

} // namespace

auto build_tower_desc(BuildingState state) -> BuildingArchetypeDesc {
  return build_tower_desc_impl(state);
}

} // namespace Render::GL::Carthage
