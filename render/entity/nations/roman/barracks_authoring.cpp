#include "render/entity/nations/roman/barracks_authoring.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <span>

#include "game/visuals/town_layout.h"
#include "render/entity/armoury.h"
#include "render/entity/basin.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_outlines.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_lot.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/roman/building_architecture.h"
#include "render/entity/town_dress.h"
#include "render/entity/town_roof.h"

namespace Render::GL::Roman {

using namespace barracks_detail;

namespace {

// The drawn masses are the ones the commander collides with.
namespace Fort = Game::Visuals::Town::RomanBarracksLot;

constexpr float k_ground = Fort::k_platform_top;
constexpr float k_wall = 0.09F;
constexpr float k_socle = 0.15F;
constexpr float k_crown = 0.10F;
constexpr float k_band = 0.055F;
// Half of the long house is all that is left of it when the barracks has burnt.
constexpr float k_broken_off = 0.32F;

constexpr float k_door_half = 0.115F;
constexpr std::array k_doors{
    Outline::Opening{-0.38F - k_door_half, -0.38F + k_door_half, k_ground + 0.80F},
    Outline::Opening{0.08F - k_door_half, 0.08F + k_door_half, k_ground + 0.80F},
    Outline::Opening{0.54F - k_door_half, 0.54F + k_door_half, k_ground + 0.80F},
    Outline::Opening{1.00F - k_door_half, 1.00F + k_door_half, k_ground + 0.80F}};
constexpr std::array k_columns{-0.60F, -0.15F, 0.31F, 0.77F, 1.23F};

constexpr float k_quarters_x = (Fort::k_quarters_x0 + Fort::k_quarters_x1) * 0.5F;
constexpr float k_quarters_z = (Fort::k_quarters_z0 + Fort::k_quarters_z1) * 0.5F;
constexpr float k_quarters_half_x = (Fort::k_quarters_x1 - Fort::k_quarters_x0) * 0.5F;
constexpr float k_quarters_half_z = (Fort::k_quarters_z1 - Fort::k_quarters_z0) * 0.5F;
constexpr std::array k_gate{
    Outline::Opening{k_quarters_x - 0.16F, k_quarters_x + 0.16F, k_ground + 0.92F}};

// The way up to the platform, in line with the soldiers' doors.
constexpr float k_flight_x = 0.26F;
constexpr float k_flight_half = 0.54F;

constexpr float k_tower_shaft = Fort::k_tower_half + 0.04F;

constexpr QVector3D k_charred{0.15F, 0.12F, 0.10F};

class BarracksBuilder {
public:
  BarracksBuilder(BuildingArchetypeDesc& desc, BuildingState state)
      : m_parts(desc)
      , m_desc(desc)
      , m_dress(Dress::roman_style())
      , m_state(state)
      , m_right(state == BuildingState::Normal ? Fort::k_range_x1 : k_broken_off) {}

  void build() {
    add_platform();
    if (m_state == BuildingState::Destroyed) {
      add_ruins();
    } else {
      add_range();
      add_range_roof();
      add_veranda();
      add_quarters();
      add_tower();
      add_shields();
    }
    Basin::add_trough(
        m_desc, {1.56F, k_ground, 0.62F}, {0.13F, 0.10F, 0.30F}, m_dress.stone);
    add_ruin_dressing(m_desc,
                      RuinDressing{.extent = QVector3D(1.46F, 0.0F, 1.28F),
                                   .stone = m_dress.stone_shade,
                                   .stone_dark = m_dress.socle,
                                   .timber = m_dress.timber_dark * 0.6F,
                                   .ground_y = k_ground,
                                   .scale = 1.25F,
                                   .seed = 443});
  }

private:
  [[nodiscard]] auto intact() const -> bool { return m_state == BuildingState::Normal; }

