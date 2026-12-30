#include "render/entity/nations/roman/home_authoring.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <string>

#include "game/visuals/town_layout.h"
#include "render/entity/basin.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_outlines.h"
#include "render/entity/garden_herbs.h"
#include "render/entity/home_yard.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_lot.h"
#include "render/entity/nations/roman/building_architecture.h"
#include "render/entity/pottery.h"
#include "render/entity/town_dress.h"
#include "render/entity/town_roof.h"

namespace Render::GL::Roman {
namespace {

namespace Lot = Game::Visuals::Town::RomanHomeLot;
using Game::Visuals::Town::roman_home_traits;
using Game::Visuals::Town::RomanHomeTraits;
using Roof = RomanHomeTraits::Roof;
using Lot::k_floor;

// The street door, side shutters, washing line and kitchen vent have live
// counterparts in home_renderer.cpp. Leave those four places to the household.
constexpr float k_face = 0.96F;
constexpr float k_wall = 0.08F;
constexpr float k_inside = k_face - k_wall;
constexpr float k_footing = 1.18F;
constexpr float k_step = 0.08F;
constexpr float k_broken_off = 0.36F;
constexpr Outline::Opening k_door{-0.25F, 0.25F, k_floor + 0.64F};
constexpr QVector3D k_charred{0.15F, 0.12F, 0.10F};
constexpr QVector3D k_black{0.16F, 0.13F, 0.11F};

class HomeBuilder {
public:
  HomeBuilder(BuildingArchetypeDesc& desc, BuildingState state, int variant)
      : m_parts(desc)
      , m_desc(desc)
      , m_dress(Dress::roman_style())
      , m_state(state)
      , m_variant(variant)
      , m_lot(roman_home_traits(variant)) {}

  void build() {
    {
      BuildingPartLabel const label(m_desc, "footing");
      Dress::add_footing(
          m_desc,
          m_dress,
          {.half = k_footing, .walls = k_face, .step = k_step, .top = k_floor});
    }
    if (m_state == BuildingState::Destroyed) {
      BuildingPartLabel const label(m_desc, "walls");
      Dress::add_ruin(m_desc,
                      m_dress,
                      {.x0 = -k_face,
                       .x1 = k_face,
                       .rear = -k_face,
                       .front = k_face,
                       .way_from = k_door.from,
                       .way_to = k_door.to,
                       .foot = k_floor,
                       .socle = 0.05F,
                       .thickness = k_wall,
                       .seed = 101 + m_variant});
    } else {
      add_ground_floor();
      if (intact()) {
        add_house();
      } else {
        add_rafters();
      }
    }
    add_frontage();
    add_ruin_dressing(m_desc,
                      RuinDressing{.extent = QVector3D(0.92F, 0.0F, 0.92F),
                                   .stone = m_dress.stone,
                                   .stone_dark = m_dress.stone_shade,
                                   .timber = m_dress.timber_dark,
                                   .ground_y = k_floor,
                                   .scale = 1.0F,
                                   .seed = 101 + m_variant});
  }

private:
  [[nodiscard]] auto intact() const -> bool { return m_state == BuildingState::Normal; }

