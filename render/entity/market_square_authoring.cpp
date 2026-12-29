#include "render/entity/market_square_authoring.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>

#include "render/entity/basin.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_outlines.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_booth.h"
#include "render/entity/market_lot.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/town_roof.h"

namespace Render::GL {
namespace {

namespace Square = Game::Visuals::Town::MarketSquareLot;

// The square is drawn with its gate at +z and its shops at the back, and turned once it
// stands.
constexpr float k_half = 1.35F;
constexpr float k_plinth_top = 0.115F;
constexpr float k_range_half = 1.24F;
constexpr float k_wall = 0.08F;
constexpr float k_socle = 0.11F;
constexpr std::array k_bays{-0.80F, 0.0F, 0.80F};

class SquareBuilder {
public:
  SquareBuilder(BuildingArchetypeDesc& desc,
                const MarketSquareLook& look,
                BuildingState state)
      : m_parts(desc)
      , m_desc(desc)
      , m_state(state)
      , m_look(look)
      , m_goods(look.goods)
      , m_dress(look.dress)
      , m_floor(look.yard)
      , m_range_front(-look.range_front)
      , m_range_back(-look.range_back)
      , m_wall_top(look.wall_top)
      , m_door_top(look.yard + 0.50F) {}

  void build() {
    add_ground();
    add_gate();
    add_well();
    if (m_state == BuildingState::Destroyed) {
      add_stumps();
      return;
    }
    add_shops();
    add_roof();
    add_booths();
  }

private:
  [[nodiscard]] auto
  openings(float half, float top) const -> std::array<Outline::Opening, k_bays.size()> {
    std::array<Outline::Opening, k_bays.size()> ways{};
    for (std::size_t i = 0; i < k_bays.size(); ++i) {
      ways[i] = {k_bays[i] - half, k_bays[i] + half, top};
    }
    return ways;
  }

  [[nodiscard]] auto intact() const -> bool { return m_state == BuildingState::Normal; }

  void plaster(float x0, float x1, float y0, float y1, float z0, float z1) {
    m_parts.slot(x0, x1, y0, y1, z0, z1, k_lot_wall_slot, k_building_material_limewash);
  }

  void add_ground() {
    BuildingPartLabel const label(m_desc, "square");
    BuildingPartMaterial const stone(m_desc, k_building_material_stone);
    m_parts.box(-k_half, k_half, 0.0F, 0.075F, -k_half, k_half, m_dress.socle);
    m_parts.box(-k_half + 0.05F,
                k_half - 0.05F,
                0.0F,
                k_plinth_top,
                -k_half + 0.05F,
                k_half - 0.05F,
                m_dress.trim);
    constexpr float k_border = 0.10F;
    Dress::add_paving(m_desc,
                      m_dress,
                      {.x0 = -k_half + k_border,
                       .x1 = k_half - k_border,
                       .z0 = -k_half + k_border,
                       .z1 = k_half - k_border,
                       .foot = k_plinth_top,
                       .top = m_floor});
  }

  void add_shops() {
    BuildingPartLabel const label(m_desc, "shops");
    const float top = intact() ? m_wall_top : m_wall_top * 0.80F;
    const auto ways = openings(0.28F, m_door_top);
    const auto blind = openings(0.30F, m_door_top + 0.02F);
    const Dress::Wall front{.x0 = -k_range_half,
                            .x1 = k_range_half,
                            .foot = m_floor,
                            .top = std::max(top, m_door_top + 0.03F),
                            .face = m_range_front,
                            .thickness = k_wall,
                            .openings = ways};
    Dress::add_wall(m_desc, m_dress, front);
    Dress::add_surrounds(m_desc, m_dress, front, 0.045F);
    Dress::add_socle(m_desc, m_dress, front, k_socle, 0.018F);

    Dress::add_blind_wall(m_desc,
                          m_dress,
                          {.x0 = -k_range_half,
                           .x1 = k_range_half,
                           .foot = k_plinth_top,
                           .socle_top = m_floor + k_socle,
                           .top = m_wall_top,
                           .face = m_range_back,
                           .out = -1.0F,
                           .thickness = k_wall,
                           .bays = blind});
    for (const float side : {-1.0F, 1.0F}) {
      Dress::add_end_wall(m_desc,
                          m_dress,
                          {.face = side * k_range_half,
                           .out = side,
                           .rear = m_range_back + k_wall,
                           .front = m_range_front - k_wall,
                           .foot = k_plinth_top,
                           .socle_top = m_floor + k_socle,
                           .top = top,
                           .thickness = k_wall});
    }

    const float inside = m_range_front - k_wall;
    int trade = 0;
    for (const Outline::Opening& bay : ways) {
      Dress::add_room(m_desc,
                      {.x0 = bay.from - 0.08F,
                       .x1 = bay.to + 0.08F,
                       .foot = m_floor,
                       .top = bay.top + 0.04F,
                       .front = inside,
                       .depth = 0.54F});
      const float middle = (bay.from + bay.to) * 0.5F;
      if (trade == 1) {
        add_counter(middle);
      } else {
        add_shop_wares(
            m_desc, {middle, m_floor + 0.008F, inside - 0.17F}, m_goods, trade);
      }
      ++trade;
    }
    if (intact()) {
      add_shop_shades();
    }
  }

