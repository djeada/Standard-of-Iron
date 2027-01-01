#include "render/entity/dock_authoring.h"

#include <QVector3D>

#include <array>
#include <cstddef>
#include <span>
#include <string>

#include "game/visuals/vessels.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_outlines.h"
#include "render/entity/dock_ship.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_goods.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/entity/plaza_authoring.h"
#include "render/entity/town_dress.h"
#include "render/entity/town_roof.h"

namespace Render::GL {
namespace {

using MarketLot::k_half;
namespace Quay = Game::Visuals::Town::DockLot;

using MarketLot::k_quay;
namespace Vessels = Game::Visuals::Vessels;
using MarketLot::k_shed_front;
using MarketLot::k_shed_height;
constexpr float k_waterline = k_quay - Vessels::k_quay;
constexpr float k_foot = k_waterline - 0.30F;
constexpr float k_wall = 0.09F;
constexpr float k_shed_top = k_quay + k_shed_height;
constexpr float k_socle_top = k_quay + 0.14F;
// So much of the shed is left when half of it has fallen.
constexpr float k_broken_off = 0.57F;

// A broad way in for the carts between two lesser ones.
constexpr std::array k_gates{Outline::Opening{-1.15F, -0.71F, k_quay + 0.60F},
                             Outline::Opening{-0.43F, 0.43F, k_quay + 0.70F},
                             Outline::Opening{0.71F, 1.15F, k_quay + 0.60F}};
constexpr std::array k_blind_rear{Outline::Opening{-1.20F, -0.52F, k_quay + 0.72F},
                                  Outline::Opening{-0.34F, 0.34F, k_quay + 0.72F},
                                  Outline::Opening{0.52F, 1.20F, k_quay + 0.72F}};

constexpr QVector3D k_charred{0.15F, 0.12F, 0.10F};

class DockBuilder {
public:
  DockBuilder(BuildingArchetypeDesc& desc,
              const DockLook& look,
              BuildingState state,
              int variant)
      : m_parts(desc)
      , m_desc(desc)
      , m_look(look)
      , m_dress(look.dress)
      , m_state(state)
      , m_variant(variant) {}

  void build() {
    add_quay();
    add_shed();
    if (m_state != BuildingState::Destroyed) {
      add_goods();
      add_crane();
    }
    if (m_variant == Vessels::k_fishing_dock) {
      add_net_rack();
    }
    add_ruin_dressing(m_desc,
                      RuinDressing{.center = QVector3D(0.0F, 0.0F, -0.4F),
                                   .extent = QVector3D(1.15F, 0.0F, 0.9F),
                                   .stone = m_dress.stone,
                                   .stone_dark = m_dress.socle,
                                   .timber = m_dress.timber_dark,
                                   .ground_y = k_quay,
                                   .apron_y = k_quay + 0.01F,
                                   .scale = 1.1F,
                                   .seed = 523 + (m_variant * 5)});
  }

private:
  [[nodiscard]] auto intact() const -> bool { return m_state == BuildingState::Normal; }
  [[nodiscard]] auto destroyed() const -> bool {
    return m_state == BuildingState::Destroyed;
  }
  [[nodiscard]] auto roll(int salt) const -> float {
    return decay_hash((m_variant * 449) + (salt * 83) + 11);
  }

