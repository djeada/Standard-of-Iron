#include "render/entity/town_palette.h"

#include <span>

#include "render/entity/building_decay.h"
#include "render/entity/home_renderer_common.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/entity/town_dress.h"
#include "render/math/math_utils.h"

namespace Render::GL {
namespace {

using Render::Geom::clamp_vec_01;

namespace Rome = Roman::BuildingPalette;
namespace Punic = Carthage::BuildingPalette;

// Neighbouring lots vary in lime wash and cloth, but share their city's trim.
constexpr std::array<QVector3D, 7> k_roman_washes{Rome::k_plaster,
                                                  QVector3D(0.92F, 0.675F, 0.39F),
                                                  QVector3D(0.91F, 0.59F, 0.405F),
                                                  Rome::k_marble,
                                                  Rome::k_limestone,
                                                  QVector3D(0.944F, 0.834F, 0.652F),
                                                  QVector3D(0.817F, 0.561F, 0.36F)};
constexpr std::array<QVector3D, 5> k_roman_accents{Rome::k_blue_accent,
                                                   Rome::k_terracotta,
                                                   Rome::k_cedar_dark,
                                                   Rome::k_blue_light,
                                                   Rome::k_terracotta_dark};
constexpr std::array<QVector3D, 5> k_roman_cloths{Rome::k_blue_light,
                                                  Rome::k_gold,
                                                  Rome::k_blue_accent,
                                                  Rome::k_marble,
                                                  QVector3D(0.79F, 0.215F, 0.12F)};
// White lime stands next to ochre, rose and clay, so a street of flat roofs is not one
// block of sand.
constexpr std::array<QVector3D, 9> k_punic_washes{Punic::k_plaster,
                                                  QVector3D(0.92F, 0.66F, 0.36F),
                                                  Punic::k_sandstone_light,
                                                  QVector3D(0.90F, 0.585F, 0.43F),
                                                  QVector3D(0.95F, 0.89F, 0.76F),
                                                  QVector3D(0.96F, 0.77F, 0.47F),
                                                  Punic::k_plaster,
                                                  QVector3D(0.79F, 0.50F, 0.33F),
                                                  QVector3D(0.93F, 0.80F, 0.60F)};
// Murex purple as it dries on a wall: deep, not the bright dye of a new cloak.
constexpr QVector3D k_murex{0.33F, 0.12F, 0.30F};
constexpr std::array<QVector3D, 5> k_punic_accents{Punic::k_teal,
                                                   k_murex,
                                                   Punic::k_teal_dark,
                                                   Punic::k_bronze,
                                                   QVector3D(0.033F, 0.50F, 0.495F)};
constexpr std::array<QVector3D, 5> k_punic_cloths{k_murex,
                                                  Punic::k_teal,
                                                  Punic::k_saffron,
                                                  Punic::k_teal_dark,
                                                  Punic::k_sandstone_light};

auto pick(std::span<const QVector3D> washes,
          std::span<const QVector3D> accents,
          std::span<const QVector3D> cloths,
          float wash_jitter,
          const QVector3D& team,
          std::uint32_t seed,
          BuildingState state) -> TownPalette {
  const int decay_seed = static_cast<int>(seed & 0xFFFFU);
  const QVector3D wash = washes[home_tint_pick(seed, washes.size())] *
                         (1.0F + (home_tint_jitter(seed) * wash_jitter));
  const QVector3D accent = accents[home_tint_pick(seed ^ 0x9E3779B9U, accents.size())] *
                           (1.0F + (home_tint_jitter(seed ^ 0x51ED27U) * 0.08F));
  const QVector3D cloth = cloths[home_tint_pick(seed ^ 0x7F4A7C15U, cloths.size())];
  return {clamp_vec_01(team),
          decayed_color(clamp_vec_01(wash), state, decay_seed),
          decayed_color(clamp_vec_01(accent), state, decay_seed + 1),
          decayed_color(cloth, state, decay_seed + 2)};
}

} // namespace

auto roman_town_palette(const QVector3D& team,
                        std::uint32_t seed,
                        BuildingState state) -> TownPalette {
  return pick(
      k_roman_washes, k_roman_accents, k_roman_cloths, 0.07F, team, seed, state);
}

auto carthage_town_palette(const QVector3D& team,
                           std::uint32_t seed,
                           BuildingState state) -> TownPalette {
  return pick(
      k_punic_washes, k_punic_accents, k_punic_cloths, 0.05F, team, seed, state);
}

namespace Dress {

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

} // namespace Dress

} // namespace Render::GL