  // Cloth over the bays on either side of the keeper's.
  void add_shop_shades() {
    for (const std::size_t bay : {std::size_t{0}, k_bays.size() - 1}) {
      const Dress::Awning awning{.x0 = k_bays[bay] - 0.38F,
                                 .x1 = k_bays[bay] + 0.38F,
                                 .back = {m_range_front + 0.012F, m_door_top + 0.075F},
                                 .front = {m_range_front + 0.36F, m_door_top - 0.045F},
                                 .sag = 0.070F,
                                 .fall = 0.055F,
                                 .seed = 31 + static_cast<int>(bay)};
      Dress::add_awning(m_desc, awning);
      Dress::add_awning_poles(m_desc, m_dress, awning, m_floor);
    }
  }

  // The keeper stands behind this one.
  void add_counter(float x) {
    const float top_y = m_floor + 0.23F;
    const float front_z = m_range_front - 0.03F;
    plaster(x - 0.25F, x + 0.25F, m_floor, top_y - 0.03F, front_z - 0.13F, front_z);
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_parts.box(x - 0.265F,
                  x + 0.265F,
                  top_y - 0.03F,
                  top_y,
                  front_z - 0.145F,
                  front_z + 0.015F,
                  m_dress.trim);
    }
    for (const float at : {-0.15F, 0.15F}) {
      add_market_amphora(m_desc,
                         {x + at, top_y, front_z - 0.065F},
                         m_goods.clay,
                         m_goods.clay_dark,
                         0.72F,
                         true);
    }
  }

  void add_roof() {
    BuildingPartLabel const label(m_desc, "roof");
    if (!intact()) {
      BuildingPartMaterial const timber(m_desc, k_building_material_wood);
      for (int i = 0; i < 5; ++i) {
        const float x = -1.0F + (0.5F * static_cast<float>(i));
        m_parts.box(x - 0.025F,
                    x + 0.025F,
                    m_wall_top - 0.115F,
                    m_wall_top - 0.065F,
                    m_range_back + 0.02F,
                    m_range_front - (0.40F * decay_hash(i + 5)),
                    m_dress.timber_dark * 0.7F);
      }
      return;
    }
    if (!m_dress.punic()) {
      add_tiles();
    } else {
      add_vaults();
    }
  }

  // Pantiles rise from the front to the rear wall.
  void add_tiles() {
    const float rise = m_look.roof_high - m_look.roof_low;
    const float front = m_range_front + 0.08F;
    Dress::add_cornice(m_desc,
                       m_dress,
                       {.x0 = -k_range_half,
                        .x1 = k_range_half,
                        .face = m_range_front,
                        .foot = m_look.roof_low - 0.085F,
                        .height = 0.085F,
                        .flare = 0.05F});
    Dress::add_cornice(m_desc,
                       m_dress,
                       {.x0 = -k_range_half,
                        .x1 = k_range_half,
                        .face = m_range_back,
                        .out = -1.0F,
                        .foot = m_look.roof_high - 0.085F,
                        .height = 0.085F,
                        .flare = 0.03F});
    // The rear wall goes up to the high side, and the ends rise with the tiles.
    plaster(-k_range_half,
            k_range_half,
            m_wall_top,
            m_look.roof_high,
            m_range_back,
            m_range_back + k_wall);
    BuildingPartMaterial const limewash(m_desc, k_building_material_limewash);
    const BuildingOutline end{{m_range_front, m_wall_top - 0.004F},
                              {m_range_front, m_look.roof_low},
                              {m_range_back + 0.01F, m_look.roof_high},
                              {m_range_back + 0.01F, m_wall_top - 0.004F}};
    for (const float side : {-1.0F, 1.0F}) {
      m_desc.add_palette_extrusion(
          end,
          {0, side * (k_range_half - k_wall), side * k_range_half},
          k_lot_wall_slot);
    }
    plaster(-k_range_half,
            k_range_half,
            m_wall_top - 0.004F,
            m_look.roof_low,
            m_range_front - k_wall,
            m_range_front);
    add_pantile_roof(m_desc,
                     PantileRoof{.x0 = -k_range_half - 0.02F,
                                 .x1 = k_range_half + 0.02F,
                                 .eave_y = m_look.roof_low,
                                 .front_z = front,
                                 .rear_z = m_range_back,
                                 .rise = rise,
                                 .tile = m_dress.tile,
                                 .tile_light = m_dress.tile_light,
                                 .tile_dark = m_dress.tile_dark,
                                 .cover_pitch = 0.18F,
                                 .lean_to = true});
  }

