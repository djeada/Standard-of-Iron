#include "render/entity/nations/carthage/home_authoring.h"

#include <QVector3D>

#include <array>
#include <span>
#include <string>

#include "game/visuals/town_layout.h"
#include "render/entity/basin.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_outlines.h"
#include "render/entity/home_yard.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_lot.h"
#include "render/entity/pottery.h"
#include "render/entity/town_dress.h"

namespace Render::GL::Carthage {
namespace {

using Game::Visuals::Town::Block;
using Game::Visuals::Town::terrace_traits;
using Game::Visuals::Town::TerraceTraits;
using Feature = TerraceTraits::Feature;
namespace Lot = Game::Visuals::Town::TerraceLot;

constexpr float k_face = Lot::k_walls;
constexpr float k_wall = 0.10F;
constexpr float k_footing = 1.14F;
constexpr float k_floor = 0.20F;
constexpr float k_crown = 0.15F;
constexpr float k_band = 0.05F;
constexpr float k_door_frame = 0.055F;
constexpr std::array k_door{Outline::Opening{-0.25F, 0.25F, k_floor + 0.64F}};
// So much is left of a house when the rest of it has fallen in.
constexpr float k_broken_off = 0.40F;

constexpr QVector3D k_clay{0.66F, 0.40F, 0.25F};
constexpr QVector3D k_slip{0.30F, 0.22F, 0.14F};
// Dark enough for the shader to put a lamp down there in the evening.
constexpr QVector3D k_dark{0.105F, 0.090F, 0.080F};

class HomeBuilder {
public:
  HomeBuilder(BuildingArchetypeDesc& desc, BuildingState state, int variant)
      : m_parts(desc)
      , m_desc(desc)
      , m_dress(Dress::carthage_style())
      , m_state(state)
      , m_variant(variant)
      , m_lot(terrace_traits(variant))
      , m_deck(m_lot.wall_height + Lot::k_deck_line)
      , m_walls_top(m_deck + Lot::k_parapet - k_crown)
      , m_right(state == BuildingState::Normal ? k_face : k_broken_off) {}

  void build() {
    {
      BuildingPartLabel const label(m_desc, "footing");
      Dress::add_footing(
          m_desc, m_dress, {.half = k_footing, .walls = k_face, .top = k_floor});
    }
    if (m_state == BuildingState::Destroyed) {
      BuildingPartLabel const label(m_desc, "walls");
      Dress::add_ruin(m_desc,
                      m_dress,
                      {.x0 = -k_face,
                       .x1 = k_face,
                       .rear = -k_face,
                       .front = k_face,
                       .way_from = k_door[0].from,
                       .way_to = k_door[0].to,
                       .foot = k_floor,
                       .socle = 0.05F,
                       .thickness = k_wall,
                       .seed = 137 + m_variant});
    } else {
      add_walls();
      add_windows();
      add_roof();
      add_on_the_roof();
    }
    add_home_yard(m_desc, m_dress, k_footing, 7 + (m_variant * 19));
    add_ruin_dressing(m_desc,
                      RuinDressing{.extent = QVector3D(0.94F, 0.0F, 0.94F),
                                   .stone = m_dress.stone,
                                   .stone_dark = m_dress.stone_shade,
                                   .timber = m_dress.timber_dark,
                                   .ground_y = k_floor,
                                   .scale = 1.0F,
                                   .seed = 137});
  }

private:
  [[nodiscard]] auto intact() const -> bool { return m_state == BuildingState::Normal; }

