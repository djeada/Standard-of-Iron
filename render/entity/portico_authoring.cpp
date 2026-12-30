#include "render/entity/portico_authoring.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <string>
#include <vector>

#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_outlines.h"
#include "render/entity/classical_column.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_goods.h"
#include "render/entity/plaza_authoring.h"
#include "render/entity/town_dress.h"
#include "render/entity/town_roof.h"

namespace Render::GL {
namespace {

using MarketLot::k_half;

using MarketLot::k_clerestory;
using MarketLot::k_column_height;
using MarketLot::k_column_z;
using MarketLot::k_entablature;
using MarketLot::k_first_top;
using MarketLot::k_floor;
using MarketLot::k_gallery_height;
using MarketLot::k_gallery_top;
using MarketLot::k_shop_front;

constexpr float k_aisle_roof_rise = 0.20F;
constexpr float k_wall = 0.09F;
constexpr float k_socle_top = k_floor + 0.13F;
constexpr float k_front_face = k_column_z + 0.085F;
using MarketLot::k_columns;
constexpr QVector3D k_charred{0.15F, 0.12F, 0.10F};
constexpr QVector3D k_dark{0.13F, 0.105F, 0.085F};

// Everything along the length of the building keeps to these four bays.
constexpr std::array k_bays{-1.05F, -0.35F, 0.35F, 1.05F};

constexpr auto openings_at(float half, float top) -> std::array<Outline::Opening, 4> {
  std::array<Outline::Opening, 4> openings{};
  for (std::size_t i = 0; i < k_bays.size(); ++i) {
    openings[i] = {k_bays[i] - half, k_bays[i] + half, top};
  }
  return openings;
}

constexpr float k_door_top = k_floor + 0.67F;
constexpr auto k_shop_doors = openings_at(0.235F, k_door_top);
constexpr auto k_blind_bays = openings_at(0.255F, k_floor + 0.76F);

class PorticoBuilder {
public:
  PorticoBuilder(BuildingArchetypeDesc& desc,
                 const PorticoLook& look,
                 BuildingState state,
                 int variant)
      : m_parts(desc)
      , m_desc(desc)
      , m_look(look)
      , m_state(state)
      , m_variant(variant)
      , m_basilica(variant == k_portico_basilica_variant)
      , m_two_storey(variant == 1 || m_basilica)
      , m_right(state == BuildingState::Normal ? k_half : 0.30F)
      , m_dress(look.dress) {}

  void build() {
    add_platform();
    if (m_state == BuildingState::Destroyed) {
      add_ruin();
      return;
    }
    add_shops();
    add_street_side();
    add_ends();
    add_colonnade();
    if (m_two_storey) {
      add_upper_storey();
      add_gallery();
    }
    if (m_basilica) {
      add_clerestory();
      add_roof(k_gallery_top, k_shop_front, k_column_z + 0.16F, true);
      add_roof(k_gallery_top + k_clerestory,
               -k_half - 0.03F,
               MarketLot::k_hall_roof_front,
               false);
    } else {
      add_roof(m_two_storey ? k_gallery_top : k_first_top,
               MarketLot::k_roof_rear,
               MarketLot::k_portico_roof_front,
               false);
    }
    add_ruin();
  }

private:
  [[nodiscard]] auto intact() const -> bool { return m_state == BuildingState::Normal; }

  [[nodiscard]] auto roll(int salt) const -> float {
    return decay_hash((m_variant * 613) + (salt * 97) + 7);
  }

  [[nodiscard]] auto wall_top() const -> float {
    return (m_two_storey ? k_gallery_top : k_first_top) +
           (m_basilica ? k_clerestory : 0.0F);
  }

  void plaster(float x0, float x1, float y0, float y1, float z0, float z1) {
    m_parts.slot(x0, x1, y0, y1, z0, z1, k_lot_wall_slot, k_building_material_limewash);
  }

