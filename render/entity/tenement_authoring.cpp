#include "render/entity/tenement_authoring.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "render/entity/building_decay.h"
#include "render/entity/building_outlines.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_lot.h"
#include "render/entity/tenement_layout.h"
#include "render/entity/town_roof.h"

namespace Render::GL {
namespace {

namespace Lot = TenementLot;
namespace Town = Game::Visuals::Town;

using Lot::k_front;
using Lot::k_half_width;
using Lot::k_mid_z;
using Lot::k_rear;
using Lot::k_wall;

constexpr float k_pavement = Lot::k_pavement_top;
constexpr float k_socle_top = k_pavement + 0.16F;
constexpr float k_door_frame = 0.050F;
constexpr float k_eaves = 0.07F;
// From the floor of a storey to the sills of its windows. They sit higher at the
// street.
constexpr float k_sill = 0.22F;
constexpr float k_street_sill = 0.42F;
constexpr float k_window_half = 0.115F;
constexpr float k_window_height = 0.32F;
// Half of the top storey is gone when it has been damaged.
constexpr float k_break_x = -0.22F;

constexpr QVector3D k_charred{0.15F, 0.12F, 0.10F};
constexpr QVector3D k_unlit{0.105F, 0.090F, 0.080F};

using Openings = std::vector<Outline::Opening>;

auto floor_of(int storey) -> float {
  return Town::tenement_floor(storey);
}

class TenementBuilder {
public:
  TenementBuilder(BuildingArchetypeDesc& desc,
                  const TenementLook& look,
                  BuildingState state,
                  int variant)
      : m_parts(desc)
      , m_desc(desc)
      , m_look(look)
      , m_dress(look.dress)
      , m_state(state)
      , m_variant(variant)
      , m_traits(tenement_traits(variant))
      , m_top(tenement_wall_top(m_traits)) {}

  void build() {
    add_pavement();
    if (m_state == BuildingState::Destroyed) {
      add_stumps();
    } else {
      add_walls();
      add_street_storey();
      add_windows();
      if (m_traits.balcony_storey > 0 && intact()) {
        m_dress.punic() ? add_bay() : add_balcony();
      }
      if (has_terrace()) {
        add_terrace();
      } else {
        add_tiled_roof();
      }
      add_broken_storey();
    }
    add_ruin_dressing(m_desc,
                      RuinDressing{.center = QVector3D(0.0F, 0.0F, k_mid_z),
                                   .extent = QVector3D(1.02F, 0.0F, 1.02F),
                                   .stone = m_dress.stone_shade,
                                   .stone_dark = m_dress.socle,
                                   .timber = m_dress.timber_dark,
                                   .ground_y = k_pavement + 0.14F,
                                   .apron_y = 0.02F,
                                   .scale = 1.15F,
                                   .seed = 307 + (m_variant * 11)});
  }

private:
  [[nodiscard]] auto intact() const -> bool { return m_state == BuildingState::Normal; }
  [[nodiscard]] auto roll(int salt) const -> float {
    return decay_hash((m_variant * 977) + (salt * 131) + 19);
  }
  [[nodiscard]] auto top_storey() const -> int { return m_traits.storeys - 1; }
  [[nodiscard]] auto has_terrace() const -> bool {
    return m_dress.punic() || m_traits.roof == TenementRoof::Terrace;
  }
  // How far the roof still reaches.
  [[nodiscard]] auto right() const -> float {
    return intact() ? k_half_width : k_break_x;
  }

  // The ways in from the street, from left to right. A shop comes before its house
  // door.
  [[nodiscard]] auto street_openings() const -> Openings {
    switch (m_traits.ground) {
    case TenementGround::Door:
      return {{-0.24F, 0.24F, k_pavement + 0.76F}};
    case TenementGround::Passage:
      return {{-0.32F, 0.32F, k_pavement + 0.76F}};
    case TenementGround::Shop:
    default:
      break;
    }
    const Outline::Opening door{0.52F, 0.94F, k_pavement + 0.76F};
    if (m_dress.punic()) {
      return {{-0.96F, 0.10F, k_pavement + 0.74F}, door};
    }
    // A Roman shop front is an arcade.
    return {{-0.98F, -0.42F, k_pavement + 0.76F},
            {-0.28F, 0.28F, k_pavement + 0.76F},
            door};
  }

  [[nodiscard]] auto court_openings() const -> Openings {
    if (m_traits.ground == TenementGround::Passage) {
      return street_openings();
    }
    return {{-0.76F, -0.36F, 0.78F}};
  }

