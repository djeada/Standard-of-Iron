#include "render/entity/farm_lot_authoring.h"

#include <QVector2D>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>

#include "game/visuals/town_layout.h"
#include "render/entity/basin.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_outlines.h"
#include "render/entity/cart_wheel.h"
#include "render/entity/farm_field.h"
#include "render/entity/farm_meshes.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_goods.h"
#include "render/entity/market_lot.h"
#include "render/entity/town_roof.h"
#include "render/entity/turned_profile.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL {
namespace {

namespace Lot = Game::Visuals::Town::FarmLot;

constexpr QVector3D k_grain{0.88F, 0.66F, 0.29F};
constexpr QVector3D k_straw{0.76F, 0.66F, 0.43F};
constexpr QVector3D k_clay{0.63F, 0.39F, 0.24F};
constexpr QVector3D k_clay_dark{0.38F, 0.18F, 0.12F};
constexpr QVector3D k_sack{0.72F, 0.62F, 0.44F};
constexpr QVector3D k_iron{0.20F, 0.20F, 0.21F};
constexpr QVector3D k_madder{0.50F, 0.15F, 0.11F};
constexpr QVector3D k_indigo{0.17F, 0.21F, 0.40F};

constexpr QVector3D k_scarecrow{0.60F, 0.03F, -0.60F};
// How far the roof of the store reaches out over its walls.
constexpr float k_eaves = 0.040F;
constexpr float k_plinth = 0.060F;

// A round floor of beaten earth inside its kerb.
auto threshing_floor() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("farm/threshing-floor"), [] {
        constexpr std::array<ProfileRing, 7> rings{{
            {0, 1},
            {.62F, 1},
            {.92F, .985F},
            {1, .955F},
            {.96F, .895F},
            {.62F, .87F},
            {.56F, .02F},
        }};
        return turned_profile(rings, 28);
      });
  return mesh;
}

// The head of a scarecrow: a bag of straw tied off at the neck, under a broad hat.
auto straw_head() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("farm/straw-head"), [] {
        constexpr std::array<ProfileRing, 10> rings{{
            {0, .20F},
            {.10F, .16F},
            {.26F, .42F},
            {.44F, .46F},
            {.56F, .40F},
            {.55F, 1},
            {.62F, .96F},
            {.70F, .44F},
            {.92F, .32F},
            {1, .04F},
        }};
        return turned_profile(rings, 12);
      });
  return mesh;
}

class FarmBuilder {
public:
  FarmBuilder(BuildingArchetypeDesc& desc,
              const Dress::Style& style,
              BuildingState state)
      : m_parts(desc)
      , m_desc(desc)
      , m_dress(style)
      , m_state(state)
      , m_store(style.punic() ? Lot::k_punic : Lot::k_roman) {}

  void build(int stage) {
    add_rows(stage);
    add_plot_wall();
    add_store();
    add_scarecrow();
    if (m_dress.punic()) {
      add_threshing_floor();
      add_well({-0.02F, 0.0F, 0.73F});
    } else {
      add_cart();
    }
    add_rick(m_dress.punic() ? QVector3D(-0.24F, 0.0F, 0.60F)
                             : QVector3D(-0.03F, 0.0F, 0.72F));
    add_burnt_ground();
  }

private:
  [[nodiscard]] auto standing() const -> bool {
    return m_state != BuildingState::Destroyed;
  }
  [[nodiscard]] auto intact() const -> bool { return m_state == BuildingState::Normal; }

  void add_rows(int stage) {
    constexpr std::array<FarmFieldClearing, 1> k_clearings{{{k_scarecrow, 0.071F}}};
    add_farm_field(m_desc,
                   {.center = {-0.08F, 0.0F, -0.22F},
                    .half_x = 0.80F,
                    .half_z = 0.62F,
                    .rows = 18,
                    .stalks_per_row = 36,
                    .seed = 7,
                    .rows_along_x = true,
                    .worker_clearings = true,
                    .clearings = k_clearings},
                   {},
                   stage);
  }