  // One step up from the street, its edge worn round, and a floor of broad slabs.
  void add_platform() {
    BuildingPartLabel const label(m_desc, "stylobate");
    BuildingPartMaterial const stone(m_desc, k_building_material_stone);
    m_parts.box(-k_half, k_half, 0.0F, k_floor, -k_half, 1.0F, m_dress.stone_shade);
    constexpr float k_joint = 0.004F;
    const auto step =
        [&](float back, float front, float top, float half, const QVector3D& color) {
          constexpr float k_round = 0.016F;
          BuildingOutline section{{back, top}, {back, 0.0F}, {front, 0.0F}};
          const BuildingOutline edge = Outline::arc(
              {front - k_round, top - k_round}, {k_round, k_round}, 0.0F, 90.0F, 4);
          section.insert(section.end(), edge.begin(), edge.end());
          m_desc.add_extrusion(section, {0, -half, half}, color);
        };
    // The treads overlap in depth. Inset the upper ends to keep their
    // exposed sides off the lower tread's plane.
    step(1.0F, 1.29F, k_floor, k_half - k_joint, m_dress.stone);
    step(1.28F, k_half, k_floor * 0.5F, k_half, m_dress.stone_shade);
    constexpr int k_slabs = 4;
    constexpr float k_span = 2.0F * k_half / k_slabs;
    // Keep a joint at the stair too. The slab beds slightly into the platform.
    for (int i = 0; i < k_slabs; ++i) {
      const float x = -k_half + (k_span * static_cast<float>(i));
      m_parts.box(x + k_joint,
                  x + k_span - k_joint,
                  k_floor,
                  k_floor + 0.006F,
                  k_shop_front,
                  1.0F - k_joint,
                  weathered(m_dress.trim, i + 25, 0.025F));
    }
  }

  // Four shops under one wall. Some stand open, deep enough to see what they sell; the
  // others have put up their boards.
  void add_shops() {
    BuildingPartLabel const label(m_desc, "shops");
    const Dress::Wall wall{.x0 = -k_half,
                           .x1 = k_half,
                           .foot = k_floor,
                           .top = k_first_top,
                           .face = k_shop_front,
                           .thickness = k_wall,
                           .openings = k_shop_doors};
    Dress::add_wall(m_desc, m_dress, wall);
    Dress::add_surrounds(m_desc, m_dress, wall, 0.045F);
    Dress::add_socle(m_desc, m_dress, wall, k_socle_top - k_floor, 0.018F);
    const float inside = k_shop_front - k_wall;
    for (std::size_t i = 0; i < k_shop_doors.size(); ++i) {
      const Outline::Opening& door = k_shop_doors[i];
      if (is_shut(i)) {
        Dress::add_plank_door(m_desc,
                              {door.from - 0.02F, door.to + 0.02F, door.top + 0.02F},
                              k_floor,
                              inside + 0.030F,
                              1.0F,
                              m_dress.timber,
                              (m_variant * 40) + (static_cast<int>(i) * 9));
        continue;
      }
      const Dress::Room room{.x0 = door.from - 0.07F,
                             .x1 = door.to + 0.07F,
                             .foot = k_floor,
                             .top = door.top + 0.05F,
                             .front = inside,
                             .depth = 0.62F};
      Dress::add_room(m_desc, room);
      add_shop_wares(m_desc,
                     {k_bays[i], k_floor + 0.008F, inside - 0.20F},
                     m_look.goods,
                     (m_variant * 3) + static_cast<int>(i));
    }
  }

  [[nodiscard]] auto is_shut(std::size_t shop) const -> bool {
    return static_cast<int>(shop) == (m_variant * 2 + 1) % 4 ||
           (m_basilica && shop % 2 == 1);
  }

