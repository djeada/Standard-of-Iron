#include "render/entity/dock_authoring.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <string>

#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/dock_ship.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_goods.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/entity/street_features.h"
#include "render/entity/town_roof.h"

namespace Render::GL {
namespace {

using MarketLot::k_half;

using Dock::k_keel;
using Dock::k_quay;
using MarketLot::k_shed_front;
using MarketLot::k_shed_height;
constexpr float k_wall = 0.08F;
constexpr QVector3D k_void{0.11F, 0.095F, 0.08F};
constexpr QVector3D k_rope{0.52F, 0.43F, 0.28F};
constexpr QVector3D k_sack{0.74F, 0.64F, 0.46F};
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
      , m_state(state)
      , m_variant(variant) {}

  void build() {
    add_quay();
    add_shed();
    if (m_state != BuildingState::Destroyed) {
      add_goods();
      add_crane();
    }
    switch (m_variant) {
    case k_dock_merchantman_variant:
      add_dock_vessel(m_desc, m_look, m_state, DockVessel::Merchantman);
      break;
    case k_dock_galley_variant:
      add_dock_vessel(m_desc, m_look, m_state, DockVessel::Galley);
      break;
    case 1:
      add_dock_vessel(m_desc, m_look, m_state, DockVessel::Boat);
      break;
    default:
      add_net_rack();
      break;
    }
    add_ruin_dressing(m_desc,
                      RuinDressing{.center = QVector3D(0.0F, 0.0F, -0.4F),
                                   .extent = QVector3D(1.15F, 0.0F, 0.9F),
                                   .stone = m_look.stone,
                                   .stone_dark = m_look.stone_dark,
                                   .timber = m_look.timber_dark,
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
    m_parts.box(-k_half, k_half, 0.0F, k_quay, -k_half, k_half - 0.10F, m_look.stone);
    // Keep a continuous backing behind the recessed joints at the waterline.
    m_parts.box(-k_half,
                k_half,
                k_keel,
                k_quay,
                k_half - 0.10F,
                k_half - 0.035F,
                m_look.stone_shade);
    constexpr int blocks = 7;
    constexpr float width = 2.0F * k_half / blocks;
    for (int i = 0; i < blocks; ++i) {
      const float x = -k_half + width * static_cast<float>(i);
      const float tide = Dock::k_waterline + 0.055F + 0.045F * roll(70 + i);
      const float face = k_half - 0.008F * roll(80 + i);
      m_parts.box(x + 0.003F,
                  x + width - 0.003F,
                  k_keel,
                  tide,
                  k_half - 0.035F,
                  face,
                  weathered(m_look.stone_dark, i + 81, 0.08F));
      m_parts.box(x + 0.003F,
                  x + width - 0.003F,
                  tide,
                  k_quay + 0.012F,
                  k_half - 0.035F,
                  face,
                  weathered(m_look.stone, i + 91, 0.09F));
    }
    {
      BuildingPartMaterial const timber(m_desc, k_building_material_wood);
      for (const float x : {-1.20F, -0.40F, 0.40F, 1.20F}) {
        m_parts.post(
            x,
            k_half + 0.045F,
            k_keel,
            k_quay + 0.10F,
            0.040F,
            weathered(m_look.timber_dark, static_cast<int>(x * 10.0F) + 20, 0.10F));
      }
    }
    for (const float x : {-0.80F, 0.80F}) {
      if (!destroyed()) {
        for (const float y : {0.045F, 0.069F, 0.093F}) {
          m_parts.post(
              x, k_half - 0.20F, k_quay + y, k_quay + y + 0.021F, 0.065F, k_rope);
        }
      }
      m_parts.post(
          x, k_half - 0.20F, k_quay, k_quay + 0.13F, 0.055F, m_look.stone_dark);
      m_parts.post(x,
                   k_half - 0.20F,
                   k_quay + 0.13F,
                   k_quay + 0.16F,
                   0.07F,
                   m_look.stone_dark * 1.1F);
    }
  }

  void add_shed() {
    BuildingPartLabel const label(m_desc, "warehouse");
    const float inner = k_half - k_wall;
    if (destroyed()) {
      for (int strip = 0; strip < 6; ++strip) {
        const float x0 = -k_half + (0.468F * static_cast<float>(strip));
        m_parts.slot(x0,
                     x0 + 0.468F,
                     k_quay,
                     k_quay + 0.16F + (0.40F * roll(strip + 30)),
                     -k_half,
                     -k_half + k_wall,
                     k_lot_wall_slot,
                     k_building_material_limewash);
      }
      return;
    }
    const float top = k_quay + k_shed_height;
    m_parts.box(
        -inner, inner, k_quay, top, -k_half + k_wall, k_shed_front - k_wall, k_void);
    m_parts.slot(-k_half,
                 k_half,
                 k_quay,
                 top,
                 -k_half,
                 -k_half + k_wall,
                 k_lot_wall_slot,
                 k_building_material_limewash);
    m_parts.slot(-k_half,
                 -inner,
                 k_quay,
                 top,
                 -k_half + k_wall,
                 k_shed_front,
                 k_lot_wall_slot,
                 k_building_material_limewash);
    m_parts.slot(inner,
                 k_half,
                 k_quay,
                 intact() ? top : k_quay + (k_shed_height * 0.5F),
                 -k_half + k_wall,
                 k_shed_front,
                 k_lot_wall_slot,
                 k_building_material_limewash);

    const float door_top = k_quay + 0.70F;
    if (intact()) {
      const StreetFeatureLook look{.stone = m_look.stone,
                                   .stone_shade = m_look.stone_shade,
                                   .timber_dark = m_look.timber_dark,
                                   .clay = m_look.clay,
                                   .clay_dark = m_look.tile_dark};
      add_notice_board(m_desc,
                       {.x = -0.62F, .foot = k_quay, .face = -k_half, .out = -1.0F},
                       look,
                       m_variant + 20);
      add_lamp_niche(
          m_desc, {.x = 0.62F, .foot = k_quay, .face = -k_half, .out = -1.0F}, look);
      // High slatted vents above the painted warehouse dado.
      for (const float x : {-0.91F, 0.91F}) {
        m_parts.box(x - 0.22F,
                    x + 0.22F,
                    k_quay + 0.49F,
                    k_quay + 0.69F,
                    k_shed_front,
                    k_shed_front + 0.006F,
                    k_void);
        BuildingPartMaterial const timber(m_desc, k_building_material_wood);
        for (const float y : {0.49F, 0.55F, 0.61F, 0.67F}) {
          m_parts.box(x - 0.23F,
                      x + 0.23F,
                      k_quay + y,
                      k_quay + y + 0.022F,
                      k_shed_front + 0.006F,
                      k_shed_front + 0.036F,
                      m_look.timber);
        }
      }
    }
    m_parts.slot(-inner,
                 -0.52F,
                 k_quay,
                 top,
                 k_shed_front - k_wall,
                 k_shed_front,
                 k_lot_wall_slot,
                 k_building_material_limewash);
    m_parts.slot(0.52F,
                 inner,
                 k_quay,
                 intact() ? top : k_quay + (k_shed_height * 0.6F),
                 k_shed_front - k_wall,
                 k_shed_front,
                 k_lot_wall_slot,
                 k_building_material_limewash);
    m_parts.slot(-0.52F,
                 0.52F,
                 door_top,
                 top,
                 k_shed_front - k_wall,
                 k_shed_front,
                 k_lot_wall_slot,
                 k_building_material_limewash);
    m_parts.slot(-inner,
                 -0.52F,
                 k_quay,
                 k_quay + 0.30F,
                 k_shed_front,
                 k_shed_front + 0.012F,
                 k_lot_accent_slot);
    m_parts.slot(0.52F,
                 inner,
                 k_quay,
                 k_quay + 0.30F,
                 k_shed_front,
                 k_shed_front + 0.012F,
                 k_lot_accent_slot);
    {
      BuildingPartMaterial const timber(m_desc, k_building_material_wood);
      m_parts.box(-0.58F,
                  0.58F,
                  door_top,
                  door_top + 0.06F,
                  k_shed_front - 0.03F,
                  k_shed_front + 0.02F,
                  m_look.timber_dark);
      m_parts.box(-0.52F,
                  -0.50F,
                  k_quay,
                  door_top,
                  k_shed_front - 0.02F,
                  k_shed_front + 0.30F,
                  m_look.timber);
      m_parts.box(0.50F,
                  0.52F,
                  k_quay,
                  door_top,
                  k_shed_front - 0.02F,
                  k_shed_front + 0.28F,
                  m_look.timber);
    }
    if (intact()) {
      m_desc.add_palette_box(QVector3D(0.0F, door_top + 0.13F, k_shed_front + 0.006F),
                             QVector3D(0.14F, 0.04F, 0.008F),
                             k_lot_team_slot);
    }

    BuildingPartLabel const roof(m_desc, "warehouse_roof");
    const float right = intact() ? k_half : 0.25F;
    if (m_look.tiled_roof) {
      add_pantile_roof(m_desc,
                       PantileRoof{.x0 = -k_half,
                                   .x1 = right,
                                   .eave_y = top,
                                   .front_z = MarketLot::k_shed_roof_front,
                                   .rear_z = MarketLot::k_roof_rear,
                                   .rise = MarketLot::k_shed_rise,
                                   .tile = m_look.tile,
                                   .tile_light = m_look.tile_light,
                                   .tile_dark = m_look.tile_dark,
                                   .cover_pitch = 0.20F});
      m_parts.gable(-k_half,
                    -k_half + k_wall,
                    top,
                    MarketLot::k_shed_rise,
                    MarketLot::k_roof_rear,
                    MarketLot::k_shed_roof_front,
                    k_lot_wall_slot,
                    k_building_material_limewash);
      if (intact()) {
        m_parts.gable(k_half - k_wall,
                      k_half,
                      top,
                      MarketLot::k_shed_rise,
                      MarketLot::k_roof_rear,
                      MarketLot::k_shed_roof_front,
                      k_lot_wall_slot,
                      k_building_material_limewash);
      }
    } else {
      m_parts.box(
          -k_half, right, top, top + 0.03F, -k_half, k_shed_front + 0.02F, m_look.deck);
      m_parts.slot(-k_half,
                   right,
                   top + 0.03F,
                   top + 0.16F,
                   k_shed_front - 0.05F,
                   k_shed_front + 0.02F,
                   k_lot_wall_slot,
                   k_building_material_limewash);
      m_parts.slot(-k_half,
                   right,
                   top + 0.03F,
                   top + 0.16F,
                   -k_half,
                   -k_half + 0.07F,
                   k_lot_wall_slot,
                   k_building_material_limewash);
      m_parts.slot(-k_half,
                   right,
                   top - 0.05F,
                   top - 0.01F,
                   k_shed_front,
                   k_shed_front + 0.012F,
                   k_lot_accent_slot);
    }
    if (!intact()) {
      BuildingPartMaterial const timber(m_desc, k_building_material_wood);
      for (const float x : {0.48F, 0.84F, 1.20F}) {
        m_parts.box(x - 0.02F,
                    x + 0.02F,
                    top - 0.02F,
                    top + 0.02F,
                    -k_half + 0.05F,
                    k_shed_front,
                    k_charred * (0.9F + (0.5F * roll(static_cast<int>(x * 10.0F)))));
      }
    }
  }

  void add_amphora(float x, float z, float base, float scale, int salt) {
    add_dock_amphora(m_desc, weathered(m_look.clay, salt, 0.10F), x, z, base, scale);
  }

  void add_goods() {
    BuildingPartLabel const label(m_desc, "cargo");
    const MarketGoodsPalette goods{m_look.clay,
                                   m_look.tile_dark,
                                   k_rope,
                                   k_rope * 0.8F,
                                   k_sack,
                                   m_look.timber,
                                   m_look.timber_dark,
                                   k_charred,
                                   k_rope};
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
    if (m_variant == k_dock_merchantman_variant) {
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
    m_parts.post(0.20F, 1.02F, k_quay, k_quay + 0.035F, 0.10F, k_rope);
    m_parts.post(0.20F, 1.02F, k_quay + 0.035F, k_quay + 0.06F, 0.075F, k_rope * 0.92F);
  }

  void add_crane() {
    if (!intact()) {
      return;
    }
    BuildingPartLabel const label(m_desc, "crane");
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    const QVector3D foot(1.06F, k_quay, 0.86F);
    const QVector3D head(1.06F, k_quay + 1.36F, 0.86F);
    const QVector3D tip(0.74F, k_quay + 1.10F, k_half + 0.50F);
    m_parts.cylinder(foot, head, 0.035F, m_look.timber_dark);
    m_parts.cylinder(foot + QVector3D(-0.26F, 0.0F, -0.20F),
                     foot + QVector3D(0.0F, 0.62F, 0.0F),
                     0.022F,
                     m_look.timber);
    m_parts.cylinder(foot + QVector3D(0.16F, 0.0F, -0.26F),
                     foot + QVector3D(0.0F, 0.62F, 0.0F),
                     0.022F,
                     m_look.timber);
    m_parts.cylinder(foot + QVector3D(0.0F, 0.52F, 0.0F), tip, 0.028F, m_look.timber);
    // Winding drum, crank and return line along the crane mast.
    const QVector3D axle = foot + QVector3D(0.0F, 0.40F, 0.0F);
    const QVector3D end = axle + QVector3D(0.15F, 0.0F, 0.0F);
    m_parts.cylinder(axle, end, 0.045F, m_look.timber_dark);
    m_parts.cylinder(axle + QVector3D(0.045F, 0.0F, 0.0F),
                     end - QVector3D(0.025F, 0.0F, 0.0F),
                     0.052F,
                     k_rope);
    m_parts.cylinder(end, end + QVector3D(0.0F, 0.10F, 0.0F), 0.013F, m_look.timber);
    m_parts.cylinder(end + QVector3D(0.0F, 0.10F, 0.0F),
                     end + QVector3D(0.06F, 0.10F, 0.0F),
                     0.012F,
                     m_look.timber_dark);
    m_parts.cylinder(axle + QVector3D(0.08F, 0.0F, 0.05F), head, 0.007F, k_rope);
    m_parts.cylinder(head, tip, 0.007F, k_rope);
    m_parts.cylinder(tip, tip - QVector3D(0.0F, 0.46F, 0.0F), 0.007F, k_rope);
    m_parts.box(tip.x() - 0.07F,
                tip.x() + 0.07F,
                tip.y() - 0.62F,
                tip.y() - 0.46F,
                tip.z() - 0.07F,
                tip.z() + 0.07F,
                m_look.timber_light);
  }

  void add_net_rack() {
    if (!intact()) {
      return;
    }
    BuildingPartLabel const label(m_desc, "net_rack");
    {
      BuildingPartMaterial const timber(m_desc, k_building_material_wood);
      for (const float x : {-0.30F, 0.46F}) {
        m_parts.post(x, 1.10F, k_quay, k_quay + 0.50F, 0.016F, m_look.timber_dark);
      }
      m_parts.cylinder(QVector3D(-0.34F, k_quay + 0.49F, 1.10F),
                       QVector3D(0.50F, k_quay + 0.49F, 1.10F),
                       0.012F,
                       m_look.timber_dark);
    }
    m_parts.slot(-0.26F,
                 0.42F,
                 k_quay + 0.12F,
                 k_quay + 0.48F,
                 1.094F,
                 1.106F,
                 k_lot_cloth_slot,
                 k_building_material_cloth);
    m_parts.post(-0.62F,
                 0.96F,
                 k_quay,
                 k_quay + 0.12F,
                 0.09F,
                 weathered(m_look.timber_light, 9, 0.08F));
    m_parts.post(-0.80F,
                 1.10F,
                 k_quay,
                 k_quay + 0.10F,
                 0.08F,
                 weathered(m_look.timber_light, 11, 0.08F));
  }

  LotParts m_parts;
  BuildingArchetypeDesc& m_desc;
  const DockLook& m_look;
  BuildingState m_state;
  int m_variant;
};

} // namespace

auto roman_dock_look() -> const DockLook& {
  namespace Palette = Roman::BuildingPalette;
  static const DockLook k_look{
      .name_prefix = "roman_dock_variant_",
      .tiled_roof = true,
      .horse_prow = false,
      .stone = Palette::k_limestone,
      .stone_shade = Palette::k_limestone_shade,
      .stone_dark = Palette::k_limestone_dark,
      .timber = Palette::k_cedar,
      .timber_light = Palette::k_cedar_light,
      .timber_dark = Palette::k_cedar_dark,
      .hull = Palette::k_terracotta_dark,
      .tile = Palette::k_terracotta,
      .tile_light = Palette::k_terracotta_light,
      .tile_dark = Palette::k_terracotta_dark,
      .deck = Palette::k_cedar_light,
      .clay = Palette::k_terracotta,
  };
  return k_look;
}

auto carthage_dock_look() -> const DockLook& {
  namespace Palette = Carthage::BuildingPalette;
  static const DockLook k_look{
      .name_prefix = "carthage_dock_variant_",
      .tiled_roof = false,
      .horse_prow = true,
      .stone = Palette::k_sandstone,
      .stone_shade = Palette::k_sandstone_shade,
      .stone_dark = Palette::k_sandstone_dark,
      .timber = Palette::k_wood,
      .timber_light = Palette::k_wood_light,
      .timber_dark = Palette::k_wood_dark,
      .hull = Palette::k_wood_dark,
      .tile = Palette::k_brick,
      .tile_light = Palette::k_sandstone,
      .tile_dark = Palette::k_brick_dark,
      .deck = Palette::k_plaster_shade,
      .clay = Palette::k_tile_red,
  };
  return k_look;
}

auto build_dock_desc(const DockLook& look,
                     BuildingState state,
                     int variant) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(look.name_prefix) + std::to_string(variant));
  DockBuilder(desc, look, state, variant).build();

  const Motif::Setter set(desc, state);
  const QVector3D corner = set.at(-1.24F, 1.14F, 0.5F);
  if (look.tiled_roof) {
    Motif::add_roman_tripod_fire(desc, corner, 1.25F);
  } else {
    Motif::add_punic_incense_stand(desc, corner, 1.25F);
  }
  return desc;
}

} // namespace Render::GL