  void add_plot_wall() {
    BuildingPartLabel const label(m_desc, "plot_wall");
    constexpr float k_edge = Lot::k_edge;
    constexpr float k_half = Lot::k_boundary * 0.42F;
    const auto run = [&](int axis, float across, float from, float to, int seed) {
      const bool broken = !intact() && decay_hash(seed) < (standing() ? 0.4F : 0.8F);
      Dress::add_yard_wall(m_desc,
                           m_dress,
                           {.axis = axis,
                            .across = across,
                            .from = from,
                            .to = to,
                            .top = Lot::k_boundary_top * (broken ? 0.55F : 1.0F),
                            .half = k_half,
                            .broken = broken});
    };
    run(0, -k_edge, -k_edge, k_edge, 3);
    run(0, k_edge, -k_edge, k_edge, 5);
    run(2, -k_edge, -k_edge, k_edge, 7);
    run(2, k_edge, -k_edge, Lot::k_gap_from, 11);
    run(2, k_edge, Lot::k_gap_to, k_edge, 13);
    const auto pillar = [&](float x, float z, float half, float top) {
      Dress::add_pillar(m_desc,
                        m_dress,
                        {.foot = {x, 0.0F, z},
                         .half = half,
                         .top = standing() ? top : top * 0.6F,
                         .socle = 0.030F,
                         .crown = standing() ? 0.024F : 0.0F,
                         .flare = 0.012F});
    };
    for (const float x : {-k_edge, k_edge}) {
      for (const float z : {-k_edge, k_edge}) {
        pillar(x, z, 0.044F, 0.100F);
      }
    }
    pillar(k_edge, Lot::k_gap_from, 0.040F, 0.150F);
    pillar(k_edge, Lot::k_gap_to, 0.040F, 0.150F);
  }