  // The side towards the next street: blind bays between socle and crown.
  void add_street_side() {
    BuildingPartLabel const label(m_desc, "street_side");
    Dress::add_blind_wall(m_desc,
                          m_dress,
                          {.x0 = -k_half,
                           .x1 = k_half,
                           .socle_top = k_socle_top,
                           .top = k_first_top,
                           .face = -k_half,
                           .out = -1.0F,
                           .thickness = k_wall,
                           .bays = k_blind_bays});
    if (m_two_storey) {
      // A moulding divides the storeys and lets the wall above stand a little back.
      Dress::add_cornice(m_desc,
                         m_dress,
                         {.x0 = -k_half,
                          .x1 = k_half,
                          .face = -k_half,
                          .out = -1.0F,
                          .foot = k_first_top - 0.055F,
                          .height = 0.055F,
                          .flare = 0.022F,
                          .band = 0.0F});
    }
  }

  void add_ends() {
    BuildingPartLabel const label(m_desc, "ends");
    // Close the joint from behind on just one end. Extending every part into
    // the next lot put differently weathered paving slabs on the same plane
    // and left the platform almost flush with the plaster of the end wall.
    plaster(k_half - 0.02F,
            k_half + 0.0175F,
            k_socle_top - 0.02F,
            wall_top() - 0.02F,
            -k_half + k_wall,
            k_shop_front - k_wall);
    for (const float side : {-1.0F, 1.0F}) {
      Dress::add_end_wall(m_desc,
                          m_dress,
                          {.face = side * k_half,
                           .out = side,
                           .rear = -k_half + k_wall,
                           .front = k_shop_front - k_wall,
                           .socle_top = k_socle_top,
                           .top = wall_top(),
                           .thickness = k_wall});
    }
  }

  // A row of windows, their reveals as deep as the wall is thick.
  void add_windows(float face, float out, float foot, float top, float half) {
    const float sill = foot + ((top - foot) * 0.36F);
    const float head = foot + ((top - foot) * 0.80F);
    const auto windows = openings_at(half, head);
    const Dress::Wall wall{.x0 = -k_half,
                           .x1 = k_half,
                           .foot = sill,
                           .top = top,
                           .face = face,
                           .out = out,
                           .thickness = 0.06F,
                           .openings = windows};
    Dress::add_wall(m_desc, m_dress, wall);
    Dress::add_surrounds(m_desc, m_dress, wall, 0.030F);
    const float back = face - (out * k_wall);
    plaster(-k_half, k_half, foot, sill, std::min(face, back), std::max(face, back));
    const float dark = face - (out * 0.06F);
    m_parts.box(-k_half + k_wall,
                k_half - k_wall,
                sill,
                top,
                std::min(dark, back),
                std::max(dark, back),
                k_dark);
    // The sill course runs through under all of them.
    BuildingPartMaterial const stone(m_desc, k_building_material_stone);
    const float lip = face + (out * 0.020F);
    m_parts.box(-k_half,
                k_half,
                sill - 0.028F,
                sill,
                std::min(face, lip),
                std::max(face, lip),
                m_dress.trim);
  }

  void add_upper_storey() {
    BuildingPartLabel const label(m_desc, "upper_storey");
    add_windows(k_shop_front, 1.0F, k_first_top, k_gallery_top, 0.105F);
    add_windows(-k_half, -1.0F, k_first_top, k_gallery_top, 0.105F);
  }

  void add_clerestory() {
    BuildingPartLabel const label(m_desc, "clerestory");
    const float top = k_gallery_top + k_clerestory;
    // The aisle's roof leans against its front, so its windows sit higher there.
    plaster(-k_half,
            k_half,
            k_gallery_top,
            k_gallery_top + 0.14F,
            k_shop_front - k_wall,
            k_shop_front);
    add_windows(k_shop_front, 1.0F, k_gallery_top + 0.14F, top, 0.135F);
    add_windows(-k_half, -1.0F, k_gallery_top, top, 0.135F);
  }

