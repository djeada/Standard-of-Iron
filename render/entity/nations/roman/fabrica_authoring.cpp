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
#include "render/entity/lot_parts.h"
#include "render/entity/market_lot.h"
#include "render/entity/nations/roman/nation_buildings_authoring.h"
#include "render/entity/roman_nation_buildings_layout.h"
#include "render/entity/town_dress.h"
#include "render/entity/town_roof.h"

namespace Render::GL::Roman {
namespace {

using namespace RomanFabrica;

constexpr float k_yard = 0.035F;
constexpr float k_wall = 0.28F;
constexpr float k_socle = 0.30F;
// So much of the hall is left when half of it has fallen in.
constexpr float k_broken_off = 0.48F;
// Rome's houses are authored smaller than they stand; a workshop in metres is not.
constexpr float k_tile_scale = 1.7F;

constexpr float k_forge_way = 0.94F;
constexpr std::array k_ways{
    Outline::Opening{
        k_forges[0].x() - k_forge_way, k_forges[0].x() + k_forge_way, 1.72F},
    Outline::Opening{-0.34F, 0.34F, 1.32F},
    Outline::Opening{
        k_forges[1].x() - k_forge_way, k_forges[1].x() + k_forge_way, 1.72F}};
constexpr std::array k_blind_rear{Outline::Opening{-2.75F, -1.15F, 1.62F},
                                  Outline::Opening{-0.80F, 0.80F, 1.62F},
                                  Outline::Opening{1.15F, 2.75F, 1.62F}};

constexpr QVector3D k_coal{0.15F, 0.135F, 0.135F};

class FabricaBuilder {
public:
  FabricaBuilder(BuildingArchetypeDesc& desc, BuildingState state)
      : m_parts(desc)
      , m_desc(desc)
      , m_dress(Dress::roman_style())
      , m_state(state)
      , m_right(state == BuildingState::Normal ? k_half_x : k_broken_off) {}

  void build() {
    add_yard();
    add_yard_walls();
    if (m_state == BuildingState::Destroyed) {
      BuildingPartLabel const label(m_desc, "hall");
      Dress::add_ruin(m_desc,
                      m_dress,
                      {.x0 = -k_half_x,
                       .x1 = k_half_x,
                       .rear = k_rear_z,
                       .front = k_hall_front_z,
                       .way_from = k_ways[0].from,
                       .way_to = k_ways[1].to,
                       .low = 0.40F,
                       .high = 1.20F,
                       .socle = k_socle,
                       .thickness = k_wall,
                       .stone = 0.30F,
                       .seed = 71});
    } else {
      add_hall();
      add_roof();
      for (const QVector3D& forge : k_forges) {
        add_forge(forge);
      }
      add_yard_work();
      add_shields();
    }
    add_ruin_dressing(m_desc,
                      RuinDressing{.center = QVector3D(0.0F, 0.0F, k_hall.z),
                                   .extent = QVector3D(2.9F, 0.0F, 1.3F),
                                   .stone = m_dress.stone,
                                   .stone_dark = m_dress.socle,
                                   .timber = m_dress.timber_dark,
                                   .ground_y = k_yard,
                                   .apron_y = k_yard + 0.02F,
                                   .scale = 1.7F,
                                   .seed = 377});
  }

private:
  static constexpr auto k_hall = Lot::k_hall;

  [[nodiscard]] auto intact() const -> bool { return m_state == BuildingState::Normal; }

  void add_yard() {
    BuildingPartLabel const label(m_desc, "yard");
    Dress::add_paving(m_desc,
                      m_dress,
                      {.x0 = -k_yard_half_x,
                       .x1 = k_yard_half_x,
                       .z0 = k_hall_front_z - k_wall,
                       .z1 = k_yard_front_z,
                       .foot = -0.12F,
                       .top = k_yard,
                       .across = 7,
                       .deep = 4,
                       .seed = 11});
  }

