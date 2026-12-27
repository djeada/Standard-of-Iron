#include "render/entity/nations/roman/home_authoring.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <span>
#include <string>

#include "game/visuals/town_layout.h"
#include "render/entity/basin.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_outlines.h"
#include "render/entity/home_yard.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_lot.h"
#include "render/entity/nations/roman/building_architecture.h"
#include "render/entity/town_dress.h"
#include "render/entity/town_roof.h"

namespace Render::GL::Roman {
namespace {

using Game::Visuals::Town::roman_home_traits;
using Game::Visuals::Town::RomanHomeTraits;
using Roof = RomanHomeTraits::Roof;
namespace Lot = Game::Visuals::Town::RomanHomeLot;

constexpr float k_face = 0.96F;
constexpr float k_wall = 0.08F;
constexpr float k_footing = 1.18F;
constexpr float k_step = 0.08F;
constexpr float k_floor = Lot::k_floor;
constexpr float k_crown = 0.09F;
constexpr float k_band = 0.05F;
constexpr float k_door_frame = 0.055F;
constexpr std::array k_door{Outline::Opening{-0.25F, 0.25F, k_floor + 0.64F}};
// Half the length of a roof along its ridge.
constexpr float k_verge = 1.05F;
constexpr float k_flue_top = 1.74F;
// The walls right of here have come down when a house has burnt out.
constexpr float k_broken_off = 0.36F;

constexpr QVector3D k_charred{0.15F, 0.12F, 0.10F};

class HomeBuilder {
public:
  HomeBuilder(BuildingArchetypeDesc& desc, BuildingState state, int variant)
      : m_parts(desc)
      , m_desc(desc)
      , m_dress(Dress::roman_style())
      , m_state(state)
      , m_variant(variant)
      , m_lot(roman_home_traits(variant))
      , m_eave(m_lot.wall_height + Lot::k_eave_line) {}

  void build() {
    {
      BuildingPartLabel const label(m_desc, "footing");
      Dress::add_footing(
          m_desc,
          m_dress,
          {.half = k_footing, .walls = k_face, .step = k_step, .top = k_floor});
    }
    switch (m_state) {
    case BuildingState::Normal:
      add_walls();
      add_windows();
      add_roof();
      break;
    case BuildingState::Damaged:
      add_walls();
      add_windows();
      add_rafters();
      break;
    case BuildingState::Destroyed: {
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
                       .seed = 101 + m_variant});
      break;
    }
    }
    add_home_yard(m_desc, m_dress, k_footing, 3 + (m_variant * 17));
    add_ruin_dressing(m_desc,
                      RuinDressing{.extent = QVector3D(0.92F, 0.0F, 0.92F),
                                   .stone = m_dress.stone,
                                   .stone_dark = m_dress.stone_shade,
                                   .timber = m_dress.timber_dark,
                                   .ground_y = k_floor,
                                   .scale = 1.0F,
                                   .seed = 101});
  }

private:
  [[nodiscard]] auto intact() const -> bool { return m_state == BuildingState::Normal; }

  void add_walls() {
    BuildingPartLabel const label(m_desc, "walls");
    constexpr float k_fallen = k_floor + 0.30F;
    for (const float out : {1.0F, -1.0F}) {
      const bool front = out > 0.0F;
      const Dress::Wall wall{.x0 = -k_face,
                             .x1 = k_face,
                             .foot = k_floor,
                             .top = m_eave,
                             .face = out * k_face,
                             .out = out,
                             .thickness = k_wall,
                             .openings = std::span(k_door).first(front ? 1U : 0U),
                             .broken = intact()
                                           ? Outline::Break{}
                                           : Outline::Break{.from = k_broken_off,
                                                            .low = k_floor + 0.24F,
                                                            .high = k_floor + 0.62F,
                                                            .seed = m_variant * 29}};
      Dress::add_wall(m_desc, m_dress, wall);
      if (front) {
        Dress::add_surrounds(m_desc, m_dress, wall, k_door_frame);
      }
      const float side = out;
      const bool fallen = side > 0.0F && !intact();
      m_parts.slot(std::min(side * k_face, side * (k_face - k_wall)),
                   std::max(side * k_face, side * (k_face - k_wall)),
                   k_floor,
                   fallen ? k_fallen : m_eave,
                   -k_face + k_wall,
                   k_face - k_wall,
                   k_lot_wall_slot,
                   k_building_material_limewash);
    }
    const float corners = m_eave - k_crown - k_band;
    Dress::add_corners(m_desc,
                       m_dress,
                       {.half_x = k_face,
                        .half_z = k_face,
                        .foot = k_floor,
                        .left_top = corners,
                        .right_top = intact() ? corners : k_fallen});
    add_way_in();
  }