  // The lights on a Punic facade stack directly above one another.
  [[nodiscard]] auto street_windows(int storey) const -> std::vector<float> {
    if (storey == m_traits.balcony_storey) {
      return {-0.76F, 0.76F};
    }
    return m_variant % 2 == 0 ? std::vector{-0.76F, 0.0F, 0.76F}
                              : std::vector{-0.76F, -0.34F, 0.34F, 0.76F};
  }

  void add_pavement() {
    BuildingPartLabel const label(m_desc, "pavement");
    constexpr float k_kerb = 0.07F;
    Dress::add_paving(m_desc,
                      m_dress,
                      {.x0 = -k_half_width,
                       .x1 = k_half_width,
                       .z0 = k_front - 0.02F,
                       .z1 = Lot::k_pavement_reach - k_kerb,
                       .top = k_pavement,
                       .across = 5,
                       .deep = 1,
                       .seed = m_variant * 5});
    BuildingPartMaterial const stone(m_desc, k_building_material_stone);
    m_parts.box(-k_half_width,
                k_half_width,
                0.0F,
                k_pavement + 0.008F,
                Lot::k_pavement_reach - k_kerb,
                Lot::k_pavement_reach,
                m_dress.stone_shade);
  }

  // Four walls in one piece each, from the ground to the roof.
  void add_walls() {
    BuildingPartLabel const label(m_desc, "walls");
    const Openings street = street_openings();
    const Openings court = court_openings();
    for (const float out : {1.0F, -1.0F}) {
      const bool front = out > 0.0F;
      const Dress::Wall wall{.x0 = -k_half_width,
                             .x1 = k_half_width,
                             .foot = front ? k_pavement : 0.0F,
                             .top = m_top,
                             .face = front ? k_front : k_rear,
                             .out = out,
                             .thickness = k_wall,
                             .openings = front ? street : court,
                             .broken = broken_top()};
      Dress::add_wall(m_desc, m_dress, wall);
      Dress::add_surrounds(m_desc, m_dress, wall, k_door_frame);
      Dress::add_socle(m_desc, m_dress, wall, k_socle_top - wall.foot, 0.018F);
      // A moulding divides the shops from the lodgings.
      Dress::add_cornice(m_desc,
                         m_dress,
                         {.x0 = -k_half_width,
                          .x1 = k_half_width,
                          .face = wall.face,
                          .out = out,
                          .foot = floor_of(1) - 0.045F,
                          .height = 0.045F,
                          .flare = 0.022F,
                          .band = 0.0F});
    }
    for (const float side : {-1.0F, 1.0F}) {
      const bool fallen = side > 0.0F && !intact();
      Dress::add_end_wall(m_desc,
                          m_dress,
                          {.face = side * k_half_width,
                           .out = side,
                           .rear = k_rear + k_wall,
                           .front = k_front - k_wall,
                           .socle_top = k_socle_top,
                           .top = fallen ? floor_of(top_storey()) + 0.24F : m_top,
                           .thickness = k_wall});
    }
  }

  [[nodiscard]] auto broken_top() const -> Outline::Break {
    if (intact()) {
      return {};
    }
    const float floor = floor_of(top_storey());
    return {.from = k_break_x,
            .low = floor + 0.16F,
            .high = floor + 0.52F,
            .seed = m_variant * 23};
  }

  void add_street_storey() {
    BuildingPartLabel const label(m_desc, "street_front");
    const Openings openings = street_openings();
    if (m_traits.ground == TenementGround::Passage) {
      const Outline::Opening& way = openings.front();
      Dress::add_room(m_desc,
                      {.x0 = way.from - 0.02F,
                       .x1 = way.to + 0.02F,
                       .foot = 0.0F,
                       .top = way.top + 0.05F,
                       .front = k_front - k_wall,
                       .depth = k_front - k_rear - (2.0F * k_wall),
                       .through = true});
      add_door_head(way);
      return;
    }
    const Outline::Opening& door = openings.back();
    add_door(door, k_front, 1.0F, k_pavement, 5);
    add_door_head(door);
    m_parts.box(door.from - k_door_frame,
                door.to + k_door_frame,
                k_pavement,
                k_pavement + 0.030F,
                k_front - 0.02F,
                k_front + 0.10F,
                m_dress.trim);
    if (openings.size() > 1) {
      add_shop(openings);
    }
    {
      BuildingPartLabel const court(m_desc, "court_side");
      add_door(court_openings().front(), k_rear, -1.0F, 0.0F, 11);
    }
  }

  void
  add_door(const Outline::Opening& door, float face, float out, float foot, int seed) {
    Dress::add_plank_door(m_desc,
                          {door.from - 0.02F, door.to + 0.02F, door.top + 0.02F},
                          foot,
                          face - (out * (k_wall + 0.004F)),
                          out,
                          m_dress.timber,
                          (m_variant * 40) + seed);
  }

