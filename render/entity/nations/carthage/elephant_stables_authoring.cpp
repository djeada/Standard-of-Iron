#include "render/entity/nations/carthage/elephant_stables_authoring.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>

#include "render/entity/armoury.h"
#include "render/entity/basin.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_outlines.h"
#include "render/entity/elephant_stables_layout.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_lot.h"
#include "render/entity/town_dress.h"

namespace Render::GL::Carthage {
namespace {

using namespace Render::GL::ElephantStables;

constexpr float k_yard = 0.03F;
constexpr float k_wall = 0.40F;
constexpr float k_socle = 0.42F;
// The walls end just under the deck they carry.
constexpr float k_walls = k_deck - 0.012F;
// So much of the hall is left when one of its stalls has fallen in.
constexpr float k_broken_off = k_pier_x[2];

constexpr QVector3D k_sand{0.80F, 0.71F, 0.53F};
constexpr QVector3D k_trodden{0.70F, 0.60F, 0.43F};
constexpr QVector3D k_straw{0.80F, 0.68F, 0.40F};
constexpr QVector3D k_leaves{0.33F, 0.41F, 0.18F};

auto bays(float half, float top) -> std::array<Outline::Opening, k_way_x.size()> {
  std::array<Outline::Opening, k_way_x.size()> openings{};
  for (std::size_t i = 0; i < k_way_x.size(); ++i) {
    openings[i] = {k_way_x[i] - half, k_way_x[i] + half, top};
  }
  return openings;
}

class ElephantStablesBuilder {
public:
  ElephantStablesBuilder(BuildingArchetypeDesc& desc, BuildingState state)
      : m_parts(desc)
      , m_desc(desc)
      , m_dress(Dress::carthage_style())
      , m_state(state)
      , m_right(state == BuildingState::Normal ? k_hall_half_x : k_broken_off) {}

  void build() {
    add_yard();
    add_yard_wall();
    add_gate();
    add_trough();
    if (m_state == BuildingState::Destroyed) {
      add_stumps();
    } else {
      add_hall();
      add_stalls();
      add_roof();
      add_loft();
      add_steps();
      add_fodder();
    }
    add_ruin_dressing(m_desc,
                      RuinDressing{.center = QVector3D(0.0F, 0.0F, -3.1F),
                                   .extent = QVector3D(4.4F, 0.0F, 1.7F),
                                   .stone = m_dress.stone,
                                   .stone_dark = m_dress.socle,
                                   .timber = m_dress.timber_dark,
                                   .ground_y = k_yard,
                                   .apron_y = k_yard + 0.02F,
                                   .scale = 2.0F,
                                   .seed = 431});
  }

private:
  [[nodiscard]] auto intact() const -> bool { return m_state == BuildingState::Normal; }

  void plaster(float x0, float x1, float y0, float y1, float z0, float z1) {
    m_parts.slot(x0, x1, y0, y1, z0, z1, k_lot_wall_slot, k_building_material_limewash);
  }

  // Raked sand with the ring the elephants have trodden into it, and broad slabs before
  // the stalls.
  void add_yard() {
    BuildingPartLabel const label(m_desc, "yard");
    constexpr float k_slabs = k_hall_front_z + 1.0F;
    Dress::add_paving(m_desc,
                      m_dress,
                      {.x0 = -k_hall_half_x,
                       .x1 = k_hall_half_x,
                       .z0 = k_hall_front_z - k_wall,
                       .z1 = k_slabs,
                       .foot = -0.12F,
                       .top = k_yard + 0.02F,
                       .across = 8,
                       .deep = 1,
                       .seed = 3});
    BuildingPartMaterial const earth(m_desc, k_building_material_stone);
    m_parts.box(
        -k_yard_half_x, k_yard_half_x, -0.12F, k_yard, k_slabs, k_yard_front_z, k_sand);
    const QVector2D middle(k_walk_centre.x(), k_walk_centre.z());
    const QVector2D way(k_walk_radius_x, k_walk_radius_z);
    const QVector2D half(0.46F, 0.46F);
    for (const float from : {0.0F, 180.0F}) {
      BuildingOutline ring = Outline::arc(middle, way + half, from, from + 180.0F, 16);
      const BuildingOutline inner =
          Outline::arc(middle, way - half, from + 180.0F, from, 16);
      ring.insert(ring.end(), inner.begin(), inner.end());
      m_desc.add_extrusion(ring, {1, k_yard - 0.01F, k_yard + 0.012F}, k_trodden);
    }
  }

