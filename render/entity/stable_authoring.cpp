#include "render/entity/stable_authoring.h"

#include <QVector3D>

#include <array>
#include <cmath>
#include <string>

#include "game/visuals/town_layout.h"
#include "render/entity/basin.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/farm_meshes.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_lot.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/entity/town_roof.h"

namespace Render::GL {
namespace {

namespace Lot = Game::Visuals::Town::StableLot;

constexpr float k_half = Lot::k_stalls.half_x;
constexpr float k_rear = Lot::k_stalls.z - Lot::k_stalls.half_z;
constexpr float k_front = Lot::k_stalls.z + Lot::k_stalls.half_z;
constexpr float k_top = Lot::k_stalls.top;
constexpr float k_yard = Lot::k_yard;
constexpr float k_wall = 0.08F;
constexpr float k_roof_front = k_front + 0.13F;
constexpr float k_roof_rear = k_rear - 0.03F;

// The doors to the stalls. The lower leaf is shut and the upper one stands open.
constexpr std::array k_doors{-0.80F, 0.0F, 0.80F};
constexpr float k_door_half = 0.22F;
constexpr float k_between_doors = 0.40F;
constexpr float k_leaf_top = 0.40F;
constexpr float k_door_top = 0.72F;

constexpr QVector3D k_void{0.11F, 0.095F, 0.08F};
constexpr QVector3D k_straw{0.80F, 0.68F, 0.40F};
constexpr QVector3D k_straw_dark{0.58F, 0.47F, 0.29F};
constexpr QVector3D k_straw_trodden{0.66F, 0.55F, 0.33F};
constexpr QVector3D k_water{0.25F, 0.46F, 0.58F};
constexpr QVector3D k_iron{0.22F, 0.21F, 0.20F};
constexpr QVector3D k_charred{0.15F, 0.12F, 0.10F};

class StableBuilder {
public:
  StableBuilder(BuildingArchetypeDesc& desc,
                const StableLook& look,
                BuildingState state)
      : m_parts(desc)
      , m_desc(desc)
      , m_look(look)
      , m_state(state) {}

  void build() {
    add_yard();
    add_trough();
    if (m_state == BuildingState::Destroyed) {
      add_stumps();
    } else {
      add_walls();
      for (std::size_t door = 0; door < k_doors.size(); ++door) {
        add_door(k_doors[door], static_cast<int>(door));
      }
      add_roof();
      add_hay();
    }
    if (intact()) {
      for (const float side : {-1.0F, 1.0F}) {
        add_painted_horse(QVector3D(side * k_between_doors, 0.565F, k_front), -side);
        add_tack(side * k_between_doors);
      }
    }
    add_ruin_dressing(m_desc,
                      RuinDressing{.center = QVector3D(0.0F, 0.0F, -0.7F),
                                   .extent = QVector3D(1.15F, 0.0F, 0.6F),
                                   .stone = m_look.stone,
                                   .stone_dark = m_look.stone_dark,
                                   .timber = m_look.timber_dark,
                                   .ground_y = k_yard,
                                   .apron_y = k_yard + 0.01F,
                                   .scale = 1.0F,
                                   .seed = 877});
  }

private:
  [[nodiscard]] auto intact() const -> bool { return m_state == BuildingState::Normal; }

  void lie(const QVector3D& centre,
           const QVector3D& half,
           const QVector3D& euler,
           const QVector3D& color) {
    m_desc.add_rotated_box(centre, half, euler, color);
  }

  void add_yard() {
    BuildingPartLabel const label(m_desc, "yard");
    constexpr float k_pad = MarketLot::k_half - 0.03F;
    m_parts.box(-k_pad, k_pad, 0.0F, k_yard, k_rear + 0.02F, k_pad, m_look.earth);
    // A kerb down either side keeps the straw in.
    for (const float side : {-1.0F, 1.0F}) {
      constexpr int k_stones = 6;
      constexpr float k_length = (k_pad - k_front) / k_stones;
      for (int i = 0; i < k_stones; ++i) {
        const float from = k_front + (k_length * static_cast<float>(i));
        const float x = side * (k_pad - 0.030F);
        m_parts.box(x - 0.035F,
                    x + 0.035F,
                    0.0F,
                    k_yard + 0.022F,
                    from + 0.004F,
                    from + k_length - 0.004F,
                    weathered(m_look.stone, i + (side > 0.0F ? 31 : 11), 0.08F));
      }
    }
    // Bedding trodden out of every stall.
    BuildingPartMaterial const straw(m_desc, k_building_material_plant);
    int patch = 0;
    for (const float door : k_doors) {
      strew(door - 0.04F, k_front + 0.10F, 0.25F, patch++);
      strew(door + 0.15F, k_front + 0.27F, 0.19F, patch++);
      strew(door - 0.10F, k_front + 0.45F, 0.12F, patch++);
    }
  }

