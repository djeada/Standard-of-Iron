#include "render/entity/plaza_authoring.h"

#include <array>
#include <cmath>
#include <string>

#include "game/visuals/town_layout.h"
#include "render/entity/basin.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_outlines.h"
#include "render/entity/classical_column.h"
#include "render/entity/market_booth.h"
#include "render/entity/market_lot.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/entity/turned_profile.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL {
namespace {

namespace Stalls = Game::Visuals::Town::StallsLot;
namespace Fountain = Game::Visuals::Town::FountainLot;

constexpr QVector3D k_fig{0.42F, 0.16F, 0.36F};
constexpr QVector3D k_citron{0.92F, 0.76F, 0.20F};
constexpr QVector3D k_pomegranate{0.72F, 0.16F, 0.14F};
constexpr QVector3D k_olive{0.36F, 0.42F, 0.16F};
constexpr QVector3D k_grain{0.86F, 0.72F, 0.40F};
constexpr QVector3D k_spice{0.80F, 0.38F, 0.10F};

class StallsBuilder {
public:
  StallsBuilder(BuildingArchetypeDesc& desc,
                const PlazaLook& look,
                BuildingState state,
                int variant)
      : m_desc(desc)
      , m_look(look)
      , m_state(state)
      , m_variant(variant) {}

  void build() {
    add_pad();
    if (m_state == BuildingState::Destroyed) {
      add_ruin_dressing(m_desc,
                        RuinDressing{.extent = QVector3D(1.0F, 0.0F, 1.0F),
                                     .stone = m_look.dress.stone,
                                     .stone_dark = m_look.dress.socle,
                                     .timber = m_look.goods.timber_dark,
                                     .ground_y = Stalls::k_ground,
                                     .scale = 0.9F,
                                     .seed = 211 + (m_variant * 7)});
      return;
    }
    const Stalls::Pitch& pitch = Stalls::k_pitches[static_cast<std::size_t>(m_variant)];
    for (int index = 0; index < pitch.booths; ++index) {
      add_booth(pitch.booth[static_cast<std::size_t>(index)], index);
    }
    add_stores();
  }

private:
  // A paved pitch inside a flat border.
  void add_pad() {
    BuildingPartLabel const label(m_desc, "pitch");
    BuildingPartMaterial const stone(m_desc, k_building_material_stone);
    constexpr float k_half = Stalls::k_pad_half;
    constexpr float k_border = 0.10F;
    m_desc.add_box(QVector3D(0.0F, Stalls::k_ground * 0.45F, 0.0F),
                   QVector3D(k_half, Stalls::k_ground * 0.45F, k_half),
                   m_look.dress.trim);
    m_desc.add_box(
        QVector3D(0.0F, Stalls::k_ground * 0.5F, 0.0F),
        QVector3D(k_half - k_border, Stalls::k_ground * 0.5F, k_half - k_border),
        m_look.dress.paving);
  }

  void add_booth(const Stalls::Booth& at, int index) {
    BuildingPartLabel const label(m_desc, "booth");
    const MarketBooth booth{.x = at.x,
                            .z = at.z,
                            .along_z = at.along_z,
                            .front = at.front,
                            .ground = Stalls::k_ground,
                            .counter_top = Stalls::k_counter_top,
                            .eave = Stalls::k_eave,
                            .ridge = Stalls::k_ridge,
                            .half_run = Stalls::k_half_run,
                            .half_depth = Stalls::k_half_depth,
                            .cloth_slot =
                                index % 2 == 0 ? k_lot_cloth_slot : k_lot_accent_slot,
                            .dyed = index % 2 != 0,
                            .seed = 11 + (index * 7),
                            .timber = m_look.goods.timber,
                            .timber_dark = m_look.goods.timber_dark};
    add_market_booth(m_desc, booth);
    add_wares(booth, index);
  }