  void add_yard_wall() {
    BuildingPartLabel const label(m_desc, "yard_wall");
    const auto run = [&](int axis, float across, float from, float to, int seed) {
      const int pieces =
          intact() ? 1 : std::max(1, static_cast<int>(std::lround((to - from) / 1.2F)));
      const float length = (to - from) / static_cast<float>(pieces);
      for (int i = 0; i < pieces; ++i) {
        const float chance = decay_hash(seed + i);
        float top = Lot::k_fence_top;
        if (m_state == BuildingState::Destroyed) {
          top = 0.30F + (0.50F * chance);
        } else if (!intact() && chance < 0.34F) {
          top = 0.42F + chance;
        }
        const float at = from + (length * static_cast<float>(i));
        Dress::add_yard_wall(m_desc,
                             m_dress,
                             {.axis = axis,
                              .across = across,
                              .from = at,
                              .to = at + length,
                              .top = top,
                              .broken = top < Lot::k_fence_top});
      }
    };
    for (const float side : {-1.0F, 1.0F}) {
      const int seed = side > 0.0F ? 61 : 17;
      run(2, side * k_yard_half_x, k_hall_front_z - 0.20F, k_yard_front_z, seed);
      const float gate = side * k_gate_pillar_x;
      const float corner = side * k_yard_half_x;
      run(0, k_yard_front_z, std::min(gate, corner), std::max(gate, corner), seed + 9);
      const float corner_top = intact() ? 1.24F : 0.70F + (0.4F * decay_hash(seed));
      Dress::add_pillar(m_desc,
                        m_dress,
                        {.foot = {corner, 0.0F, k_yard_front_z},
                         .half = 0.28F,
                         .top = corner_top,
                         .socle = 0.27F,
                         .crown = intact() ? 0.24F : 0.0F,
                         .flare = 0.10F});
    }
  }

  // Two pillars in the owner's colours; its leaves stand open to the yard.
  void add_gate() {
    BuildingPartLabel const label(m_desc, "gate");
    constexpr float k_half = 0.33F;
    for (const float side : {-1.0F, 1.0F}) {
      const float x = side * k_gate_pillar_x;
      const bool whole =
          intact() || (side < 0.0F && m_state != BuildingState::Destroyed);
      Dress::add_pillar(m_desc,
                        m_dress,
                        {.foot = {x, 0.0F, k_yard_front_z},
                         .half = k_half,
                         .top = whole ? 2.15F : 0.95F + (side * 0.25F),
                         .socle = 0.34F,
                         .crown = whole ? 0.34F : 0.0F,
                         .flare = 0.13F});
      if (!whole) {
        continue;
      }
      Armoury::add_banner(m_desc,
                          m_dress,
                          {.at = x,
                           .half = 0.18F,
                           .top = 1.86F,
                           .length = 0.94F,
                           .face = k_yard_front_z + (k_half * 0.92F)});
      add_gate_leaf(side);
    }
  }

  void add_gate_leaf(float side) {
    constexpr int k_planks = 6;
    constexpr float k_plank = 0.19F;
    constexpr float k_foot = 0.10F;
    constexpr float k_height = 1.24F;
    constexpr float k_hinge = k_yard_front_z - 0.12F;
    const float x = side * (k_gate_pillar_x - 0.38F);
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    for (int i = 0; i < k_planks; ++i) {
      m_desc.add_box({x,
                      k_foot + (k_height * 0.5F),
                      k_hinge - (k_plank * (static_cast<float>(i) + 0.5F))},
                     {0.030F, k_height * 0.5F, (k_plank * 0.5F) - 0.004F},
                     weathered(m_dress.timber, i + (side > 0.0F ? 20 : 0), 0.07F));
    }
    constexpr float k_half = k_plank * static_cast<float>(k_planks) * 0.5F;
    for (const float y : {0.36F, 1.08F}) {
      m_desc.add_box({x - (side * 0.045F), y, k_hinge - k_half},
                     {0.018F, 0.065F, k_half},
                     m_dress.timber_dark);
    }
  }