  void add_walls() {
    BuildingPartLabel const label(m_desc, "walls");
    for (const float out : {1.0F, -1.0F}) {
      const bool front = out > 0.0F;
      const Dress::Wall wall{.x0 = -k_face,
                             .x1 = k_face,
                             .foot = k_floor,
                             .top = m_walls_top,
                             .face = out * k_face,
                             .out = out,
                             .thickness = k_wall,
                             .openings = std::span(k_door).first(front ? 1U : 0U),
                             .broken = intact()
                                           ? Outline::Break{}
                                           : Outline::Break{.from = k_broken_off,
                                                            .low = k_floor + 0.24F,
                                                            .high = k_floor + 0.62F,
                                                            .seed = m_variant * 23}};
      Dress::add_wall(m_desc, m_dress, wall);
      if (front) {
        Dress::add_surrounds(m_desc, m_dress, wall, k_door_frame);
      }
    }
    const auto across = [&](float x0, float x1, float top) {
      m_parts.slot(x0,
                   x1,
                   k_floor,
                   top,
                   -k_face + k_wall,
                   k_face - k_wall,
                   k_lot_wall_slot,
                   k_building_material_limewash);
    };
    constexpr float k_fallen = k_floor + 0.30F;
    across(-k_face, -k_face + k_wall, m_walls_top);
    across(k_face - k_wall, k_face, intact() ? m_walls_top : k_fallen);
    if (!intact()) {
      across(m_right - 0.06F, m_right, m_walls_top);
    }
    Dress::add_corners(m_desc,
                       m_dress,
                       {.half_x = k_face,
                        .half_z = k_face,
                        .foot = k_floor,
                        .left_top = m_walls_top - k_band,
                        .right_top = intact() ? m_walls_top - k_band : k_fallen});

    BuildingPartLabel const door(m_desc, "front_door");
    const Outline::Opening& way = k_door[0];
    Dress::add_plank_door(m_desc,
                          {way.from - 0.02F, way.to + 0.02F, way.top + 0.02F},
                          k_floor,
                          k_face - k_wall - 0.004F,
                          1.0F,
                          m_dress.timber,
                          m_variant * 40);
    Dress::add_door_head(
        m_desc, m_dress, {.opening = way, .face = k_face, .width = k_door_frame});
  }

  void add_windows() {
    BuildingPartLabel const label(m_desc, "windows");
    for (const float x : {-0.70F, 0.70F}) {
      if (x < m_right) {
        Dress::add_window(
            m_desc,
            m_dress,
            {.at = x,
             .half = 0.095F,
             .sill = k_floor + 0.33F,
             .top = k_floor + 0.64F,
             .face = k_face,
             .frame = 0.036F,
             .shut = decay_hash((m_variant * 7) + (x > 0.0F ? 1 : 2)) < 0.3F});
      }
    }
    // The house has shutters to these, which its people open and close.
    for (const float side : {-1.0F, 1.0F}) {
      if (side * k_face > m_right) {
        continue;
      }
      for (const float z : {-0.32F, 0.32F}) {
        Dress::add_window(m_desc,
                          m_dress,
                          {.at = z,
                           .half = 0.075F,
                           .sill = 0.36F,
                           .top = 0.80F,
                           .face = side * k_face,
                           .out = side,
                           .axis = 0,
                           .frame = 0.034F,
                           .proud = 0.018F});
      }
    }
    for (const float x : {-0.46F, 0.46F}) {
      if (x < m_right) {
        Dress::add_window(m_desc,
                          m_dress,
                          {.at = x,
                           .half = 0.11F,
                           .sill = 0.52F,
                           .top = 0.84F,
                           .face = -k_face,
                           .out = -1.0F});
      }
    }
  }

  void add_roof() {
    BuildingPartLabel const label(m_desc, "terrace");
    Dress::add_terrace(m_desc,
                       m_dress,
                       {.x0 = -k_face,
                        .x1 = m_right,
                        .rear = -k_face,
                        .front = k_face,
                        .deck = m_deck,
                        .top = m_deck + Lot::k_parapet,
                        .crown = k_crown,
                        .flare = 0.060F,
                        .parapet = Lot::k_parapet_width,
                        .band = k_band});
  }

  void add_on_the_roof() {
    if (intact()) {
      add_stair_head();
      add_shade();
    }
    BuildingPartLabel const label(m_desc, "roof_feature");
    switch (m_lot.feature) {
    case Feature::UpperRoom:
      add_upper_room();
      break;
    case Feature::Cistern:
      if (intact()) {
        constexpr auto cistern = Lot::k_cistern;
        Basin::add_trough(m_desc,
                          {cistern.x, m_deck, cistern.z},
                          {cistern.half_x, cistern.top * 0.5F, cistern.half_z},
                          m_dress.trim);
      }
      break;
    case Feature::LightWell:
      add_light_well();
      break;
    default:
      if (intact() && !m_lot.pergola) {
        add_herb_bed(m_desc,
                     m_dress,
                     {.foot = {0.30F, m_deck, 0.79F},
                      .half_x = 0.46F,
                      .half_z = 0.080F,
                      .growth = 0.12F,
                      .seed = m_variant + 3});
      }
      break;
    }
  }

  void add_stair_head() {
    BuildingPartLabel const label(m_desc, "stair_head");
    constexpr auto room = Lot::k_stair_head;
    Dress::add_roof_room(m_desc, m_dress, room, m_deck);
    Dress::add_flue(m_desc,
                    m_dress,
                    {.foot = {room.x, m_deck + room.top - 0.004F, room.z},
                     .half = 0.055F,
                     .top = m_deck + room.top + 0.135F});
  }

