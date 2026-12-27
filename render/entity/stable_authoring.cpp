#include "render/entity/stable_authoring.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string>

#include "game/visuals/town_layout.h"
#include "render/entity/basin.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_outlines.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_lot.h"
#include "render/entity/town_dress.h"
#include "render/entity/town_roof.h"

namespace Render::GL {
namespace {

namespace Lot = Game::Visuals::Town::StableLot;

constexpr float k_half = Lot::k_stalls.half_x;
constexpr float k_rear = Lot::k_stalls.z - Lot::k_stalls.half_z;
constexpr float k_front = Lot::k_stalls.z + Lot::k_stalls.half_z;
constexpr float k_top = Lot::k_stalls.top;
constexpr float k_yard = Lot::k_yard;
constexpr float k_wall = 0.10F;
constexpr float k_roof_front = k_front + 0.13F;
constexpr float k_roof_rear = k_rear - 0.03F;
constexpr float k_socle = 0.15F;
// A crown that goes all round needs room for its overhang on the lot.
constexpr float k_set_in = 0.055F;
constexpr float k_door_top = 0.74F;
// So much of the roof is left when half of it has fallen.
constexpr float k_broken_off = 0.36F;

// The ways into the stalls, wide enough for a horse with its groom beside it.
constexpr std::array k_doors{Outline::Opening{-1.12F, -0.52F, k_door_top},
                             Outline::Opening{-0.30F, 0.30F, k_door_top},
                             Outline::Opening{0.52F, 1.12F, k_door_top}};
// Shallow bays that keep a long wall from looking like the side of a box.
constexpr std::array k_blind_rear{Outline::Opening{-1.18F, -0.50F, k_door_top},
                                  Outline::Opening{-0.34F, 0.34F, k_door_top},
                                  Outline::Opening{0.50F, 1.18F, k_door_top}};

constexpr QVector3D k_straw{0.80F, 0.68F, 0.40F};
constexpr QVector3D k_charred{0.15F, 0.12F, 0.10F};

class StableBuilder {
public:
  StableBuilder(BuildingArchetypeDesc& desc,
                const StableLook& look,
                BuildingState state)
      : m_parts(desc)
      , m_desc(desc)
      , m_dress(look.dress)
      , m_state(state)
      , m_half(m_dress.punic() ? k_half - k_set_in : k_half)
      , m_rear(m_dress.punic() ? k_rear + (k_set_in * 0.5F) : k_rear)
      , m_right(state == BuildingState::Normal ? m_half : k_broken_off) {}

  void build() {
    add_yard();
    add_trough();
    if (m_state == BuildingState::Destroyed) {
      add_stumps();
    } else {
      add_walls();
      add_stalls();
      if (!m_dress.punic()) {
        add_tiled_roof();
      } else {
        add_vaulted_roof();
      }
      add_hay();
    }
    add_ruin_dressing(m_desc,
                      RuinDressing{.center = QVector3D(0.0F, 0.0F, -0.7F),
                                   .extent = QVector3D(1.15F, 0.0F, 0.6F),
                                   .stone = m_dress.stone,
                                   .stone_dark = m_dress.socle,
                                   .timber = m_dress.timber_dark,
                                   .ground_y = k_yard,
                                   .apron_y = k_yard + 0.01F,
                                   .scale = 1.0F,
                                   .seed = 877});
  }

private:
  [[nodiscard]] auto intact() const -> bool { return m_state == BuildingState::Normal; }

  // A paved court inside a low kerb, open towards the street.
  void add_yard() {
    BuildingPartLabel const label(m_desc, "yard");
    BuildingPartMaterial const stone(m_desc, k_building_material_stone);
    constexpr float k_pad = MarketLot::k_half - 0.03F;
    constexpr float k_kerb = 0.075F;
    m_parts.box(
        -k_pad, k_pad, 0.0F, k_yard, k_rear + 0.02F, k_pad - k_kerb, m_dress.paving);
    constexpr float k_rise = k_yard + 0.030F;
    const auto kerb = [](float inner, float outer) {
      const float out = outer > inner ? 1.0F : -1.0F;
      BuildingOutline section{{inner, k_rise}, {inner, 0.0F}, {outer, 0.0F}};
      const BuildingOutline edge =
          Outline::arc({outer - (out * 0.025F), k_rise - 0.025F},
                       {out * 0.025F, 0.025F},
                       0.0F,
                       90.0F,
                       4);
      section.insert(section.end(), edge.begin(), edge.end());
      return section;
    };
    for (const float side : {-1.0F, 1.0F}) {
      m_desc.add_extrusion(kerb(side * (k_pad - k_kerb), side * k_pad),
                           {2, k_front, k_pad - k_kerb},
                           m_dress.trim);
      // The kerb ends either side of the way out.
      m_desc.add_extrusion(
          kerb(k_pad - k_kerb, k_pad), {0, side * 0.62F, side * k_pad}, m_dress.trim);
    }
    m_parts.box(-0.62F, 0.62F, 0.0F, k_yard, k_pad - k_kerb, k_pad, m_dress.paving);
  }