  void add_door_head(const Outline::Opening& door) {
    Dress::add_door_head(
        m_desc, m_dress, {.opening = door, .face = k_front, .width = k_door_frame});
  }

  // One room behind the shop front, its counter and what it sells.
  void add_shop(const Openings& openings) {
    BuildingPartLabel const label(m_desc, "shop");
    const float from = openings.front().from;
    const float to = openings[openings.size() - 2].to;
    const float inside = k_front - k_wall;
    Dress::add_room(m_desc,
                    {.x0 = from - 0.06F,
                     .x1 = to + 0.06F,
                     .foot = k_pavement,
                     .top = openings.front().top + 0.05F,
                     .front = inside,
                     .depth = 0.62F});
    {
      BuildingPartMaterial const plaster(m_desc, k_building_material_limewash);
      const Outline::Opening counter{from + 0.05F, from + 0.50F, k_pavement + 0.29F};
      m_desc.add_palette_extrusion(
          Outline::leaf(counter, k_pavement, Outline::Head::Battered),
          {2, inside - 0.26F, inside - 0.06F},
          k_lot_accent_slot);
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_parts.box(counter.from - 0.015F,
                  counter.to + 0.015F,
                  counter.top,
                  counter.top + 0.030F,
                  inside - 0.285F,
                  inside - 0.035F,
                  m_dress.trim);
    }
    add_shop_wares(m_desc,
                   {to - 0.24F, k_pavement + 0.008F, inside - 0.22F},
                   m_look.goods,
                   m_variant);
    if (!intact()) {
      return;
    }
    const Town::Canopy cover = Town::shop_awning(m_variant, m_dress.punic());
    const float edge = k_front + cover.reach;
    Dress::add_awning(m_desc,
                      {.x0 = cover.x0,
                       .x1 = cover.x1,
                       .back = {k_front + 0.010F, cover.wall_y},
                       .front = {edge, cover.edge_y},
                       .sag = 0.060F,
                       .fall = 0.055F,
                       .ties = 3,
                       .seed = m_variant});
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    constexpr float k_stay = 0.024F;
    // Nobody walks into a stay with their head.
    constexpr float k_over_heads = 0.64F;
    const float low = std::max(cover.edge_y - 0.20F, k_over_heads);
    const float high = cover.edge_y - 0.012F;
    for (const float x : {cover.x0 + 0.03F, cover.x1 - 0.03F}) {
      m_desc.add_extrusion({{k_front, low},
                            {edge - 0.02F, high - k_stay},
                            {edge - 0.02F, high},
                            {k_front, low + k_stay}},
                           {0, x - (k_stay * 0.5F), x + (k_stay * 0.5F)},
                           m_dress.timber_dark);
    }
  }

  void add_window(float at, float sill, float face, float out, int axis, int salt) {
    const bool party_wall = axis == 0;
    Dress::add_window(m_desc,
                      m_dress,
                      {.at = at,
                       .half = k_window_half,
                       .sill = sill,
                       .top = sill + k_window_height,
                       .face = face,
                       .out = out,
                       .axis = axis,
                       .frame = 0.038F,
                       // It has to stay on this side of the neighbour's wall.
                       .proud = party_wall ? 0.012F : 0.026F,
                       .shut = roll(salt) < 0.30F});
  }

  // A recessed loggia. A single cut of brickwork leaves three arches standing
  // over the dark of the gallery, with a white impost at each springing.
  void add_loggia(float floor, bool balcony) {
    BuildingPartLabel const label(m_desc, "brick loggia");
    const float sill = floor + (balcony ? 0.010F : 0.15F);
    const float head = floor + 0.51F;
    const std::array openings{Outline::Opening{-1.01F, -0.43F, head},
                              Outline::Opening{-0.29F, 0.29F, head},
                              Outline::Opening{0.43F, 1.01F, head}};
    m_parts.box(-1.08F, 1.08F, sill, head, k_front - 0.01F, k_front + 0.012F, k_unlit);
    BuildingPartMaterial const stone(m_desc, k_building_material_stone);
    m_desc.add_extrusion(
        Outline::wall(-1.15F, 1.15F, sill, head + 0.06F, openings, m_dress.head),
        {2, k_front, k_front + 0.078F},
        m_dress.tile);
    for (const float x : {-1.08F, -0.36F, 0.36F, 1.08F}) {
      m_desc.add_box({x, head - (balcony ? 0.29F : 0.27F), k_front + 0.05F},
                     {0.085F, 0.022F, 0.048F},
                     m_dress.trim);
    }
    if (!balcony) {
      m_parts.box(
          -1.16F, 1.16F, sill - 0.05F, sill, k_front, k_front + 0.10F, m_dress.trim);
    }
  }

