#include <QVector2D>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

#include "render/entity/armoury.h"
#include "render/entity/building_battlements.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_outlines.h"
#include "render/entity/camp_hearth.h"
#include "render/entity/camp_tents.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_lot.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/roman/building_architecture.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/entity/nations/roman/nation_buildings_authoring.h"
#include "render/entity/roman_nation_buildings_layout.h"
#include "render/entity/town_dress.h"
#include "render/entity/town_roof.h"

namespace Render::GL::Roman {
namespace {

using namespace RomanCastra;

constexpr QVector3D k_earth{0.50F, 0.42F, 0.31F};
constexpr QVector3D k_hide{0.60F, 0.44F, 0.27F};
constexpr QVector3D k_hide_dark{0.38F, 0.26F, 0.16F};

constexpr float k_outer = k_half + k_rampart_half_width;
// The square works at the corners, which close the runs of the rampart between them.
constexpr float k_corner = 0.40F;
constexpr float k_road = 0.045F;
// Rome's houses are authored smaller than they stand; a camp in metres is not.
constexpr float k_tile_scale = 1.7F;

// The headquarters: a hall under tiles behind four columns.
constexpr float k_hall_x = 0.98F;
constexpr float k_hall_rear = Lot::k_praetorium.z - 0.88F;
constexpr float k_hall_front = Lot::k_praetorium.z + 0.44F;
constexpr float k_porch = Lot::k_praetorium.z + 0.84F;
constexpr float k_podium = 0.16F;
constexpr float k_hall_walls = 1.30F;
constexpr std::array k_hall_way{Outline::Opening{-0.20F, 0.20F, k_podium + 0.84F}};

class CastraBuilder {
public:
  CastraBuilder(BuildingArchetypeDesc& desc, BuildingState state)
      : m_parts(desc)
      , m_desc(desc)
      , m_dress(Dress::roman_style())
      , m_state(state) {}

  void build() {
    add_ground();
    add_rampart();
    for (const float side : {-1.0F, 1.0F}) {
      add_gate_tower(side);
    }
    if (standing()) {
      add_gate_bridge();
    }
    add_headquarters();
    add_tents();
    Camp::add_hearth(m_desc, k_fire, 0.34F, m_dress.stone_shade, m_dress.timber_dark);
    add_ruin_dressing(m_desc,
                      RuinDressing{.center = k_praetorium,
                                   .extent = QVector3D(0.9F, 0.0F, 0.8F),
                                   .stone = m_dress.stone,
                                   .stone_dark = m_dress.socle,
                                   .timber = m_dress.timber_dark,
                                   .ground_y = k_road,
                                   .scale = 1.4F,
                                   .seed = 211});
  }

private:
  [[nodiscard]] auto standing() const -> bool {
    return m_state != BuildingState::Destroyed;
  }
  [[nodiscard]] auto intact() const -> bool { return m_state == BuildingState::Normal; }

  void add_ground() {
    BuildingPartLabel const label(m_desc, "ground");
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_parts.box(-k_half, k_half, -0.10F, 0.015F, -k_half, k_half, k_earth);
    }
    // One street from the gate to the headquarters, the other across it.
    Dress::add_paving(m_desc,
                      m_dress,
                      {.x0 = -0.72F,
                       .x1 = 0.72F,
                       .z0 = k_porch,
                       .z1 = k_outer + 0.30F,
                       .foot = -0.10F,
                       .top = k_road,
                       .across = 2,
                       .deep = 7,
                       .seed = 3});
    for (const float side : {-1.0F, 1.0F}) {
      Dress::add_paving(m_desc,
                        m_dress,
                        {.x0 = side < 0.0F ? -k_half + 0.36F : 0.72F,
                         .x1 = side < 0.0F ? -0.72F : k_half - 0.36F,
                         .z0 = -0.62F,
                         .z1 = -0.08F,
                         .foot = -0.10F,
                         .top = k_road,
                         .across = 4,
                         .deep = 1,
                         .seed = side < 0.0F ? 17 : 23});
    }
  }

