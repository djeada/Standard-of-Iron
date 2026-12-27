#include "render/entity/nations/carthage/barracks_authoring.h"

#include <QVector2D>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <span>

#include "game/visuals/town_layout.h"
#include "render/entity/armoury.h"
#include "render/entity/basin.h"
#include "render/entity/building_battlements.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_outlines.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_lot.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/pottery.h"
#include "render/entity/town_dress.h"

namespace Render::GL::Carthage {

using namespace barracks_detail;

namespace {

// The drawn masses are the ones the commander collides with.
namespace Fort = Game::Visuals::Town::PunicBarracksLot;

constexpr float k_ground = Fort::k_platform_top;
// Its walls lean in over a foot of sandstone, like those of the watchtowers.
constexpr float k_foot_top = 0.92F;
constexpr float k_lean = 0.075F;
constexpr float k_crown = 0.13F;
constexpr float k_flare = 0.06F;
constexpr float k_band = 0.065F;
constexpr float k_merlon_half = 0.105F;
constexpr float k_merlon_depth = 0.05F;
constexpr float k_merlon_height = 0.23F;

constexpr float k_keep_z = (Fort::k_keep_rear + Fort::k_keep_front) * 0.5F;
constexpr float k_keep_half_z = (Fort::k_keep_front - Fort::k_keep_rear) * 0.5F;
constexpr float k_donjon_z = (Fort::k_donjon_rear + Fort::k_donjon_front) * 0.5F;
constexpr float k_donjon_half_z = (Fort::k_donjon_front - Fort::k_donjon_rear) * 0.5F;

constexpr float k_tower_half = 0.35F;
constexpr float k_tower_top = 2.36F;
// Where a tower has broken off.
constexpr float k_tower_broken = 1.52F;

constexpr float k_gate_wall = 0.13F;
constexpr std::array k_gate_way{Outline::Opening{-0.27F, 0.27F, 1.34F}};
constexpr std::array k_roof_door{
    Outline::Opening{-0.12F, 0.12F, Fort::k_keep_top + 0.47F}};

constexpr float k_flight_half = 0.60F;

constexpr QVector3D k_clay{0.66F, 0.38F, 0.25F};
constexpr QVector3D k_clay_dark{0.44F, 0.23F, 0.16F};

// One square block of the fort.
struct Block {
  float x{0.0F};
  float z{0.0F};
  float half_x{1.0F};
  float half_z{1.0F};
};

class FortBuilder {
public:
  FortBuilder(BuildingArchetypeDesc& desc, BuildingState state)
      : m_parts(desc)
      , m_desc(desc)
      , m_dress(Dress::carthage_style())
      , m_state(state) {}

  void build() {
    add_platform();
    if (m_state == BuildingState::Destroyed) {
      add_ruins();
    } else {
      add_keep();
      add_towers();
      add_donjon();
      add_gatehouse();
      add_roof_life();
    }
    Basin::add_trough(
        m_desc, {-1.58F, k_ground, 1.16F}, {0.13F, 0.10F, 0.28F}, m_dress.stone);
    add_ruin_dressing(m_desc,
                      RuinDressing{.extent = QVector3D(1.46F, 0.0F, 1.28F),
                                   .stone = m_dress.stone,
                                   .stone_dark = m_dress.socle,
                                   .timber = m_dress.timber_dark * 0.6F,
                                   .ground_y = k_ground,
                                   .scale = 1.25F,
                                   .seed = 487});
  }

private:
  [[nodiscard]] auto intact() const -> bool { return m_state == BuildingState::Normal; }