  // Limewashed infill and cedar posts under a single lintel. Only the rail
  // of a balcony extends past the depth of the folded shutters.
  void add_timber_room(float floor, float x, float half, int bays) {
    BuildingPartLabel const label(m_desc, "timber lodgings");
    // Sink the frame into the wall behind the plaster panels and balcony returns.
    constexpr float k_frame_back = k_front - 0.02F;
    const float left = x - half;
    const float right = x + half;
    const float pitch = 2.F * half / static_cast<float>(bays);
    const float sill = floor + 0.205F;
    const float head = floor + 0.49F;
    m_parts.box(left, right, sill, head, k_front - 0.01F, k_front + 0.022F, k_unlit);
    m_parts.slot(left,
                 right,
                 floor + 0.09F,
                 sill,
                 k_front - 0.01F,
                 k_front + 0.064F,
                 k_lot_accent_slot,
                 k_building_material_limewash);
    BuildingPartMaterial const wood(m_desc, k_building_material_wood);
    for (int i = 0; i <= bays; ++i) {
      const float at = left + pitch * static_cast<float>(i);
      m_parts.box(at - 0.026F,
                  at + 0.026F,
                  floor + 0.09F,
                  head,
                  k_frame_back,
                  k_front + 0.085F,
                  m_dress.timber_dark);
    }
    // Board up one of the lights, leaving its neighbours open.
    const float shut = left + pitch * static_cast<float>(m_variant % bays);
    m_parts.box(shut + 0.026F,
                shut + pitch - 0.026F,
                sill,
                head,
                k_front + 0.02F,
                k_front + 0.055F,
                m_dress.timber_light);
    for (const float y : {floor + 0.04F, head}) {
      m_parts.box(left - 0.05F,
                  right + 0.05F,
                  y,
                  y + 0.05F,
                  k_frame_back,
                  k_front + 0.10F,
                  m_dress.timber_dark);
    }
  }

  // The face of a small household shrine over a passage to the courtyard.
  void add_aedicula(float floor) {
    BuildingPartLabel const label(m_desc, "painted aedicula");
    m_parts.slot(-0.19F,
                 0.19F,
                 floor + 0.12F,
                 floor + 0.45F,
                 k_front,
                 k_front + 0.018F,
                 k_lot_accent_slot,
                 k_building_material_limewash);
    BuildingPartMaterial const stone(m_desc, k_building_material_stone);
    for (const float x : {-0.17F, 0.17F}) {
      m_parts.post(
          x, k_front + 0.05F, floor + 0.12F, floor + 0.45F, 0.036F, m_dress.trim);
    }
    for (const float y : {floor + 0.08F, floor + 0.45F}) {
      m_desc.add_box(
          {0.F, y + 0.02F, k_front + 0.047F}, {0.25F, 0.02F, 0.055F}, m_dress.trim);
    }
    m_desc.add_tapered_box({0.F, floor + 0.54F, k_front + 0.045F},
                           {0.25F, 0.05F, 0.05F},
                           {.top_x = 0.F},
                           m_dress.tile);
    BuildingPartMaterial const metal(m_desc, k_building_material_metal);
    m_desc.add_cylinder({0.F, floor + 0.30F, k_front + 0.016F},
                        {0.F, floor + 0.30F, k_front + 0.049F},
                        0.085F,
                        {0.93F, 0.66F, 0.23F});
  }