  // Each patch lies a hair above the one before, so that none fights another.
  void strew(float x, float z, float radius, int patch) {
    const float lift = 0.0035F + (0.0015F * static_cast<float>(patch));
    m_parts.post(
        x,
        z,
        k_yard,
        k_yard + lift,
        radius,
        weathered(patch % 3 == 0 ? k_straw_dark : k_straw_trodden, patch, 0.06F));
  }

  void add_walls() {
    BuildingPartLabel const label(m_desc, "stalls");
    const float inner = k_half - k_wall;
    m_parts.box(
        -inner, inner, k_yard, k_top, k_rear + k_wall, k_front - k_wall, k_void);
    wall(-k_half, k_half, 0.0F, k_top, k_rear, k_rear + k_wall);
    wall(-k_half, -inner, 0.0F, k_top, k_rear + k_wall, k_front);
    wall(inner,
         k_half,
         0.0F,
         intact() ? k_top : k_top * 0.55F,
         k_rear + k_wall,
         k_front);
    // The front between its doors, painted up to where the horses rub against it.
    float from = -inner;
    for (const float door : k_doors) {
      front(from, door - k_door_half);
      wall(door - k_door_half,
           door + k_door_half,
           k_door_top,
           k_top,
           k_front - k_wall,
           k_front);
      from = door + k_door_half;
    }
    front(from, inner);
  }

  void front(float x0, float x1) {
    wall(x0, x1, 0.0F, k_top, k_front - k_wall, k_front);
    m_parts.slot(
        x0, x1, k_yard, k_yard + 0.28F, k_front, k_front + 0.010F, k_lot_accent_slot);
  }

  void wall(float x0, float x1, float y0, float y1, float z0, float z1) {
    m_parts.slot(x0, x1, y0, y1, z0, z1, k_lot_wall_slot, k_building_material_limewash);
  }

  void add_door(float x, int salt) {
    BuildingPartLabel const label(m_desc, "stall_door");
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    for (const float side : {-1.0F, 1.0F}) {
      const float jamb = x + (side * k_door_half);
      m_parts.box(jamb - 0.022F,
                  jamb + 0.022F,
                  k_yard,
                  k_door_top,
                  k_front - 0.05F,
                  k_front + 0.022F,
                  m_look.timber_dark);
    }
    m_parts.box(x - k_door_half - 0.05F,
                x + k_door_half + 0.05F,
                k_door_top,
                k_door_top + 0.055F,
                k_front - 0.05F,
                k_front + 0.030F,
                m_look.timber_dark);
    if (!intact() && salt == 2) {
      return;
    }
    constexpr int k_planks = 5;
    constexpr float k_plank = 2.0F * k_door_half / k_planks;
    for (int i = 0; i < k_planks; ++i) {
      const float from = x - k_door_half + (k_plank * static_cast<float>(i));
      m_parts.box(from + 0.003F,
                  from + k_plank - 0.003F,
                  k_yard + 0.02F,
                  k_leaf_top,
                  k_front - 0.035F,
                  k_front - 0.005F,
                  weathered(m_look.timber, (salt * 9) + i, 0.10F));
    }
    for (const float y : {0.10F, 0.33F}) {
      m_parts.box(x - k_door_half + 0.02F,
                  x + k_door_half - 0.02F,
                  y - 0.018F,
                  y + 0.018F,
                  k_front - 0.005F,
                  k_front + 0.012F,
                  m_look.timber_light);
    }
    lie(QVector3D(x, 0.215F, k_front + 0.002F),
        QVector3D(0.205F, 0.016F, 0.008F),
        QVector3D(0.0F, 0.0F, salt == 1 ? -26.0F : 26.0F),
        m_look.timber_light);
    m_parts.box(x - k_door_half,
                x + k_door_half,
                k_leaf_top,
                k_leaf_top + 0.022F,
                k_front - 0.045F,
                k_front + 0.012F,
                m_look.timber_dark);
    if (salt != 1 && intact()) {
      // A saddle cloth airs over the leaf.
      const float aside = salt == 0 ? 0.05F : -0.06F;
      m_parts.slot(x + aside - 0.12F,
                   x + aside + 0.12F,
                   0.20F,
                   k_leaf_top + 0.030F,
                   k_front + 0.013F,
                   k_front + 0.022F,
                   k_lot_cloth_slot,
                   k_building_material_cloth);
      m_parts.slot(x + aside - 0.12F,
                   x + aside + 0.12F,
                   k_leaf_top + 0.022F,
                   k_leaf_top + 0.031F,
                   k_front - 0.045F,
                   k_front + 0.022F,
                   k_lot_cloth_slot,
                   k_building_material_cloth);
    }
  }