  void add_rampart() {
    BuildingPartLabel const label(m_desc, "rampart");
    const float top = standing() ? k_rampart_top : 0.34F;
    const float lost = intact() ? 0.0F : (standing() ? 0.22F : 0.75F);
    constexpr float k_batter = 0.10F;
    constexpr float k_worn = 0.05F;
    constexpr float k_socle = 0.17F;
    const auto run = [&](int axis, float across, float from, float to, int seed) {
      const float out = across > 0.0F ? 1.0F : -1.0F;
      const auto at = [&](float reach, float up) {
        return QVector2D(across + (out * reach), up);
      };
      const float w = k_rampart_half_width;
      {
        BuildingPartMaterial const stone(m_desc, k_building_material_stone);
        BuildingOutline bank{at(-w, 0.0F), at(w, 0.0F), at(w - k_batter, top - k_worn)};
        bank.push_back(at(w - k_batter - k_worn, top));
        bank.push_back(at(-w + 0.04F, top));
        m_desc.add_extrusion(bank, {axis, from, to}, m_dress.stone);
        m_desc.add_extrusion({at(0.0F, 0.0F),
                              at(w + 0.035F, 0.0F),
                              at(w + 0.030F, k_socle * 0.85F),
                              at(w - 0.02F, k_socle),
                              at(0.0F, k_socle)},
                             {axis, from, to},
                             m_dress.socle);
      }
      const auto place = [&](float along) {
        const float line = across + (out * 0.10F);
        return axis == 0 ? QVector2D(along, line) : QVector2D(line, along);
      };
      Camp::add_palisade(m_desc,
                         {.from = place(from),
                          .to = place(to),
                          .foot = top - 0.05F,
                          .top = k_palisade_top,
                          .radius = 0.095F,
                          .timber = BuildingPalette::k_palisade,
                          .rail = m_dress.timber_dark,
                          .seed = seed,
                          .lost = lost});
    };
    constexpr float k_end = k_half - k_corner + 0.06F;
    constexpr float k_tower_edge = Lot::k_tower.x + Lot::k_tower.half_x - 0.02F;
    run(0, -k_half, -k_end, k_end, 100);
    run(2, -k_half, -k_end, k_end, 200);
    run(2, k_half, -k_end, k_end, 300);
    run(0, k_half, -k_end, -k_tower_edge, 400);
    run(0, k_half, k_tower_edge, k_end, 500);
    for (const float x : {-k_half, k_half}) {
      for (const float z : {-k_half, k_half}) {
        const bool whole = intact() || (standing() && x < 0.0F);
        Dress::add_pillar(m_desc,
                          m_dress,
                          {.foot = {x, 0.0F, z},
                           .half = k_corner,
                           .top = whole ? 1.34F : (standing() ? 0.86F : 0.50F),
                           .socle = 0.26F,
                           .crown = whole ? 0.20F : 0.0F,
                           .flare = 0.085F});
      }
    }
  }