  void add_roman_front(int storey) {
    const float floor = floor_of(storey);
    const auto light = [&](float x, float half) {
      Dress::add_window(m_desc,
                        m_dress,
                        {.at = x,
                         .half = half,
                         .sill = floor + 0.17F,
                         .top = floor + 0.47F,
                         .face = k_front,
                         .shut = roll(storey * 17 + (x < 0.F ? 1 : 2)) < 0.25F});
    };
    if (storey == m_traits.balcony_storey) {
      if (m_traits.roof == TenementRoof::Terrace) {
        add_loggia(floor, true);
      } else {
        const float side = m_variant % 2 == 0 ? -1.F : 1.F;
        add_timber_room(floor, -side * 0.38F, 0.64F, 3);
        Dress::add_window(m_desc,
                          m_dress,
                          {.at = side * 0.61F,
                           .half = 0.16F,
                           .sill = floor + 0.010F,
                           .top = floor + 0.55F,
                           .face = k_front,
                           .shut = true});
      }
    } else if (m_traits.balcony_storey == storey + 1) {
      // Low heads leave room for the corbels of the gallery above.
      if (m_traits.roof == TenementRoof::Terrace) {
        light(-0.54F, 0.23F);
        light(0.54F, 0.23F);
      } else if (m_traits.storeys == 4) {
        for (const float x : {-0.90F, -0.46F, 0.46F, 0.90F}) {
          light(x, 0.13F);
        }
      } else {
        light(-0.72F, 0.145F);
        light(0.F, 0.22F);
        light(0.72F, 0.145F);
      }
    } else if (storey < top_storey() ||
               (m_traits.storeys == 2 && m_traits.ground == TenementGround::Shop)) {
      add_loggia(floor, false);
    } else if (m_traits.roof == TenementRoof::Terrace) {
      add_aedicula(floor);
      for (const float x : {-0.68F, 0.68F}) {
        light(x, 0.19F);
      }
    } else if (m_traits.storeys > 2 && m_traits.ground != TenementGround::Shop) {
      add_timber_room(floor, 0.F, 1.10F, m_traits.storeys + 1);
    } else {
      const float side = m_variant % 2 == 0 ? -1.F : 1.F;
      add_timber_room(floor, -side * 0.47F, 0.59F, 2);
      light(side * 0.64F, 0.20F);
    }
  }

  void add_windows() {
    BuildingPartLabel const label(m_desc, "windows");
    if (m_traits.ground != TenementGround::Shop) {
      for (const float x : {-0.76F, 0.76F}) {
        add_window(x, k_pavement + k_street_sill, k_front, 1.0F, 2, x > 0.0F ? 1 : 2);
      }
    }
    for (int storey = 1; storey < m_traits.storeys; ++storey) {
      const bool broken = !intact() && storey == top_storey();
      const float sill = floor_of(storey) + k_sill;
      int salt = storey * 13;
      const auto add = [&](float at, float face, float out, int axis) {
        const float right_edge = axis == 0 ? out : at + 0.20F;
        ++salt;
        if (!broken || right_edge < k_break_x) {
          add_window(at, sill, face, out, axis, salt);
        }
      };
      if (!m_dress.punic() && !broken) {
        add_roman_front(storey);
        // The small lights over a stair follow it up the party wall.
        const float step = storey % 2 == 0 ? 0.43F : -0.43F;
        for (const float side : {-1.F, 1.F}) {
          add(k_mid_z + side * step, side * k_half_width, side, 0);
        }
        if ((m_variant + storey) % 3 == 0) {
          add(step, k_rear, -1.F, 2);
        } else {
          for (const float x : {-0.55F, 0.55F}) {
            add(x + step * 0.40F, k_rear, -1.F, 2);
          }
        }
        continue;
      }
      for (const float x : street_windows(storey)) {
        add(x, k_front, 1.0F, 2);
      }
      for (const float x : {-0.56F, 0.56F}) {
        add(x, k_rear, -1.0F, 2);
      }
      for (const float side : {-1.0F, 1.0F}) {
        for (const float z : {-0.52F, 0.52F}) {
          add(k_mid_z + z, side * k_half_width, side, 0);
        }
      }
    }
  }

  // The closed bay of a Punic house, from which one sees the street without being seen:
  // a chest of cedar on two brackets, with lights to three sides.
  void add_bay() {
    BuildingPartLabel const label(m_desc, "bay");
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    constexpr auto bay = Town::k_punic_bay;
    constexpr float k_half = bay.half_x - 0.04F;
    constexpr float k_reach = k_front + bay.reach - 0.035F;
    constexpr float k_crown = 0.075F;
    const float floor = floor_of(m_traits.balcony_storey);
    const float foot = floor + bay.below;
    const float top = floor + bay.above;
    m_parts.box(
        -k_half, k_half, foot, top - k_crown, k_front - 0.02F, k_reach, m_dress.timber);
    Dress::add_crown(m_desc,
                     m_dress.head,
                     {.foot = {0.0F, top - k_crown, (k_front - 0.02F + k_reach) * 0.5F},
                      .half_x = k_half,
                      .half_z = (k_reach - k_front + 0.02F) * 0.5F,
                      .height = k_crown,
                      .flare = 0.032F},
                     m_dress.timber_light);
    // A board under the lights and one at the foot hold it together.
    for (const float level : {foot + 0.012F, foot + 0.155F}) {
      m_parts.box(-k_half - 0.010F,
                  k_half + 0.010F,
                  level - 0.014F,
                  level + 0.014F,
                  k_front - 0.01F,
                  k_reach + 0.010F,
                  m_dress.timber_dark);
    }
    const float sill = foot + 0.169F;
    const float head = top - k_crown - 0.030F;
    const auto light = [&](float at, float half, float face, float out, int axis) {
      const Outline::Opening way{at - half, at + half, head};
      m_desc.add_extrusion(Outline::leaf(way, sill, m_dress.head),
                           {axis, face - (out * 0.01F), face + (out * 0.004F)},
                           {0.105F, 0.090F, 0.080F});
      m_desc.add_extrusion(Outline::surround(way, sill, 0.022F, m_dress.head),
                           {axis, face - (out * 0.01F), face + (out * 0.012F)},
                           m_dress.timber_light);
    };
    for (const float x : {-0.135F, 0.135F}) {
      light(x, 0.080F, k_reach, 1.0F, 2);
    }
    for (const float side : {-1.0F, 1.0F}) {
      light((k_front + k_reach) * 0.5F, 0.045F, side * k_half, side, 0);
      m_desc.add_extrusion(
          Outline::corbel(k_front, k_reach - k_front - 0.02F, foot - 0.17F, foot),
          {0, (side * 0.19F) - 0.024F, (side * 0.19F) + 0.024F},
          m_dress.timber_dark);
    }
  }