  void add_platform() {
    BuildingPartLabel const label(m_desc, "platform");
    constexpr float k_step = 0.10F;
    constexpr float k_front = 1.60F;
    constexpr float k_rear = -1.62F;
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_parts.box(-1.90F, 1.90F, 0.0F, k_step, k_rear, k_front, m_dress.stone_shade);
      m_parts.box(-1.83F,
                  1.83F,
                  k_step,
                  k_ground - 0.012F,
                  k_rear + 0.07F,
                  k_front - 0.07F,
                  m_dress.stone);
    }
    Dress::add_paving(m_desc,
                      m_dress,
                      {.x0 = -1.82F,
                       .x1 = 1.82F,
                       .z0 = Fort::k_keep_front - 0.04F,
                       .z1 = k_front - 0.08F,
                       .foot = k_ground - 0.02F,
                       .top = k_ground,
                       .across = 10,
                       .deep = 3,
                       .seed = 13});
    BuildingPartMaterial const stone(m_desc, k_building_material_stone);
    for (int i = 0; i < 2; ++i) {
      const auto down = static_cast<float>(i);
      m_parts.box(-k_flight_half,
                  k_flight_half,
                  0.0F,
                  k_ground - (k_ground / 3.0F * (down + 1.0F)),
                  k_front - 0.08F,
                  k_front + 0.09F + (0.12F * down),
                  m_dress.trim);
    }
    // The fires of the city burn on both sides of the way up.
    for (const float side : {-1.0F, 1.0F}) {
      constexpr float k_half = 0.11F;
      constexpr float k_top = 0.56F;
      const float crown = m_state == BuildingState::Destroyed ? 0.0F : 0.09F;
      const QVector3D foot(side * (k_flight_half + k_half + 0.02F), 0.0F, 1.74F);
      Dress::add_pillar(m_desc,
                        m_dress,
                        {.foot = foot,
                         .half = k_half,
                         .top = crown > 0.0F ? k_top : k_top * 0.7F,
                         .socle = 0.10F,
                         .crown = crown,
                         .flare = 0.042F});
      if (crown > 0.0F) {
        Motif::add_fire_bowl(m_desc,
                             foot + QVector3D(0.0F, k_top + crown, 0.0F),
                             m_dress.punic(),
                             1.15F);
      }
    }
  }

  // Sandstone below, limewash above it, one leaning wall. Returns nothing above `top`.
  void add_walls(const Block& block, float foot, float top) {
    const auto middle = [&](float y) {
      return QVector3D(block.x, y, block.z);
    };
    const float dado = std::min(top, k_foot_top);
    if (foot < dado) {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      const float half_x = block.half_x + k_lean;
      const float half_z = block.half_z + k_lean;
      m_desc.add_tapered_box(middle((foot + dado) * 0.5F),
                             {half_x, (dado - foot) * 0.5F, half_z},
                             BuildingTaper{.top_x = (block.half_x + 0.012F) / half_x,
                                           .top_z = (block.half_z + 0.012F) / half_z},
                             m_dress.stone);
      constexpr float k_socle = 0.10F;
      m_desc.add_box(middle(foot + (k_socle * 0.5F)),
                     {half_x + 0.018F, k_socle * 0.5F, half_z + 0.018F},
                     m_dress.socle);
    }
    const float from = std::max(foot, dado);
    if (from < top) {
      BuildingPartMaterial const plaster(m_desc, k_building_material_limewash);
      m_desc.add_palette_box(middle((from + top) * 0.5F),
                             {block.half_x, (top - from) * 0.5F, block.half_z},
                             k_lot_wall_slot);
    }
  }

  // The painted band and the flaring crown under a flat roof whose floor lies at
  // `deck`.
  void add_roof_line(const Block& block, float deck) {
    const float foot = deck - k_crown;
    {
      BuildingPartMaterial const paint(m_desc, k_building_material_limewash);
      m_desc.add_palette_box(
          {block.x, foot - (k_band * 0.5F), block.z},
          {block.half_x + 0.010F, k_band * 0.5F, block.half_z + 0.010F},
          k_lot_accent_slot);
      m_desc.add_palette_box({block.x, deck, block.z},
                             {block.half_x - 0.03F, 0.007F, block.half_z - 0.03F},
                             k_lot_wall_slot);
    }
    BuildingPartMaterial const stone(m_desc, k_building_material_stone);
    Dress::add_crown(m_desc,
                     m_dress.head,
                     {.foot = {block.x, foot, block.z},
                      .half_x = block.half_x,
                      .half_z = block.half_z,
                      .height = k_crown,
                      .flare = k_flare},
                     m_dress.trim);
  }

  void add_merlon(const QVector3D& foot, bool along_z) {
    BuildingPartMaterial const stone(m_desc, k_building_material_stone);
    Battlement::add_merlon(m_desc,
                           Battlement::Crenel::Rounded,
                           foot,
                           along_z ? QVector3D(k_merlon_depth, 0.0F, k_merlon_half)
                                   : QVector3D(k_merlon_half, 0.0F, k_merlon_depth),
                           k_merlon_height,
                           {m_dress.trim, m_dress.trim},
                           BuildingStateMask::All,
                           along_z);
  }