  // Three large things of one kind on every counter.
  void add_wares(const MarketBooth& booth, int index) {
    BuildingPartLabel const label(m_desc, "wares");
    const MarketGoodsPalette& goods = m_look.goods;
    const auto on_counter = [&](float u) {
      return booth.at(u, booth.counter_top, booth.counter_w());
    };
    struct Ware {
      float u;
      QVector3D first;
      QVector3D second;
    };
    switch ((m_variant + (index * 3)) % 3) {
    case 0:
      for (const Ware& ware : {Ware{-0.25F, k_fig, k_citron},
                               Ware{0.0F, k_pomegranate, k_fig},
                               Ware{0.25F, k_citron, k_olive}}) {
        add_market_basket(
            m_desc, on_counter(ware.u), 0.092F, goods, ware.first, ware.second);
      }
      break;
    case 1:
      for (const float u : {-0.27F, -0.09F, 0.09F, 0.27F}) {
        add_market_amphora(m_desc,
                           on_counter(u),
                           goods.clay,
                           goods.clay_dark,
                           0.72F,
                           m_look.dress.punic());
      }
      break;
    default:
      for (const Ware& ware : {Ware{-0.24F, k_grain, {}},
                               Ware{0.0F, k_spice, {}},
                               Ware{0.24F, k_olive, {}}}) {
        add_market_sack(
            m_desc, on_counter(ware.u), 0.085F, 0.115F, goods, ware.first, true);
      }
      break;
    }
  }

  // What stands on the pitch beside the booths.
  void add_stores() {
    BuildingPartLabel const label(m_desc, "stores");
    constexpr float k_ground = Stalls::k_ground;
    const MarketGoodsPalette& goods = m_look.goods;
    const auto jars = [&](float x, float z, int count, float step_x, float step_z) {
      for (int index = 0; index < count; ++index) {
        add_market_amphora(m_desc,
                           QVector3D(x + (step_x * static_cast<float>(index)),
                                     k_ground,
                                     z + (step_z * static_cast<float>(index))),
                           goods.clay,
                           goods.clay_dark,
                           1.35F,
                           m_look.dress.punic());
      }
    };
    switch (m_variant) {
    case 0:
      jars(-1.08F, -0.17F, 3, 0.0F, 0.17F);
      add_market_crate(m_desc,
                       QVector3D(1.08F, k_ground + 0.10F, 0.0F),
                       {0.13F, 0.10F, 0.18F},
                       goods,
                       true);
      break;
    case 1:
      add_market_crate(m_desc,
                       QVector3D(-0.14F, k_ground + 0.11F, 0.0F),
                       {0.17F, 0.11F, 0.15F},
                       goods,
                       true);
      jars(0.18F, -0.16F, 3, 0.0F, 0.16F);
      break;
    case 2:
      jars(-0.92F, 0.62F, 3, 0.17F, 0.04F);
      add_market_crate(m_desc,
                       QVector3D(-0.18F, k_ground + 0.10F, 0.80F),
                       {0.18F, 0.10F, 0.13F},
                       goods,
                       true);
      break;
    default:
      jars(-0.25F, -1.02F, 4, 0.17F, 0.0F);
      add_market_sack(m_desc,
                      QVector3D(-0.16F, k_ground, 1.02F),
                      0.12F,
                      0.24F,
                      goods,
                      k_grain,
                      false);
      add_market_sack(m_desc,
                      QVector3D(0.12F, k_ground, 1.05F),
                      0.11F,
                      0.18F,
                      goods,
                      k_spice,
                      true);
      break;
    }
  }

  BuildingArchetypeDesc& m_desc;
  const PlazaLook& m_look;
  BuildingState m_state;
  int m_variant;
};

auto fountain_bowl() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("plaza/bowl"), [] {
        constexpr std::array<ProfileRing, 11> rings{{
            {0, .31F},
            {.12F, .32F},
            {.27F, .50F},
            {.44F, .78F},
            {.66F, .93F},
            {.81F, .96F},
            {.84F, 1},
            {.96F, 1},
            {1, .95F},
            {1, .86F},
            {.56F, .62F},
        }};
        return turned_profile(rings, 20);
      });
  return mesh;
}

// How far the water stands below the lip it runs over.
constexpr float k_below_lip = 0.020F;