  // The gate's towers are the town's own watchtowers, only smaller.
  void add_gate_tower(float side) {
    BuildingPartLabel const label(m_desc, "gate_tower");
    constexpr float k_shaft = Lot::k_tower.half_x;
    constexpr float k_socle = 0.28F;
    constexpr float k_crown = 0.17F;
    constexpr float k_band = 0.08F;
    const QVector3D middle(side * k_tower_x, 0.0F, k_half);
    const auto at = [&](float y) {
      return middle + QVector3D(0.0F, y, 0.0F);
    };
    const float walls = standing() ? k_tower_deck - k_crown : 0.92F;
    {
      BuildingPartMaterial const plaster(m_desc, k_building_material_limewash);
      m_desc.add_palette_box(
          at(walls * 0.5F), {k_shaft, walls * 0.5F, k_shaft}, k_lot_wall_slot);
    }
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_desc.add_box(at(k_socle * 0.5F),
                     {k_shaft + 0.045F, k_socle * 0.5F, k_shaft + 0.045F},
                     m_dress.socle);
    }
    Dress::add_corners(m_desc,
                       m_dress,
                       {.middle = {middle.x(), middle.z()},
                        .half_x = k_shaft,
                        .half_z = k_shaft,
                        .foot = k_socle,
                        .left_top = walls - (standing() ? k_band : 0.10F),
                        .right_top = walls - (standing() ? k_band : 0.30F),
                        .width = 0.12F});
    if (!standing()) {
      return;
    }
    Dress::add_window(m_desc,
                      m_dress,
                      {.at = middle.z(),
                       .half = 0.065F,
                       .sill = 1.06F,
                       .top = 1.48F,
                       .face = middle.x() + (side * k_shaft),
                       .out = side,
                       .axis = 0,
                       .frame = 0.045F,
                       .proud = 0.030F});
    Armoury::add_banner(m_desc,
                        m_dress,
                        {.at = middle.x(),
                         .half = 0.20F,
                         .top = 1.62F,
                         .length = 0.86F,
                         .face = middle.z() + k_shaft});
    {
      BuildingPartMaterial const paint(m_desc, k_building_material_limewash);
      constexpr float k_under = 0.006F;
      m_desc.add_palette_box(
          at(walls - ((k_band + k_under) * 0.5F)),
          {k_shaft + 0.016F, (k_band - k_under) * 0.5F, k_shaft + 0.016F},
          k_lot_accent_slot);
    }
    constexpr float k_gallery = 0.55F;
    constexpr float k_wall = 0.045F;
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      Dress::add_crown(m_desc,
                       m_dress.head,
                       {.foot = at(walls),
                        .half_x = k_shaft,
                        .half_z = k_shaft,
                        .height = k_crown,
                        .flare = k_gallery - k_shaft},
                       m_dress.trim);
      Battlement::add_parapet(
          m_desc,
          Battlement::Crenel::Capped,
          Battlement::Parapet{.center = at(k_tower_deck),
                              .half_x = k_gallery,
                              .half_z = k_gallery,
                              .wall_thickness = k_wall,
                              .breast_height = 0.17F,
                              .merlon_height = 0.24F,
                              .merlon_half_length = 0.12F,
                              .corner_half = 0.10F,
                              .colors = {m_dress.stone, m_dress.trim},
                              .fallen = intact() ? 0U : 0b0010'0100U});
    }
    if (!intact()) {
      return;
    }
    // The roof over the lookouts.
    constexpr float k_eave = k_tower_deck + 1.16F;
    constexpr float k_post = k_gallery - (2.0F * k_wall) - 0.04F;
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    for (const float x : {-k_post, k_post}) {
      for (const float z : {-k_post, k_post}) {
        m_desc.add_box(at((k_tower_deck + k_eave) * 0.5F) + QVector3D(x, 0.0F, z),
                       {0.038F, (k_eave - k_tower_deck) * 0.5F, 0.038F},
                       m_dress.timber_dark);
      }
    }
    m_desc.add_box(at(k_eave - 0.035F), {0.56F, 0.035F, 0.56F}, m_dress.timber_dark);
    add_tiled_hip_roof(m_desc,
                       at(k_eave),
                       0.68F,
                       0.68F,
                       0.44F,
                       BuildingStateMask::Normal,
                       k_tile_scale);
  }