  void add_column(float x, float base, float height, float radius, int salt) {
    if (!intact() && x > m_right) {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_desc.add_axial_mesh(
          Column::shaft,
          {x, base, k_column_z},
          {x, base + (height * (0.22F + (0.30F * roll(salt)))), k_column_z},
          radius,
          m_dress.trim);
      return;
    }
    Dress::add_support(
        m_desc,
        m_dress,
        {.foot = {x, base, k_column_z}, .height = height, .radius = radius});
  }

  void add_colonnade() {
    BuildingPartLabel const label(m_desc, "colonnade");
    for (const float x : k_columns) {
      add_column(x,
                 k_floor,
                 k_column_height,
                 MarketLot::k_column_radius,
                 static_cast<int>(x * 10.0F));
    }
    add_beam(k_floor + k_column_height, k_first_top, m_two_storey);
  }

  // The beam over a row of columns. If a storey stands on it, its own moulding ends it;
  // otherwise the crown of the roof does.
  void add_beam(float foot, float top, bool moulded) {
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_parts.box(-k_half,
                  m_right,
                  foot,
                  top,
                  k_column_z - 0.075F,
                  k_front_face - 0.010F,
                  m_dress.trim);
    }
    if (moulded) {
      const float height = (top - foot) * 0.52F;
      Dress::add_cornice(m_desc,
                         m_dress,
                         {.x0 = -k_half,
                          .x1 = m_right,
                          .face = k_front_face - 0.010F,
                          .foot = top - height,
                          .height = height,
                          .flare = 0.045F,
                          .band = (top - foot) * 0.26F});
    }
    if (m_variant == 2 && intact()) {
      add_curtain(foot);
    }
  }

  // A cloth let down across the sunny bay to the height of a man's hip.
  void add_curtain(float beam) {
    constexpr float k_hem = k_floor + 0.38F;
    m_desc.add_palette_cloth({.back_from = {-0.87F, beam, k_column_z},
                              .back_to = {-0.29F, beam, k_column_z},
                              .front_from = {-0.85F, k_hem, k_column_z + 0.02F},
                              .front_to = {-0.31F, k_hem, k_column_z + 0.02F},
                              .sag = 0.0F,
                              .droop = 0.0F,
                              .fall = 0.07F,
                              .ripple = 0.030F,
                              .folds = 5,
                              .seed = 51},
                             k_lot_cloth_slot);
  }

  void add_gallery() {
    BuildingPartLabel const label(m_desc, "gallery");
    BuildingPartMaterial const stone(m_desc, k_building_material_stone);
    m_parts.box(-k_half,
                m_right,
                k_first_top,
                k_first_top + 0.025F,
                k_shop_front,
                k_front_face,
                m_dress.stone);
    const float foot = k_first_top + 0.025F;
    for (const float x : k_columns) {
      if (x > m_right) {
        continue;
      }
      add_column(
          x, foot, k_gallery_height - 0.025F, 0.043F, static_cast<int>(x * 7.0F) + 31);
    }
    // One pierced parapet from end to end, under a broad rail.
    constexpr float k_rail = 0.20F;
    constexpr float k_pitch = 0.156F;
    const int count = static_cast<int>((m_right + k_half - 0.04F) / k_pitch);
    std::vector<Outline::Opening> gaps;
    const float start = ((m_right - k_half) * 0.5F) - (k_pitch * 0.5F * count);
    for (int i = 0; i < count; ++i) {
      const float middle = start + (k_pitch * (static_cast<float>(i) + 0.5F));
      gaps.push_back({middle - 0.044F, middle + 0.044F, foot + k_rail - 0.030F});
    }
    m_desc.add_extrusion(
        Outline::wall(-k_half, m_right, foot, foot + k_rail, gaps, m_dress.head),
        {2, k_column_z - 0.018F, k_column_z + 0.018F},
        m_dress.trim);
    m_parts.box(-k_half,
                m_right,
                foot + k_rail,
                foot + k_rail + 0.028F,
                k_column_z - 0.036F,
                k_column_z + 0.036F,
                m_dress.stone);
    add_beam(k_first_top + k_gallery_height, k_gallery_top, false);
  }