  // The garden and the atrium have planted thresholds. A potter stacks
  // his stock beside the stall, clear of the steps where people sit.
  void add_frontage() {
    BuildingPartLabel const label(m_desc, "frontage");
    switch (m_lot.roof) {
    case Roof::Compluvium:
    case Roof::Garden:
      for (float side : {-1.0F, 1.0F}) {
        add_herb_bed(m_desc,
                     m_dress,
                     {.foot = {side * 0.79F, k_step, 1.088F},
                      .half_x = 0.235F,
                      .half_z = 0.092F,
                      .kerb = 0.075F,
                      .growth = m_lot.roof == Roof::Garden ? 0.20F : 0.105F,
                      .seed = m_variant + (side < 0 ? 9 : 27)});
      }
      break;
    case Roof::Loft:
    case Roof::GableX: {
      const float side = m_lot.roof == Roof::Loft ? 1.0F : -1.0F;
      for (int i = 0; i < 3; ++i) {
        const float x = side * (0.65F + 0.165F * static_cast<float>(i));
        const float y = i == 1 ? 0.39F : 0.29F;
        add_pottery(m_desc,
                    side > 0 ? VesselForm::StoreJar : VesselForm::Italic,
                    {x, k_step, 1.10F},
                    {x, y, 1.10F},
                    0.074F,
                    m_dress.tile,
                    m_dress.tile_dark,
                    k_building_state_mask_intact);
      }
      break;
    }
    case Roof::Gallery: {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      for (float side : {-1.0F, 1.0F}) {
        // The benches are part of the street face, built into its base.
        for (float x : {0.60F, 0.93F}) {
          m_desc.add_box({side * x, 0.16F, 1.08F},
                         {0.039F, 0.08F, 0.092F},
                         m_dress.stone_shade,
                         k_building_state_mask_intact);
        }
        m_desc.add_box({side * 0.765F, 0.26F, 1.077F},
                       {0.236F, 0.03F, 0.101F},
                       m_dress.trim,
                       k_building_state_mask_intact);
      }
      break;
    }
    case Roof::GableZ:
      add_home_yard(m_desc, m_dress, k_footing, 3);
      break;
    }
  }

  // At the garden gate and the atrium, a stone lintel spans straight jambs.
  void add_lintel(const Dress::Wall& wall) {
    BuildingOutline opening{{-k_face, wall.top},
                            {-k_face, k_floor},
                            {k_door.from, k_floor},
                            {k_door.from, k_door.top},
                            {k_door.to, k_door.top},
                            {k_door.to, k_floor},
                            {k_face, k_floor},
                            {k_face, wall.top}};
    {
      BuildingPartMaterial const lime(m_desc, k_building_material_limewash);
      m_desc.add_palette_extrusion(opening, {2, k_inside, k_face}, k_lot_wall_slot);
    }
    BuildingPartMaterial const frame(m_desc, k_building_material_stone);
    for (float side : {-1.0F, 1.0F}) {
      m_desc.add_box({side * 0.289F, (k_floor + k_door.top) * 0.5F, k_face},
                     {0.039F, (k_door.top - k_floor) * 0.5F, 0.045F},
                     m_dress.stone);
    }
    m_desc.add_box(
        {0, k_door.top + 0.0225F, k_face}, {0.347F, 0.0225F, 0.048F}, m_dress.trim);
  }

  // An arch cut through the shop wall looks in on the counter. The other
  // houses turn their rooms towards the court, with high lights to the street.
  void add_ground_floor() {
    BuildingPartLabel const label(m_desc, "walls");
    const bool left = m_lot.roof == Roof::GableX;
    const bool right = intact() && m_lot.roof == Roof::Loft;
    constexpr Outline::Opening k_left{-0.88F, -0.37F, 0.91F};
    constexpr Outline::Opening k_right{0.37F, 0.88F, 0.88F};
    constexpr std::array k_ways{k_left, k_door, k_right};
    const auto ways = std::span(k_ways).subspan(left ? 0 : 1, left || right ? 2 : 1);
    for (const float side : {-1.0F, 1.0F}) {
      const bool street = side > 0;
      const Dress::Wall wall{.x0 = -k_face,
                             .x1 = k_face,
                             .foot = k_floor,
                             .top = m_lot.wall_top,
                             .face = side * k_face,
                             .out = side,
                             .thickness = k_wall,
                             .openings = street ? ways : ways.first(0),
                             .broken = intact()
                                           ? Outline::Break{}
                                           : Outline::Break{.from = k_broken_off,
                                                            .low = k_floor + 0.24F,
                                                            .high = k_floor + 0.62F,
                                                            .seed = m_variant * 29}};
      if (street && intact() &&
          (m_lot.roof == Roof::Compluvium || m_lot.roof == Roof::Garden)) {
        add_lintel(wall);
      } else {
        Dress::add_wall(m_desc, m_dress, wall);
        if (street) {
          Dress::add_surrounds(m_desc, m_dress, wall, 0.045F);
        }
      }
      Dress::add_socle(m_desc, m_dress, wall, 0.10F, 0.016F);
      const float x = side * (k_face - k_wall * 0.5F);
      const bool fallen = street && !intact();
      m_parts.slot(x - k_wall * 0.5F,
                   x + k_wall * 0.5F,
                   k_floor,
                   fallen ? k_floor + 0.30F : m_lot.wall_top,
                   -k_inside,
                   k_inside,
                   k_lot_wall_slot,
                   k_building_material_limewash);
      m_parts.slot(x - 0.049F,
                   x + 0.049F,
                   k_floor,
                   0.30F,
                   -k_face,
                   k_face,
                   k_lot_accent_slot,
                   k_building_material_limewash);
      if (fallen) {
        continue;
      }
      for (float z : {-0.32F, 0.32F}) {
        Dress::add_window(m_desc,
                          m_dress,
                          {.at = z,
                           .half = 0.13F,
                           .sill = 0.36F,
                           .top = 0.80F,
                           .face = side * k_face,
                           .out = side,
                           .axis = 0,
                           .frame = 0.036F,
                           .proud = 0.020F});
      }
      Dress::add_window(m_desc,
                        m_dress,
                        {.at = side * 0.58F,
                         .half = 0.12F,
                         .sill = 0.49F,
                         .top = 0.81F,
                         .face = -k_face,
                         .out = -1.0F,
                         .shut = (side < 0) == (m_variant % 2 == 0)});
      if (side < 0 ? left : right) {
        add_shop(side < 0 ? k_left : k_right);
      } else {
        add_fresco(side);
      }
    }
    add_way_in();
  }