  // Rounded merlons all round a roof, evenly spaced from corner to corner.
  void
  add_battlements(const Block& block, float deck, int per_x, int per_z, int fallen) {
    const float edge_x = block.half_x + k_flare - k_merlon_depth;
    const float edge_z = block.half_z + k_flare - k_merlon_depth;
    const float reach_x = block.half_x + k_flare - k_merlon_half;
    const float reach_z = block.half_z + k_flare - k_merlon_half;
    int index = 0;
    const auto stands = [&] {
      return index++ % 5 >= fallen;
    };
    for (const float side : {-1.0F, 1.0F}) {
      for (int i = 0; i < per_x; ++i) {
        const float t =
            (static_cast<float>(i) / static_cast<float>(per_x - 1) * 2.0F) - 1.0F;
        if (stands()) {
          add_merlon({block.x + (t * reach_x), deck, block.z + (side * edge_z)}, false);
        }
      }
      for (int i = 1; i + 1 < per_z; ++i) {
        const float t =
            (static_cast<float>(i) / static_cast<float>(per_z - 1) * 2.0F) - 1.0F;
        if (stands()) {
          add_merlon({block.x + (side * edge_x), deck, block.z + (t * reach_z)}, true);
        }
      }
    }
  }

  void add_light(float at, float sill, float half, float face, float out, int axis) {
    Dress::add_window(m_desc,
                      m_dress,
                      {.at = at,
                       .half = half,
                       .sill = sill,
                       .top = sill + 0.32F,
                       .face = face,
                       .out = out,
                       .axis = axis,
                       .frame = 0.032F,
                       .proud = 0.022F});
  }

  void add_keep() {
    BuildingPartLabel const label(m_desc, "keep");
    const Block keep{0.0F, k_keep_z, Fort::k_keep_half_x, k_keep_half_z};
    add_walls(keep, k_ground, Fort::k_keep_top - 0.02F);
    add_roof_line(keep, Fort::k_keep_top);
    for (const float side : {-1.0F, 1.0F}) {
      add_light(side * 0.76F, 1.20F, 0.055F, Fort::k_keep_front, 1.0F, 2);
      add_light(side * 0.52F, 1.20F, 0.055F, Fort::k_keep_rear, -1.0F, 2);
      const float face = side * Fort::k_keep_half_x;
      for (const float z : {-0.74F, -0.10F}) {
        add_light(z, 1.20F, 0.055F, face, side, 0);
      }
      Armoury::add_banner(m_desc,
                          m_dress,
                          {.at = k_keep_z,
                           .half = 0.13F,
                           .top = 1.68F,
                           .length = 0.84F,
                           .face = face,
                           .out = side,
                           .axis = 0});
      // Between the corner towers, and on the front beside the gatehouse.
      const float edge = Fort::k_keep_half_x + k_flare - k_merlon_depth;
      for (const float z : {-0.84F, -0.42F, 0.0F}) {
        if (intact() || side < 0.0F) {
          add_merlon({side * edge, Fort::k_keep_top, z}, true);
        }
      }
      add_merlon({side * 0.77F,
                  Fort::k_keep_top,
                  Fort::k_keep_front + k_flare - k_merlon_depth},
                 false);
      if (intact() || side < 0.0F) {
        add_merlon({side * 0.52F,
                    Fort::k_keep_top,
                    Fort::k_keep_rear - k_flare + k_merlon_depth},
                   false);
      }
    }
  }

  void add_towers() {
    BuildingPartLabel const label(m_desc, "corner_towers");
    for (const float x : {-1.0F, 1.0F}) {
      for (const float z : {-1.0F, 1.0F}) {
        const Block tower{x * Fort::k_keep_half_x,
                          z > 0.0F ? Fort::k_keep_front : Fort::k_keep_rear,
                          k_tower_half,
                          k_tower_half};
        const bool whole = intact() || x < 0.0F;
        const float top =
            whole ? k_tower_top : k_tower_broken - (z > 0.0F ? 0.0F : 0.22F);
        add_walls(tower, k_ground, whole ? top - 0.02F : top);
        if (!whole) {
          add_broken_top(tower, top, static_cast<int>(z) + 7);
          continue;
        }
        add_light(tower.x, 1.34F, 0.034F, tower.z + (z * k_tower_half), z, 2);
        add_light(tower.z, 1.34F, 0.034F, tower.x + (x * k_tower_half), x, 0);
        add_roof_line(tower, top);
        add_battlements(tower, top, 3, 3, 0);
        if (z > 0.0F) {
          // Watch fires on the two towers that flank the gate.
          Motif::add_punic_incense_stand(m_desc, {tower.x, top, tower.z}, 1.25F);
        }
      }
    }
  }