// Rome sets a round bowl on a column.
void add_bowl(BuildingArchetypeDesc& desc, const Dress::Style& dress) {
  constexpr float k_top = Fountain::k_bowl_top;
  desc.add_box({0.0F, Fountain::k_basin_top - 0.04F, 0.0F},
               {Fountain::k_pier_half + 0.07F, 0.05F, Fountain::k_pier_half + 0.07F},
               dress.stone);
  desc.add_axial_mesh(Column::shaft,
                      {0.0F, Fountain::k_step_top, 0.0F},
                      {0.0F, k_top - 0.24F, 0.0F},
                      Fountain::k_pier_half,
                      dress.trim);
  desc.add_axial_mesh(fountain_bowl,
                      {0.0F, k_top - 0.25F, 0.0F},
                      {0.0F, k_top, 0.0F},
                      Fountain::k_bowl_radius + 0.015F,
                      dress.trim);
  Basin::add_round_pool(desc,
                        {0.0F, k_top - k_below_lip, 0.0F},
                        Fountain::k_bowl_radius + 0.015F,
                        dress.trim * 0.62F);
}

// Carthage flares a battered pier into a square one, as it crowns its walls.
void add_tray(BuildingArchetypeDesc& desc, const Dress::Style& dress) {
  constexpr float k_neck = 0.16F;
  constexpr float k_height = 0.26F;
  constexpr float k_reach = Fountain::k_bowl_radius - k_neck;
  constexpr float k_foot = Fountain::k_bowl_top - k_height;
  constexpr float k_floor = k_height - 0.045F;
  constexpr float k_rim = 0.045F;
  desc.add_tapered_box({0.0F, (Fountain::k_step_top + k_foot) * 0.5F, 0.0F},
                       {Fountain::k_pier_half + 0.05F,
                        (k_foot - Fountain::k_step_top) * 0.5F,
                        Fountain::k_pier_half + 0.05F},
                       BuildingTaper{.top_x = k_neck / (Fountain::k_pier_half + 0.05F),
                                     .top_z = k_neck / (Fountain::k_pier_half + 0.05F)},
                       dress.trim);
  BuildingOutline section{{-k_neck, k_floor}, {-k_neck, 0.0F}};
  const BuildingOutline hollow =
      Outline::arc({k_reach, 0.0F}, {-k_reach, k_height * 0.70F}, 0.0F, 90.0F, 9);
  section.insert(section.end(), hollow.begin(), hollow.end());
  section.push_back({k_reach + 0.012F, k_height * 0.70F});
  section.push_back({k_reach + 0.012F, k_height});
  section.push_back({k_reach - k_rim, k_height});
  section.push_back({k_reach - k_rim, k_floor});
  Dress::add_ring(desc, section, {0.0F, k_foot, 0.0F}, k_neck, k_neck, dress.trim);
  constexpr float k_water_half = k_neck + k_reach - k_rim;
  Basin::add_pool(desc,
                  {0.0F, Fountain::k_bowl_top - k_below_lip, 0.0F},
                  k_water_half,
                  k_water_half,
                  dress.trim * 0.62F);
}