  void add_way_in() {
    BuildingPartLabel const label(m_desc, "front_door");
    Dress::add_room(m_desc,
                    {.x0 = -0.30F,
                     .x1 = 0.30F,
                     .foot = k_floor,
                     .top = k_door.top + 0.04F,
                     .front = k_inside,
                     .depth = 0.38F});
    {
      BuildingPartMaterial const wood(m_desc, k_building_material_wood);
      m_desc.add_axial_mesh(Basin::strand,
                            {k_door.from, 0.705F, 0.92F},
                            {k_door.to, 0.705F, 0.92F},
                            0.010F,
                            m_dress.timber_dark);
    }
    Dress::add_door_head(m_desc,
                         m_dress,
                         {.opening = k_door,
                          .face = k_face,
                          .width = 0.045F,
                          .board = 0.055F,
                          .cornice = 0.04F});
  }

  void add_fresco(float side) {
    BuildingPartLabel const label(m_desc, "painted_plaster");
    const bool blind = m_lot.roof == Roof::Compluvium;
    const float x = side * 0.64F;
    if (m_lot.roof == Roof::Gallery) {
      m_parts.vent({x, 0.683F, 0.967F}, 0.188F, 0.135F, m_dress.timber);
      Dress::add_cornice(m_desc,
                         m_dress,
                         {.x0 = x - 0.234F,
                          .x1 = x + 0.234F,
                          .face = k_face,
                          .foot = 0.834F,
                          .height = 0.051F,
                          .flare = 0.048F,
                          .band = 0.0F});
      return;
    }
    const float top = blind ? 0.84F : 0.47F;
    {
      BuildingPartMaterial const paint(m_desc, k_building_material_limewash);
      m_desc.add_palette_box({x, (0.26F + top) * 0.5F, k_face},
                             {0.269F, (top - 0.26F) * 0.5F, 0.008F},
                             k_lot_accent_slot);
      m_desc.add_box({x, top, 0.969F}, {0.27F, 0.012F, 0.007F}, m_dress.trim);
      if (blind) {
        // A lozenge set into each plaster panel, in the colours of the floor.
        m_desc.add_rotated_box(
            {x, 0.57F, 0.969F}, {0.118F, 0.118F, 0.005F}, {0, 0, 45}, m_dress.stone);
        m_desc.add_rotated_box(
            {x, 0.57F, 0.975F}, {0.083F, 0.083F, 0.004F}, {0, 0, 45}, k_black);
        return;
      }
    }
    const bool pair = m_lot.roof == Roof::Garden;
    for (int i = 0; i < (pair ? 2 : 1); ++i) {
      Dress::add_window(m_desc,
                        m_dress,
                        {.at = x + (pair ? (i == 0 ? -0.106F : 0.106F) : 0.0F),
                         .half = pair ? 0.066F : 0.133F,
                         .sill = 0.57F,
                         .top = 0.835F,
                         .face = k_face,
                         .frame = 0.028F,
                         .shut = m_lot.roof == Roof::Loft});
    }
  }