  void add_upper_room() {
    constexpr auto room = Lot::k_upper_room;
    Dress::add_roof_room(m_desc, m_dress, room, m_deck, -0.15F);
    Dress::add_window(m_desc,
                      m_dress,
                      {.at = room.x + 0.17F,
                       .half = 0.075F,
                       .sill = m_deck + 0.19F,
                       .top = m_deck + 0.40F,
                       .face = room.z + room.half_z - 0.045F,
                       .frame = 0.028F,
                       .proud = 0.018F});
  }

  // Light for the rooms below, and a grid over it so that nobody steps into it.
  void add_light_well() {
    constexpr auto well = Lot::k_light_well;
    constexpr float k_kerb = 0.045F;
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      Dress::add_ring(m_desc,
                      Basin::wall_section(well.top, k_kerb, 0.004F),
                      {well.x, m_deck, well.z},
                      well.half_x + k_kerb,
                      well.half_z + k_kerb,
                      m_dress.trim);
      m_desc.add_box(
          {well.x, m_deck, well.z}, {well.half_x, 0.004F, well.half_z}, k_dark);
    }
    {
      BuildingPartMaterial const timber(m_desc, k_building_material_wood);
      constexpr int k_bars = 7;
      constexpr float k_half = 0.011F;
      for (int bar = 0; bar < k_bars; ++bar) {
        const float share = (static_cast<float>(bar) + 0.5F) / k_bars;
        m_desc.add_box({well.x + (well.half_x * ((2.0F * share) - 1.0F)),
                        m_deck + well.top - k_half - 0.004F,
                        well.z},
                       {k_half, k_half, well.half_z + 0.02F},
                       m_dress.timber_dark);
      }
    }
    if (!intact()) {
      return;
    }
    // A cypress grows in this one.
    const QVector3D pot(0.62F, m_deck, 0.62F);
    add_pottery(m_desc,
                VesselForm::Planter,
                pot,
                pot + QVector3D(0.0F, 0.152F, 0.0F),
                0.115F,
                k_clay,
                k_slip,
                k_building_state_mask_intact);
  }

  void add_shade() {
    const Block shade = m_lot.shade();
    if (!m_lot.pergola) {
      Dress::add_roof_shade(m_desc, m_dress, shade, m_deck);
      return;
    }
    const float top = m_deck + shade.top;
    constexpr float k_slat = 0.017F;
    constexpr float k_beam = 0.026F;
    const float beams = top - (2.0F * k_slat);
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    {
      BuildingPartLabel const label(m_desc, "shade");
      constexpr int k_slats = 9;
      for (int slat = 0; slat < k_slats; ++slat) {
        const float share = static_cast<float>(slat) / (k_slats - 1);
        m_desc.add_box({shade.x,
                        top - k_slat,
                        shade.z + ((shade.half_z - 0.03F) * ((2.0F * share) - 1.0F))},
                       {shade.half_x, k_slat, 0.022F},
                       weathered(m_dress.timber_light, slat + 3, 0.06F));
      }
      for (const float side : {-1.0F, 1.0F}) {
        m_desc.add_box(
            {shade.x + (side * (shade.half_x - 0.07F)), beams - k_beam, shade.z},
            {k_beam, k_beam, shade.half_z},
            m_dress.timber);
      }
    }
    BuildingPartLabel const label(m_desc, "shade_posts");
    const float head = beams - (2.0F * k_beam);
    for (const float x : {-1.0F, 1.0F}) {
      for (const float z : {-1.0F, 1.0F}) {
        m_desc.add_box({shade.x + (x * (shade.half_x - 0.07F)),
                        (m_deck + head) * 0.5F,
                        shade.z + (z * (shade.half_z - 0.05F))},
                       {0.021F, (head - m_deck) * 0.5F, 0.021F},
                       m_dress.timber_dark);
      }
    }
  }

  LotParts m_parts;
  BuildingArchetypeDesc& m_desc;
  const Dress::Style& m_dress;
  BuildingState m_state;
  int m_variant;
  TerraceTraits m_lot;
  float m_deck;
  float m_walls_top;
  float m_right;
};

} // namespace

auto build_home_desc(BuildingState state, int variant) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(variant == 0
                                 ? "carthage_home"
                                 : "carthage_home_variant_" + std::to_string(variant));
  HomeBuilder(desc, state, variant).build();
  return desc;
}

} // namespace Render::GL::Carthage