  void add_quay() {
    BuildingPartLabel const label(m_desc, "quay");
    m_parts.box(-k_half,
                k_half,
                0.0F,
                k_quay - 0.012F,
                -k_half,
                k_half - 0.10F,
                m_dress.stone_shade);
    Dress::add_paving(m_desc,
                      m_dress,
                      {.x0 = -k_half,
                       .x1 = k_half,
                       .z0 = k_shed_front,
                       .z1 = k_half - 0.10F,
                       .foot = k_quay - 0.03F,
                       .top = k_quay,
                       .across = 5,
                       .deep = 3,
                       .seed = m_variant * 11});
    // Keep a continuous backing behind the recessed joints at the waterline.
    m_parts.box(-k_half,
                k_half,
                k_foot,
                k_quay,
                k_half - 0.10F,
                k_half - 0.035F,
                m_dress.stone_shade);
    // Continue the recessed joints across the tide line. When the courses
    // touch, the bake extends both stones onto the same exposed face.
    constexpr float k_joint = 0.003F;
    constexpr int blocks = 7;
    constexpr float width = 2.0F * k_half / blocks;
    for (int i = 0; i < blocks; ++i) {
      const float x = -k_half + width * static_cast<float>(i);
      const float tide = k_waterline + 0.055F + 0.045F * roll(70 + i);
      const float face = k_half - 0.008F * roll(80 + i);
      m_parts.box(x + k_joint,
                  x + width - k_joint,
                  k_foot,
                  tide - k_joint,
                  k_half - 0.035F,
                  face,
                  weathered(m_dress.socle, i + 81, 0.08F));
      m_parts.box(x + k_joint,
                  x + width - k_joint,
                  tide + k_joint,
                  k_quay + 0.012F,
                  k_half - 0.035F,
                  face,
                  weathered(m_dress.stone, i + 91, 0.09F));
    }
    {
      BuildingPartMaterial const timber(m_desc, k_building_material_wood);
      for (const float x : {-1.20F, -0.40F, 0.40F, 1.20F}) {
        m_parts.post(
            x,
            k_half + 0.045F,
            k_foot,
            k_quay + 0.10F,
            0.040F,
            weathered(m_dress.timber_dark, static_cast<int>(x * 10.0F) + 20, 0.10F));
      }
    }
    for (const float x : {-Dock::k_bollard, Dock::k_bollard}) {
      if (!destroyed()) {
        for (const float y : {0.045F, 0.069F, 0.093F}) {
          m_parts.post(x,
                       Quay::k_bollard.z,
                       k_quay + y,
                       k_quay + y + 0.021F,
                       0.065F,
                       m_look.goods.rope);
        }
      }
      m_parts.post(x, Quay::k_bollard.z, k_quay, k_quay + 0.13F, 0.055F, m_dress.socle);
      m_parts.post(x,
                   Quay::k_bollard.z,
                   k_quay + 0.13F,
                   Quay::k_bollard.top,
                   Quay::k_bollard.half_x,
                   m_dress.socle * 1.1F);
    }
  }

  void add_shed() {
    BuildingPartLabel const label(m_desc, "warehouse");
    if (destroyed()) {
      add_stumps();
      return;
    }
    const float right = intact() ? k_half : k_broken_off;
    const std::span<const Outline::Opening> gates(k_gates.data(), intact() ? 3U : 2U);
    const Dress::Wall front{.x0 = -k_half,
                            .x1 = right,
                            .foot = k_quay,
                            .top = k_shed_top,
                            .face = k_shed_front,
                            .thickness = k_wall,
                            .openings = gates};
    Dress::add_wall(m_desc, m_dress, front);
    Dress::add_surrounds(m_desc, m_dress, front, 0.055F);
    Dress::add_socle(m_desc, m_dress, front, k_socle_top - k_quay, 0.020F);
    Dress::add_blind_wall(m_desc,
                          m_dress,
                          {.x0 = -k_half,
                           .x1 = k_half,
                           .foot = k_quay - 0.02F,
                           .socle_top = k_socle_top,
                           .top = k_shed_top,
                           .face = -k_half,
                           .out = -1.0F,
                           .thickness = k_wall,
                           .bays = k_blind_rear});
    for (const float side : {-1.0F, 1.0F}) {
      const bool fallen = side > 0.0F && !intact();
      Dress::add_end_wall(
          m_desc,
          m_dress,
          {.face = side * k_half,
           .out = side,
           .rear = -k_half + k_wall,
           .front = k_shed_front - k_wall,
           .foot = k_quay - 0.02F,
           .socle_top = k_socle_top,
           .top = fallen ? k_quay + (k_shed_height * 0.45F) : k_shed_top,
           .thickness = k_wall});
    }
    add_stores(gates);
    add_roof(right);
  }