  void add_roof() {
    BuildingPartLabel const label(m_desc, "stable_roof");
    const float right = intact() ? k_half : 0.30F;
    if (m_look.tiled_roof) {
      add_pantile_roof(m_desc,
                       PantileRoof{.x0 = -k_half,
                                   .x1 = right,
                                   .eave_y = k_top,
                                   .front_z = k_roof_front,
                                   .rear_z = k_roof_rear,
                                   .rise = Lot::k_stalls.rise,
                                   .tile = m_look.tile,
                                   .tile_light = m_look.tile_light,
                                   .tile_dark = m_look.tile_dark,
                                   .cover_pitch = 0.20F});
      gable(-k_half, -k_half + k_wall);
      if (intact()) {
        gable(k_half - k_wall, k_half);
        for (const float side : {-1.0F, 1.0F}) {
          add_horse_head(QVector3D(side * (k_half - 0.11F),
                                   k_top + Lot::k_stalls.rise + 0.04F,
                                   (k_roof_front + k_roof_rear) * 0.5F),
                         side * 90.0F,
                         0.62F,
                         m_look.tile_light,
                         k_building_material_ceramic);
        }
      }
    } else {
      add_terrace(right);
    }
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    // Rafters carry the eave out over the doors.
    constexpr int k_rafters = 9;
    for (int i = 0; i < k_rafters; ++i) {
      const float x =
          -k_half + 0.10F +
          ((2.0F * k_half - 0.20F) * static_cast<float>(i) / (k_rafters - 1));
      if (x > right) {
        m_parts.box(x - 0.02F,
                    x + 0.02F,
                    k_top + 0.002F,
                    k_top + 0.040F,
                    k_rear + 0.05F,
                    k_front - 0.01F,
                    k_charred * (0.9F + (0.5F * decay_hash(i + 19))));
        continue;
      }
      m_parts.box(x - 0.018F,
                  x + 0.018F,
                  k_top - 0.045F,
                  k_top - 0.006F,
                  k_front,
                  m_look.tiled_roof ? k_roof_front - 0.02F : k_front + 0.07F,
                  m_look.timber_dark);
    }
    if (intact()) {
      m_desc.add_palette_box(QVector3D(0.0F, k_door_top + 0.125F, k_front + 0.008F),
                             QVector3D(0.17F, 0.045F, 0.008F),
                             k_lot_team_slot);
    }
  }

  void gable(float x0, float x1) {
    m_parts.gable(x0,
                  x1,
                  k_top,
                  Lot::k_stalls.rise,
                  k_roof_rear,
                  k_roof_front,
                  k_lot_wall_slot,
                  k_building_material_limewash);
  }