  void add_shop(const Outline::Opening& shop) {
    BuildingPartLabel const label(m_desc, "taberna");
    const float x = (shop.from + shop.to) * 0.5F;
    Dress::add_room(m_desc,
                    {.x0 = shop.from - 0.02F,
                     .x1 = shop.to + 0.02F,
                     .foot = k_floor,
                     .top = shop.top,
                     .front = k_inside + 0.008F,
                     .depth = 0.36F});
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_desc.add_box({x, 0.284F, 0.88F}, {0.252F, 0.124F, 0.105F}, m_dress.stone_shade);
      m_desc.add_box({x, 0.42F, 0.89F}, {0.263F, 0.021F, 0.116F}, m_dress.trim);
    }
    for (int i : {-1, 0, 1}) {
      float const at = x + static_cast<float>(i) * 0.135F;
      add_pottery(m_desc,
                  i == 0 ? VesselForm::Italic : VesselForm::StoreJar,
                  {at, 0.441F, 0.90F},
                  {at, i == 0 ? 0.68F : 0.59F, 0.90F},
                  0.047F,
                  m_dress.tile,
                  m_dress.tile_dark,
                  k_building_state_mask_intact);
    }
    if (x < 0 && intact()) {
      Dress::add_awning(m_desc,
                        {.x0 = -0.98F,
                         .x1 = -0.32F,
                         .back = {k_face, 1.05F},
                         .front = {1.211F, 0.895F},
                         .sag = 0.032F,
                         .seed = 17,
                         .dyed = true});
      BuildingPartMaterial const wood(m_desc, k_building_material_wood);
      for (float post : {-0.966F, -0.334F}) {
        m_desc.add_cylinder(
            {post, 0.765F, k_face}, {post, 0.89F, 1.21F}, 0.018F, m_dress.timber);
      }
    }
  }

  void add_house() {
    {
      BuildingPartLabel const label(m_desc, "string_course");
      Dress::add_crown(m_desc,
                       m_dress.head,
                       {.foot = {0, m_lot.wall_top - 0.075F, 0},
                        .half_x = k_face,
                        .half_z = k_face,
                        .height = 0.075F,
                        .flare = 0.038F,
                        .depth = k_wall},
                       m_dress.stone);
    }
    switch (m_lot.roof) {
    case Roof::GableZ:
      add_high_hall();
      break;
    case Roof::GableX:
      add_workshop();
      break;
    case Roof::Compluvium:
      add_atrium();
      break;
    case Roof::Loft:
      add_pottery_loft();
      break;
    case Roof::Garden:
      add_garden();
      break;
    case Roof::Gallery:
      add_gallery();
      break;
    }
    for (auto const& wing : m_lot.wings) {
      if (wing.roof.rise > 0) {
        add_wing_roof(wing);
      }
    }
    BuildingPartLabel const label(m_desc, "flue");
    Dress::add_flue(
        m_desc,
        m_dress,
        {.foot = {0, m_lot.wall_top, -0.73F}, .half = 0.062F, .top = 1.74F});
  }

  void add_wing_roof(const Lot::Wing& wing) {
    BuildingPartLabel const label(m_desc, "tegulae");
    const auto& r = wing.roof;
    if (wing.along_z) {
      // The edge tiles overhang the bed of a high roof. Lower side
      // ranges run under that edge, tight against the clerestory.
      const float run = m_lot.roof == Roof::GableZ && r.x != 0.0F ? r.half_x + 0.036F
                                                                  : r.half_x - 0.015F;
      add_tiled_roof(m_desc,
                     {r.x, r.top, r.z},
                     r.half_z,
                     run,
                     r.rise,
                     true,
                     BuildingStateMask::Normal,
                     true);
      return;
    }
    const float firing = m_lot.roof == Roof::GableX ? 0.80F : 1.0F;
    add_pantile_roof(m_desc,
                     {.x0 = r.x - r.half_x,
                      .x1 = r.x + r.half_x,
                      .eave_y = r.top,
                      .front_z = r.z + r.half_z,
                      .rear_z = r.z - r.half_z,
                      .rise = r.rise,
                      .tile = m_dress.tile * firing,
                      .tile_light = m_dress.tile_light * firing,
                      .tile_dark = m_dress.tile_dark,
                      .cover_pitch = 0.18F,
                      .scale = 0.80F});
    for (float side : {-1.0F, 1.0F}) {
      float const at = r.x + side * (r.half_x - 0.076F);
      m_parts.gable(at - 0.024F,
                    at + 0.024F,
                    r.top,
                    r.rise,
                    r.z - r.half_z,
                    r.z + r.half_z,
                    k_lot_wall_slot,
                    k_building_material_limewash);
    }
  }