  void add_platform() {
    BuildingPartLabel const label(m_desc, "platform");
    constexpr float k_step = 0.075F;
    constexpr float k_front = 1.66F;
    constexpr float k_rear = -1.90F;
    BuildingPartMaterial const stone(m_desc, k_building_material_stone);
    m_parts.box(-1.90F, 1.90F, 0.0F, k_step, k_rear, k_front, m_dress.stone_shade);
    m_parts.box(-1.83F,
                1.83F,
                k_step,
                k_ground - 0.012F,
                k_rear + 0.07F,
                k_front - 0.07F,
                m_dress.stone);
    Dress::add_paving(m_desc,
                      m_dress,
                      {.x0 = -1.82F,
                       .x1 = 1.82F,
                       .z0 = Fort::k_range_z1 - 0.06F,
                       .z1 = k_front - 0.08F,
                       .foot = k_ground - 0.02F,
                       .top = k_ground,
                       .across = 12,
                       .deep = 4,
                       .seed = 5});
    // Two treads between two pillars, and the fire of Rome on each of them.
    for (int i = 0; i < 2; ++i) {
      const auto down = static_cast<float>(i);
      m_parts.box(k_flight_x - k_flight_half,
                  k_flight_x + k_flight_half,
                  0.0F,
                  k_ground - (k_ground / 3.0F * (down + 1.0F)),
                  k_front - 0.08F,
                  k_front + 0.055F + (0.115F * down),
                  m_dress.trim);
    }
    for (const float side : {-1.0F, 1.0F}) {
      constexpr float k_half = 0.105F;
      constexpr float k_top = 0.52F;
      const float crown = m_state == BuildingState::Destroyed ? 0.0F : 0.085F;
      const QVector3D foot(
          k_flight_x + (side * (k_flight_half + k_half + 0.015F)), 0.0F, 1.745F);
      Dress::add_pillar(m_desc,
                        m_dress,
                        {.foot = foot,
                         .half = k_half,
                         .top = crown > 0.0F ? k_top : k_top * 0.7F,
                         .socle = 0.10F,
                         .crown = crown,
                         .flare = 0.040F});
      if (crown > 0.0F) {
        Motif::add_fire_bowl(m_desc,
                             foot + QVector3D(0.0F, k_top + crown, 0.0F),
                             m_dress.punic(),
                             1.15F);
      }
    }
  }

  // The long house of the soldiers, one room beside the other.
  void add_range() {
    BuildingPartLabel const label(m_desc, "range");
    const Outline::Break broken =
        intact() ? Outline::Break{}
                 : Outline::Break{
                       .from = k_broken_off, .low = 0.42F, .high = 0.96F, .seed = 17};
    const Dress::Wall front{.x0 = Fort::k_quarters_x1,
                            .x1 = Fort::k_range_x1,
                            .foot = k_ground,
                            .top = Fort::k_range_wall_top,
                            .face = Fort::k_range_z1,
                            .thickness = k_wall,
                            .openings = std::span(k_doors).first(intact() ? 4U : 2U),
                            .broken = broken};
    Dress::add_wall(m_desc, m_dress, front);
    Dress::add_surrounds(m_desc, m_dress, front, 0.045F);
    Dress::add_socle(m_desc, m_dress, front, k_socle, 0.016F);
    Dress::Wall rear = front;
    rear.face = Fort::k_range_z0;
    rear.out = -1.0F;
    rear.openings = {};
    rear.broken.seed = 23;
    Dress::add_wall(m_desc, m_dress, rear);
    Dress::add_socle(m_desc, m_dress, rear, k_socle, 0.016F);
    Dress::add_end_wall(m_desc,
                        m_dress,
                        {.face = Fort::k_range_x1,
                         .rear = Fort::k_range_z0 + k_wall,
                         .front = Fort::k_range_z1 - k_wall,
                         .foot = k_ground,
                         .socle_top = k_ground + k_socle,
                         .top = intact() ? Fort::k_range_wall_top : k_ground + 0.44F,
                         .thickness = k_wall,
                         .proud = 0.016F});
    Dress::add_room(m_desc,
                    {.x0 = Fort::k_quarters_x1 + 0.02F,
                     .x1 = m_right - 0.04F,
                     .foot = k_ground,
                     .top = 1.10F,
                     .front = Fort::k_range_z1 - k_wall,
                     .depth = 0.62F});
    // Two of them are out, and have shut their doors.
    for (const std::size_t shut : {std::size_t{0}, std::size_t{2}}) {
      if (shut < front.openings.size()) {
        Dress::add_plank_door(m_desc,
                              front.openings[shut],
                              k_ground,
                              Fort::k_range_z1 - (k_wall * 0.55F),
                              1.0F,
                              m_dress.timber,
                              static_cast<int>(shut) + 5);
      }
    }

    const auto light = [&](float at, float face, float out, int axis) {
      Dress::add_window(m_desc,
                        m_dress,
                        {.at = at,
                         .half = 0.085F,
                         .sill = 0.84F,
                         .top = 1.16F,
                         .face = face,
                         .out = out,
                         .axis = axis,
                         .frame = 0.034F,
                         .proud = 0.022F});
    };
    for (const float x : {-0.42F, 0.05F, 0.52F, 0.99F}) {
      if (x < m_right) {
        light(x, Fort::k_range_z0, -1.0F, 2);
      }
    }
    if (intact()) {
      for (const float z : {-0.66F, -0.14F}) {
        light(z, Fort::k_range_x1, 1.0F, 0);
      }
    }
  }