  void add_walls() {
    BuildingPartLabel const label(m_desc, "stalls");
    const std::size_t standing = intact() ? k_doors.size() : k_doors.size() - 1;
    const std::span<const Outline::Opening> doors(k_doors.data(), standing);
    const Dress::Wall front{.x0 = -m_half,
                            .x1 = m_right,
                            .top = k_top,
                            .face = k_front,
                            .thickness = k_wall,
                            .openings = doors};
    Dress::add_wall(m_desc, m_dress, front);
    Dress::add_surrounds(m_desc, m_dress, front, 0.055F);
    Dress::add_socle(m_desc, m_dress, front, k_socle, 0.022F);

    Dress::add_blind_wall(m_desc,
                          m_dress,
                          {.x0 = -m_half,
                           .x1 = m_half,
                           .socle_top = k_socle,
                           .top = k_top,
                           .face = m_rear,
                           .out = -1.0F,
                           .thickness = k_wall,
                           .bays = k_blind_rear});
    for (const float side : {-1.0F, 1.0F}) {
      const bool fallen = side > 0.0F && !intact();
      Dress::add_end_wall(m_desc,
                          m_dress,
                          {.face = side * m_half,
                           .out = side,
                           .rear = m_rear + k_wall,
                           .front = k_front - k_wall,
                           .socle_top = k_socle,
                           .top = fallen ? k_top * 0.45F : k_top,
                           .thickness = k_wall});
    }
  }

  // Behind every way in lies a stall with hay at its back; a half door shuts two of
  // them.
  void add_stalls() {
    BuildingPartLabel const label(m_desc, "stall");
    for (std::size_t i = 0; i < k_doors.size(); ++i) {
      if (!intact() && i + 1 == k_doors.size()) {
        continue;
      }
      const Outline::Opening& door = k_doors[i];
      constexpr float k_depth = 0.72F;
      const float inside = k_front - k_wall;
      Dress::add_room(m_desc,
                      {.x0 = door.from - 0.08F,
                       .x1 = door.to + 0.08F,
                       .foot = k_yard,
                       .top = k_door_top + 0.05F,
                       .front = inside,
                       .depth = k_depth});
      {
        BuildingPartMaterial const straw(m_desc, k_building_material_plant);
        m_desc.add_extrusion(
            Outline::heap({(door.from + door.to) * 0.5F, k_yard}, 0.33F, 0.30F),
            {2, inside - k_depth + 0.02F, inside - k_depth + 0.24F},
            k_straw * 0.62F);
      }
      // Some of it is trodden out over the threshold.
      Dress::add_straw(m_desc,
                       {(door.from + door.to) * 0.5F, k_yard, k_front + 0.02F},
                       {0.27F, 0.19F},
                       k_straw * 0.88F,
                       static_cast<int>(i));
      if (i != 1) {
        const Outline::Opening leaf{door.from - 0.02F, door.to + 0.02F, 0.37F};
        Dress::add_plank_door(m_desc,
                              leaf,
                              k_yard,
                              inside + 0.035F,
                              1.0F,
                              m_dress.timber,
                              static_cast<int>(i) * 9);
      }
    }
  }

  void add_fallen_rafters() {
    if (intact()) {
      return;
    }
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    for (int i = 0; i < 3; ++i) {
      const float x = m_right + 0.20F + (0.27F * static_cast<float>(i));
      m_parts.box(x - 0.024F,
                  x + 0.024F,
                  k_top - 0.03F,
                  k_top + 0.02F,
                  m_rear + 0.02F,
                  k_front - (0.55F * decay_hash(i + 19)),
                  k_charred);
    }
  }

  void add_tiled_roof() {
    BuildingPartLabel const label(m_desc, "stable_roof");
    for (const float side : {-1.0F, 1.0F}) {
      Dress::add_cornice(m_desc,
                         m_dress,
                         {.x0 = -m_half,
                          .x1 = m_right,
                          .face = side > 0.0F ? k_front : m_rear,
                          .out = side,
                          .foot = k_top - 0.10F,
                          .height = 0.10F,
                          .flare = side > 0.0F ? 0.075F : 0.035F});
    }
    add_pantile_roof(m_desc,
                     PantileRoof{.x0 = -m_half,
                                 .x1 = m_right,
                                 .eave_y = k_top,
                                 .front_z = k_roof_front,
                                 .rear_z = k_roof_rear,
                                 .rise = Lot::k_stalls.rise,
                                 .tile = m_dress.tile,
                                 .tile_light = m_dress.tile_light,
                                 .tile_dark = m_dress.tile_dark,
                                 .cover_pitch = 0.20F});
    const auto gable = [&](float x0, float x1) {
      m_parts.gable(x0,
                    x1,
                    k_top,
                    Lot::k_stalls.rise,
                    k_roof_rear,
                    k_roof_front,
                    k_lot_wall_slot,
                    k_building_material_limewash);
    };
    gable(-m_half, -m_half + k_wall);
    if (intact()) {
      gable(m_half - k_wall, m_half);
    }
    add_fallen_rafters();
  }