  // Water runs into it from a pillar.
  void add_trough() {
    BuildingPartLabel const label(m_desc, "trough");
    constexpr auto k_trough = Lot::k_trough;
    Basin::add_trough(m_desc,
                      {k_trough.x, 0.0F, k_trough.z},
                      {k_trough.half_x, k_trough.top * 0.5F, k_trough.half_z},
                      m_dress.trim,
                      BuildingStateMask::All,
                      0.10F);
    if (m_state == BuildingState::Destroyed) {
      return;
    }
    constexpr float k_pillar = 0.20F;
    constexpr float k_end = k_trough.z - k_trough.half_z;
    Dress::add_pillar(m_desc,
                      m_dress,
                      {.foot = {k_trough.x, 0.0F, k_end - k_pillar},
                       .half = k_pillar,
                       .top = 1.05F,
                       .socle = 0.20F,
                       .crown = 0.20F,
                       .flare = 0.08F});
    if (!intact()) {
      return;
    }
    Basin::add_fall(m_desc,
                    {k_trough.x, 0.80F, k_end - 0.03F},
                    {k_trough.x, Basin::waterline(k_trough.top), k_end + 0.32F},
                    0.034F,
                    m_dress.trim * 0.62F);
  }

  void add_hall() {
    BuildingPartLabel const label(m_desc, "hall");
    const auto openings = bays(k_way_half, k_way_top);
    const std::size_t standing = intact() ? openings.size() : openings.size() - 1;
    const Dress::Wall front{.x0 = -k_hall_half_x,
                            .x1 = m_right,
                            .top = k_walls,
                            .face = k_hall_front_z,
                            .thickness = k_wall,
                            .openings = std::span(openings.data(), standing)};
    Dress::add_wall(m_desc, m_dress, front);
    Dress::add_surrounds(m_desc, m_dress, front, 0.16F);
    Dress::add_socle(m_desc, m_dress, front, k_socle, 0.06F);
    Dress::add_door_head(m_desc,
                         m_dress,
                         {.opening = openings[1],
                          .face = k_hall_front_z,
                          .width = 0.16F,
                          .board = 0.15F,
                          .cornice = 0.12F});

    const auto blind = bays(1.22F, 2.30F);
    Dress::add_blind_wall(m_desc,
                          m_dress,
                          {.x0 = -k_hall_half_x,
                           .x1 = k_hall_half_x,
                           .socle_top = k_socle,
                           .top = k_walls,
                           .face = k_hall_rear_z,
                           .out = -1.0F,
                           .thickness = k_wall,
                           .relief = 0.10F,
                           .proud = 0.045F,
                           .bays = blind});
    for (const float side : {-1.0F, 1.0F}) {
      const bool fallen = side > 0.0F && !intact();
      Dress::add_end_wall(m_desc,
                          m_dress,
                          {.face = side * k_hall_half_x,
                           .out = side,
                           .rear = k_hall_rear_z + k_wall,
                           .front = k_hall_front_z - k_wall,
                           .socle_top = k_socle,
                           .top = fallen ? k_deck * 0.45F : k_walls,
                           .thickness = k_wall,
                           .proud = 0.045F});
      if (fallen) {
        continue;
      }
      for (const float z : {-4.05F, -2.75F}) {
        Dress::add_window(m_desc,
                          m_dress,
                          {.at = z,
                           .half = 0.23F,
                           .sill = 1.72F,
                           .top = 2.42F,
                           .face = side * k_hall_half_x,
                           .out = side,
                           .axis = 0,
                           .frame = 0.085F,
                           .proud = 0.055F});
      }
    }
  }