  // Two ranks of thin cedar laths cross in the gaps between the uprights.
  void add_wooden_rail(float slab, float rail) {
    BuildingPartLabel const label(m_desc, "crossed cedar rails");
    BuildingPartMaterial const wood(m_desc, k_building_material_wood);
    constexpr auto balcony = Town::k_roman_balcony;
    constexpr float front = k_front + balcony.reach;
    constexpr float half = balcony.half_x - 0.03F;
    constexpr float span = 2.F * half / 3.F;
    const float top = rail - 0.04F;
    m_desc.add_box({0.F, top + 0.02F, front - 0.03F},
                   {balcony.half_x, 0.02F, 0.03F},
                   m_dress.timber_dark);
    for (const float x : {-half, half}) {
      m_parts.box(
          x - 0.03F, x + 0.03F, top, rail, k_front, front - 0.06F, m_dress.timber_dark);
    }
    for (int i = 0; i <= 3; ++i) {
      const float x = -half + span * static_cast<float>(i);
      m_desc.add_box({x, (top + slab) * 0.5F, front - 0.03F},
                     {0.026F, (top - slab) * 0.5F, 0.026F},
                     m_dress.timber);
      if (i == 3) {
        break;
      }
      const float left = x + 0.026F;
      const float right = x + span - 0.026F;
      for (const bool rising : {true, false}) {
        const float a = rising ? slab : top - 0.036F;
        const float b = rising ? top - 0.036F : slab;
        const float z = front - (rising ? 0.05F : 0.03F);
        m_desc.add_extrusion(
            {{left, a}, {right, b}, {right, b + 0.036F}, {left, a + 0.036F}},
            {2, z, z + 0.02F},
            m_dress.timber_light);
      }
    }
  }

  // All four galleries sit on the same stone brackets, with either open
  // woodwork or a plastered parapet along the street.
  void add_balcony() {
    BuildingPartLabel const label(m_desc, "balcony");
    constexpr auto balcony = Town::k_roman_balcony;
    constexpr float k_half = balcony.half_x;
    constexpr float k_reach = k_front + balcony.reach;
    constexpr float k_thick = 0.045F;
    const float floor = floor_of(m_traits.balcony_storey);
    const float foot = floor + balcony.below;
    const float slab = floor + 0.010F;
    const float rail = floor + balcony.above;
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_parts.box(-k_half, k_half, foot, slab, k_front - 0.02F, k_reach, m_dress.trim);
      for (const float x : {-0.78F, -0.26F, 0.26F, 0.78F}) {
        m_desc.add_extrusion(
            Outline::corbel(k_front, balcony.reach - 0.06F, foot - 0.15F, foot),
            {0, x - 0.035F, x + 0.035F},
            m_dress.trim);
      }
    }
    if (m_traits.roof == TenementRoof::Gable &&
        m_traits.ground == TenementGround::Shop) {
      add_wooden_rail(slab, rail);
      return;
    }
    constexpr float k_cap = 0.026F;
    constexpr float k_in = 0.018F;
    {
      BuildingPartMaterial const plaster(m_desc, k_building_material_limewash);
      const auto parapet = [&](float x0, float x1, float z0, float z1) {
        m_desc.add_palette_box(
            {(x0 + x1) * 0.5F, (slab + rail - k_cap) * 0.5F, (z0 + z1) * 0.5F},
            {(x1 - x0) * 0.5F, (rail - k_cap - slab) * 0.5F, (z1 - z0) * 0.5F},
            k_lot_accent_slot);
      };
      parapet(-k_half + k_in, k_half - k_in, k_reach - k_in - k_thick, k_reach - k_in);
      parapet(
          -k_half + k_in, -k_half + k_in + k_thick, k_front, k_reach - k_in - k_thick);
      parapet(
          k_half - k_in - k_thick, k_half - k_in, k_front, k_reach - k_in - k_thick);
    }
    BuildingPartMaterial const stone(m_desc, k_building_material_stone);
    constexpr float k_wide = k_thick + (2.0F * k_in);
    m_parts.box(
        -k_half, k_half, rail - k_cap, rail, k_reach - k_wide, k_reach, m_dress.trim);
    for (const float side : {-1.0F, 1.0F}) {
      const float outer = side * k_half;
      const float inner = side * (k_half - k_wide);
      m_parts.box(std::min(outer, inner),
                  std::max(outer, inner),
                  rail - k_cap,
                  rail,
                  k_front,
                  k_reach - k_wide,
                  m_dress.trim);
    }
    if (m_traits.ground == TenementGround::Passage) {
      m_desc.add_palette_cloth({.back_from = {-0.68F, rail + 0.012F, k_reach - 0.06F},
                                .back_to = {-0.09F, rail + 0.012F, k_reach - 0.06F},
                                .front_from = {-0.68F, rail + 0.01F, k_reach + 0.018F},
                                .front_to = {-0.09F, rail + 0.01F, k_reach + 0.018F},
                                .sag = 0.003F,
                                .droop = 0.003F,
                                .fall = 0.17F,
                                .ripple = 0.004F,
                                .seed = m_variant,
                                .dyed = true},
                               k_lot_cloth_slot);
    }
  }