  // Ragged courses where the upper half of a tower has come down.
  void add_broken_top(const Block& block, float top, int seed) {
    BuildingPartMaterial const plaster(m_desc, k_building_material_limewash);
    for (const float side : {-1.0F, 1.0F}) {
      const float high = 0.12F + (0.22F * decay_hash(seed + (side > 0.0F ? 1 : 0)));
      const BuildingOutline ragged =
          Outline::broken_off(Outline::wall(block.x - block.half_x,
                                            block.x + block.half_x,
                                            top,
                                            top + high,
                                            {},
                                            m_dress.head),
                              {.from = block.x - (block.half_x * 0.6F),
                               .low = top + 0.02F,
                               .high = top + high,
                               .seed = seed + 3,
                               .stone = 0.12F});
      const float face = block.z + (side * block.half_z);
      m_desc.add_palette_extrusion(
          ragged, {2, face - (side * 0.09F), face}, k_lot_wall_slot);
    }
  }

  // The tower of the commander, on the roof of the keep.
  void add_donjon() {
    BuildingPartLabel const label(m_desc, "donjon");
    const float top = intact() ? Fort::k_donjon_top : 2.44F;
    const Block donjon{0.0F, k_donjon_z, Fort::k_donjon_half_x, k_donjon_half_z};
    const Dress::Wall front{.x0 = -Fort::k_donjon_half_x,
                            .x1 = Fort::k_donjon_half_x,
                            .foot = Fort::k_keep_top,
                            .top = top - 0.02F,
                            .face = Fort::k_donjon_front,
                            .thickness = 0.10F,
                            .openings = k_roof_door};
    Dress::add_wall(m_desc, m_dress, front);
    Dress::add_surrounds(m_desc, m_dress, front, 0.040F);
    Dress::add_plank_door(m_desc,
                          k_roof_door[0],
                          Fort::k_keep_top,
                          Fort::k_donjon_front - 0.055F,
                          1.0F,
                          m_dress.timber,
                          5);
    {
      BuildingPartMaterial const plaster(m_desc, k_building_material_limewash);
      m_desc.add_palette_box(
          {0.0F, (Fort::k_keep_top + top) * 0.5F - 0.01F, k_donjon_z - 0.05F},
          {Fort::k_donjon_half_x,
           ((top - Fort::k_keep_top) * 0.5F) - 0.01F,
           k_donjon_half_z - 0.05F},
          k_lot_wall_slot);
    }
    for (const float side : {-1.0F, 1.0F}) {
      add_light(side * 0.36F, 2.16F, 0.050F, Fort::k_donjon_front, 1.0F, 2);
      add_light(side * 0.24F, 2.16F, 0.050F, Fort::k_donjon_rear, -1.0F, 2);
      add_light(k_donjon_z, 2.16F, 0.050F, side * Fort::k_donjon_half_x, side, 0);
    }
    if (!intact()) {
      add_broken_top(donjon, top - 0.02F, 29);
      return;
    }
    add_roof_line(donjon, top);
    add_battlements(donjon, top, 4, 4, 0);
  }

  void add_gatehouse() {
    BuildingPartLabel const label(m_desc, "gatehouse");
    const float top = Fort::k_gate_top;
    const float z = (Fort::k_keep_front + Fort::k_gate_front) * 0.5F;
    const Block gate{
        0.0F, z, Fort::k_gate_half_x, (Fort::k_gate_front - Fort::k_keep_front) * 0.5F};
    const Dress::Wall front{.x0 = -Fort::k_gate_half_x,
                            .x1 = Fort::k_gate_half_x,
                            .foot = k_ground,
                            .top = top - 0.02F,
                            .face = Fort::k_gate_front,
                            .thickness = k_gate_wall,
                            .openings = k_gate_way};
    Dress::add_wall(m_desc, m_dress, front);
    Dress::add_surrounds(m_desc, m_dress, front, 0.055F);
    Dress::add_socle(m_desc, m_dress, front, 0.17F, 0.022F);
    for (const float side : {-1.0F, 1.0F}) {
      Dress::add_end_wall(m_desc,
                          m_dress,
                          {.face = side * Fort::k_gate_half_x,
                           .out = side,
                           .rear = Fort::k_keep_front - 0.02F,
                           .front = Fort::k_gate_front - k_gate_wall,
                           .foot = k_ground,
                           .socle_top = k_ground + 0.17F,
                           .top = top - 0.02F,
                           .thickness = k_gate_wall,
                           .proud = 0.022F});
    }
    // It stands open in the daytime, its leaves folded back against the walls.
    Dress::add_room(
        m_desc,
        {.x0 = -Fort::k_gate_half_x + k_gate_wall,
         .x1 = Fort::k_gate_half_x - k_gate_wall,
         .foot = k_ground,
         .top = 1.50F,
         .front = Fort::k_gate_front - k_gate_wall,
         .depth = Fort::k_gate_front - Fort::k_keep_front - k_gate_wall - 0.01F});
    {
      BuildingPartMaterial const wood(m_desc, k_building_material_wood);
      for (const float side : {-1.0F, 1.0F}) {
        m_parts.box(std::min(side * 0.30F, side * 0.33F),
                    std::max(side * 0.30F, side * 0.33F),
                    k_ground + 0.02F,
                    1.28F,
                    Fort::k_gate_front - k_gate_wall - 0.27F,
                    Fort::k_gate_front - k_gate_wall - 0.01F,
                    m_dress.timber);
      }
    }
    Dress::add_door_head(m_desc,
                         m_dress,
                         {.opening = k_gate_way[0],
                          .face = Fort::k_gate_front,
                          .width = 0.055F,
                          .board = 0.075F,
                          .cornice = 0.060F});
    add_punic_tanit_relief(m_desc,
                           {0.0F, 1.795F, Fort::k_gate_front + 0.010F},
                           BuildingFacadePlane::XY,
                           0.34F,
                           BuildingPalette::k_bronze,
                           BuildingPalette::k_oxblood);
    for (const float side : {-1.0F, 1.0F}) {
      Armoury::add_banner(m_desc,
                          m_dress,
                          {.at = side * 0.445F,
                           .half = 0.085F,
                           .top = 1.88F,
                           .length = 0.92F,
                           .face = Fort::k_gate_front});
    }
    add_roof_line(gate, top);
    const float edge = Fort::k_gate_front + k_flare - k_merlon_depth;
    for (const float x : {-0.535F, -0.178F, 0.178F, 0.535F}) {
      if (intact() || x < 0.4F) {
        add_merlon({x, top, edge}, false);
      }
    }
  }