  // Fodder lies at the back of every stall, and straw is trodden out before it.
  void add_stalls() {
    BuildingPartLabel const label(m_desc, "stall");
    constexpr float k_inside = k_hall_front_z - k_wall;
    constexpr float k_depth = 2.48F;
    constexpr float k_floor = k_yard + 0.02F;
    for (std::size_t i = 0; i < k_way_x.size(); ++i) {
      const float x = k_way_x[i];
      if (x > m_right) {
        continue;
      }
      Dress::add_room(m_desc,
                      {.x0 = x - k_way_half - 0.10F,
                       .x1 = x + k_way_half + 0.10F,
                       .foot = k_floor,
                       .top = k_way_top + 0.10F,
                       .front = k_inside,
                       .depth = k_depth});
      {
        BuildingPartMaterial const plant(m_desc, k_building_material_plant);
        m_desc.add_extrusion(
            Outline::heap({x, k_floor}, 1.05F, 0.66F),
            {2, k_inside - k_depth + 0.02F, k_inside - k_depth + 0.62F},
            i == 1 ? k_leaves * 0.55F : k_straw * 0.55F);
      }
      Dress::add_straw(m_desc,
                       {x, k_floor, k_hall_front_z + 0.05F},
                       {0.92F, 0.52F},
                       k_straw * 0.88F,
                       static_cast<int>(i));
    }
  }

  // A terrace with a low vault on either side of the loft.
  void add_roof() {
    BuildingPartLabel const label(m_desc, "roof");
    Dress::add_terrace(
        m_desc,
        m_dress,
        {.x0 = -k_hall_half_x,
         .x1 = m_right,
         .rear = k_hall_rear_z,
         .front = k_hall_front_z,
         .deck = k_deck,
         .top = k_deck + 0.34F,
         .crown = 0.44F,
         .flare = 0.17F,
         .rear_flare = 0.10F,
         .parapet = 0.16F,
         .band = 0.11F,
         .ends = intact() ? Dress::TerraceEnds::Crowned : Dress::TerraceEnds::Open});
    BuildingPartMaterial const limewash(m_desc, k_building_material_limewash);
    for (const float side : {-1.0F, 1.0F}) {
      if (side * k_way_x[2] < m_right) {
        m_desc.add_palette_extrusion(
            Outline::heap({side * k_way_x[2], k_deck - 0.01F}, 1.52F, 0.36F),
            {2, k_hall_rear_z + 0.26F, k_hall_front_z - 0.26F},
            k_lot_wall_slot);
      }
    }
    if (intact()) {
      return;
    }
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    for (int i = 0; i < 4; ++i) {
      const float x = m_right + 0.55F + (0.85F * static_cast<float>(i));
      m_parts.box(x - 0.07F,
                  x + 0.07F,
                  k_deck - 0.20F,
                  k_deck - 0.04F,
                  k_hall_rear_z + 0.16F,
                  k_hall_front_z - (1.9F * decay_hash(i + 19)),
                  m_dress.timber_dark * 0.6F);
    }
  }

  // Where the fodder is kept dry. Its door opens onto the terrace under a cloth.
  void add_loft() {
    BuildingPartLabel const label(m_desc, "loft");
    constexpr auto k_loft = Lot::k_loft;
    constexpr float k_front = k_loft.z + k_loft.half_z;
    constexpr float k_crown = 0.28F;
    constexpr float k_neck = k_loft.top - k_crown;
    plaster(-k_loft.half_x,
            k_loft.half_x,
            k_deck - 0.02F,
            k_neck + 0.02F,
            k_loft.z - k_loft.half_z,
            k_front);
    {
      BuildingPartMaterial const paint(m_desc, k_building_material_limewash);
      m_desc.add_palette_box({0.0F, k_neck - 0.045F, k_loft.z},
                             {k_loft.half_x + 0.012F, 0.045F, k_loft.half_z + 0.012F},
                             k_lot_accent_slot);
    }
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      Dress::add_crown(m_desc,
                       m_dress.head,
                       {.foot = {0.0F, k_neck, k_loft.z},
                        .half_x = k_loft.half_x,
                        .half_z = k_loft.half_z,
                        .height = k_crown,
                        .flare = 0.11F},
                       m_dress.trim);
    }
    Dress::add_window(m_desc,
                      m_dress,
                      {.half = 0.34F,
                       .sill = k_deck + 0.05F,
                       .top = k_deck + 0.92F,
                       .face = k_front,
                       .frame = 0.075F,
                       .proud = 0.045F});
    for (const float x : {-0.98F, 0.98F}) {
      Dress::add_window(m_desc,
                        m_dress,
                        {.at = x,
                         .half = 0.15F,
                         .sill = k_deck + 0.50F,
                         .top = k_deck + 0.90F,
                         .face = k_front,
                         .frame = 0.055F,
                         .proud = 0.040F});
    }
    if (!intact()) {
      return;
    }
    constexpr float k_reach = k_front + 1.05F;
    constexpr float k_eave = k_deck + 0.88F;
    const Dress::Awning awning{.x0 = -k_loft.half_x,
                               .x1 = k_loft.half_x,
                               .back = {k_front, k_deck + 1.12F},
                               .front = {k_reach, k_eave},
                               .sag = 0.20F,
                               .fall = 0.15F,
                               .ties = 3,
                               .seed = 8,
                               .cloth_slot = k_lot_team_slot};
    Dress::add_awning(m_desc, awning);
    Dress::add_awning_poles(m_desc, m_dress, awning, k_deck);
  }