  void add_range_roof() {
    BuildingPartLabel const label(m_desc, "range_roof");
    const float front = Fort::k_range_z1 + Fort::k_range_roof_overhang;
    const float rear = Fort::k_range_z0 - Fort::k_range_roof_overhang;
    const float eave = Fort::k_range_wall_top;
    Dress::add_cornice(m_desc,
                       m_dress,
                       {.x0 = Fort::k_quarters_x1,
                        .x1 = m_right,
                        .face = Fort::k_range_z0,
                        .out = -1.0F,
                        .foot = eave - k_crown,
                        .height = k_crown,
                        .flare = 0.055F,
                        .depth = 0.04F,
                        .band = k_band});
    add_pantile_roof(
        m_desc,
        tiles(
            {.x0 = Fort::k_quarters_x1 - 0.02F,
             .x1 = intact() ? Fort::k_range_x1 + Fort::k_range_roof_overhang : m_right,
             .eave_y = eave,
             .front_z = front,
             .rear_z = rear,
             .rise = Fort::k_range_roof_rise}));
    if (!intact()) {
      add_charred_rafters();
      return;
    }
    BuildingPartMaterial const plaster(m_desc, k_building_material_limewash);
    const float half = (front - rear) * 0.5F;
    const float at_wall =
        eave + (Fort::k_range_roof_rise * Fort::k_range_roof_overhang / half);
    m_desc.add_palette_extrusion(
        {{Fort::k_range_z0, eave - 0.01F},
         {Fort::k_range_z1, eave - 0.01F},
         {Fort::k_range_z1, at_wall},
         {(front + rear) * 0.5F, eave + Fort::k_range_roof_rise},
         {Fort::k_range_z0, at_wall}},
        {0, Fort::k_range_x1 - k_wall, Fort::k_range_x1},
        k_lot_wall_slot);
    Dress::add_cornice(m_desc,
                       m_dress,
                       {.axis = 2,
                        .x0 = Fort::k_range_z0,
                        .x1 = Fort::k_range_z1,
                        .face = Fort::k_range_x1,
                        .foot = eave - 0.045F,
                        .height = 0.045F,
                        .flare = 0.024F,
                        .depth = 0.02F,
                        .band = k_band});
    Dress::add_flue(m_desc,
                    m_dress,
                    {.foot = {k_cookhouse_vent.x(), eave + 0.30F, k_cookhouse_vent.z()},
                     .half = 0.075F,
                     .top = k_cookhouse_vent.y(),
                     .crown = 0.065F,
                     .flare = 0.028F});
  }

  void add_charred_rafters() {
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    for (int i = 0; i < 3; ++i) {
      const float x = m_right + 0.16F + (0.29F * static_cast<float>(i));
      m_parts.box(x - 0.024F,
                  x + 0.024F,
                  Fort::k_range_wall_top - 0.06F,
                  Fort::k_range_wall_top,
                  Fort::k_range_z0 + 0.02F,
                  Fort::k_range_z1 - 0.3F - (0.9F * decay_hash(i + 61)),
                  k_charred);
    }
  }

  // Shade and shelter along the front of the rooms.
  void add_veranda() {
    BuildingPartLabel const label(m_desc, "veranda");
    constexpr float k_beam = 0.075F;
    const float foot = Fort::k_veranda_beam_y - k_beam;
    const float right = intact() ? Fort::k_range_x1 + 0.09F : 0.36F;
    for (const float x : k_columns) {
      if (x < right) {
        Dress::add_support(m_desc,
                           m_dress,
                           {.foot = {x, k_ground, Fort::k_veranda_post_z},
                            .height = foot - k_ground,
                            .radius = 0.046F});
      }
    }
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_parts.box(Fort::k_quarters_x1,
                  right,
                  foot,
                  Fort::k_veranda_beam_y,
                  Fort::k_veranda_post_z - 0.05F,
                  Fort::k_veranda_post_z + 0.05F,
                  m_dress.trim);
    }
    const float eave = Fort::k_veranda_beam_y - 0.02F;
    const float rise = Fort::k_range_wall_top - 0.04F - eave;
    {
      BuildingPartMaterial const plaster(m_desc, k_building_material_limewash);
      m_desc.add_palette_extrusion({{Fort::k_range_z1 - 0.01F, foot},
                                    {Fort::k_veranda_post_z + 0.04F, foot},
                                    {Fort::k_veranda_post_z + 0.04F, eave + 0.02F},
                                    {Fort::k_range_z1 - 0.01F, eave + rise}},
                                   {0, right - 0.05F, right - 0.005F},
                                   k_lot_wall_slot);
    }
    add_pantile_roof(m_desc,
                     tiles({.x0 = Fort::k_quarters_x1,
                            .x1 = right + 0.05F,
                            .eave_y = eave,
                            .front_z = Fort::k_veranda_eave_z,
                            .rear_z = Fort::k_range_z1,
                            .rise = rise,
                            .lean_to = true}));
  }