  void add_yard_walls() {
    BuildingPartLabel const label(m_desc, "yard_wall");
    constexpr float k_half = 0.15F;
    const auto run = [&](int axis, float across, float from, float to, int seed) {
      const int pieces = intact() ? 1 : 2;
      const float length = (to - from) / static_cast<float>(pieces);
      for (int i = 0; i < pieces; ++i) {
        const float chance = decay_hash(seed + i);
        const bool broken =
            m_state == BuildingState::Destroyed || (!intact() && chance < 0.45F);
        const float at = from + (length * static_cast<float>(i));
        Dress::add_yard_wall(
            m_desc,
            m_dress,
            {.axis = axis,
             .across = across,
             .from = at,
             .to = at + length,
             .top = broken ? 0.22F + (0.22F * chance) : Lot::k_fence_top,
             .half = k_half,
             .broken = broken});
      }
    };
    for (const float side : {-1.0F, 1.0F}) {
      const int seed = side > 0.0F ? 41 : 23;
      const float corner = side * k_yard_half_x;
      const float gate = side * k_gate_pillar_x;
      run(2, corner, k_hall_front_z - 0.10F, k_yard_front_z, seed);
      run(0, k_yard_front_z, std::min(corner, gate), std::max(corner, gate), seed + 5);
      const auto pillar = [&](float x, float half, float top) {
        const bool whole =
            intact() || (side < 0.0F && m_state != BuildingState::Destroyed);
        Dress::add_pillar(m_desc,
                          m_dress,
                          {.foot = {x, 0.0F, k_yard_front_z},
                           .half = half,
                           .top = whole ? top : top * 0.55F,
                           .socle = half * 0.95F,
                           .crown = whole ? half * 0.90F : 0.0F,
                           .flare = half * 0.38F});
      };
      pillar(corner, 0.19F, 0.72F);
      pillar(gate, 0.22F, 1.06F);
    }
  }

  void add_hall() {
    BuildingPartLabel const label(m_desc, "hall");
    const Dress::Wall front{
        .x0 = -k_half_x,
        .x1 = m_right,
        .top = k_eave,
        .face = k_hall_front_z,
        .thickness = k_wall,
        .openings = std::span(k_ways.data(), intact() ? k_ways.size() : 2U)};
    Dress::add_wall(m_desc, m_dress, front);
    Dress::add_surrounds(m_desc, m_dress, front, 0.11F);
    Dress::add_socle(m_desc, m_dress, front, k_socle, 0.045F);
    // The owner's colour runs along under the eaves and hangs beside the arches.
    {
      BuildingPartMaterial const paint(m_desc, k_building_material_limewash);
      m_desc.add_palette_box({(m_right - k_half_x) * 0.5F, 1.985F, k_hall_front_z},
                             {(m_right + k_half_x) * 0.5F, 0.065F, 0.014F},
                             k_lot_team_slot);
    }
    for (const float x : {-2.97F, 2.97F}) {
      if (x < m_right) {
        Armoury::add_banner(m_desc,
                            m_dress,
                            {.at = x,
                             .half = 0.17F,
                             .top = 1.675F,
                             .length = 0.82F,
                             .face = k_hall_front_z});
      }
    }

    Dress::add_blind_wall(m_desc,
                          m_dress,
                          {.x0 = -k_half_x,
                           .x1 = k_half_x,
                           .socle_top = k_socle,
                           .top = k_eave,
                           .face = k_rear_z,
                           .out = -1.0F,
                           .thickness = k_wall,
                           .relief = 0.08F,
                           .proud = 0.035F,
                           .bays = k_blind_rear});
    for (const float side : {-1.0F, 1.0F}) {
      const bool fallen = side > 0.0F && !intact();
      Dress::add_end_wall(m_desc,
                          m_dress,
                          {.face = side * k_half_x,
                           .out = side,
                           .rear = k_rear_z + k_wall,
                           .front = k_hall_front_z - k_wall,
                           .socle_top = k_socle,
                           .top = fallen ? k_eave * 0.40F : k_eave,
                           .thickness = k_wall,
                           .proud = 0.035F});
      if (!fallen) {
        Dress::add_window(m_desc,
                          m_dress,
                          {.at = k_hall.z,
                           .half = 0.24F,
                           .sill = 1.10F,
                           .top = 1.78F,
                           .face = side * k_half_x,
                           .out = side,
                           .axis = 0,
                           .frame = 0.075F,
                           .proud = 0.045F});
      }
    }
    Dress::add_room(m_desc,
                    {.x0 = -k_half_x + k_wall,
                     .x1 = m_right - 0.05F,
                     .foot = k_yard,
                     .top = 1.95F,
                     .front = k_hall_front_z - k_wall,
                     .depth = k_hall_front_z - k_rear_z - (2.0F * k_wall)});
  }