  // An arch between the towers carries the walk from one to the other.
  void add_gate_bridge() {
    BuildingPartLabel const label(m_desc, "gate_bridge");
    constexpr float k_from = Lot::k_tower.x - Lot::k_tower.half_x + 0.02F;
    constexpr float k_deep = 0.30F;
    constexpr float k_crown = 0.17F;
    constexpr float k_walls = k_tower_deck - k_crown;
    constexpr std::array k_way{Outline::Opening{-0.70F, 0.70F, 1.62F}};
    {
      BuildingPartMaterial const plaster(m_desc, k_building_material_limewash);
      m_desc.add_palette_extrusion(
          Outline::wall(-k_from, k_from, 0.0F, k_walls, k_way, Outline::Head::Arch),
          {2, k_half - k_deep, k_half + k_deep},
          k_lot_wall_slot);
    }
    for (const float side : {-1.0F, 1.0F}) {
      const Dress::Wall face{.x0 = -k_from,
                             .x1 = k_from,
                             .top = k_walls,
                             .face = k_half + (side * k_deep),
                             .out = side,
                             .openings = k_way};
      Dress::add_surrounds(m_desc, m_dress, face, 0.085F);
      Dress::add_cornice(m_desc,
                         m_dress,
                         {.x0 = -k_from,
                          .x1 = k_from,
                          .face = face.face,
                          .out = side,
                          .foot = k_walls,
                          .height = k_crown,
                          .flare = 0.09F,
                          .depth = k_deep,
                          .band = 0.08F});
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_desc.add_box({0.0F, k_tower_deck + 0.080F, k_half + (side * (k_deep + 0.04F))},
                     {k_from - 0.05F, 0.080F, 0.045F},
                     m_dress.stone);
      Battlement::add_merlon(
          m_desc,
          Battlement::Crenel::Capped,
          {0.0F, k_tower_deck + 0.17F, k_half + (side * (k_deep + 0.04F))},
          {0.15F, 0.0F, 0.045F},
          0.24F,
          {m_dress.stone, m_dress.trim},
          k_building_state_mask_intact,
          false);
      // The leaves are folded back against the towers.
      const float x = side * 0.665F;
      BuildingPartMaterial const wood(m_desc, k_building_material_wood);
      m_desc.add_extrusion({{k_half - k_deep - 0.62F, 0.05F},
                            {k_half - k_deep - 0.02F, 0.05F},
                            {k_half - k_deep - 0.02F, 1.44F},
                            {k_half - k_deep - 0.34F, 1.36F},
                            {k_half - k_deep - 0.62F, 1.00F}},
                           {0, x - 0.03F, x + 0.03F},
                           m_dress.timber);
    }
    for (const float side : {-1.0F, 1.0F}) {
      Motif::add_fire_bowl(m_desc,
                           {side * (k_tower_x + 0.68F), 0.55F, k_outer + 0.36F},
                           m_dress.punic(),
                           2.2F);
      Dress::add_pillar(m_desc,
                        m_dress,
                        {.foot = {side * (k_tower_x + 0.68F), 0.0F, k_outer + 0.36F},
                         .half = 0.17F,
                         .top = 0.42F,
                         .socle = 0.12F,
                         .crown = 0.13F,
                         .flare = 0.055F});
    }
  }