  [[nodiscard]] auto tiles(PantileRoof roof) const -> PantileRoof {
    roof.tile = m_dress.tile;
    roof.tile_light = m_dress.tile_light;
    roof.tile_dark = m_dress.tile_dark;
    return roof;
  }

  // The officers live across the end of it, over their hall.
  void add_quarters() {
    BuildingPartLabel const label(m_desc, "quarters");
    const float walls = Fort::k_quarters_wall_top;
    const Dress::Wall front{.x0 = Fort::k_quarters_x0,
                            .x1 = Fort::k_quarters_x1,
                            .foot = k_ground,
                            .top = walls,
                            .face = Fort::k_quarters_z1,
                            .thickness = k_wall,
                            .openings = k_gate};
    Dress::add_wall(m_desc, m_dress, front);
    Dress::add_surrounds(m_desc, m_dress, front, 0.055F);
    Dress::add_socle(m_desc, m_dress, front, k_socle, 0.016F);
    Dress::add_plank_door(m_desc,
                          k_gate[0],
                          k_ground,
                          Fort::k_quarters_z1 - (k_wall * 0.5F),
                          1.0F,
                          m_dress.timber,
                          3);
    Dress::add_door_head(
        m_desc,
        m_dress,
        {.opening = k_gate[0], .face = Fort::k_quarters_z1, .width = 0.055F});
    Dress::Wall rear = front;
    rear.face = Fort::k_quarters_z0;
    rear.out = -1.0F;
    rear.openings = {};
    Dress::add_wall(m_desc, m_dress, rear);
    Dress::add_socle(m_desc, m_dress, rear, k_socle, 0.016F);
    for (const float side : {-1.0F, 1.0F}) {
      Dress::add_end_wall(
          m_desc,
          m_dress,
          {.face = side < 0.0F ? Fort::k_quarters_x0 : Fort::k_quarters_x1,
           .out = side,
           .rear = Fort::k_quarters_z0 + k_wall,
           .front = Fort::k_quarters_z1 - k_wall,
           .foot = k_ground,
           .socle_top = k_ground + k_socle,
           .top = walls,
           .thickness = k_wall,
           .proud = 0.016F});
    }
    const float corners = walls - k_crown - k_band;
    Dress::add_corners(m_desc,
                       m_dress,
                       {.middle = {k_quarters_x, k_quarters_z},
                        .half_x = k_quarters_half_x,
                        .half_z = k_quarters_half_z,
                        .foot = k_ground + k_socle,
                        .left_top = corners,
                        .right_top = corners,
                        .width = 0.10F});
    add_quarters_windows();
    add_quarters_roof();
  }

  void add_quarters_windows() {
    const auto light = [&](float at, float sill, float face, float out, int axis) {
      Dress::add_window(m_desc,
                        m_dress,
                        {.at = at,
                         .half = 0.085F,
                         .sill = sill,
                         .top = sill + 0.32F,
                         .face = face,
                         .out = out,
                         .axis = axis,
                         .frame = 0.034F,
                         .proud = 0.022F});
    };
    constexpr float k_upper = 1.47F;
    for (const float x : {-0.19F, 0.19F}) {
      light(k_quarters_x + x, k_upper, Fort::k_quarters_z1, 1.0F, 2);
      light(k_quarters_x + x, k_upper, Fort::k_quarters_z0, -1.0F, 2);
    }
    for (const float z : {-1.12F, -0.32F, 0.48F}) {
      light(z, k_upper, Fort::k_quarters_x0, -1.0F, 0);
      light(z, 0.72F, Fort::k_quarters_x0, -1.0F, 0);
    }
    for (const float z : {-1.12F, 0.48F}) {
      Armoury::add_banner(m_desc,
                          m_dress,
                          {.at = z + 0.40F,
                           .half = 0.13F,
                           .top = 1.76F,
                           .length = 0.78F,
                           .face = Fort::k_quarters_x0,
                           .out = -1.0F,
                           .axis = 0});
    }
  }