  // A terrace with a low vault over every shop.
  void add_vaults() {
    Dress::add_terrace(m_desc,
                       m_dress,
                       {.x0 = -k_range_half,
                        .x1 = k_range_half,
                        .rear = m_range_back,
                        .front = m_range_front,
                        .deck = m_look.roof_low - 0.05F,
                        .top = m_look.roof_low + 0.045F,
                        .vaults = 3,
                        .vault_rise = 0.13F});
  }

  void add_booths() {
    BuildingPartLabel const label(m_desc, "booth");
    int index = 0;
    for (const float side : {-1.0F, 1.0F}) {
      const MarketBooth booth{.x = side * Square::k_booth.x,
                              .z = Square::k_booth.z,
                              .along_z = true,
                              .front = -side,
                              .ground = m_floor,
                              .counter_top = 0.36F,
                              .eave = Square::k_booth.top,
                              .ridge = Square::k_booth.top + Square::k_booth.rise,
                              .half_run = Square::k_booth.half_z,
                              .half_depth = Square::k_booth.half_x,
                              .cloth_slot =
                                  index == 0 ? k_lot_cloth_slot : k_lot_accent_slot,
                              .dyed = index != 0,
                              .seed = 23 + (index * 9),
                              .timber = m_goods.timber,
                              .timber_dark = m_goods.timber_dark};
      add_market_booth(m_desc, booth);
      for (const float u : {-0.24F, 0.0F, 0.24F}) {
        const QVector3D on = booth.at(u, booth.counter_top, booth.counter_w());
        if (index == 0) {
          add_market_basket(m_desc,
                            on,
                            0.085F,
                            m_goods,
                            u < 0.1F ? QVector3D(0.72F, 0.16F, 0.14F)
                                     : QVector3D(0.92F, 0.76F, 0.20F),
                            QVector3D(0.42F, 0.16F, 0.36F));
        } else {
          add_market_sack(m_desc,
                          on,
                          0.080F,
                          0.11F,
                          m_goods,
                          u < -0.1F  ? QVector3D(0.86F, 0.72F, 0.40F)
                          : u < 0.1F ? QVector3D(0.80F, 0.38F, 0.10F)
                                     : QVector3D(0.36F, 0.42F, 0.16F),
                          true);
        }
      }
      ++index;
    }
  }

  // Two battered pillars with the city's crown mark the way in, and its fire burns on
  // them.
  void add_gate() {
    BuildingPartLabel const label(m_desc, "gate");
    constexpr float k_pillar = Square::k_pillar.half_x;
    constexpr float k_z = Square::k_pillar.z;
    const float top = m_state == BuildingState::Normal    ? Square::k_pillar.top
                      : m_state == BuildingState::Damaged ? 0.62F
                                                          : 0.34F;
    const float crown = intact() ? Square::k_pillar.rise : 0.0F;
    for (const float side : {-1.0F, 1.0F}) {
      const float x = side * Square::k_pillar.x;
      Dress::add_pillar(
          m_desc,
          m_dress,
          {.foot = {x, m_floor, k_z}, .half = k_pillar, .top = top, .crown = crown});
      if (intact()) {
        Motif::add_fire_bowl(m_desc, {x, top + crown, k_z}, m_dress.punic(), 1.15F);
      }
    }
  }