  void add_terrace() {
    BuildingPartLabel const label(m_desc, "roof_terrace");
    const float deck = m_top + Lot::k_deck_line;
    Dress::add_terrace(m_desc,
                       m_dress,
                       {.x0 = -k_half_width,
                        .x1 = right(),
                        .rear = k_rear,
                        .front = k_front,
                        .deck = deck,
                        .top = deck + Lot::k_parapet,
                        .crown = 0.15F,
                        .flare = 0.050F,
                        .ends = Dress::TerraceEnds::Walled});
    if (m_traits.roof == TenementRoof::Terrace) {
      Dress::add_roof_room(m_desc, m_dress, Lot::k_roof_room, deck);
      if (intact()) {
        Dress::add_roof_shade(m_desc, m_dress, Lot::k_roof_shade, deck);
      }
    } else if (intact() || Lot::roof_vault(m_variant).x < 0.0F) {
      add_roof_vault(deck);
    }
    if (intact()) {
      add_flue(tenement_vent(m_dress, m_variant), deck);
    }
  }

  // A chamber under a barrel vault, the coolest of the house.
  void add_roof_vault(float deck) {
    const Town::Block vault = Lot::roof_vault(m_variant);
    const float spring = deck + vault.top;
    BuildingOutline section{{vault.z - vault.half_z, deck}};
    {
      const BuildingOutline over =
          Outline::arc({vault.z, spring}, {vault.half_z, vault.rise}, 180.0F, 0.0F, 14);
      section.insert(section.end(), over.begin(), over.end());
      section.push_back({vault.z + vault.half_z, deck});
    }
    {
      BuildingPartMaterial const plaster(m_desc, k_building_material_limewash);
      m_desc.add_palette_extrusion(section,
                                   {0, vault.x - vault.half_x, vault.x + vault.half_x},
                                   k_lot_wall_slot);
    }
    const float face = vault.z + vault.half_z;
    Dress::add_window(m_desc,
                      m_dress,
                      {.at = vault.x - 0.24F,
                       .half = 0.09F,
                       .sill = deck,
                       .top = deck + vault.top - 0.035F,
                       .face = face,
                       .frame = 0.028F,
                       .proud = 0.018F,
                       .shut = true});
    Dress::add_window(m_desc,
                      m_dress,
                      {.at = vault.x + 0.24F,
                       .half = 0.08F,
                       .sill = deck + 0.10F,
                       .top = deck + vault.top - 0.035F,
                       .face = face,
                       .frame = 0.028F,
                       .proud = 0.018F});
  }

  void add_flue(const QVector3D& mouth, float foot) {
    BuildingPartLabel const label(m_desc, "flue");
    Dress::add_flue(
        m_desc, m_dress, {.foot = {mouth.x(), foot, mouth.z()}, .top = mouth.y()});
  }