  // A flat roof with a parapet, where the fodder dries.
  void add_terrace(float right) {
    constexpr float k_deck = k_top + 0.03F;
    constexpr float k_parapet = 0.12F;
    m_parts.box(-k_half, right, k_top, k_deck, k_rear, k_front + 0.02F, m_look.deck);
    wall(-k_half, right, k_deck, k_deck + k_parapet, k_front - 0.05F, k_front + 0.02F);
    wall(-k_half, right, k_deck, k_deck + k_parapet, k_rear, k_rear + 0.07F);
    wall(-k_half,
         -k_half + 0.07F,
         k_deck,
         k_deck + k_parapet,
         k_rear + 0.07F,
         k_front - 0.05F);
    m_parts.slot(-k_half,
                 right,
                 k_top - 0.055F,
                 k_top - 0.010F,
                 k_front,
                 k_front + 0.012F,
                 k_lot_accent_slot);
    if (!intact()) {
      return;
    }
    wall(k_half - 0.07F,
         k_half,
         k_deck,
         k_deck + k_parapet,
         k_rear + 0.07F,
         k_front - 0.05F);
    for (const float side : {-1.0F, 1.0F}) {
      add_horse_head(
          QVector3D(side * (k_half - 0.10F), k_deck + k_parapet, k_front - 0.03F),
          0.0F,
          0.75F,
          m_look.stone,
          k_building_material_stone);
    }
    // Turn the cut ends alternately towards the two parapets. Keep the
    // bundles clear of the horse heads even at the ends of the terrace.
    for (int row = 0; row < 2; ++row) {
      float const z = k_rear + .29F + .36F * static_cast<float>(row);
      for (int i = 0; i < 4; ++i) {
        float const x = -.86F + .54F * static_cast<float>(i) + .08F * row;
        float const direction = (i + row) % 2 == 0 ? 1.F : -1.F;
        QVector3D const center(x, k_deck + .079F, z);
        QVector3D const axis(.25F * direction, 0, .026F * (i % 2 == 0 ? 1.F : -1.F));
        FarmMesh::Sheaf const sheaf{center - axis, center + axis, .087F};
        sheaf.add_to(m_desc, weathered(k_straw, i + row * 9, .09F), m_look.timber_dark);
      }
    }
  }

  void add_stumps() {
    BuildingPartLabel const label(m_desc, "stalls");
    constexpr int k_strips = 6;
    constexpr float k_strip = 2.0F * k_half / k_strips;
    for (int strip = 0; strip < k_strips; ++strip) {
      const float x0 = -k_half + (k_strip * static_cast<float>(strip));
      wall(x0,
           x0 + k_strip,
           0.0F,
           k_yard + 0.14F + (0.36F * decay_hash(strip + 30)),
           k_rear,
           k_rear + k_wall);
    }
    for (const float side : {-1.0F, 1.0F}) {
      const float x = side * (k_half - (k_wall * 0.5F));
      wall(x - (k_wall * 0.5F),
           x + (k_wall * 0.5F),
           0.0F,
           k_yard + 0.22F,
           k_rear + k_wall,
           k_front);
    }
  }

  // Bundled fodder drying around the fork.
  void add_hay() {
    BuildingPartLabel const label(m_desc, "hay");
    constexpr auto k_hay = Lot::k_hay;
    {
      BuildingPartMaterial const straw(m_desc, k_building_material_plant);
      QVector3D const center(k_hay.x, k_yard, k_hay.z);
      for (int i = 0; i < 6; ++i) {
        float const angle = static_cast<float>(i) * 1.04719755F;
        QVector3D const radial(std::cos(angle), 0, std::sin(angle));
        FarmMesh::Sheaf const sheaf{center + radial * .119F,
                                    center + radial * .052F +
                                        QVector3D(0, .29F + .05F * decay_hash(i), 0),
                                    .069F};
        sheaf.add_to(m_desc, weathered(k_straw, 91 + i, .10F), m_look.timber_dark);
      }
    }
    if (!intact()) {
      return;
    }
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    const QVector3D tines(k_hay.x + 0.05F, k_hay.top - 0.05F, k_hay.z + 0.06F);
    const QVector3D grip(k_hay.x + 0.20F, k_hay.top + 0.36F, k_hay.z + 0.16F);
    m_parts.cylinder(tines, grip, 0.010F, m_look.timber_light);
    for (const float side : {-1.0F, 0.0F, 1.0F}) {
      m_parts.cylinder(tines,
                       tines + QVector3D(-0.03F, -0.11F, side * 0.035F),
                       0.006F,
                       m_look.timber_dark);
    }
  }