  void add_well() {
    BuildingPartLabel const label(m_desc, "well");
    constexpr float k_z = Square::k_well_z;
    constexpr float k_radius = Square::k_well_radius;
    const float rim = m_floor + Square::k_rim_height;
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_desc.add_axial_mesh(Basin::curb,
                            {0.0F, m_floor - 0.01F, k_z},
                            {0.0F, rim, k_z},
                            k_radius,
                            m_dress.trim);
    }
    // One looks deep down into a well, and at the floor of a fountain.
    const QVector3D floor = m_dress.trim * (m_look.fountain ? 0.62F : 0.22F);
    Basin::add_round_pool(m_desc, {0.0F, rim - 0.06F, k_z}, k_radius, floor);
    if (!intact()) {
      return;
    }
    if (m_look.fountain) {
      add_fountain_pier(k_z, rim, floor);
      return;
    }
    BuildingPartMaterial const wood(m_desc, k_building_material_wood);
    constexpr float k_beam = Square::k_beam;
    for (const float x : {-0.205F, 0.205F}) {
      m_desc.add_box({x, (m_floor + k_beam) * 0.5F, k_z},
                     {0.022F, (k_beam - m_floor) * 0.5F, 0.022F},
                     m_dress.timber_dark);
    }
    m_desc.add_box({0.0F, k_beam, k_z}, {0.27F, 0.026F, 0.026F}, m_dress.timber_dark);
    const QVector3D knot(0.0F, 0.50F, k_z);
    m_desc.add_axial_mesh(
        Basin::strand, {0.0F, k_beam, k_z}, knot, 0.006F, m_goods.rope);
    Basin::add_pail(m_desc, knot, 0.050F, m_dress.timber, m_goods.rope);
  }

  // Rome lets its water run: from a pier with the city's own crown, to either side.
  void add_fountain_pier(float z, float rim, const QVector3D& floor) {
    constexpr float k_pier = 0.058F;
    const float top = rim + 0.24F;
    BuildingPartMaterial const stone(m_desc, k_building_material_stone);
    m_desc.add_box({0.0F, (m_floor + top) * 0.5F, z},
                   {k_pier, (top - m_floor) * 0.5F, k_pier},
                   m_dress.trim);
    Dress::add_crown(m_desc,
                     m_dress.head,
                     {.foot = {0.0F, top, z},
                      .half_x = k_pier,
                      .half_z = k_pier,
                      .height = 0.06F,
                      .flare = 0.024F},
                     m_dress.trim);
    for (const float side : {-1.0F, 1.0F}) {
      Basin::add_fall(m_desc,
                      {side * (k_pier - 0.01F), top - 0.05F, z},
                      {side * (k_pier + 0.062F), rim - 0.06F, z},
                      0.011F,
                      floor);
    }
  }

  void add_stumps() {
    BuildingPartLabel const label(m_desc, "shops");
    Dress::add_ruin(m_desc,
                    m_dress,
                    {.x0 = -k_range_half,
                     .x1 = k_range_half,
                     .rear = m_range_back,
                     .front = m_range_front,
                     .way_from = -0.62F,
                     .way_to = 0.36F,
                     .foot = k_plinth_top,
                     .low = 0.13F,
                     .high = 0.42F,
                     .socle = k_socle,
                     .thickness = k_wall,
                     .seed = 12});
  }

  LotParts m_parts;
  BuildingArchetypeDesc& m_desc;
  BuildingState m_state;
  const MarketSquareLook& m_look;
  const MarketGoodsPalette& m_goods;
  const Dress::Style& m_dress;
  float m_floor;
  float m_range_front;
  float m_range_back;
  float m_wall_top;
  float m_door_top;
};

} // namespace

auto build_market_square_desc(const MarketSquareLook& look,
                              BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc{std::string(look.name)};
  SquareBuilder(desc, look, state).build();
  desc.turn_to_minus_x();
  add_ruin_dressing(desc,
                    RuinDressing{.extent = QVector3D(1.12F, 0.0F, 1.12F),
                                 .stone = look.dress.stone,
                                 .stone_dark = look.dress.socle,
                                 .timber = look.dress.timber_dark,
                                 .ground_y = look.yard,
                                 .scale = 1.0F,
                                 .seed = 223});
  return desc;
}

} // namespace Render::GL
