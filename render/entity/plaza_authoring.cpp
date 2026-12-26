#include "render/entity/plaza_authoring.h"

#include <array>
#include <cmath>
#include <string>

#include "game/visuals/town_layout.h"
#include "render/entity/basin.h"
#include "render/entity/building_decay.h"
#include "render/entity/classical_column.h"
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

constexpr float k_degrees = 57.29578F;
constexpr QVector3D k_water{0.25F, 0.46F, 0.58F};
constexpr QVector3D k_water_fall{0.52F, 0.72F, 0.82F};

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
                                     .stone = m_look.stone,
                                     .stone_dark = m_look.stone_dark,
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
  struct Frame {
    const Stalls::Booth& booth;

    // A point of the booth: u along the counter, w outward to the customer.
    [[nodiscard]] auto at(float u, float y, float w) const -> QVector3D {
      return booth.along_z ? QVector3D(booth.x + (booth.front * w), y, booth.z + u)
                           : QVector3D(booth.x + u, y, booth.z + (booth.front * w));
    }
    [[nodiscard]] auto half(float u, float y, float w) const -> QVector3D {
      return booth.along_z ? QVector3D(w, y, u) : QVector3D(u, y, w);
    }
  };

  void add_pad() {
    BuildingPartLabel const label(m_desc, "pitch");
    BuildingPartMaterial const stone(m_desc, k_building_material_stone);
    constexpr float k_half = Stalls::k_pad_half;
    m_desc.add_box(QVector3D(0.0F, Stalls::k_ground * 0.4F, 0.0F),
                   QVector3D(k_half, Stalls::k_ground * 0.4F, k_half),
                   m_look.stone_shade);
    m_desc.add_box(QVector3D(0.0F, Stalls::k_ground * 0.5F, 0.0F),
                   QVector3D(k_half - 0.06F, Stalls::k_ground * 0.5F, k_half - 0.06F),
                   m_look.stone);
  }

  // The cloth of a booth: every other booth takes the second colour.
  void cloth_box(const QVector3D& center,
                 const QVector3D& half,
                 const QVector3D& euler,
                 int booth_index,
                 bool pale) {
    BuildingPartMaterial const cloth(m_desc, k_building_material_cloth);
    if (pale) {
      m_desc.add_rotated_box(
          center, half, euler, m_look.cloth_pale, BuildingStateMask::Normal);
      return;
    }
    m_desc.add_palette_rotated_box(center,
                                   half,
                                   euler,
                                   (booth_index % 2) == 0 ? k_lot_cloth_slot
                                                          : k_lot_accent_slot,
                                   BuildingStateMask::Normal);
  }

  void add_booth(const Stalls::Booth& booth, int index) {
    BuildingPartLabel const label(m_desc, "booth");
    Frame const f{booth};
    constexpr float k_ground = Stalls::k_ground;
    constexpr float k_run = Stalls::k_half_run;
    constexpr float k_depth = Stalls::k_half_depth;
    constexpr float k_eave = Stalls::k_eave;
    constexpr float k_ridge = Stalls::k_ridge;
    {
      BuildingPartMaterial const wood(m_desc, k_building_material_wood);
      for (const float u : {-1.0F, 1.0F}) {
        for (const float w : {-1.0F, 1.0F}) {
          m_desc.add_cylinder(
              f.at(u * (k_run - 0.03F), k_ground, w * (k_depth - 0.03F)),
              f.at(u * (k_run - 0.03F), k_eave, w * (k_depth - 0.03F)),
              0.020F,
              m_look.goods.timber_dark,
              k_building_state_mask_intact);
        }
        m_desc.add_cylinder(f.at(u * (k_run - 0.03F), k_ground, 0.0F),
                            f.at(u * (k_run - 0.03F), k_ridge - 0.012F, 0.0F),
                            0.018F,
                            m_look.goods.timber_dark,
                            k_building_state_mask_intact);
      }
      m_desc.add_cylinder(f.at(-k_run - 0.04F, k_ridge - 0.012F, 0.0F),
                          f.at(k_run + 0.04F, k_ridge - 0.012F, 0.0F),
                          0.016F,
                          m_look.goods.timber,
                          k_building_state_mask_intact);

      // The counter, and a shelf under it.
      constexpr float k_counter_half = 0.085F;
      const float counter_w = k_depth - k_counter_half - 0.02F;
      const float body_half = (Stalls::k_counter_top - k_ground - 0.03F) * 0.5F;
      m_desc.add_box(f.at(0.0F, k_ground + body_half, counter_w),
                     f.half(k_run - 0.07F, body_half, k_counter_half - 0.015F),
                     m_look.goods.timber,
                     k_building_state_mask_intact);
      m_desc.add_box(f.at(0.0F, Stalls::k_counter_top - 0.015F, counter_w),
                     f.half(k_run - 0.04F, 0.015F, k_counter_half + 0.01F),
                     m_look.goods.timber_dark,
                     k_building_state_mask_intact);
    }

    // The ridge tent, striped along its run, and the cloth at its back.
    const float slope = std::hypot(k_depth + 0.05F, k_ridge - k_eave);
    const float pitch = std::atan2(k_ridge - k_eave, k_depth + 0.05F) * k_degrees;
    constexpr int k_stripes = 5;
    const float stripe = ((k_run + 0.05F) * 2.0F) / static_cast<float>(k_stripes);
    const bool striped = ((m_variant + index) % 2) == 0;
    for (const float w : {-1.0F, 1.0F}) {
      const float tilt = w * booth.front * pitch;
      const QVector3D euler =
          booth.along_z ? QVector3D(0.0F, 0.0F, -tilt) : QVector3D(tilt, 0.0F, 0.0F);
      for (int band = 0; band < k_stripes; ++band) {
        const float u = -(k_run + 0.05F) + (stripe * (static_cast<float>(band) + 0.5F));
        cloth_box(
            f.at(u, (k_eave + k_ridge) * 0.5F - 0.008F, w * (k_depth + 0.05F) * 0.5F),
            f.half(stripe * 0.5F, 0.010F, slope * 0.5F),
            euler,
            index,
            striped && (band % 2) == 1);
      }
      // A valance hangs from each eave.
      cloth_box(f.at(0.0F, k_eave - 0.045F, w * (k_depth + 0.045F)),
                f.half(k_run + 0.05F, 0.035F, 0.006F),
                QVector3D(0.0F, 0.0F, 0.0F),
                index,
                !striped);
    }
    cloth_box(f.at(0.0F, (Stalls::k_counter_top + k_eave) * 0.5F, -(k_depth - 0.035F)),
              f.half(k_run - 0.05F, (k_eave - Stalls::k_counter_top) * 0.5F, 0.006F),
              QVector3D(0.0F, 0.0F, 0.0F),
              index,
              true);

    add_wares(f, index);
  }

  void add_wares(const Frame& f, int index) {
    BuildingPartLabel const label(m_desc, "wares");
    constexpr float k_top = Stalls::k_counter_top;
    const float counter_w = Stalls::k_half_depth - 0.105F;
    const MarketGoodsPalette& goods = m_look.goods;
    switch ((m_variant + (index * 3)) % 4) {
    case 0:
      add_market_basket(
          m_desc, f.at(-0.24F, k_top, counter_w), 0.075F, goods, k_fig, k_citron);
      add_market_basket(
          m_desc, f.at(0.0F, k_top, counter_w), 0.075F, goods, k_pomegranate, k_fig);
      add_market_basket(
          m_desc, f.at(0.24F, k_top, counter_w), 0.075F, goods, k_citron, k_olive);
      break;
    case 1:
      for (const float u : {-0.27F, -0.09F, 0.09F, 0.27F}) {
        add_market_amphora(m_desc,
                           f.at(u, k_top, counter_w),
                           goods.clay,
                           goods.clay_dark,
                           0.62F,
                           true);
      }
      add_market_amphora(m_desc,
                         f.at(0.56F, Stalls::k_ground, 0.12F),
                         goods.clay,
                         goods.clay_dark,
                         1.15F,
                         false);
      break;
    case 2:
      add_market_sack(
          m_desc, f.at(-0.22F, k_top, counter_w), 0.07F, 0.09F, goods, k_grain, true);
      add_market_sack(
          m_desc, f.at(0.0F, k_top, counter_w), 0.07F, 0.09F, goods, k_spice, true);
      add_market_sack(
          m_desc, f.at(0.22F, k_top, counter_w), 0.07F, 0.09F, goods, k_olive, true);
      add_market_sack(m_desc,
                      f.at(-0.55F, Stalls::k_ground, 0.10F),
                      0.10F,
                      0.16F,
                      goods,
                      k_grain,
                      false);
      break;
    default:
      add_market_crate(m_desc,
                       f.at(-0.20F, k_top + 0.045F, counter_w),
                       QVector3D(0.09F, 0.045F, 0.06F),
                       goods,
                       false);
      add_market_basket(
          m_desc, f.at(0.16F, k_top, counter_w), 0.08F, goods, k_olive, k_citron);
      add_market_scale(m_desc, f.at(0.0F, k_top, counter_w), goods);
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
                           1.1F,
                           (index % 2) == 0);
      }
    };
    switch (m_variant) {
    case 0:
      jars(-1.08F, -0.16F, 3, 0.0F, 0.16F);
      add_market_crate(m_desc,
                       QVector3D(1.08F, k_ground + 0.09F, 0.0F),
                       {0.11F, 0.09F, 0.16F},
                       goods,
                       true);
      break;
    case 1:
      add_market_crate(m_desc,
                       QVector3D(-0.12F, k_ground + 0.10F, 0.0F),
                       {0.16F, 0.10F, 0.14F},
                       goods,
                       true);
      add_market_crate(m_desc,
                       QVector3D(-0.10F, k_ground + 0.26F, 0.02F),
                       {0.11F, 0.06F, 0.10F},
                       goods,
                       false);
      jars(0.18F, -0.14F, 3, 0.0F, 0.14F);
      break;
    case 2: {
      // Rugs on the paving, and what is sold from them.
      BuildingPartMaterial const cloth(m_desc, k_building_material_cloth);
      m_desc.add_palette_box(QVector3D(-0.62F, k_ground + 0.006F, 0.50F),
                             QVector3D(0.34F, 0.006F, 0.24F),
                             k_lot_cloth_slot,
                             k_building_state_mask_intact);
      m_desc.add_box(QVector3D(-0.62F, k_ground + 0.008F, 0.50F),
                     QVector3D(0.26F, 0.007F, 0.16F),
                     m_look.cloth_pale,
                     k_building_state_mask_intact);
      m_desc.add_palette_box(QVector3D(0.08F, k_ground + 0.006F, 0.86F),
                             QVector3D(0.26F, 0.006F, 0.20F),
                             k_lot_accent_slot,
                             k_building_state_mask_intact);
      add_market_basket(m_desc,
                        QVector3D(-0.74F, k_ground + 0.012F, 0.48F),
                        0.085F,
                        goods,
                        k_citron,
                        k_fig);
      add_market_basket(m_desc,
                        QVector3D(-0.50F, k_ground + 0.012F, 0.54F),
                        0.085F,
                        goods,
                        k_pomegranate,
                        k_olive);
      jars(-0.04F, 0.84F, 3, 0.13F, 0.02F);
      break;
    }
    default:
      jars(-0.20F, -1.02F, 4, 0.14F, 0.0F);
      add_market_sack(m_desc,
                      QVector3D(-0.16F, k_ground, 1.02F),
                      0.11F,
                      0.17F,
                      goods,
                      k_grain,
                      false);
      add_market_sack(m_desc,
                      QVector3D(0.10F, k_ground, 1.06F),
                      0.10F,
                      0.15F,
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

auto fountain_finial() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("plaza/finial"), [] {
        constexpr std::array<ProfileRing, 10> rings{{
            {0, .55F},
            {.16F, .50F},
            {.36F, .48F},
            {.40F, .92F},
            {.47F, .92F},
            {.50F, .70F},
            {.60F, 1},
            {.74F, .96F},
            {.90F, .60F},
            {1, .15F},
        }};
        return turned_profile(rings);
      });
  return mesh;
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
                 look.stone_shade);
    desc.add_box(QVector3D(0.0F, Fountain::k_step_top * 0.5F, 0.0F),
                 QVector3D(Fountain::k_step_half - 0.12F,
                           Fountain::k_step_top * 0.5F,
                           Fountain::k_step_half - 0.12F),
                 look.stone);
  }
  if (!standing) {
    add_ruin_dressing(desc,
                      RuinDressing{.extent = QVector3D(0.8F, 0.0F, 0.8F),
                                   .stone = look.stone,
                                   .stone_dark = look.stone_dark,
                                   .timber = look.stone_dark,
                                   .ground_y = Fountain::k_step_top,
                                   .scale = 1.0F,
                                   .seed = 97});
    return;
  }
  {
    BuildingPartLabel const label(desc, "basin");
    BuildingPartMaterial const stone(desc, k_building_material_stone);
    constexpr float k_half = Fountain::k_basin_half;
    constexpr float k_rim = Fountain::k_basin_rim;
    const float wall_mid = (Fountain::k_step_top + Fountain::k_basin_top) * 0.5F;
    const float wall_half = (Fountain::k_basin_top - Fountain::k_step_top) * 0.5F;
    for (const float side : {-1.0F, 1.0F}) {
      desc.add_box(QVector3D(0.0F, wall_mid, side * (k_half - (k_rim * 0.5F))),
                   QVector3D(k_half, wall_half, k_rim * 0.5F),
                   look.marble);
      desc.add_box(QVector3D(side * (k_half - (k_rim * 0.5F)), wall_mid, 0.0F),
                   QVector3D(k_rim * 0.5F, wall_half, k_half - k_rim),
                   look.marble);
      // A coping, broader than the wall it lies on.
      desc.add_box(QVector3D(0.0F,
                             Fountain::k_basin_top + 0.012F,
                             side * (k_half - (k_rim * 0.5F))),
                   QVector3D(k_half + 0.025F, 0.014F, (k_rim * 0.5F) + 0.025F),
                   look.stone);
      desc.add_box(QVector3D(side * (k_half - (k_rim * 0.5F)),
                             Fountain::k_basin_top + 0.0125F,
                             0.0F),
                   QVector3D((k_rim * 0.5F) + 0.025F, 0.014F, k_half - k_rim - 0.025F),
                   look.stone);
    }
    BuildingPartMaterial const liquid(desc, k_building_material_metal);
    desc.add_box({0, Fountain::k_water - .012F, 0},
                 {k_half - k_rim, .012F, k_half - k_rim},
                 k_water);
  }
  {
    BuildingPartLabel const label(desc, "pier");
    BuildingPartMaterial const stone(desc, k_building_material_stone);
    constexpr float k_pier = Fountain::k_pier_half;
    constexpr float top = Fountain::k_bowl_top;
    constexpr float radius = Fountain::k_bowl_radius + .015F;
    desc.add_box({0, Fountain::k_water + .03F, 0},
                 {k_pier + .07F, .05F, k_pier + .07F},
                 look.stone);
    desc.add_axial_mesh(Column::shaft,
                        {0, Fountain::k_step_top, 0},
                        {0, top - .24F, 0},
                        k_pier,
                        look.marble);
    desc.add_axial_mesh(
        fountain_bowl, {0, top - .25F, 0}, {0, top, 0}, radius, look.marble);
    Basin::fill(desc, {0, top - .023F, 0}, radius, k_water);
    desc.add_axial_mesh(fountain_finial,
                        {0, top - .11F, 0},
                        {0, Fountain::k_finial_top, 0},
                        .11F,
                        look.stone_shade);

    // Outlet tubes project beyond the lip so the falling water clears it.
    BuildingPartMaterial const metal(desc, k_building_material_metal);
    for (int side = 0; side < 4; ++side) {
      float const angle = (static_cast<float>(side) + .5F) * 1.5707963F;
      QVector3D const radial(std::cos(angle), 0, std::sin(angle));
      QVector3D const mouth = radial * (radius + .048F) + QVector3D(0, top - .07F, 0);
      desc.add_axial_mesh(
          Basin::strand, mouth - radial * .13F, mouth, .024F, look.goods.metal);
      desc.add_axial_mesh(Basin::strand,
                          mouth,
                          radial * (radius + .14F) + QVector3D(0, Fountain::k_water, 0),
                          .012F,
                          k_water_fall);
    }
  }
}

} // namespace

auto roman_plaza_look() -> const PlazaLook& {
  namespace P = Roman::BuildingPalette;
  static const PlazaLook k_look{
      .stalls_prefix = "roman_stalls_variant_",
      .fountain_prefix = "roman_fountain_variant_",
      .punic = false,
      .stone = P::k_limestone,
      .stone_shade = P::k_limestone_shade,
      .stone_dark = P::k_limestone_dark,
      .marble = P::k_marble,
      .cloth_pale = QVector3D(0.93F, 0.88F, 0.76F),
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
      .punic = true,
      .stone = P::k_sandstone,
      .stone_shade = P::k_sandstone_shade,
      .stone_dark = P::k_sandstone_dark,
      .marble = P::k_sandstone_light,
      .cloth_pale = QVector3D(0.95F, 0.90F, 0.78F),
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