  // Jars and sacks stand in the dark behind the broad gate; planks shut the others.
  void add_stores(std::span<const Outline::Opening> gates) {
    const float inside = k_shed_front - k_wall;
    for (std::size_t i = 0; i < gates.size(); ++i) {
      const Outline::Opening& gate = gates[i];
      if (i != 1) {
        Dress::add_plank_door(m_desc,
                              {gate.from - 0.02F, gate.to + 0.02F, gate.top + 0.02F},
                              k_quay,
                              inside + 0.032F,
                              1.0F,
                              m_dress.timber,
                              (m_variant * 30) + (static_cast<int>(i) * 9));
        continue;
      }
      Dress::add_room(m_desc,
                      {.x0 = gate.from - 0.09F,
                       .x1 = gate.to + 0.09F,
                       .foot = k_quay,
                       .top = gate.top + 0.05F,
                       .front = inside,
                       .depth = 0.86F});
      for (const float side : {-1.0F, 1.0F}) {
        add_shop_wares(m_desc,
                       {side * 0.24F, k_quay + 0.008F, inside - 0.30F},
                       m_look.goods,
                       side < 0.0F ? 0 : m_variant + 1);
      }
    }
  }

  void add_roof(float right) {
    BuildingPartLabel const label(m_desc, "warehouse_roof");
    if (m_dress.punic()) {
      Dress::add_terrace(m_desc,
                         m_dress,
                         {.x0 = -k_half,
                          .x1 = right,
                          .rear = -k_half,
                          .front = k_shed_front,
                          .deck = k_shed_top - 0.055F,
                          .top = k_shed_top + 0.10F,
                          .vaults = intact() ? 3 : 2,
                          .ends = Dress::TerraceEnds::Open});
    } else {
      add_tiled_roof(right);
    }
    if (intact()) {
      return;
    }
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    for (const float x : {0.72F, 0.98F, 1.24F}) {
      m_parts.box(x - 0.024F,
                  x + 0.024F,
                  k_shed_top - 0.03F,
                  k_shed_top + 0.02F,
                  -k_half + 0.05F,
                  k_shed_front - (0.50F * roll(static_cast<int>(x * 50.0F))),
                  k_charred);
    }
  }

  void add_tiled_roof(float right) {
    for (const float side : {-1.0F, 1.0F}) {
      Dress::add_cornice(m_desc,
                         m_dress,
                         {.x0 = -k_half,
                          .x1 = right,
                          .face = side > 0.0F ? k_shed_front : -k_half,
                          .out = side,
                          .foot = k_shed_top - 0.10F,
                          .height = 0.10F,
                          .flare = side > 0.0F ? 0.060F : 0.030F});
    }
    add_pantile_roof(m_desc,
                     PantileRoof{.x0 = -k_half,
                                 .x1 = right,
                                 .eave_y = k_shed_top,
                                 .front_z = MarketLot::k_shed_roof_front,
                                 .rear_z = MarketLot::k_roof_rear,
                                 .rise = MarketLot::k_shed_rise,
                                 .tile = m_dress.tile,
                                 .tile_light = m_dress.tile_light,
                                 .tile_dark = m_dress.tile_dark,
                                 .cover_pitch = 0.20F});
    const auto gable = [&](float x0, float x1) {
      m_parts.gable(x0,
                    x1,
                    k_shed_top,
                    MarketLot::k_shed_rise,
                    MarketLot::k_roof_rear,
                    MarketLot::k_shed_roof_front,
                    k_lot_wall_slot,
                    k_building_material_limewash);
    };
    gable(-k_half, -k_half + k_wall);
    if (intact()) {
      gable(k_half - k_wall, k_half);
    }
  }

  void add_stumps() {
    Dress::add_ruin(m_desc,
                    m_dress,
                    {.x0 = -k_half,
                     .x1 = k_half,
                     .rear = -k_half,
                     .front = k_shed_front,
                     .way_from = k_gates[0].from,
                     .way_to = k_gates[1].to,
                     .foot = k_quay,
                     .low = 0.16F,
                     .high = 0.56F,
                     .socle = k_socle_top - k_quay,
                     .thickness = k_wall,
                     .seed = 30 + m_variant});
  }

  void add_amphora(float x, float z, float base, float scale, int salt) {
    add_dock_amphora(
        m_desc, weathered(m_look.goods.clay, salt, 0.10F), x, z, base, scale);
  }