  void add_roof(float eave, float rear, float front, bool lean_to) {
    BuildingPartLabel const label(m_desc, lean_to ? "aisle_roof" : "roof");
    if (!m_dress.punic()) {
      add_tiled_roof(eave, rear, front, lean_to);
    } else {
      add_flat_roof(eave, lean_to ? rear : -k_half, front, lean_to);
    }
  }

  void crown_of_roof(float face, float out, float foot, float height, float flare) {
    Dress::add_cornice(m_desc,
                       m_dress,
                       {.x0 = -k_half,
                        .x1 = m_right,
                        .face = face,
                        .out = out,
                        .foot = foot,
                        .height = height,
                        .flare = flare});
  }

  void add_tiled_roof(float eave, float rear, float front, bool lean_to) {
    const float rise = lean_to ? k_aisle_roof_rise : MarketLot::k_portico_rise;
    const bool over_hall = m_basilica && !lean_to;
    crown_of_roof(over_hall ? k_shop_front : k_front_face - 0.010F,
                  1.0F,
                  eave - 0.075F,
                  0.075F,
                  over_hall ? 0.045F : 0.055F);
    if (!lean_to) {
      crown_of_roof(-k_half, -1.0F, eave - 0.085F, 0.085F, 0.030F);
    }
    add_pantile_roof(m_desc,
                     PantileRoof{.x0 = -k_half,
                                 .x1 = m_right,
                                 .eave_y = eave,
                                 .front_z = front,
                                 .rear_z = rear,
                                 .rise = rise,
                                 .tile = m_dress.tile,
                                 .tile_light = m_dress.tile_light,
                                 .tile_dark = m_dress.tile_dark,
                                 .cover_pitch = 0.20F,
                                 .lean_to = lean_to});
    if (lean_to) {
      return;
    }
    const auto gable = [&](float x0, float x1) {
      m_parts.gable(x0,
                    x1,
                    eave,
                    rise,
                    rear,
                    front,
                    k_lot_wall_slot,
                    k_building_material_limewash);
    };
    gable(-k_half, -k_half + k_wall);
    if (intact()) {
      gable(k_half - k_wall, k_half);
      return;
    }
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    const float ridge_z = (front + rear) * 0.5F;
    const float half_depth = (front - rear) * 0.5F;
    const float slope = std::sqrt((half_depth * half_depth) + (rise * rise));
    const float angle =
        std::atan2(rise, half_depth) * 180.0F / std::numbers::pi_v<float>;
    for (const float x : {0.52F, 0.86F, 1.20F}) {
      for (const float side : {-1.0F, 1.0F}) {
        if (roll(static_cast<int>(x * 10.0F) + (side > 0.0F ? 3 : 9)) < 0.3F) {
          continue;
        }
        m_desc.add_rotated_box(
            QVector3D(x, eave + (rise * 0.5F), ridge_z + (side * half_depth * 0.5F)),
            QVector3D(0.020F, 0.018F, slope * 0.5F),
            QVector3D(side * angle, 0.0F, 0.0F),
            k_charred);
      }
    }
  }

  void add_flat_roof(float eave, float rear, float front, bool aisle) {
    const bool over_hall = m_basilica && !aisle;
    const float face = over_hall ? k_shop_front : k_front_face - 0.010F;
    const float deck = eave + 0.03F;
    const float flare = std::min(front - face, 0.075F);
    if (aisle) {
      // It leans on the wall of the hall, which needs no parapet towards it.
      constexpr float k_crown = 0.15F;
      m_parts.box(
          -k_half, m_right, deck - 0.05F, deck, rear, face - 0.025F, m_dress.paving);
      crown_of_roof(face, 1.0F, deck + 0.07F - k_crown, k_crown, flare);
      return;
    }
    Dress::add_terrace(m_desc,
                       m_dress,
                       {.x0 = -k_half,
                        .x1 = m_right,
                        .rear = rear,
                        .front = face,
                        .deck = deck,
                        .top = deck + 0.11F,
                        .crown = 0.19F,
                        .flare = flare,
                        .ends = Dress::TerraceEnds::Open});
    if (over_hall) {
      add_hall_vault(deck);
    } else if (intact()) {
      add_roof_awning(deck);
    }
  }