  // Water runs from the mouth of a horse into the trough.
  void add_trough() {
    BuildingPartLabel const label(m_desc, "trough");
    BuildingPartMaterial const stone(m_desc, k_building_material_stone);
    constexpr auto k_trough = Lot::k_trough;
    constexpr float x0 = k_trough.x - k_trough.half_x;
    constexpr float z0 = k_trough.z - k_trough.half_z;
    constexpr float z1 = k_trough.z + k_trough.half_z;
    Basin::add_trough(m_desc,
                      {k_trough.x, 0, k_trough.z},
                      {k_trough.half_x, k_trough.top * .5F, k_trough.half_z},
                      m_look.stone,
                      k_water,
                      BuildingStateMask::All,
                      .035F);
    if (m_state == BuildingState::Destroyed) {
      return;
    }
    constexpr float k_pillar = 0.075F;
    constexpr float k_pillar_top = 0.44F;
    m_parts.box(k_trough.x - k_pillar,
                k_trough.x + k_pillar,
                0.0F,
                k_pillar_top,
                z0 - (2.0F * k_pillar),
                z0,
                m_look.stone);
    m_parts.box(k_trough.x - k_pillar - 0.015F,
                k_trough.x + k_pillar + 0.015F,
                k_pillar_top,
                k_pillar_top + 0.03F,
                z0 - (2.0F * k_pillar) - 0.015F,
                z0 + 0.015F,
                m_look.stone_shade);
    const QVector3D spout(k_trough.x, k_pillar_top + 0.03F, z0 - 0.06F);
    add_horse_head(spout, 0.0F, 0.95F, m_look.stone, k_building_material_stone);
    if (!intact()) {
      return;
    }
    BuildingPartMaterial const metal(m_desc, k_building_material_metal);
    m_desc.add_axial_mesh(Basin::strand,
                          spout + QVector3D(0, .10F, .156F),
                          {k_trough.x, k_trough.top * .74F, z0 + .185F},
                          .010F,
                          k_water * 1.5F);
    m_parts.post(x0 - .09F, z1 - .07F, k_yard + .03F, k_yard + .045F, .039F, k_iron);
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    QVector3D const foot(x0 - .09F, k_yard, z1 - .07F);
    m_desc.add_axial_mesh(
        Basin::tub, foot, foot + QVector3D(0, .095F, 0), .045F, m_look.timber);
  }

  // A carved horse's head on its neck. It looks along z, turned by so many degrees.
  void add_horse_head(const QVector3D& foot,
                      float yaw,
                      float size,
                      const QVector3D& color,
                      int material) {
    BuildingPartMaterial const carved(m_desc, material);
    const float radians = yaw * 3.14159265F / 180.0F;
    const auto at = [&](float ahead, float up, float aside = 0.0F) {
      return foot +
             (QVector3D((std::sin(radians) * ahead) + (std::cos(radians) * aside),
                        up,
                        (std::cos(radians) * ahead) - (std::sin(radians) * aside)) *
              size);
    };
    const auto piece = [&](const QVector3D& centre,
                           const QVector3D& half,
                           float pitch,
                           const QVector3D& tone) {
      lie(centre, half * size, QVector3D(pitch, yaw, 0.0F), tone);
    };
    piece(at(-0.005F, 0.06F), QVector3D(0.040F, 0.080F, 0.062F), 14.0F, color);
    piece(at(0.030F, 0.145F), QVector3D(0.035F, 0.065F, 0.046F), 28.0F, color);
    piece(at(0.095F, 0.175F), QVector3D(0.032F, 0.036F, 0.072F), 34.0F, color * 1.04F);
    piece(at(0.150F, 0.128F), QVector3D(0.026F, 0.027F, 0.032F), 34.0F, color * 0.94F);
    // The mane stands like a brush.
    piece(at(-0.050F, 0.115F), QVector3D(0.012F, 0.105F, 0.018F), 20.0F, color * 0.72F);
    for (const float side : {-1.0F, 1.0F}) {
      m_desc.add_cone(at(0.045F, 0.205F, side * 0.020F),
                      at(0.035F, 0.262F, side * 0.026F),
                      0.013F * size,
                      color);
      piece(at(0.090F, 0.192F, side * 0.031F),
            QVector3D(0.004F, 0.007F, 0.009F),
            34.0F,
            color * 0.35F);
    }
  }