  void add_high_hall() {
    BuildingPartLabel const label(m_desc, "clerestory");
    const float top = m_lot.wings[0].roof.top;
    m_parts.slot(-0.45F,
                 0.45F,
                 m_lot.wall_top,
                 top,
                 -k_face,
                 k_face,
                 k_lot_wall_slot,
                 k_building_material_limewash);
    for (float side : {-1.0F, 1.0F}) {
      for (float z : {-0.62F, 0.0F, 0.62F}) {
        Dress::add_window(m_desc,
                          m_dress,
                          {.at = z,
                           .half = 0.12F,
                           .sill = top - 0.21F,
                           .top = top - 0.07F,
                           .face = side * 0.45F,
                           .out = side,
                           .axis = 0,
                           .frame = 0.023F});
      }
      m_parts.slot(-0.45F,
                   0.45F,
                   top - 0.055F,
                   top,
                   side * k_face - 0.012F,
                   side * k_face + 0.012F,
                   k_lot_accent_slot,
                   k_building_material_limewash);
      Dress::add_support(
          m_desc,
          m_dress,
          {.foot = {side * 0.39F, 0.22F, 1.108F}, .height = 0.755F, .radius = 0.043F});
    }
    m_parts.vent({0, 1.226F, 0.967F}, 0.21F, 0.093F, m_dress.timber_dark);
    {
      BuildingPartMaterial const wood(m_desc, k_building_material_wood);
      m_desc.add_box({0, 1.0F, 1.105F}, {0.471F, 0.031F, 0.045F}, m_dress.timber);
    }
    add_pantile_roof(m_desc,
                     {.x0 = -0.49F,
                      .x1 = 0.49F,
                      .eave_y = 1.03F,
                      .front_z = 1.18F,
                      .rear_z = k_face,
                      .rise = 0.095F,
                      .cover_pitch = 0.15F,
                      .scale = 0.70F,
                      .lean_to = true});
  }

  void add_workshop() {
    BuildingPartLabel const label(m_desc, "workshop");
    BuildingPartMaterial const wood(m_desc, k_building_material_wood);
    const auto& roof = m_lot.wings.front().roof;
    const float pitch = std::atan2(roof.rise, roof.half_z);
    const float y = roof.top + 0.43F * roof.rise - 0.02F;
    for (float side : {-1.0F, 1.0F}) {
      const float x = side * 0.973F;
      m_desc.add_box(
          {x, roof.top - 0.018F, 0}, {0.022F, 0.028F, 0.98F}, m_dress.timber_dark);
      for (float end : {-1.0F, 1.0F}) {
        m_desc.add_rotated_box({x, y, 0.444F * end},
                               {0.02F, 0.021F, 0.444F / std::cos(pitch)},
                               {pitch * 180.0F / std::numbers::pi_v<float> * end, 0, 0},
                               m_dress.timber);
      }
      m_desc.add_box({x, y, 0}, {0.02F, y - roof.top, 0.026F}, m_dress.timber);
    }
    for (int i = -4; i <= 4; ++i) {
      m_desc.add_box({static_cast<float>(i) * 0.21F, roof.top - 0.104F, 0.993F},
                     {0.028F, 0.028F, 0.052F},
                     m_dress.timber_dark);
    }
  }