  // A terrace with a low vault over each stall.
  void add_vaulted_roof() {
    BuildingPartLabel const label(m_desc, "stable_roof");
    Dress::add_terrace(
        m_desc,
        m_dress,
        {.x0 = -m_half,
         .x1 = m_right,
         .rear = m_rear,
         .front = k_front,
         .deck = k_top - 0.055F,
         .top = k_top + 0.10F,
         .vaults = intact() ? 3 : 2,
         .ends = intact() ? Dress::TerraceEnds::Crowned : Dress::TerraceEnds::Open});
    if (intact()) {
      // A canopy of cloth keeps the noon off two of the stalls.
      const Dress::Awning awning{.x0 = -1.22F,
                                 .x1 = 0.40F,
                                 .back = {k_front, k_door_top + 0.055F},
                                 .front = {k_front + 0.46F, k_door_top - 0.10F},
                                 .sag = 0.085F,
                                 .fall = 0.065F,
                                 .ties = 3,
                                 .seed = 5};
      Dress::add_awning(m_desc, awning);
      Dress::add_awning_poles(m_desc, m_dress, awning, k_yard);
    }
    add_fallen_rafters();
  }

  void add_stumps() {
    BuildingPartLabel const label(m_desc, "stalls");
    Dress::add_ruin(m_desc,
                    m_dress,
                    {.x0 = -m_half,
                     .x1 = m_half,
                     .rear = m_rear,
                     .front = k_front,
                     .way_from = k_doors[0].from,
                     .way_to = k_doors[1].to,
                     .low = k_yard + 0.16F,
                     .high = k_yard + 0.48F,
                     .socle = k_socle,
                     .thickness = k_wall,
                     .seed = 30});
  }

  void add_hay() {
    BuildingPartLabel const label(m_desc, "hay");
    constexpr auto k_hay = Lot::k_hay;
    Dress::add_heap(
        m_desc, {k_hay.x, k_yard, k_hay.z}, k_hay.half_x, k_hay.top - k_yard, k_straw);
  }

  // Water runs into it from a pillar with the town's own crown.
  void add_trough() {
    BuildingPartLabel const label(m_desc, "trough");
    constexpr auto k_trough = Lot::k_trough;
    constexpr float z0 = k_trough.z - k_trough.half_z;
    Basin::add_trough(m_desc,
                      {k_trough.x, 0, k_trough.z},
                      {k_trough.half_x, k_trough.top * .5F, k_trough.half_z},
                      m_dress.trim,
                      BuildingStateMask::All,
                      .035F);
    if (m_state == BuildingState::Destroyed) {
      return;
    }
    constexpr float k_pillar = 0.085F;
    Dress::add_pillar(m_desc,
                      m_dress,
                      {.foot = {k_trough.x, 0.0F, z0 - k_pillar},
                       .half = k_pillar,
                       .top = 0.42F,
                       .crown = 0.075F,
                       .flare = 0.030F});
    if (!intact()) {
      return;
    }
    Basin::add_fall(m_desc,
                    {k_trough.x, 0.315F, z0 - .010F},
                    {k_trough.x, Basin::waterline(k_trough.top), z0 + .125F},
                    .013F,
                    m_dress.trim * .62F);
  }

  LotParts m_parts;
  BuildingArchetypeDesc& m_desc;
  const Dress::Style& m_dress;
  BuildingState m_state;
  float m_half;
  float m_rear;
  float m_right;
};

} // namespace

auto roman_stable_look() -> const StableLook& {
  static const StableLook k_look{
      .name_prefix = "roman_stable_variant_",
      .dress = Dress::roman_style(),
  };
  return k_look;
}

auto carthage_stable_look() -> const StableLook& {
  static const StableLook k_look{
      .name_prefix = "carthage_stable_variant_",
      .dress = Dress::carthage_style(),
  };
  return k_look;
}

auto build_stable_desc(const StableLook& look,
                       BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(look.name_prefix) + "0");
  StableBuilder(desc, look, state).build();
  return desc;
}

} // namespace Render::GL