void add_fountain(BuildingArchetypeDesc& desc,
                  const PlazaLook& look,
                  BuildingState state) {
  const bool standing = state != BuildingState::Destroyed;
  {
    BuildingPartLabel const label(desc, "steps");
    BuildingPartMaterial const stone(desc, k_building_material_stone);
    desc.add_box(QVector3D(0.0F, Fountain::k_step_top * 0.25F, 0.0F),
                 QVector3D(Fountain::k_step_half,
                           Fountain::k_step_top * 0.25F,
                           Fountain::k_step_half),
                 look.dress.stone_shade);
    desc.add_box(QVector3D(0.0F, Fountain::k_step_top * 0.5F, 0.0F),
                 QVector3D(Fountain::k_step_half - 0.12F,
                           Fountain::k_step_top * 0.5F,
                           Fountain::k_step_half - 0.12F),
                 look.dress.stone);
  }
  if (!standing) {
    add_ruin_dressing(desc,
                      RuinDressing{.extent = QVector3D(0.8F, 0.0F, 0.8F),
                                   .stone = look.dress.stone,
                                   .stone_dark = look.dress.socle,
                                   .timber = look.dress.socle,
                                   .ground_y = Fountain::k_step_top,
                                   .scale = 1.0F,
                                   .seed = 97});
    return;
  }
  constexpr float k_height = Fountain::k_basin_top + 0.026F - Fountain::k_step_top;
  {
    BuildingPartLabel const label(desc, "basin");
    constexpr float k_half = Fountain::k_basin_half + 0.030F;
    Basin::add_trough(desc,
                      {0.0F, Fountain::k_step_top, 0.0F},
                      {k_half, k_height * 0.5F, k_half},
                      look.dress.trim,
                      BuildingStateMask::All,
                      Fountain::k_basin_rim);
  }
  BuildingPartLabel const label(desc, "pier");
  {
    BuildingPartMaterial const stone(desc, k_building_material_stone);
    look.dress.punic() ? add_tray(desc, look.dress) : add_bowl(desc, look.dress);
  }
  // It wells up in the middle and runs over the lip to four sides.
  const QVector3D floor = look.dress.trim * 0.62F;
  Basin::add_rings(
      desc, {0.0F, Fountain::k_bowl_top - k_below_lip, 0.0F}, 0.20F, floor);
  constexpr float k_level = Fountain::k_step_top + Basin::waterline(k_height);
  constexpr float k_lip = Fountain::k_bowl_radius - 0.020F;
  for (const QVector3D& out : {QVector3D(1.0F, 0.0F, 0.0F),
                               QVector3D(-1.0F, 0.0F, 0.0F),
                               QVector3D(0.0F, 0.0F, 1.0F),
                               QVector3D(0.0F, 0.0F, -1.0F)}) {
    Basin::add_fall(desc,
                    (out * k_lip) + QVector3D(0.0F, Fountain::k_bowl_top, 0.0F),
                    (out * (k_lip + 0.20F)) + QVector3D(0.0F, k_level, 0.0F),
                    0.024F,
                    floor);
  }
}

} // namespace

auto roman_plaza_look() -> const PlazaLook& {
  namespace P = Roman::BuildingPalette;
  static const PlazaLook k_look{
      .stalls_prefix = "roman_stalls_variant_",
      .fountain_prefix = "roman_fountain_variant_",
      .dress = Dress::roman_style(),
      .goods = MarketGoodsPalette{.clay = P::k_terracotta,
                                  .clay_dark = P::k_terracotta_dark,
                                  .wicker = QVector3D(0.66F, 0.52F, 0.30F),
                                  .wicker_dark = QVector3D(0.42F, 0.30F, 0.14F),
                                  .burlap = QVector3D(0.66F, 0.56F, 0.38F),
                                  .timber = P::k_cedar_light,
                                  .timber_dark = P::k_cedar_dark,
                                  .metal = P::k_bronze,
                                  .rope = P::k_rope}};
  return k_look;
}

auto carthage_plaza_look() -> const PlazaLook& {
  namespace P = Carthage::BuildingPalette;
  static const PlazaLook k_look{
      .stalls_prefix = "carthage_stalls_variant_",
      .fountain_prefix = "carthage_fountain_variant_",
      .dress = Dress::carthage_style(),
      .goods = MarketGoodsPalette{.clay = P::k_brick,
                                  .clay_dark = P::k_brick_dark,
                                  .wicker = QVector3D(0.66F, 0.52F, 0.30F),
                                  .wicker_dark = QVector3D(0.42F, 0.30F, 0.14F),
                                  .burlap = QVector3D(0.66F, 0.56F, 0.38F),
                                  .timber = P::k_wood_light,
                                  .timber_dark = P::k_wood_dark,
                                  .metal = P::k_bronze,
                                  .rope = P::k_rope}};
  return k_look;
}

auto build_stalls_desc(const PlazaLook& look,
                       BuildingState state,
                       int variant) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(look.stalls_prefix) + std::to_string(variant));
  StallsBuilder(desc, look, state, variant).build();
  return desc;
}

auto build_fountain_desc(const PlazaLook& look,
                         BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(look.fountain_prefix) + "0");
  add_fountain(desc, look, state);
  return desc;
}

} // namespace Render::GL