  void add_goods() {
    BuildingPartLabel const label(m_desc, "cargo");
    const MarketGoodsPalette& goods = m_look.goods;
    for (int row = 0; row < 2; ++row) {
      for (int col = 0; col < 3; ++col) {
        add_amphora(-1.22F + (0.14F * static_cast<float>(col)),
                    0.10F + (0.15F * static_cast<float>(row)),
                    k_quay,
                    0.78F + 0.22F * roll(31 + row * 3 + col),
                    (row * 3) + col);
      }
    }
    add_market_crate(m_desc,
                     QVector3D(0.99F, k_quay + 0.10F, 0.23F),
                     QVector3D(0.13F, 0.10F, 0.13F),
                     goods,
                     true);
    add_market_crate(m_desc,
                     QVector3D(1.25F, k_quay + 0.085F, 0.23F),
                     QVector3D(0.11F, 0.085F, 0.11F),
                     goods,
                     true);
    if (Vessels::caller_at(m_variant) == Vessels::Kind::Merchantman) {
      add_market_crate(m_desc,
                       QVector3D(1.00F, k_quay + 0.288F, 0.23F),
                       QVector3D(0.105F, 0.08F, 0.10F),
                       goods,
                       true);
    }
    for (int i = 0; i < 3; ++i) {
      const float x = -0.35F + 0.17F * static_cast<float>(i);
      add_market_sack(m_desc,
                      QVector3D(x, k_quay, 0.52F + 0.10F * roll(42 + i)),
                      0.072F,
                      0.125F + 0.065F * roll(52 + i),
                      goods,
                      QVector3D(0.86F, 0.68F, 0.32F),
                      i == 1);
    }
    m_parts.post(0.20F, 1.02F, k_quay, k_quay + 0.035F, 0.10F, m_look.goods.rope);
    m_parts.post(0.20F,
                 1.02F,
                 k_quay + 0.035F,
                 k_quay + 0.06F,
                 0.075F,
                 m_look.goods.rope * 0.92F);
  }

  void add_crane() {
    if (!intact()) {
      return;
    }
    BuildingPartLabel const label(m_desc, "crane");
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    constexpr auto mast = Quay::k_mast;
    const QVector3D foot(mast.x, k_quay, mast.z);
    const QVector3D head(mast.x, mast.top, mast.z);
    const QVector3D tip(0.74F, k_quay + 1.10F, k_half + 0.50F);
    m_parts.cylinder(foot, head, mast.half_x, m_dress.timber_dark);
    m_parts.cylinder(foot + QVector3D(-0.26F, 0.0F, -0.20F),
                     foot + QVector3D(0.0F, 0.62F, 0.0F),
                     0.022F,
                     m_dress.timber);
    m_parts.cylinder(foot + QVector3D(0.16F, 0.0F, -0.26F),
                     foot + QVector3D(0.0F, 0.62F, 0.0F),
                     0.022F,
                     m_dress.timber);
    m_parts.cylinder(foot + QVector3D(0.0F, 0.52F, 0.0F), tip, 0.028F, m_dress.timber);
    // Winding drum, crank and return line along the crane mast.
    const QVector3D axle = foot + QVector3D(0.0F, 0.40F, 0.0F);
    const QVector3D end = axle + QVector3D(0.15F, 0.0F, 0.0F);
    m_parts.cylinder(axle, end, 0.045F, m_dress.timber_dark);
    m_parts.cylinder(axle + QVector3D(0.045F, 0.0F, 0.0F),
                     end - QVector3D(0.025F, 0.0F, 0.0F),
                     0.052F,
                     m_look.goods.rope);
    m_parts.cylinder(end, end + QVector3D(0.0F, 0.10F, 0.0F), 0.013F, m_dress.timber);
    m_parts.cylinder(end + QVector3D(0.0F, 0.10F, 0.0F),
                     end + QVector3D(0.06F, 0.10F, 0.0F),
                     0.012F,
                     m_dress.timber_dark);
    m_parts.cylinder(
        axle + QVector3D(0.08F, 0.0F, 0.05F), head, 0.007F, m_look.goods.rope);
    m_parts.cylinder(head, tip, 0.007F, m_look.goods.rope);
    m_parts.cylinder(
        tip, tip - QVector3D(0.0F, 0.46F, 0.0F), 0.007F, m_look.goods.rope);
    m_parts.box(tip.x() - 0.07F,
                tip.x() + 0.07F,
                tip.y() - 0.62F,
                tip.y() - 0.46F,
                tip.z() - 0.07F,
                tip.z() + 0.07F,
                m_dress.timber_light);
  }