  // Four mitred pitches run to the compluvium. The cover tiles get shorter
  // as they approach a valley. No slab crosses the opening above the water.
  void add_atrium() {
    BuildingPartLabel const label(m_desc, "compluvium");
    constexpr float outer = Lot::k_eaves;
    constexpr float inner = Lot::k_court;
    constexpr float run = outer - inner;
    const float top = m_lot.wall_top + Lot::k_atrium_bed;
    const float lip = top - Lot::k_atrium_fall;
    {
      BuildingPartMaterial const clay(m_desc, k_building_material_ceramic);
      Dress::add_ring(m_desc,
                      {{-run, -0.025F},
                       {0, Lot::k_atrium_fall - 0.025F},
                       {0, Lot::k_atrium_fall + 0.012F},
                       {-run, 0.012F}},
                      {0, lip, 0},
                      outer,
                      outer,
                      m_dress.tile);
      for (float side : {-1.0F, 1.0F}) {
        for (const bool across : {false, true}) {
          const auto tile = [side, across, lip](float at, float d) {
            const float y = lip + (d - inner) * Lot::k_atrium_fall / run + 0.018F;
            return across ? QVector3D(at, y, side * d) : QVector3D(side * d, y, at);
          };
          for (int i = -5; i <= 5; ++i) {
            const float at = static_cast<float>(i) * 0.176F;
            m_desc.add_cylinder(tile(at, std::max(inner, std::abs(at))),
                                tile(at, outer),
                                0.017F,
                                weathered(m_dress.tile_light, i + 19, 0.10F));
          }
          m_desc.add_cylinder(
              tile(-outer, outer), tile(outer, outer), 0.032F, m_dress.tile_dark);
          m_desc.add_cylinder(
              tile(-inner, inner), tile(inner, inner), 0.028F, m_dress.tile_dark);
        }
        for (float end : {-1.0F, 1.0F}) {
          m_desc.add_cylinder({side * inner, lip + 0.021F, end * inner},
                              {side * outer, top + 0.021F, end * outer},
                              0.026F,
                              m_dress.tile_dark);
        }
      }
    }
    {
      BuildingPartMaterial const timber(m_desc, k_building_material_wood);
      Dress::add_ring(m_desc,
                      {{-k_wall, 0}, {0, 0}, {0, 0.034F}, {-k_wall, 0.006F}},
                      {0, m_lot.wall_top, 0},
                      k_face,
                      k_face,
                      m_dress.timber_dark);
    }
    {
      BuildingPartLabel const shrine(m_desc, "pediment");
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_desc.add_tapered_box(
          {0, 1.034F, 0.997F}, {0.392F, 0.094F, 0.067F}, {.top_x = 0}, m_dress.trim);
      m_desc.add_tapered_box({0, 1.023F, 1.062F},
                             {0.288F, 0.068F, 0.009F},
                             {.top_x = 0},
                             m_dress.tile_dark);
      m_desc.add_cylinder(
          {0, 1.028F, 1.069F}, {0, 1.028F, 1.093F}, 0.044F, BuildingPalette::k_gold);
    }
    BuildingPartLabel const court(m_desc, "impluvium");
    for (float x : {-0.485F, 0.485F}) {
      for (float z : {-0.485F, 0.485F}) {
        Dress::add_support(
            m_desc,
            m_dress,
            {.foot = {x, k_floor, z}, .height = lip - k_floor, .radius = 0.042F});
      }
    }
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_desc.add_box({0, k_floor, 0}, {0.405F, 0.008F, 0.405F}, k_black);
      m_desc.add_box({0, k_floor + 0.01F, 0}, {0.37F, 0.006F, 0.37F}, m_dress.trim);
      for (float side : {-1.0F, 1.0F}) {
        for (float end : {-1.0F, 1.0F}) {
          m_desc.add_rotated_box({side * 0.31F, k_floor + 0.018F, end * 0.31F},
                                 {0.033F, 0.004F, 0.033F},
                                 {0, 45, 0},
                                 k_black);
        }
      }
    }
    Basin::add_trough(m_desc,
                      {0, k_floor + 0.016F, 0},
                      {0.267F, 0.024F, 0.267F},
                      m_dress.stone,
                      BuildingStateMask::Normal,
                      0.044F);
  }