  void add_quarters_roof() {
    const float eave = Fort::k_quarters_wall_top;
    {
      BuildingPartMaterial const paint(m_desc, k_building_material_limewash);
      m_desc.add_palette_box(
          {k_quarters_x, eave - k_crown - (k_band * 0.5F), k_quarters_z},
          {k_quarters_half_x + 0.008F, k_band * 0.5F, k_quarters_half_z + 0.008F},
          k_lot_accent_slot);
    }
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      Dress::add_crown(m_desc,
                       m_dress.head,
                       {.foot = {k_quarters_x, eave - k_crown, k_quarters_z},
                        .half_x = k_quarters_half_x,
                        .half_z = k_quarters_half_z,
                        .height = k_crown,
                        .flare = 0.055F,
                        .depth = k_wall},
                       m_dress.trim);
    }
    const float overhang = Fort::k_quarters_overhang;
    const float half = k_quarters_half_x + overhang;
    const float rise = Fort::k_quarters_roof_rise;
    add_tiled_roof(m_desc,
                   {k_quarters_x, eave, k_quarters_z},
                   k_quarters_half_z + overhang,
                   half,
                   rise,
                   true);
    const float at_wall = eave + (rise * overhang / half);
    for (const float side : {-1.0F, 1.0F}) {
      const float face = side > 0.0F ? Fort::k_quarters_z1 : Fort::k_quarters_z0;
      const float back = face - (side * k_wall);
      {
        BuildingPartMaterial const plaster(m_desc, k_building_material_limewash);
        m_desc.add_palette_extrusion({{Fort::k_quarters_x0, eave - 0.01F},
                                      {Fort::k_quarters_x1, eave - 0.01F},
                                      {Fort::k_quarters_x1, at_wall},
                                      {k_quarters_x, eave + rise},
                                      {Fort::k_quarters_x0, at_wall}},
                                     {2, std::min(face, back), std::max(face, back)},
                                     k_lot_wall_slot);
      }
      Dress::add_window(m_desc,
                        m_dress,
                        {.at = k_quarters_x,
                         .half = 0.065F,
                         .sill = eave + 0.10F,
                         .top = eave + 0.31F,
                         .face = face,
                         .out = side,
                         .frame = 0.028F,
                         .proud = 0.018F});
    }
  }