  // Shade and water for the watch, and the flue of the cookhouse.
  void add_roof_life() {
    if (!intact()) {
      return;
    }
    constexpr float k_deck = Fort::k_keep_top;
    Dress::add_flue(m_desc,
                    m_dress,
                    {.foot = {k_oven_vent.x(), k_deck, k_oven_vent.z()},
                     .half = 0.085F,
                     .top = k_oven_vent.y(),
                     .crown = 0.065F,
                     .flare = 0.030F});
    constexpr Game::Visuals::Town::Block k_shade{
        .x = 0.86F, .z = -0.40F, .half_x = 0.21F, .half_z = 0.34F, .top = 0.34F};
    Dress::add_roof_shade(m_desc, m_dress, k_shade, k_deck);
    struct Jar {
      float z;
      float height;
      float radius;
      VesselForm form;
    };
    constexpr std::array k_jars{Jar{-0.54F, 0.30F, 0.075F, VesselForm::WaterJar},
                                Jar{-0.32F, 0.22F, 0.090F, VesselForm::StoreJar}};
    for (const Jar& jar : k_jars) {
      const QVector3D foot(k_shade.x + 0.04F, k_deck, jar.z);
      add_pottery(m_desc,
                  jar.form,
                  foot,
                  foot + QVector3D(0.0F, jar.height, 0.0F),
                  jar.radius,
                  k_clay,
                  k_clay_dark,
                  BuildingStateMask::All);
    }
  }

  void add_ruins() {
    BuildingPartLabel const label(m_desc, "walls");
    Dress::add_ruin(m_desc,
                    m_dress,
                    {.x0 = -Fort::k_keep_half_x,
                     .x1 = Fort::k_keep_half_x,
                     .rear = Fort::k_keep_rear,
                     .front = Fort::k_keep_front,
                     .way_from = -0.34F,
                     .way_to = 0.34F,
                     .foot = k_ground,
                     .low = 0.24F,
                     .high = 0.66F,
                     .socle = 0.17F,
                     .thickness = 0.13F,
                     .seed = 97});
    for (const float x : {-1.0F, 1.0F}) {
      for (const float z : {-1.0F, 1.0F}) {
        const Block tower{x * Fort::k_keep_half_x,
                          z > 0.0F ? Fort::k_keep_front : Fort::k_keep_rear,
                          k_tower_half,
                          k_tower_half};
        const int seed = static_cast<int>((x * 3.0F) + z) + 40;
        add_walls(tower, k_ground, 0.62F + (0.24F * decay_hash(seed)));
      }
    }
  }

  LotParts m_parts;
  BuildingArchetypeDesc& m_desc;
  const Dress::Style& m_dress;
  BuildingState m_state;
};

} // namespace

auto build_barracks_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("carthage_barracks");
  FortBuilder(desc, state).build();
  return desc;
}

auto build_barracks_grounds_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("carthage_barracks_grounds");
  add_barracks_grounds(desc, Dress::carthage_style(), k_grounds, state);
  return desc;
}

} // namespace Render::GL::Carthage