  void add_headquarters() {
    BuildingPartLabel const label(m_desc, "headquarters");
    constexpr float k_wall = 0.12F;
    constexpr float k_socle = 0.20F;
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_parts.box(-k_hall_x - 0.10F,
                  k_hall_x + 0.10F,
                  -0.05F,
                  k_podium,
                  k_hall_rear - 0.08F,
                  k_porch + 0.10F,
                  m_dress.stone_shade);
      m_parts.box(-0.42F,
                  0.42F,
                  0.0F,
                  k_podium * 0.55F,
                  k_porch + 0.05F,
                  k_porch + 0.24F,
                  m_dress.trim);
    }
    if (!standing()) {
      Dress::add_ruin(m_desc,
                      m_dress,
                      {.x0 = -k_hall_x,
                       .x1 = k_hall_x,
                       .rear = k_hall_rear,
                       .front = k_hall_front,
                       .way_from = k_hall_way[0].from,
                       .way_to = k_hall_way[0].to,
                       .foot = k_podium,
                       .low = 0.24F,
                       .high = 0.78F,
                       .socle = k_socle,
                       .thickness = k_wall,
                       .stone = 0.22F,
                       .seed = 61});
      return;
    }
    const Dress::Wall front{.x0 = -k_hall_x,
                            .x1 = k_hall_x,
                            .foot = k_podium,
                            .top = k_hall_walls,
                            .face = k_hall_front,
                            .thickness = k_wall,
                            .openings = k_hall_way};
    Dress::add_wall(m_desc, m_dress, front);
    Dress::add_surrounds(m_desc, m_dress, front, 0.06F);
    Dress::add_socle(m_desc, m_dress, front, k_socle, 0.022F);
    Dress::add_plank_door(m_desc,
                          k_hall_way[0],
                          k_podium,
                          k_hall_front - (k_wall * 0.5F),
                          1.0F,
                          m_dress.timber,
                          7);
    Dress::Wall rear = front;
    rear.face = k_hall_rear;
    rear.out = -1.0F;
    rear.openings = {};
    Dress::add_wall(m_desc, m_dress, rear);
    Dress::add_socle(m_desc, m_dress, rear, k_socle, 0.022F);
    for (const float side : {-1.0F, 1.0F}) {
      Dress::add_end_wall(m_desc,
                          m_dress,
                          {.face = side * k_hall_x,
                           .out = side,
                           .rear = k_hall_rear + k_wall,
                           .front = k_hall_front - k_wall,
                           .foot = k_podium,
                           .socle_top = k_podium + k_socle,
                           .top = k_hall_walls,
                           .thickness = k_wall,
                           .proud = 0.022F});
      Dress::add_window(m_desc,
                        m_dress,
                        {.at = (k_hall_rear + k_hall_front) * 0.5F,
                         .half = 0.11F,
                         .sill = 0.66F,
                         .top = 1.04F,
                         .face = side * k_hall_x,
                         .out = side,
                         .axis = 0,
                         .frame = 0.042F,
                         .proud = 0.028F});
      // The colours hang on both sides of the door.
      Armoury::add_banner(m_desc,
                          m_dress,
                          {.at = side * 0.60F,
                           .half = 0.15F,
                           .top = 1.04F,
                           .length = 0.58F,
                           .face = k_hall_front});
    }
    for (const float x : {-0.88F, -0.36F, 0.36F, 0.88F}) {
      Dress::add_support(m_desc,
                         m_dress,
                         {.foot = {x, k_podium, k_porch},
                          .height = k_hall_walls - k_podium - 0.10F,
                          .radius = 0.058F});
    }
    m_parts.box(-k_hall_x,
                k_hall_x,
                k_hall_walls - 0.10F,
                k_hall_walls,
                k_porch - 0.07F,
                k_porch + 0.07F,
                m_dress.trim);
    // One roof over hall and porch.
    constexpr float k_side = 0.11F;
    const float eave_front = k_porch + 0.20F;
    const float eave_rear = k_hall_rear - 0.14F;
    const float rise = 0.52F;
    const float right = intact() ? k_hall_x + k_side : 0.18F;
    add_pantile_roof(m_desc,
                     PantileRoof{.x0 = -k_hall_x - k_side,
                                 .x1 = right,
                                 .eave_y = k_hall_walls,
                                 .front_z = eave_front,
                                 .rear_z = eave_rear,
                                 .rise = rise,
                                 .tile = m_dress.tile,
                                 .tile_light = m_dress.tile_light,
                                 .tile_dark = m_dress.tile_dark,
                                 .cover_pitch = 0.27F,
                                 .scale = k_tile_scale * 0.8F});
    const auto gable = [&](float x0, float x1) {
      m_parts.gable(x0,
                    x1,
                    k_hall_walls,
                    rise,
                    eave_rear,
                    eave_front,
                    k_lot_wall_slot,
                    k_building_material_limewash);
    };
    gable(-k_hall_x, -k_hall_x + k_wall);
    if (intact()) {
      gable(k_hall_x - k_wall, k_hall_x);
    }
  }

  void add_tents() {
    BuildingPartLabel const label(m_desc, "tents");
    for (std::size_t i = 0; i < k_tents.size(); ++i) {
      const auto seed = static_cast<int>(i) * 5;
      const bool sunk = !standing() || (!intact() && i % 3 == 1);
      Camp::add_ridge_tent(m_desc,
                           {.foot = k_tents[i] + QVector3D(0.0F, 0.01F, 0.0F),
                            .half = 0.44F,
                            .length = 0.56F,
                            .ridge = standing() ? (sunk ? 0.46F : 0.80F) : 0.17F,
                            .hide = standing() ? k_hide : k_hide * 0.45F,
                            .hem = standing() ? k_hide_dark : k_hide_dark * 0.5F,
                            .pole = m_dress.timber_dark,
                            .seed = seed},
                           BuildingStateMask::All);
    }
    if (!standing()) {
      return;
    }
    // The men's shields stand along the headquarters.
    for (const float side : {-1.0F, 1.0F}) {
      for (int i = 0; i < 3; ++i) {
        Armoury::add_shield(
            m_desc,
            m_dress,
            {.at = {side * (k_hall_x + 0.045F),
                    k_podium + 0.27F,
                    k_hall_rear + 0.26F + (0.36F * static_cast<float>(i))},
             .height = 0.54F,
             .facing = side * 90.0F});
      }
    }
  }

  LotParts m_parts;
  BuildingArchetypeDesc& m_desc;
  const Dress::Style& m_dress;
  BuildingState m_state;
};

} // namespace

auto build_castra_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("roman_castra");
  CastraBuilder(desc, state).build();
  return desc;
}

} // namespace Render::GL::Roman