  // The lookout: the walls of the town's towers and their tiled roof, only smaller.
  void add_tower() {
    BuildingPartLabel const label(m_desc, "watchtower");
    const QVector3D middle(Fort::k_tower_x, 0.0F, Fort::k_tower_z);
    const float deck = Fort::k_tower_deck_y;
    const auto at = [&](float y) {
      return middle + QVector3D(0.0F, y, 0.0F);
    };
    const float walls = intact() ? deck - k_crown : 1.62F;
    {
      BuildingPartMaterial const plaster(m_desc, k_building_material_limewash);
      m_desc.add_palette_box(at((k_ground + walls) * 0.5F),
                             {k_tower_shaft, (walls - k_ground) * 0.5F, k_tower_shaft},
                             k_lot_wall_slot);
    }
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_desc.add_box(at(k_ground + (k_socle * 0.75F)),
                     {k_tower_shaft + 0.030F, k_socle * 0.75F, k_tower_shaft + 0.030F},
                     m_dress.socle);
    }
    Dress::add_corners(m_desc,
                       m_dress,
                       {.middle = {middle.x(), middle.z()},
                        .half_x = k_tower_shaft,
                        .half_z = k_tower_shaft,
                        .foot = k_ground + (k_socle * 1.5F),
                        .left_top = walls - (intact() ? k_band : 0.0F),
                        .right_top = walls - (intact() ? k_band : 0.24F),
                        .width = 0.075F});
    for (const float sill : {0.86F, 1.62F}) {
      if (sill + 0.3F > walls) {
        continue;
      }
      for (const int axis : {0, 2}) {
        Dress::add_window(
            m_desc,
            m_dress,
            {.at = axis == 2 ? middle.x() : middle.z(),
             .half = 0.040F,
             .sill = sill,
             .top = sill + 0.26F,
             .face = (axis == 2 ? middle.z() : middle.x()) + k_tower_shaft,
             .axis = axis,
             .frame = 0.026F,
             .proud = 0.018F});
      }
    }
    if (!intact()) {
      return;
    }
    {
      BuildingPartMaterial const paint(m_desc, k_building_material_limewash);
      m_desc.add_palette_box(
          at(walls - (k_band * 0.5F)),
          {k_tower_shaft + 0.008F, k_band * 0.5F, k_tower_shaft + 0.008F},
          k_lot_accent_slot);
    }
    BuildingPartMaterial const stone(m_desc, k_building_material_stone);
    Dress::add_crown(m_desc,
                     m_dress.head,
                     {.foot = at(walls),
                      .half_x = k_tower_shaft,
                      .half_z = k_tower_shaft,
                      .height = k_crown,
                      .flare = 0.075F},
                     m_dress.trim);
    constexpr float k_rail = 0.15F;
    constexpr float k_out = k_tower_shaft + 0.055F;
    Dress::add_ring(m_desc,
                    {{-0.050F, 0.0F}, {0.0F, 0.0F}, {0.0F, k_rail}, {-0.050F, k_rail}},
                    at(deck - 0.004F),
                    k_out,
                    k_out,
                    m_dress.stone);
    constexpr float k_eave = Fort::k_tower_eave_y;
    for (const float x : {-1.0F, 1.0F}) {
      for (const float z : {-1.0F, 1.0F}) {
        Dress::add_support(m_desc,
                           m_dress,
                           {.foot = at(deck) + QVector3D(x * 0.215F, 0.0F, z * 0.215F),
                            .height = k_eave - deck - 0.05F,
                            .radius = 0.030F});
      }
    }
    m_desc.add_box(at(k_eave - 0.030F), {0.275F, 0.026F, 0.275F}, m_dress.trim);
    add_tiled_hip_roof(m_desc, at(k_eave), 0.38F, 0.38F, 0.27F);
  }

  // Every man has hung his shield up beside his door.
  void add_shields() {
    BuildingPartLabel const label(m_desc, "shields");
    for (const float x : {-0.15F, 0.31F, 0.77F}) {
      if (x < m_right - 0.1F) {
        Armoury::add_shield(
            m_desc,
            m_dress,
            {.at = {x, 0.68F, Fort::k_range_z1 + 0.004F}, .height = 0.44F});
      }
    }
  }

  void add_ruins() {
    BuildingPartLabel const label(m_desc, "walls");
    Dress::add_ruin(m_desc,
                    m_dress,
                    {.x0 = Fort::k_quarters_x1,
                     .x1 = Fort::k_range_x1,
                     .rear = Fort::k_range_z0,
                     .front = Fort::k_range_z1,
                     .way_from = k_doors[1].from,
                     .way_to = k_doors[2].to,
                     .foot = k_ground,
                     .low = 0.18F,
                     .high = 0.48F,
                     .socle = k_socle,
                     .thickness = k_wall,
                     .seed = 71});
    Dress::add_ruin(m_desc,
                    m_dress,
                    {.x0 = Fort::k_quarters_x0,
                     .x1 = Fort::k_quarters_x1,
                     .rear = Fort::k_quarters_z0 + 0.012F,
                     .front = Fort::k_quarters_z1,
                     .way_from = k_gate[0].from,
                     .way_to = k_gate[0].to,
                     .foot = k_ground,
                     .low = 0.24F,
                     .high = 0.62F,
                     .socle = k_socle,
                     .thickness = k_wall,
                     .seed = 89});
    BuildingPartMaterial const plaster(m_desc, k_building_material_limewash);
    m_desc.add_palette_box({Fort::k_tower_x, k_ground + 0.22F, Fort::k_tower_z},
                           {k_tower_shaft, 0.22F, k_tower_shaft},
                           k_lot_wall_slot);
  }

  LotParts m_parts;
  BuildingArchetypeDesc& m_desc;
  const Dress::Style& m_dress;
  BuildingState m_state;
  // Where the long house ends.
  float m_right;
};

} // namespace

auto build_barracks_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("roman_barracks");
  BarracksBuilder(desc, state).build();
  return desc;
}

auto build_barracks_grounds_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("roman_barracks_grounds");
  add_barracks_grounds(desc, Dress::roman_style(), k_grounds, state);
  return desc;
}

} // namespace Render::GL::Roman