  void add_roof() {
    BuildingPartLabel const label(m_desc, "hall_roof");
    constexpr float k_overhang = 0.24F;
    constexpr float k_gable_side = 0.16F;
    const float front = k_hall_front_z + k_overhang;
    const float rear = k_rear_z - 0.09F;
    for (const float side : {-1.0F, 1.0F}) {
      Dress::add_cornice(m_desc,
                         m_dress,
                         {.x0 = -k_half_x,
                          .x1 = m_right,
                          .face = side > 0.0F ? k_hall_front_z : k_rear_z,
                          .out = side,
                          .foot = k_eave - 0.21F,
                          .height = 0.21F,
                          .flare = side > 0.0F ? 0.15F : 0.06F,
                          .depth = 0.08F,
                          .band = side > 0.0F ? 0.0F : 0.10F});
    }
    add_pantile_roof(m_desc,
                     PantileRoof{.x0 = -k_half_x - k_gable_side,
                                 .x1 = m_right + (intact() ? k_gable_side : 0.0F),
                                 .eave_y = k_eave,
                                 .front_z = front,
                                 .rear_z = rear,
                                 .rise = k_hall.rise,
                                 .tile = m_dress.tile,
                                 .tile_light = m_dress.tile_light,
                                 .tile_dark = m_dress.tile_dark,
                                 .cover_pitch = 0.34F,
                                 .scale = k_tile_scale});
    const auto gable = [&](float x0, float x1) {
      m_parts.gable(x0,
                    x1,
                    k_eave,
                    k_hall.rise,
                    rear,
                    front,
                    k_lot_wall_slot,
                    k_building_material_limewash);
    };
    gable(-k_half_x, -k_half_x + k_wall);
    if (intact()) {
      gable(k_half_x - k_wall, k_half_x);
      return;
    }
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    for (int i = 0; i < 4; ++i) {
      const float x = m_right + 0.35F + (0.62F * static_cast<float>(i));
      m_parts.box(x - 0.045F,
                  x + 0.045F,
                  k_eave - 0.12F,
                  k_eave - 0.02F,
                  k_rear_z + 0.05F,
                  k_hall_front_z - (1.3F * decay_hash(i + 19)),
                  m_dress.timber_dark * 0.6F);
    }
  }

  void add_forge(const QVector3D& forge) {
    BuildingPartLabel const label(m_desc, "forge");
    const bool lit = intact() || forge.x() < m_right;
    Armoury::add_forge(m_desc,
                       m_dress,
                       {.foot = forge + QVector3D(0.0F, k_yard, 0.0F),
                        .flue_top = k_flue_top,
                        .coals = lit,
                        .flame = lit});
  }

  // Where the smiths work: an anvil before either forge, the trough between them, and
  // behind the gate the stone they grind on and their charcoal.
  void add_yard_work() {
    BuildingPartLabel const label(m_desc, "yard_work");
    for (const QVector3D& anvil : k_anvils) {
      Armoury::add_anvil(m_desc, m_dress, anvil);
    }
    Basin::add_trough(m_desc,
                      k_quench,
                      {0.52F, 0.20F, 0.27F},
                      m_dress.stone,
                      k_building_state_mask_intact,
                      0.10F);
    add_grindstone();
    Dress::add_heap(
        m_desc, k_charcoal + QVector3D(0.04F, k_yard, 0.04F), 0.46F, 0.46F, k_coal);
  }

  void add_grindstone() {
    constexpr float k_axle = 0.56F;
    constexpr float k_radius = 0.34F;
    const QVector2D middle(k_grindstone.z(), k_axle);
    BuildingOutline wheel =
        Outline::arc(middle, {k_radius, k_radius}, 0.0F, 340.0F, 17);
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_desc.add_extrusion(wheel,
                           {0, k_grindstone.x() - 0.075F, k_grindstone.x() + 0.075F},
                           m_dress.stone);
    }
    BuildingPartMaterial const wood(m_desc, k_building_material_wood);
    const BuildingOutline trestle{{middle.x() - 0.34F, 0.0F},
                                  {middle.x() - 0.23F, 0.0F},
                                  {middle.x(), k_axle - 0.11F},
                                  {middle.x() + 0.23F, 0.0F},
                                  {middle.x() + 0.34F, 0.0F},
                                  {middle.x() + 0.065F, k_axle + 0.06F},
                                  {middle.x() - 0.065F, k_axle + 0.06F}};
    for (const float side : {-1.0F, 1.0F}) {
      const float x = k_grindstone.x() + (side * 0.15F);
      m_desc.add_extrusion(trestle, {0, x - 0.030F, x + 0.030F}, m_dress.timber_dark);
    }
  }

  // Finished shields stand in a row against the yard's wall.
  void add_shields() {
    BuildingPartLabel const label(m_desc, "shields");
    constexpr float k_height = 0.70F;
    for (int i = 0; i < 4; ++i) {
      if (intact() || i % 2 == 0) {
        Armoury::add_shield(m_desc,
                            m_dress,
                            {.at = {-k_yard_half_x + 0.20F,
                                    k_yard + (k_height * 0.5F),
                                    -0.12F + (0.46F * static_cast<float>(i))},
                             .height = k_height,
                             .facing = 90.0F});
      }
    }
  }

  LotParts m_parts;
  BuildingArchetypeDesc& m_desc;
  const Dress::Style& m_dress;
  BuildingState m_state;
  float m_right;
};

} // namespace

auto build_fabrica_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("roman_fabrica");
  FabricaBuilder(desc, state).build();
  return desc;
}

} // namespace Render::GL::Roman