  // A house stands open in the daytime, with a curtain across its door. It moves in the
  // wind and is drawn with the people who live here; its rod is not.
  void add_way_in() {
    BuildingPartLabel const label(m_desc, "front_door");
    const Outline::Opening& way = k_door[0];
    Dress::add_room(m_desc,
                    {.x0 = way.from - 0.05F,
                     .x1 = way.to + 0.05F,
                     .foot = k_floor,
                     .top = way.top + 0.04F,
                     .front = k_face - k_wall,
                     .depth = 0.42F});
    constexpr float k_rod = 0.705F;
    const float middle = k_face - (k_wall * 0.5F);
    {
      BuildingPartMaterial const wood(m_desc, k_building_material_wood);
      m_desc.add_axial_mesh(Basin::strand,
                            {way.from, k_rod, middle},
                            {way.to, k_rod, middle},
                            0.010F,
                            m_dress.timber_dark);
    }
    Dress::add_door_head(
        m_desc,
        m_dress,
        {.opening = way, .face = k_face, .width = k_door_frame, .cornice = 0.045F});
  }

  void add_windows() {
    BuildingPartLabel const label(m_desc, "windows");
    const auto stands = [&](float x) {
      return intact() || x < k_broken_off;
    };
    for (const float x : {-0.70F, 0.70F}) {
      if (stands(x)) {
        Dress::add_window(
            m_desc,
            m_dress,
            {.at = x,
             .half = 0.10F,
             .sill = k_floor + 0.31F,
             .top = k_floor + 0.64F,
             .face = k_face,
             .frame = 0.036F,
             .shut = decay_hash((m_variant * 11) + (x > 0.0F ? 1 : 2)) < 0.3F});
      }
    }
    for (const float x : {-0.50F, 0.50F}) {
      if (stands(x)) {
        Dress::add_window(m_desc,
                          m_dress,
                          {.at = x,
                           .half = 0.11F,
                           .sill = 0.48F,
                           .top = 0.82F,
                           .face = -k_face,
                           .out = -1.0F});
      }
    }
    for (const float side : {-1.0F, 1.0F}) {
      if (!stands(side)) {
        continue;
      }
      // The house has shutters to these, which its people open and close.
      for (const float z : {-0.32F, 0.32F}) {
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
      if (m_lot.upper_windows) {
        Dress::add_window(m_desc,
                          m_dress,
                          {.half = 0.075F,
                           .sill = 0.92F,
                           .top = 1.11F,
                           .face = side * k_face,
                           .out = side,
                           .axis = 0,
                           .frame = 0.030F,
                           .proud = 0.018F});
      }
    }
  }

  void add_roof() {
    {
      BuildingPartLabel const label(m_desc, "eaves");
      Dress::add_band(m_desc,
                      {.foot = {0.0F, m_eave - k_crown - k_band, 0.0F},
                       .half_x = k_face,
                       .half_z = k_face,
                       .height = k_band});
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      Dress::add_crown(m_desc,
                       m_dress.head,
                       {.foot = {0.0F, m_eave - k_crown, 0.0F},
                        .half_x = k_face,
                        .half_z = k_face,
                        .height = k_crown,
                        .flare = 0.052F,
                        .depth = k_wall},
                       m_dress.trim);
    }
    if (m_lot.porch_roof) {
      add_porch();
    }
    if (m_lot.roof == Roof::Compluvium) {
      add_court();
    } else {
      add_gabled_roof();
    }
    BuildingPartLabel const label(m_desc, "flue");
    Dress::add_flue(
        m_desc,
        m_dress,
        {.foot = {0.0F, m_eave, -Lot::k_wing}, .half = 0.062F, .top = k_flue_top});
  }

  void add_gabled_roof() {
    BuildingPartLabel const label(m_desc, "gable_roof");
    const bool along_z = m_lot.roof == Roof::GableZ;
    add_tiled_roof(m_desc,
                   {0.0F, m_eave, 0.0F},
                   k_verge,
                   Lot::k_eaves,
                   m_lot.pitch,
                   along_z,
                   BuildingStateMask::All);
    {
      BuildingPartMaterial const plaster(m_desc, k_building_material_limewash);
      const float rise = m_lot.pitch * 0.5F;
      constexpr float k_thick = k_wall * 0.5F;
      BuildingTaper taper;
      (along_z ? taper.top_x : taper.top_z) = 0.0F;
      for (const float end : {-1.0F, 1.0F}) {
        const float at = end * (k_face - k_thick);
        m_desc.add_palette_tapered_box(along_z ? QVector3D(0.0F, m_eave + rise, at)
                                               : QVector3D(at, m_eave + rise, 0.0F),
                                       along_z ? QVector3D(Lot::k_eaves, rise, k_thick)
                                               : QVector3D(k_thick, rise, Lot::k_eaves),
                                       taper,
                                       k_lot_wall_slot);
      }
    }
    // Under the roof lies the grain, which has to stay dry and cool.
    const float sill = m_eave + (m_lot.pitch * 0.20F);
    for (const float end : {-1.0F, 1.0F}) {
      Dress::add_window(m_desc,
                        m_dress,
                        {.half = 0.065F,
                         .sill = sill,
                         .top = sill + (m_lot.pitch * 0.46F),
                         .face = end * k_face,
                         .out = end,
                         .axis = along_z ? 2 : 0,
                         .frame = 0.028F,
                         .proud = 0.018F});
    }
  }

  // Three wings round a court that is open to the sky, and slats over the front of it.
  void add_court() {
    BuildingPartLabel const label(m_desc, "courtyard");
    const auto wing = [&](float x, float z, float half_length, bool ridge_along_z) {
      add_tiled_roof(m_desc,
                     {x, m_eave, z},
                     half_length,
                     Lot::k_wing_half_run,
                     m_lot.pitch,
                     ridge_along_z,
                     BuildingStateMask::All);
    };
    constexpr float k_court = Lot::k_court_half_x;
    for (const float side : {-1.0F, 1.0F}) {
      const float x = side * Lot::k_wing;
      wing(x, 0.0F, Lot::k_wing_half_length, true);
      BuildingPartMaterial const plaster(m_desc, k_building_material_limewash);
      for (const float end : {-1.0F, 1.0F}) {
        m_desc.add_palette_tapered_box(
            {x, m_eave + (m_lot.pitch * 0.5F), end * (k_face - (k_wall * 0.5F))},
            {Lot::k_wing_half_run, m_lot.pitch * 0.5F, k_wall * 0.5F},
            BuildingTaper{.top_x = 0.0F},
            k_lot_wall_slot);
      }
      const float inner = side * (k_court - 0.01F);
      const float outer = side * (k_court + 0.05F);
      m_parts.slot(std::min(inner, outer),
                   std::max(inner, outer),
                   k_floor,
                   m_eave,
                   -k_face + k_wall,
                   k_face - k_wall,
                   k_lot_wall_slot,
                   k_building_material_limewash);
    }
    wing(0.0F, -Lot::k_wing, k_court - 0.01F, false);
    m_parts.slot(-k_court,
                 k_court,
                 k_floor,
                 m_eave,
                 -Lot::k_wing + Lot::k_wing_half_run - 0.05F,
                 -Lot::k_wing + Lot::k_wing_half_run + 0.01F,
                 k_lot_wall_slot,
                 k_building_material_limewash);
    // The rain runs into the basin in the middle.
    Basin::add_trough(
        m_desc, {0.0F, k_floor, 0.0F}, {0.23F, 0.050F, 0.23F}, m_dress.trim);

    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    constexpr int k_slats = 7;
    const float top = m_eave + Lot::k_slats_top;
    for (const float side : {-1.0F, 1.0F}) {
      m_parts.box((side * 0.39F) - 0.025F,
                  (side * 0.39F) + 0.025F,
                  m_eave,
                  top - 0.036F,
                  Lot::k_slats_from - 0.05F,
                  k_face,
                  m_dress.timber_dark);
    }
    for (int slat = 0; slat < k_slats; ++slat) {
      m_desc.add_box(
          {0.0F, top - 0.018F, Lot::k_slats_from + (0.090F * static_cast<float>(slat))},
          {0.43F, 0.018F, 0.024F},
          weathered(m_dress.timber, slat + 11, 0.06F));
    }
  }

  // Tiles over the door, on two columns that stand on the step of the house.
  void add_porch() {
    BuildingPartLabel const label(m_desc, "porch");
    constexpr float k_x = 0.62F;
    constexpr float k_z = 1.10F;
    constexpr float k_beam_foot = 0.945F;
    constexpr float k_eave = 1.005F;
    constexpr float k_rise = 0.105F;
    constexpr float k_end = k_x + 0.09F;
    for (const float side : {-1.0F, 1.0F}) {
      Dress::add_support(m_desc,
                         m_dress,
                         {.foot = {side * k_x, k_step, k_z},
                          .height = k_beam_foot - k_step,
                          .radius = 0.040F});
    }
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_parts.box(
          -k_end, k_end, k_beam_foot, k_eave, k_z - 0.035F, k_z + 0.035F, m_dress.trim);
    }
    {
      BuildingPartMaterial const plaster(m_desc, k_building_material_limewash);
      const BuildingOutline end{{k_face - 0.01F, k_beam_foot},
                                {k_z - 0.03F, k_beam_foot},
                                {k_z + 0.05F, k_eave + 0.01F},
                                {k_face - 0.01F, k_eave + k_rise}};
      for (const float side : {-1.0F, 1.0F}) {
        m_desc.add_palette_extrusion(
            end,
            {0, (side * (k_end - 0.03F)) - 0.02F, (side * (k_end - 0.03F)) + 0.02F},
            k_lot_wall_slot);
      }
    }
    add_pantile_roof(m_desc,
                     PantileRoof{.x0 = -k_end - 0.03F,
                                 .x1 = k_end + 0.03F,
                                 .eave_y = k_eave,
                                 .front_z = k_z + 0.075F,
                                 .rear_z = k_face,
                                 .rise = k_rise,
                                 .tile = m_dress.tile,
                                 .tile_light = m_dress.tile_light,
                                 .tile_dark = m_dress.tile_dark,
                                 .cover_pitch = 0.16F,
                                 .scale = 0.8F,
                                 .lean_to = true});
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
                  m_eave - 0.11F,
                  m_eave - 0.05F,
                  -k_face + 0.02F,
                  k_face - 0.02F - burnt,
                  k_charred);
    }
    constexpr float k_inside = k_face - k_wall;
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
  float m_eave;
};

} // namespace

auto build_home_desc(BuildingState state, int variant) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(
      variant == 0 ? "roman_home" : "roman_home_variant_" + std::to_string(variant));
  HomeBuilder(desc, state, variant).build();
  return desc;
}

} // namespace Render::GL::Roman