  // A horse at a trot on the plaster, for whoever cannot read.
  void add_painted_horse(const QVector3D& centre, float way) {
    BuildingPartLabel const label(m_desc, "painted_horse");
    const auto stroke =
        [&](float x, float y, float half_x, float half_y, float degrees) {
          lie(centre + QVector3D(x * way, y, 0.003F),
              QVector3D(half_x, half_y, 0.003F),
              QVector3D(0.0F, 0.0F, degrees * way),
              m_look.paint);
        };
    stroke(0.0F, 0.0F, 0.080F, 0.032F, 3.0F);
    stroke(-0.062F, 0.006F, 0.034F, 0.036F, 12.0F);
    stroke(0.090F, 0.046F, 0.050F, 0.021F, 56.0F);
    stroke(0.128F, 0.082F, 0.034F, 0.013F, -38.0F);
    stroke(0.100F, 0.108F, 0.012F, 0.004F, 70.0F);
    // One foreleg lifted, the others under him.
    stroke(0.085F, -0.030F, 0.036F, 0.008F, -22.0F);
    stroke(0.112F, -0.066F, 0.026F, 0.006F, -110.0F);
    stroke(0.056F, -0.076F, 0.052F, 0.008F, 98.0F);
    stroke(-0.066F, -0.070F, 0.050F, 0.009F, 78.0F);
    stroke(-0.094F, -0.066F, 0.050F, 0.008F, 116.0F);
    stroke(-0.118F, 0.010F, 0.044F, 0.008F, 58.0F);
  }

  // A saddle and a bridle on their pegs, under the painting.
  void add_tack(float x) {
    BuildingPartLabel const label(m_desc, "tack");
    {
      BuildingPartMaterial const timber(m_desc, k_building_material_wood);
      m_parts.cylinder(QVector3D(x, 0.355F, k_front),
                       QVector3D(x, 0.355F, k_front + 0.085F),
                       0.012F,
                       m_look.timber_dark);
    }
    BuildingPartMaterial const leather(m_desc, k_building_material_leather);
    lie(QVector3D(x, 0.378F, k_front + 0.045F),
        QVector3D(0.060F, 0.014F, 0.040F),
        QVector3D(0.0F, 0.0F, 0.0F),
        m_look.leather);
    for (const float side : {-1.0F, 1.0F}) {
      lie(QVector3D(x + (side * 0.066F), 0.330F, k_front + 0.045F),
          QVector3D(0.010F, 0.055F, 0.038F),
          QVector3D(0.0F, 0.0F, side * 14.0F),
          m_look.leather * 0.88F);
      for (const float end : {0.014F, 0.076F}) {
        m_desc.add_cone(QVector3D(x + (side * 0.042F), 0.388F, k_front + end),
                        QVector3D(x + (side * 0.056F), 0.428F, k_front + end),
                        0.012F,
                        m_look.leather * 1.12F);
      }
    }
  }

  LotParts m_parts;
  BuildingArchetypeDesc& m_desc;
  const StableLook& m_look;
  BuildingState m_state;
};

} // namespace

auto roman_stable_look() -> const StableLook& {
  namespace Palette = Roman::BuildingPalette;
  static const StableLook k_look{
      .name_prefix = "roman_stable_variant_",
      .tiled_roof = true,
      .stone = Palette::k_limestone,
      .stone_shade = Palette::k_limestone_shade,
      .stone_dark = Palette::k_limestone_dark,
      .timber = Palette::k_cedar,
      .timber_light = Palette::k_cedar_light,
      .timber_dark = Palette::k_cedar_dark,
      .tile = Palette::k_terracotta,
      .tile_light = Palette::k_terracotta_light,
      .tile_dark = Palette::k_terracotta_dark,
      .deck = Palette::k_cedar_light,
      .earth = Palette::k_earth_light * 1.18F,
      .leather = QVector3D(0.40F, 0.23F, 0.13F),
      .paint = Palette::k_terracotta_dark,
  };
  return k_look;
}

auto carthage_stable_look() -> const StableLook& {
  namespace Palette = Carthage::BuildingPalette;
  static const StableLook k_look{
      .name_prefix = "carthage_stable_variant_",
      .tiled_roof = false,
      .stone = Palette::k_sandstone,
      .stone_shade = Palette::k_sandstone_shade,
      .stone_dark = Palette::k_sandstone_dark,
      .timber = Palette::k_wood,
      .timber_light = Palette::k_wood_light,
      .timber_dark = Palette::k_wood_dark,
      .tile = Palette::k_brick,
      .tile_light = Palette::k_sandstone,
      .tile_dark = Palette::k_brick_dark,
      .deck = Palette::k_plaster_shade,
      .earth = Palette::k_earth_light * 1.30F,
      .leather = QVector3D(0.44F, 0.25F, 0.14F),
      .paint = Palette::k_teal_dark,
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