  // The mahout climbs onto his elephant from these.
  void add_steps() {
    BuildingPartLabel const label(m_desc, "steps");
    constexpr int k_steps = 8;
    constexpr float k_top = Lot::k_steps.top;
    constexpr float k_run =
        (k_steps_foot_z - k_steps_deck_z1) / static_cast<float>(k_steps);
    constexpr float k_rise = k_top / static_cast<float>(k_steps);
    constexpr float k_cheek = 0.15F;
    BuildingOutline flight{{k_steps_deck_z0, 0.0F}, {k_steps_foot_z, 0.0F}};
    for (int step = 0; step < k_steps; ++step) {
      const float z = k_steps_foot_z - (k_run * static_cast<float>(step));
      const float y = k_rise * static_cast<float>(step + 1);
      flight.push_back({z, y});
      flight.push_back({z - k_run, y});
    }
    flight.push_back({k_steps_deck_z0, k_top});
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_desc.add_extrusion(
          flight, {0, k_steps_x0 + k_cheek, k_steps_x1 - k_cheek}, m_dress.trim);
    }
    // Between two cheeks that rake down with it.
    constexpr float k_above = 0.15F;
    const BuildingOutline cheek{{k_steps_deck_z0, 0.0F},
                                {k_steps_foot_z + 0.03F, 0.0F},
                                {k_steps_foot_z + 0.03F, k_rise + k_above},
                                {k_steps_deck_z1 + k_run, k_top + k_above},
                                {k_steps_deck_z0, k_top + k_above}};
    BuildingPartMaterial const limewash(m_desc, k_building_material_limewash);
    m_desc.add_palette_extrusion(
        cheek, {0, k_steps_x0, k_steps_x0 + k_cheek}, k_lot_wall_slot);
    m_desc.add_palette_extrusion(
        cheek, {0, k_steps_x1 - k_cheek, k_steps_x1}, k_lot_wall_slot);
  }

  void add_fodder() {
    BuildingPartLabel const label(m_desc, "fodder");
    const QVector3D on_the_ground(0.0F, k_yard, 0.0F);
    Dress::add_straw(
        m_desc, k_hay_stack + on_the_ground, {0.98F, 0.86F}, k_straw * 0.92F, 5);
    Dress::add_heap(m_desc, k_hay_stack + on_the_ground, 0.68F, 1.20F, k_straw);
    Dress::add_heap(m_desc, k_fodder_heap + on_the_ground, 0.72F, 0.70F, k_leaves);
  }

  void add_stumps() {
    BuildingPartLabel const label(m_desc, "hall");
    Dress::add_ruin(m_desc,
                    m_dress,
                    {.x0 = -k_hall_half_x,
                     .x1 = k_hall_half_x,
                     .rear = k_hall_rear_z,
                     .front = k_hall_front_z,
                     .way_from = k_way_x[0] - k_way_half,
                     .way_to = k_way_x[1] + k_way_half,
                     .low = 0.55F,
                     .high = 1.70F,
                     .socle = k_socle,
                     .thickness = k_wall,
                     .stone = 0.34F,
                     .seed = 30});
  }

  LotParts m_parts;
  BuildingArchetypeDesc& m_desc;
  const Dress::Style& m_dress;
  BuildingState m_state;
  float m_right;
};

} // namespace

auto build_elephant_stables_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("carthage_elephant_stables");
  ElephantStablesBuilder(desc, state).build();
  return desc;
}

} // namespace Render::GL::Carthage