  // The hall's one long vault shows between the parapets, as it does over a stable.
  void add_hall_vault(float deck) {
    constexpr float k_margin = 0.16F;
    BuildingPartMaterial const plaster(m_desc, k_building_material_limewash);
    m_desc.add_palette_extrusion(
        Outline::heap({(k_shop_front - k_half) * 0.5F, deck - 0.01F},
                      ((k_shop_front + k_half) * 0.5F) - k_margin,
                      0.17F),
        {0, -k_half, m_right},
        k_lot_wall_slot);
  }

  // Where the family above the shops spends its evenings.
  void add_roof_awning(float deck) {
    const float x0 = m_variant % 2 == 0 ? -1.12F : 0.14F;
    const float x1 = x0 + 0.98F;
    constexpr float z0 = -1.16F;
    constexpr float z1 = -0.42F;
    const Dress::Awning awning{.x0 = x0,
                               .x1 = x1,
                               .back = {z0, deck + 0.42F},
                               .front = {z1, deck + 0.35F},
                               .sag = 0.085F,
                               .fall = 0.055F,
                               .seed = 40 + m_variant};
    Dress::add_awning(m_desc, awning);
    Dress::add_awning_poles(m_desc, m_dress, awning, deck, true);
  }

  void add_ruin() {
    if (m_state == BuildingState::Destroyed) {
      BuildingPartLabel const label(m_desc, "ruin");
      int salt = 0;
      for (const float x : k_columns) {
        ++salt;
        m_desc.add_axial_mesh(Column::shaft,
                              {x, k_floor, k_column_z},
                              {x, k_floor + 0.14F + (0.34F * roll(salt)), k_column_z},
                              0.056F,
                              m_dress.trim * 0.9F);
      }
      for (int strip = 0; strip < 6; ++strip) {
        const float x0 = -k_half + (0.468F * static_cast<float>(strip));
        plaster(x0,
                x0 + 0.468F,
                k_floor,
                k_floor + 0.18F + (0.46F * roll(strip + 20)),
                -k_half,
                -k_half + k_wall);
      }
    }
    add_ruin_dressing(m_desc,
                      RuinDressing{.center = QVector3D(0.0F, 0.0F, 0.0F),
                                   .extent = QVector3D(1.2F, 0.0F, 1.2F),
                                   .stone = m_dress.stone,
                                   .stone_dark = m_dress.socle,
                                   .timber = m_dress.timber_dark,
                                   .ground_y = k_floor,
                                   .apron_y = 0.02F,
                                   .scale = 1.2F,
                                   .seed = 419 + (m_variant * 7)});
  }

  LotParts m_parts;
  BuildingArchetypeDesc& m_desc;
  const PorticoLook& m_look;
  BuildingState m_state;
  int m_variant;
  bool m_basilica;
  bool m_two_storey;
  float m_right;
  const Dress::Style& m_dress;
};

} // namespace

auto roman_portico_look() -> const PorticoLook& {
  static const PorticoLook k_look{
      .name_prefix = "roman_portico_variant_",
      .dress = Dress::roman_style(),
      .goods = roman_plaza_look().goods,
  };
  return k_look;
}

auto carthage_portico_look() -> const PorticoLook& {
  static const PorticoLook k_look{
      .name_prefix = "carthage_portico_variant_",
      .dress = Dress::carthage_style(),
      .goods = carthage_plaza_look().goods,
  };
  return k_look;
}

auto build_portico_desc(const PorticoLook& look,
                        BuildingState state,
                        int variant) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(look.name_prefix) + std::to_string(variant));
  PorticoBuilder(desc, look, state, variant).build();
  return desc;
}

} // namespace Render::GL