  void add_net_rack() {
    if (!intact()) {
      return;
    }
    BuildingPartLabel const label(m_desc, "net_rack");
    {
      BuildingPartMaterial const timber(m_desc, k_building_material_wood);
      constexpr auto rack = Quay::k_net_rack;
      for (const float x : {rack.x - rack.half_x, rack.x + rack.half_x}) {
        m_parts.post(x, rack.z, k_quay, rack.top, rack.half_z, m_dress.timber_dark);
      }
      m_parts.cylinder(QVector3D(-0.34F, k_quay + 0.49F, 1.10F),
                       QVector3D(0.50F, k_quay + 0.49F, 1.10F),
                       0.012F,
                       m_dress.timber_dark);
    }
    // Sailcloth thrown over the rail to dry, longer on the side of the water.
    constexpr float k_rail = k_quay + 0.504F;
    m_desc.add_palette_cloth({.back_from = {-0.26F, k_rail, 1.10F},
                              .back_to = {0.42F, k_rail, 1.10F},
                              .front_from = {-0.24F, k_quay + 0.17F, 1.13F},
                              .front_to = {0.41F, k_quay + 0.21F, 1.13F},
                              .sag = 0.0F,
                              .droop = 0.0F,
                              .fall = 0.05F,
                              .ripple = 0.020F,
                              .folds = 5,
                              .seed = 71},
                             k_lot_cloth_slot);
    m_desc.add_palette_cloth({.back_from = {0.42F, k_rail, 1.10F},
                              .back_to = {-0.26F, k_rail, 1.10F},
                              .front_from = {0.41F, k_quay + 0.33F, 1.07F},
                              .front_to = {-0.25F, k_quay + 0.30F, 1.07F},
                              .sag = 0.0F,
                              .droop = 0.0F,
                              .fall = 0.04F,
                              .ripple = 0.016F,
                              .folds = 5,
                              .seed = 72},
                             k_lot_cloth_slot);
    m_parts.post(-0.62F,
                 0.96F,
                 k_quay,
                 k_quay + 0.12F,
                 0.09F,
                 weathered(m_dress.timber_light, 9, 0.08F));
    m_parts.post(-0.80F,
                 1.10F,
                 k_quay,
                 k_quay + 0.10F,
                 0.08F,
                 weathered(m_dress.timber_light, 11, 0.08F));
  }

  LotParts m_parts;
  BuildingArchetypeDesc& m_desc;
  const DockLook& m_look;
  const Dress::Style& m_dress;
  BuildingState m_state;
  int m_variant;
};

} // namespace

auto roman_dock_look() -> const DockLook& {
  static const DockLook k_look{.name_prefix = "roman_dock_variant_",
                               .vessel_prefix = "roman_vessel_",
                               .dress = Dress::roman_style(),
                               .hull = Roman::BuildingPalette::k_terracotta_dark,
                               .goods = roman_plaza_look().goods};
  return k_look;
}

auto carthage_dock_look() -> const DockLook& {
  static const DockLook k_look{.name_prefix = "carthage_dock_variant_",
                               .vessel_prefix = "carthage_vessel_",
                               .dress = Dress::carthage_style(),
                               .hull = Carthage::BuildingPalette::k_wood_dark,
                               .goods = carthage_plaza_look().goods};
  return k_look;
}

auto build_dock_desc(const DockLook& look,
                     BuildingState state,
                     int variant) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(look.name_prefix) + std::to_string(variant));
  DockBuilder(desc, look, state, variant).build();

  const Motif::Setter set(desc, state);
  const QVector3D corner = set.at(Quay::k_fire_stand.x, Quay::k_fire_stand.z, 0.5F);
  if (look.dress.punic()) {
    Motif::add_punic_incense_stand(desc, corner, 1.25F);
  } else {
    Motif::add_roman_tripod_fire(desc, corner, 1.25F);
  }
  return desc;
}

} // namespace Render::GL