  // One room for the corn, raised off the damp, with its door towards the field.
  void add_store() {
    BuildingPartLabel const label(m_desc, "store");
    const float half_x = m_store.half_x - k_eaves;
    const float half_z = m_store.half_z - k_eaves;
    const float x0 = m_store.x - half_x;
    const float x1 = m_store.x + half_x;
    const float rear = m_store.z - half_z;
    const float front = m_store.z + half_z;
    constexpr float k_wall = 0.022F;
    constexpr float k_socle = 0.036F;
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_desc.add_box({m_store.x, (k_plinth * 0.5F) - 0.01F, m_store.z},
                     {half_x + 0.034F, (k_plinth * 0.5F) + 0.01F, half_z + 0.034F},
                     m_dress.stone);
      m_desc.add_box({m_store.x, k_plinth * 0.25F, rear - 0.055F},
                     {0.105F, k_plinth * 0.25F, 0.034F},
                     m_dress.trim);
    }
    if (!standing()) {
      Dress::add_ruin(m_desc,
                      m_dress,
                      {.x0 = x0,
                       .x1 = x1,
                       .rear = rear,
                       .front = front,
                       .way_from = m_store.x - 0.07F,
                       .way_to = m_store.x + 0.07F,
                       .foot = k_plinth,
                       .low = 0.05F,
                       .high = 0.17F,
                       .socle = k_socle,
                       .thickness = k_wall,
                       .stone = 0.055F,
                       .seed = 211});
      return;
    }
    const float walls = m_dress.punic() ? m_store.top - 0.030F : m_store.top - 0.165F;
    const std::array way{
        Outline::Opening{m_store.x - 0.062F, m_store.x + 0.062F, k_plinth + 0.205F}};
    const Dress::Wall face{.x0 = x0,
                           .x1 = x1,
                           .foot = k_plinth,
                           .top = walls,
                           .face = rear,
                           .out = -1.0F,
                           .thickness = k_wall,
                           .openings = way};
    Dress::add_wall(m_desc, m_dress, face);
    Dress::add_surrounds(m_desc, m_dress, face, 0.017F);
    Dress::add_socle(m_desc, m_dress, face, k_socle, 0.007F);
    Dress::add_plank_door(
        m_desc, way[0], k_plinth, rear + (k_wall * 0.6F), -1.0F, m_dress.timber, 3);
    Dress::Wall back = face;
    back.face = front;
    back.out = 1.0F;
    back.openings = {};
    Dress::add_wall(m_desc, m_dress, back);
    Dress::add_socle(m_desc, m_dress, back, k_socle, 0.007F);
    for (const float side : {-1.0F, 1.0F}) {
      Dress::add_end_wall(m_desc,
                          m_dress,
                          {.face = side > 0.0F ? x1 : x0,
                           .out = side,
                           .rear = rear + k_wall,
                           .front = front - k_wall,
                           .foot = k_plinth,
                           .socle_top = k_plinth + k_socle,
                           .top = walls,
                           .thickness = k_wall,
                           .proud = 0.007F});
    }
    // Small lights high up under the eaves let the air go through the corn.
    const auto light = [&](float at, float wall, float out, int axis) {
      Dress::add_window(m_desc,
                        m_dress,
                        {.at = at,
                         .half = 0.026F,
                         .sill = k_plinth + 0.128F,
                         .top = k_plinth + 0.205F,
                         .face = wall,
                         .out = out,
                         .axis = axis,
                         .frame = 0.011F,
                         .proud = 0.013F});
    };
    for (const float side : {-1.0F, 1.0F}) {
      light(m_store.x + (side * half_x * 0.62F), rear, -1.0F, 2);
      light(m_store.x + (side * half_x * 0.45F), front, 1.0F, 2);
      light(m_store.z, side > 0.0F ? x1 : x0, side, 0);
    }
    if (m_dress.punic()) {
      Dress::add_terrace(m_desc,
                         m_dress,
                         {.x0 = x0,
                          .x1 = x1,
                          .rear = rear,
                          .front = front,
                          .deck = m_store.top - 0.030F,
                          .top = m_store.top,
                          .crown = 0.050F,
                          .flare = 0.024F,
                          .rear_flare = 0.024F,
                          .parapet = 0.022F,
                          .band = 0.024F});
    } else {
      add_store_roof(x0, x1, rear, front, walls);
    }
    for (int i = 0; i < 3; ++i) {
      add_market_amphora(
          m_desc,
          {x0 - 0.036F, 0.0F, m_store.z + (0.088F * static_cast<float>(i - 1))},
          k_clay,
          k_clay_dark,
          i == 1 ? 0.50F : 0.58F,
          m_dress.punic());
    }
  }

  void add_store_roof(float x0, float x1, float rear, float front, float walls) {
    const float rise = m_store.top - walls - 0.010F;
    constexpr float k_crown = 0.026F;
    for (const float side : {-1.0F, 1.0F}) {
      Dress::add_cornice(m_desc,
                         m_dress,
                         {.x0 = x0,
                          .x1 = x1,
                          .face = side > 0.0F ? front : rear,
                          .out = side,
                          .foot = walls - k_crown,
                          .height = k_crown,
                          .flare = 0.018F,
                          .depth = 0.012F,
                          .band = 0.018F});
    }
    // Its gables rise from the walls to the ridge.
    const float half = (front - rear) * 0.5F;
    const float at_wall = walls + (rise * k_eaves / (half + k_eaves));
    BuildingPartMaterial const plaster(m_desc, k_building_material_limewash);
    for (const float side : {-1.0F, 1.0F}) {
      const float wall = side > 0.0F ? x1 : x0;
      m_desc.add_palette_extrusion({{rear, walls - 0.004F},
                                    {front, walls - 0.004F},
                                    {front, at_wall},
                                    {m_store.z, walls + rise},
                                    {rear, at_wall}},
                                   {0, wall - (side * 0.022F), wall},
                                   k_lot_wall_slot);
    }
    add_pantile_roof(m_desc,
                     {.x0 = x0 - k_eaves,
                      .x1 = intact() ? x1 + k_eaves : m_store.x + 0.02F,
                      .eave_y = walls,
                      .front_z = front + k_eaves,
                      .rear_z = rear - k_eaves,
                      .rise = rise,
                      .tile = m_dress.tile,
                      .tile_light = m_dress.tile_light,
                      .tile_dark = m_dress.tile_dark,
                      .cover_pitch = 0.054F,
                      .scale = 0.27F});
  }

  void add_scarecrow() {
    if (!standing()) {
      return;
    }
    // The lot is drawn taller than it is broad.
    constexpr float k_wide = 0.72F;
    const auto at = [](float x, float y) {
      return k_scarecrow + QVector3D(x * k_wide, y, 0.0F);
    };
    {
      BuildingPartMaterial const wood(m_desc, k_building_material_wood);
      m_desc.add_box(at(0.0F, 0.12F), {0.0045F, 0.12F, 0.0045F}, m_dress.timber_dark);
      m_desc.add_box(
          at(0.0F, 0.178F), {0.076F * k_wide, 0.0045F, 0.0040F}, m_dress.timber_dark);
    }
    {
      // An old tunic with its sleeves drawn over the crossbar.
      BuildingPartMaterial const cloth(m_desc, k_building_material_cloth);
      BuildingOutline tunic{{-0.072F, 0.190F},
                            {-0.074F, 0.142F},
                            {-0.058F, 0.150F},
                            {-0.036F, 0.146F},
                            {-0.040F, 0.082F},
                            {-0.022F, 0.094F},
                            {-0.004F, 0.076F},
                            {0.016F, 0.092F},
                            {0.040F, 0.080F},
                            {0.036F, 0.148F},
                            {0.060F, 0.138F},
                            {0.074F, 0.150F},
                            {0.072F, 0.190F},
                            {0.018F, 0.200F},
                            {-0.018F, 0.200F}};
      for (QVector2D& point : tunic) {
        point = {k_scarecrow.x() + (point.x() * k_wide), k_scarecrow.y() + point.y()};
      }
      m_desc.add_extrusion(tunic,
                           {2, k_scarecrow.z() - 0.011F, k_scarecrow.z() + 0.011F},
                           m_dress.punic() ? k_indigo : k_madder);
    }
    BuildingPartMaterial const straw(m_desc, k_building_material_plant);
    m_desc.add_axial_mesh(
        straw_head, at(0.0F, 0.196F), at(0.0F, 0.268F), 0.050F * k_wide, k_straw);
  }

  // Sheaves stood on end against one another.
  void add_rick(const QVector3D& foot) {
    if (!standing()) {
      return;
    }
    constexpr int k_sheaves = 9;
    for (int i = 0; i < k_sheaves; ++i) {
      const float turn = 2.0F * std::numbers::pi_v<float> * static_cast<float>(i) /
                         static_cast<float>(k_sheaves);
      const QVector3D out(std::cos(turn), 0.0F, std::sin(turn));
      const float height = 0.253F + (0.052F * decay_hash(687 + i));
      const FarmMesh::Sheaf bundle{foot + (out * 0.091F),
                                   foot + (out * 0.030F) +
                                       QVector3D(0.0F, height, 0.0F),
                                   0.048F};
      bundle.add_to(m_desc,
                    k_grain * (0.86F + (0.22F * decay_hash(701 + i))),
                    m_dress.timber_dark);
    }
  }

  void add_threshing_floor() {
    const QVector3D middle(-0.60F, 0.0F, 0.69F);
    const auto up = [&](float y) {
      return middle + QVector3D(0.0F, y, 0.0F);
    };
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_desc.add_axial_mesh(threshing_floor, middle, up(0.062F), 0.225F, m_dress.stone);
    }
    if (!standing()) {
      return;
    }
    Dress::add_straw(m_desc, up(0.034F), {0.165F, 0.150F}, k_grain, 41);
    Dress::add_heap(
        m_desc, up(0.036F) + QVector3D(-0.050F, 0.0F, 0.030F), 0.092F, 0.085F, k_grain);
    for (int i = 0; i < 2; ++i) {
      const auto side = static_cast<float>(i);
      const QVector3D at =
          up(0.070F) + QVector3D(0.088F, 0.0F, -0.045F + (0.080F * side));
      const QVector3D along(0.030F - (0.050F * side), 0.004F, 0.092F);
      const FarmMesh::Sheaf bundle{at - along, at + along, 0.040F};
      bundle.add_to(m_desc, k_grain * (0.90F + (0.08F * side)), m_dress.timber_dark);
    }
    MarketGoodsPalette goods{};
    goods.burlap = k_sack;
    goods.rope = m_dress.timber_dark;
    for (int i = 0; i < 4; ++i) {
      const auto place = static_cast<float>(i);
      add_market_sack(
          m_desc,
          {-0.235F + (0.100F * std::min(place, 2.0F)) - (i == 3 ? 0.055F : 0.0F),
           i == 3 ? 0.075F : 0.0F,
           0.835F + (i == 1 ? 0.012F : 0.0F)},
          0.047F,
          0.112F,
          goods,
          k_grain,
          false,
          k_building_state_mask_intact);
    }
  }

  // The bucket hangs between two pillars over the curb.
  void add_well(const QVector3D& middle) {
    const auto up = [&](float y) {
      return middle + QVector3D(0.0F, y, 0.0F);
    };
    {
      BuildingPartMaterial const stone(m_desc, k_building_material_stone);
      m_desc.add_axial_mesh(Basin::curb, middle, up(0.150F), 0.105F, m_dress.trim);
    }
    Basin::add_round_pool(m_desc, up(0.108F), 0.105F, m_dress.trim * 0.22F);
    constexpr float k_apart = 0.138F;
    constexpr float k_top = 0.300F;
    for (const float side : {-1.0F, 1.0F}) {
      Dress::add_pillar(m_desc,
                        m_dress,
                        {.foot = middle + QVector3D(side * k_apart, 0.0F, 0.0F),
                         .half = 0.030F,
                         .top = standing() ? k_top : 0.16F,
                         .socle = 0.040F,
                         .crown = standing() ? 0.030F : 0.0F,
                         .flare = 0.012F});
    }
    if (!standing()) {
      return;
    }
    {
      BuildingPartMaterial const wood(m_desc, k_building_material_wood);
      m_desc.add_box(
          up(k_top + 0.044F), {k_apart + 0.040F, 0.014F, 0.014F}, m_dress.timber);
      m_desc.add_axial_mesh(Basin::strand,
                            up(k_top + 0.034F),
                            up(0.236F),
                            0.004F,
                            m_dress.timber_dark,
                            BuildingStateMask::Normal);
    }
    Basin::add_pail(m_desc, up(0.240F), 0.034F, m_dress.timber, m_dress.timber_dark);
  }

  // The ox cart that brings the sheaves in, its pole resting on the ground.
  void add_cart() {
    const QVector3D middle(-0.55F, 0.0F, 0.72F);
    constexpr float k_wheel = 0.085F;
    constexpr float k_bed = k_wheel + 0.045F;
    const auto at = [&](float x, float y, float z) {
      return middle + QVector3D(x, y, z);
    };
    if (!standing()) {
      BuildingPartMaterial const wood(m_desc, k_building_material_wood);
      m_desc.add_rotated_box(at(0.0F, 0.030F, 0.0F),
                             {0.17F, 0.016F, 0.12F},
                             {0.0F, 14.0F, 6.0F},
                             m_dress.timber_dark * 0.5F);
      return;
    }
    for (const float side : {-1.0F, 1.0F}) {
      add_cart_wheel(m_desc,
                     at(0.0F, k_wheel, side * 0.152F),
                     k_wheel,
                     m_dress.timber_dark,
                     k_iron);
    }
    {
      BuildingPartMaterial const wood(m_desc, k_building_material_wood);
      m_desc.add_box(
          at(0.0F, k_wheel, 0.0F), {0.013F, 0.013F, 0.150F}, m_dress.timber_dark);
      m_desc.add_box(at(0.02F, k_bed, 0.0F), {0.185F, 0.012F, 0.120F}, m_dress.timber);
      // Its sides lean out, higher behind than before.
      for (const float side : {-1.0F, 1.0F}) {
        m_desc.add_extrusion(
            {{middle.x() - 0.165F, k_bed},
             {middle.x() + 0.205F, k_bed},
             {middle.x() + 0.225F, k_bed + 0.085F},
             {middle.x() - 0.150F, k_bed + 0.055F}},
            {2, middle.z() + (side * 0.118F), middle.z() + (side * 0.128F)},
            m_dress.timber_light);
      }
      m_desc.add_extrusion({{middle.x() - 0.36F, 0.008F},
                            {middle.x() - 0.34F, 0.030F},
                            {middle.x() - 0.13F, k_bed + 0.012F},
                            {middle.x() - 0.13F, k_bed - 0.014F}},
                           {2, middle.z() - 0.011F, middle.z() + 0.011F},
                           m_dress.timber);
    }
    for (int i = 0; i < 5; ++i) {
      const float across =
          i < 3 ? 0.078F * static_cast<float>(i - 1) : (i == 3 ? -0.039F : 0.039F);
      const QVector3D load = at(0.02F, i < 3 ? k_bed + 0.050F : k_bed + 0.112F, across);
      const QVector3D along(
          i % 2 == 0 ? 0.165F : -0.155F, 0.004F, 0.018F * (decay_hash(611 + i) - 0.5F));
      const FarmMesh::Sheaf bundle{load - along, load + along, 0.045F};
      bundle.add_to(m_desc,
                    k_grain * (0.90F + (0.18F * decay_hash(631 + i))),
                    m_dress.timber_dark);
    }
  }

  void add_burnt_ground() {
    add_scorch_patch(m_desc,
                     ScorchPatch{.center = QVector3D(-0.08F, 0.0F, -0.2F),
                                 .radius = 0.55F,
                                 .ground_y = 0.05F,
                                 .count = 6,
                                 .seed = 331});
    add_charred_beams(m_desc,
                      CharredBeams{.center = QVector3D(m_store.x, 0.0F, m_store.z),
                                   .extent = QVector3D(0.24F, 0.0F, 0.14F),
                                   .timber = m_dress.timber_dark * 0.5F,
                                   .ground_y = k_plinth,
                                   .length = 0.4F,
                                   .radius = 0.013F,
                                   .count = 4,
                                   .seed = 353});
  }

  LotParts m_parts;
  BuildingArchetypeDesc& m_desc;
  const Dress::Style& m_dress;
  BuildingState m_state;
  const Lot::Store& m_store;
};

} // namespace

auto build_farm_desc(const Dress::Style& style,
                     BuildingState state,
                     int stage) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(style.punic() ? "carthage" : "roman") +
                             "_farm_stage_" + std::to_string(stage));
  FarmBuilder(desc, style, state).build(stage);
  return desc;
}

} // namespace Render::GL