  void add_tiled_roof() {
    BuildingPartLabel const label(m_desc, "tiled_roof");
    const float rise = m_traits.roof_rise;
    for (const float side : {-1.0F, 1.0F}) {
      Dress::add_cornice(m_desc,
                         m_dress,
                         {.x0 = -k_half_width,
                          .x1 = right(),
                          .face = side > 0.0F ? k_front : k_rear,
                          .out = side,
                          .foot = m_top - 0.085F,
                          .height = 0.085F,
                          .flare = 0.055F,
                          .band = 0.04F});
    }
    const float firing = 0.78F + 0.30F * roll(71);
    add_pantile_roof(m_desc,
                     PantileRoof{.x0 = -k_half_width,
                                 .x1 = right(),
                                 .eave_y = m_top,
                                 .front_z = k_front + k_eaves,
                                 .rear_z = k_rear - k_eaves,
                                 .rise = rise,
                                 .tile = m_dress.tile * firing,
                                 .tile_light = m_dress.tile_light * firing,
                                 .tile_dark = m_dress.tile_dark});
    const auto gable = [&](float x0, float x1) {
      m_parts.gable(x0,
                    x1,
                    m_top,
                    rise,
                    k_rear - k_eaves,
                    k_front + k_eaves,
                    k_lot_wall_slot,
                    k_building_material_limewash);
    };
    gable(-k_half_width, -k_half_width + k_wall);
    if (intact()) {
      gable(k_half_width - k_wall, k_half_width);
      add_flue(tenement_vent(m_dress, m_variant), m_top + (rise * 0.25F));
    }
  }

  // What the fire left: the floor of the top storey lies open, its beams burnt through.
  void add_broken_storey() {
    if (intact()) {
      return;
    }
    BuildingPartLabel const label(m_desc, "broken_storey");
    const float floor = floor_of(top_storey());
    m_parts.box(k_break_x,
                k_half_width - k_wall,
                floor,
                floor + 0.06F,
                k_rear + k_wall,
                k_front - k_wall,
                k_charred * 1.5F);
    m_parts.slot(k_break_x - 0.05F,
                 k_break_x,
                 floor,
                 m_top,
                 k_rear + k_wall,
                 k_front - k_wall,
                 k_lot_wall_slot,
                 k_building_material_limewash);
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    for (int i = 0; i < 4; ++i) {
      const float z = k_rear + 0.42F + (0.48F * static_cast<float>(i));
      m_parts.box(k_break_x,
                  k_break_x + 0.25F + (0.75F * roll(i + 90)),
                  m_top - 0.07F,
                  m_top - 0.02F,
                  z - 0.024F,
                  z + 0.024F,
                  k_charred);
    }
  }

  // Of a house that fell in only the lowest courses stand, with a gap in the street
  // wall.
  void add_stumps() {
    BuildingPartLabel const label(m_desc, "stumps");
    m_parts.box(-k_half_width + k_wall,
                k_half_width - k_wall,
                0.0F,
                k_pavement + 0.14F,
                k_rear + k_wall,
                k_front - k_wall,
                m_dress.stone_shade * 0.55F);
    Dress::add_ruin(m_desc,
                    m_dress,
                    {.x0 = -k_half_width,
                     .x1 = k_half_width,
                     .rear = k_rear,
                     .front = k_front,
                     .way_from = -0.34F,
                     .way_to = 0.42F,
                     .low = k_pavement + 0.24F,
                     .high = k_pavement + 0.66F,
                     .socle = k_socle_top,
                     .thickness = k_wall,
                     .seed = m_variant * 31});
  }

  LotParts m_parts;
  BuildingArchetypeDesc& m_desc;
  const TenementLook& m_look;
  const Dress::Style& m_dress;
  BuildingState m_state;
  int m_variant;
  TenementTraits m_traits;
  float m_top;
};

} // namespace

auto build_tenement_desc(const TenementLook& look,
                         BuildingState state,
                         int variant) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(look.name_prefix) + std::to_string(variant));
  TenementBuilder(desc, look, state, variant).build();
  return desc;
}

auto tenement_vent(const Dress::Style& dress, int variant) -> QVector3D {
  const TenementTraits& traits = tenement_traits(variant);
  const float top = tenement_wall_top(traits);
  if (!dress.punic() && traits.roof == TenementRoof::Gable) {
    return {0.52F,
            top + (traits.roof_rise * 0.5F) + 0.30F,
            k_mid_z - (Lot::k_half_depth * 0.5F)};
  }
  // Across from whatever stands on the deck.
  const bool vaulted = traits.roof == TenementRoof::Gable;
  const float x = vaulted && Lot::roof_vault(variant).x > 0.0F ? -0.62F : 0.62F;
  return {x, top + 0.40F, k_rear + 0.30F};
}

} // namespace Render::GL