  // Pottery dries on the low roof in the sun, beside the shuttered loft.
  void add_pottery_loft() {
    BuildingPartLabel const label(m_desc, "potters_loft");
    float const deck = m_lot.wall_top;
    float const top = m_lot.wings[0].roof.top;
    m_parts.slot(-k_face,
                 -0.29F,
                 deck,
                 top,
                 -k_face,
                 k_face,
                 k_lot_wall_slot,
                 k_building_material_limewash);
    for (float side : {-1.0F, 1.0F}) {
      Dress::add_window(m_desc,
                        m_dress,
                        {.at = -0.63F,
                         .half = 0.165F,
                         .sill = deck + 0.18F,
                         .top = top - 0.15F,
                         .face = side * k_face,
                         .out = side,
                         .shut = side < 0});
      for (float z : {-0.53F, 0.0F, 0.53F}) {
        Dress::add_window(m_desc,
                          m_dress,
                          {.at = z,
                           .half = 0.101F,
                           .sill = deck + 0.18F,
                           .top = top - 0.15F,
                           .face = side < 0 ? -k_face : -0.29F,
                           .out = side,
                           .axis = 0,
                           .shut = z == 0});
      }
    }
    Dress::add_band(m_desc,
                    {.foot = {-0.625F, top - 0.086F, 0},
                     .half_x = 0.335F,
                     .half_z = k_face,
                     .height = 0.072F});
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_parts.box(-0.29F, k_inside, deck - 0.06F, deck, 0.22F, k_face, m_dress.paving);
      m_parts.box(-0.29F, k_face, deck, deck + 0.063F, 0.907F, k_face, m_dress.trim);
      m_parts.box(0.905F, k_face, deck, deck + 0.063F, 0.28F, 0.907F, m_dress.trim);
    }
    for (int i = 0; i < 4; ++i) {
      const float x = 0.19F + 0.191F * static_cast<float>(i);
      add_pottery(m_desc,
                  VesselForm::StoreJar,
                  {x, deck, 0.68F},
                  {x, deck + (i % 2 == 0 ? 0.17F : 0.21F), 0.68F},
                  0.071F,
                  i % 2 == 0 ? m_dress.tile_light : m_dress.tile,
                  m_dress.tile_dark,
                  BuildingStateMask::Normal);
    }
  }

  void add_garden() {
    BuildingPartLabel const label(m_desc, "hortus");
    constexpr float court = Lot::k_court;
    float const rear = m_lot.wings[2].roof.top;
    m_parts.slot(-court,
                 court,
                 k_floor,
                 rear,
                 -k_inside,
                 -court,
                 k_lot_wall_slot,
                 k_building_material_limewash);
    m_parts.slot(-court,
                 court,
                 m_lot.wall_top,
                 rear,
                 -k_face,
                 -k_inside,
                 k_lot_wall_slot,
                 k_building_material_limewash);
    m_parts.vent({0, 0.82F, -court + 0.006F}, 0.19F, 0.14F, m_dress.timber_dark);
    for (float side : {-1.0F, 1.0F}) {
      const float x = side * (court + 0.036F);
      m_parts.slot(x - 0.036F,
                   x + 0.036F,
                   k_floor,
                   m_lot.wall_top,
                   -k_inside,
                   k_inside,
                   k_lot_wall_slot,
                   k_building_material_limewash);
      add_herb_bed(m_desc,
                   m_dress,
                   {.foot = {side * 0.277F, k_floor, 0},
                    .half_x = 0.11F,
                    .half_z = 0.36F,
                    .kerb = 0.05F,
                    .growth = 0.09F,
                    .seed = side > 0 ? 17 : 5});
    }
    {
      BuildingPartMaterial const vine(m_desc, k_building_material_plant);
      for (int i = 0; i < 6; ++i) {
        const float x = -0.307F + 0.045F * static_cast<float>(i);
        const float z = 0.54F + 0.071F * static_cast<float>(i);
        m_desc.add_axial_mesh(garden_herbs,
                              {x, Lot::k_pergola - 0.015F, z},
                              {x, Lot::k_pergola + 0.05F, z},
                              0.113F,
                              weathered({0.26F, 0.414F, 0.12F}, i, 0.24F));
      }
    }
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    for (float z : {court + 0.025F, 0.926F}) {
      m_desc.add_box({0, Lot::k_pergola - 0.061F, z},
                     {0.459F, 0.024F, 0.03F},
                     m_dress.timber_dark);
    }
    for (int i = -4; i <= 4; ++i) {
      m_desc.add_box({0.093F * static_cast<float>(i), Lot::k_pergola - 0.019F, 0.72F},
                     {0.024F, 0.019F, 0.30F},
                     weathered(m_dress.timber, i + 21, 0.10F));
    }
  }

  // A real recess across the top floor, with rooms behind the colonnade.
  void add_gallery() {
    BuildingPartLabel const label(m_desc, "upper_portico");
    const float floor = m_lot.wall_top;
    const float top = m_lot.wings[0].roof.top;
    m_parts.slot(-k_face,
                 k_face,
                 floor,
                 top,
                 0.124F,
                 0.526F,
                 k_lot_wall_slot,
                 k_building_material_limewash);
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_parts.box(
          -k_inside, k_inside, floor - 0.06F, floor, 0.45F, k_face, m_dress.paving);
      m_parts.box(-k_face, k_face, top - 0.063F, top, 0.526F, k_face, m_dress.stone);
    }
    for (const float x : {-0.68F, 0.0F, 0.68F}) {
      Dress::add_window(m_desc,
                        m_dress,
                        {.at = x,
                         .half = 0.123F,
                         .sill = floor + 0.255F,
                         .top = top - 0.096F,
                         .face = 0.124F,
                         .out = -1.0F});
    }
    for (int i = -2; i <= 2; ++i) {
      const float x = static_cast<float>(i) * 0.44F;
      Dress::add_support(m_desc,
                         m_dress,
                         {.foot = {x, floor, 0.865F},
                          .height = top - floor - 0.063F,
                          .radius = 0.046F});
      if (i < 2) {
        Dress::add_window(m_desc,
                          m_dress,
                          {.at = x + 0.22F,
                           .half = 0.12F,
                           .sill = floor + 0.09F,
                           .top = top - 0.09F,
                           .face = 0.526F,
                           .shut = i == -1});
      }
    }
    m_parts.slot(-k_face,
                 k_face,
                 floor,
                 floor + 0.134F,
                 0.901F,
                 k_face,
                 k_lot_accent_slot,
                 k_building_material_limewash);
    BuildingPartMaterial const stone(m_desc, k_building_material_stone);
    m_desc.add_box({0, floor + 0.15F, 0.937F}, {0.974F, 0.016F, 0.046F}, m_dress.trim);
    Dress::add_awning(m_desc,
                      {.x0 = -0.83F,
                       .x1 = -0.054F,
                       .back = {0.846F, top - 0.060F},
                       .front = {1.033F, floor + 0.405F},
                       .sag = 0.035F,
                       .fall = 0.094F,
                       .seed = 31,
                       .dyed = true});
  }

  // The fire has taken the roof and left some of what carried it.
  void add_rafters() {
    BuildingPartLabel const label(m_desc, "rafters");
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    for (int i = 0; i < 4; ++i) {
      const float x = -0.76F + (0.34F * static_cast<float>(i));
      const float burnt =
          i % 2 == 0 ? 0.0F : 0.4F + (0.9F * decay_hash((m_variant * 5) + i));
      m_parts.box(x - 0.026F,
                  x + 0.026F,
                  m_lot.wall_top - 0.11F,
                  m_lot.wall_top - 0.05F,
                  -k_face + 0.02F,
                  k_face - 0.02F - burnt,
                  k_charred);
    }
    m_parts.box(-k_inside,
                k_inside,
                k_floor,
                k_floor + 0.02F,
                -k_inside,
                k_inside,
                k_charred * 1.7F);
  }

  LotParts m_parts;
  BuildingArchetypeDesc& m_desc;
  const Dress::Style& m_dress;
  BuildingState m_state;
  int m_variant;
  RomanHomeTraits m_lot;
};

} // namespace

auto build_home_desc(BuildingState state, int variant) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(
      variant == 0 ? "roman_home" : "roman_home_variant_" + std::to_string(variant));
  HomeBuilder(desc, state, variant).build();
  return desc;
}

} // namespace Render::GL::Roman
