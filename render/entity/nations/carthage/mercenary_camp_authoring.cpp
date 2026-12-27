#include "render/entity/nations/carthage/mercenary_camp_authoring.h"

#include <QVector3D>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "render/entity/armoury.h"
#include "render/entity/basin.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_outlines.h"
#include "render/entity/camp_hearth.h"
#include "render/entity/camp_tents.h"
#include "render/entity/market_lot.h"
#include "render/entity/mercenary_camp_layout.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/pottery.h"
#include "render/entity/town_dress.h"
#include "render/entity/turned_profile.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL::Carthage {
namespace {

using namespace Render::GL::MercenaryCamp;
namespace Pal = BuildingPalette;

constexpr auto k_intact = k_building_state_mask_intact;
constexpr auto k_normal = BuildingStateMask::Normal;
constexpr float k_deg = 180.0F / std::numbers::pi_v<float>;

constexpr QVector3D k_earth{0.53F, 0.44F, 0.31F};
constexpr QVector3D k_sand{0.72F, 0.62F, 0.45F};
constexpr QVector3D k_canvas{0.84F, 0.77F, 0.62F};
constexpr QVector3D k_hide{0.50F, 0.35F, 0.22F};
constexpr QVector3D k_hide_dark{0.33F, 0.23F, 0.15F};
constexpr QVector3D k_goat_hair{0.20F, 0.16F, 0.14F};
constexpr QVector3D k_ochre{0.68F, 0.47F, 0.24F};
constexpr QVector3D k_madder{0.50F, 0.15F, 0.11F};
constexpr QVector3D k_shadow{0.085F, 0.068F, 0.055F};
constexpr QVector3D k_straw{0.80F, 0.68F, 0.40F};
constexpr QVector3D k_silver{0.80F, 0.80F, 0.78F};

// Leave two lower panels open towards the campfire. On a vertical axial mesh
// the starting meridian is +Z, increasing towards +X.
auto tent_cover() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("camp/cover"), [] {
        constexpr std::array<ProfileRing, 6> rings{{
            {0, 1},
            {.06F, .98F},
            {.44F, .54F},
            {.52F, .45F},
            {.80F, .18F},
            {1, .03F},
        }};
        auto cloth = turned_profile(rings, 16, false);
        return cloth->clone_with_filtered_indices(
            [](unsigned i, unsigned j, unsigned k, const auto& vertices) {
              auto const in_door = [&](unsigned index) {
                auto const& uv = vertices[index].tex_coord;
                return uv[1] <= .44F && uv[0] >= 13.F / 16.F && uv[0] <= 15.F / 16.F;
              };
              return in_door(i) && in_door(j) && in_door(k);
            });
      });
  return mesh;
}

auto tent_border() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("camp/border"), [] {
        constexpr std::array<ProfileRing, 2> rings{{{0, .548F}, {1, .458F}}};
        return turned_profile(rings, 16, false);
      });
  return mesh;
}

auto tent_lining() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("camp/lining"), [] {
        constexpr std::array<ProfileRing, 4> rings{{
            {0, 1},
            {.48F, .53F},
            {.85F, .17F},
            {1, .02F},
        }};
        return turned_profile(rings, 16);
      });
  return mesh;
}

// Coins as they are poured out: a flat heap that runs out thin.
auto coin_heap() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("camp/coins"), [] {
        constexpr std::array<ProfileRing, 5> rings{{
            {0, 1},
            {.18F, .90F},
            {.58F, .55F},
            {.88F, .24F},
            {1, .03F},
        }};
        return turned_profile(rings, 11);
      });
  return mesh;
}

auto log_seat() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("camp/log"), [] {
        constexpr std::array<ProfileRing, 6> rings{{
            {0, .86F},
            {.03F, 1},
            {.40F, .95F},
            {.72F, 1},
            {.97F, .97F},
            {1, .84F},
        }};
        return turned_profile(rings, 12);
      });
  return mesh;
}

auto basket_seat() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("camp/basket"), [] {
        constexpr std::array<ProfileRing, 8> rings{{
            {0, .97F},
            {.08F, 1},
            {.17F, .96F},
            {.41F, .92F},
            {.45F, .89F},
            {.50F, .91F},
            {.94F, .77F},
            {1, .70F},
        }};
        return turned_profile(rings, 12);
      });
  return mesh;
}

auto basket_binding() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("camp/basket_binding"), [] {
        constexpr std::array<ProfileRing, 4> rings{{
            {0, .93F},
            {.17F, 1},
            {.78F, .99F},
            {1, .90F},
        }};
        return turned_profile(rings, 12, false);
      });
  return mesh;
}

// The straw a slinger aims at, bound tighter towards its middle.
auto target() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("camp/target"), [] {
        constexpr std::array<ProfileRing, 7> rings{{
            {0, .90F},
            {.22F, 1},
            {.62F, .98F},
            {.84F, .80F},
            {.90F, .52F},
            {1, .40F},
            {1, .04F},
        }};
        return turned_profile(rings, 18);
      });
  return mesh;
}

class CampBuilder {
public:
  CampBuilder(BuildingArchetypeDesc& desc, BuildingState state)
      : m_desc(desc)
      , m_dress(Dress::carthage_style())
      , m_state(state) {}

  void build() {
    add_ground();
    add_stakes();
    add_pavilion();
    add_gallic_tent();
    add_numidian_hut();
    add_iberian_tent();
    add_campfire();
    add_horse_line();
    add_ranges();
  }

private:
  [[nodiscard]] auto standing() const -> bool {
    return m_state != BuildingState::Destroyed;
  }
  [[nodiscard]] auto intact() const -> bool { return m_state == BuildingState::Normal; }

  // Earth trodden bare, with no straight edge anywhere.
  void add_ground() {
    BuildingPartLabel const label(m_desc, "ground");
    BuildingPartMaterial const earth(m_desc, k_building_material_stone);
    constexpr int k_points = 40;
    BuildingOutline rim;
    for (int i = 0; i < k_points; ++i) {
      const float turn =
          2.0F * std::numbers::pi_v<float> * static_cast<float>(i) / k_points;
      const float c = std::cos(turn);
      const float s = std::sin(turn);
      // A square with its corners rounded off, worn a little further here and there.
      const float square =
          1.0F /
          std::pow(std::pow(std::abs(c), 4.0F) + std::pow(std::abs(s), 4.0F), 0.25F);
      const float worn = 0.965F + (0.035F * std::sin((turn * 5.0F) + 1.1F));
      rim.emplace_back(c * square * worn * (k_half_x - 0.15F),
                       s * square * worn * (k_front_z - 0.10F));
    }
    m_desc.add_extrusion(rim, {1, -0.10F, 0.018F}, k_earth);
    const auto disc = [&](const QVector3D& at, float radius, float top) {
      BuildingOutline ring =
          Outline::arc({at.x(), at.z()}, {radius, radius}, 0.0F, 345.0F, 23);
      m_desc.add_extrusion(ring, {1, -0.05F, top}, k_sand);
    };
    disc(k_brawl_ring, k_brawl_radius + 0.14F, 0.036F);
  }

  // Crossed stakes close the back and both flanks.
  void add_stakes() {
    BuildingPartLabel const label(m_desc, "stakes");
    const float lost = intact() ? 0.0F : (standing() ? 0.20F : 0.75F);
    constexpr float k_top = 0.92F;
    constexpr float k_side = k_half_x - 0.10F;
    const auto run = [&](const QVector2D& from, const QVector2D& to, int seed) {
      Camp::add_palisade(m_desc,
                         {.from = from,
                          .to = to,
                          .foot = -0.02F,
                          .top = k_top,
                          .radius = 0.085F,
                          .timber = Pal::k_palisade,
                          .rail = m_dress.timber_dark,
                          .seed = seed,
                          .lost = lost});
    };
    run({-k_side, k_back_z}, {k_side, k_back_z}, 40);
    for (const float side : {-1.0F, 1.0F}) {
      run({side * k_side, k_back_z},
          {side * k_side, k_flank_z},
          side > 0.0F ? 140 : 240);
      for (const float z : {k_back_z, k_flank_z}) {
        Dress::add_pillar(m_desc,
                          m_dress,
                          {.foot = {side * k_side, 0.0F, z},
                           .half = 0.20F,
                           .top = standing() ? 0.92F : 0.45F,
                           .socle = 0.18F,
                           .crown = standing() ? 0.16F : 0.0F,
                           .flare = 0.07F});
      }
    }
  }

  // The paymaster sits under a canopy in his master's colours, open to the fire.
  void add_pavilion() {
    BuildingPartLabel const label(m_desc, "pavilion");
    const float x = k_pavilion.x();
    const float z = k_pavilion.z();
    const float hx = k_pavilion_half_x;
    const float hz = k_pavilion_half_z;
    if (!standing()) {
      BuildingPartMaterial const cloth(m_desc, k_building_material_cloth);
      m_desc.add_extrusion({{z - hz, 0.0F},
                            {z + hz, 0.0F},
                            {z + (hz * 0.7F), 0.10F},
                            {z + (hz * 0.1F), 0.16F},
                            {z - (hz * 0.4F), 0.30F},
                            {z - (hz * 0.8F), 0.09F}},
                           {0, x - (hx * 0.9F), x + (hx * 0.8F)},
                           k_canvas * 0.30F);
      return;
    }
    const float eave = k_pavilion_eave;
    const float ridge = intact() ? k_pavilion_ridge : k_pavilion_ridge - 0.40F;
    constexpr float k_over = 0.24F;
    // Two great cloths, dyed for the captain, meet over the ridge pole.
    for (const float side : {-1.0F, 1.0F}) {
      const float edge = z + (side * (hz + k_over));
      const BuildingSheet roof{.back_from = {x - hx - 0.14F, ridge + 0.05F, z},
                               .back_to = {x + hx + 0.14F, ridge + 0.05F, z},
                               .front_from = {x - hx - 0.14F, eave - 0.04F, edge},
                               .front_to = {x + hx + 0.14F, eave - 0.07F, edge},
                               .sag = 0.17F,
                               .droop = 0.11F,
                               .fall = 0.17F,
                               .ripple = 0.030F,
                               .folds = 7,
                               .ties = 4,
                               .seed = side > 0.0F ? 61 : 62,
                               .dyed = true};
      m_desc.add_palette_cloth(roof, k_lot_team_slot);
      for (const QVector3D& tie : building_sheet_ties(roof)) {
        Dress::add_tent_pole(m_desc,
                             m_dress,
                             {.tie = tie,
                              .radius = 0.040F,
                              .lean = {tie.x() > x ? 0.04F : -0.04F, side * 0.05F}});
      }
    }
    {
      BuildingPartMaterial const wood(m_desc, k_building_material_wood);
      m_desc.add_axial_mesh(rough_pole_mesh,
                            {x - hx - 0.24F, ridge, z},
                            {x + hx + 0.26F, ridge, z},
                            0.045F,
                            m_dress.timber_dark);
    }
    // Back and flanks are closed with hangings, the gables over them with hide.
    const auto hanging = [&](const QVector3D& from, const QVector3D& to, int seed) {
      const QVector3D down(0.0F, 0.24F - eave, 0.0F);
      m_desc.add_palette_cloth({.back_from = from,
                                .back_to = to,
                                .front_from = from + down,
                                .front_to = to + down,
                                .sag = 0.0F,
                                .droop = 0.0F,
                                .fall = 0.20F,
                                .ripple = 0.045F,
                                .folds = 7,
                                .seed = seed},
                               k_lot_team_slot);
    };
    hanging({x - hx, eave, z - hz}, {x + hx, eave, z - hz}, 63);
    for (const float side : {-1.0F, 1.0F}) {
      const float at = x + (side * hx);
      hanging({at, eave, z - hz}, {at, eave, z + hz}, side > 0.0F ? 64 : 65);
      BuildingPartMaterial const hide(m_desc, k_building_material_leather);
      m_desc.add_extrusion({{z - hz - 0.05F, eave - 0.06F},
                            {z + hz + 0.05F, eave - 0.06F},
                            {z + (hz * 0.5F), eave + ((ridge - eave) * 0.36F)},
                            {z, ridge - 0.02F},
                            {z - (hz * 0.5F), eave + ((ridge - eave) * 0.36F)}},
                           {0, at - 0.018F, at + 0.018F},
                           k_canvas * 0.72F);
    }
    BuildingPartMaterial const cloth(m_desc, k_building_material_cloth);
    m_desc.add_box({x, 0.022F, z}, {hx - 0.03F, 0.012F, hz - 0.03F}, k_madder * 0.75F);
    for (const float side : {-1.0F, 1.0F}) {
      Armoury::add_banner(m_desc,
                          m_dress,
                          {.at = z,
                           .half = 0.24F,
                           .top = 1.30F,
                           .length = 0.80F,
                           .face = x + (side * (hx + 0.018F)),
                           .out = side,
                           .axis = 0});
    }
    add_pay_table({x, 0.0F, z + 0.45F});
  }

  // Silver on the table, and the chests it came in.
  void add_pay_table(const QVector3D& at) {
    constexpr float k_top = 0.72F;
    {
      BuildingPartMaterial const cloth(m_desc, k_building_material_cloth);
      // A cloth hides the trestles.
      const float face = at.z() + 0.335F;
      m_desc.add_palette_cloth({.back_from = {at.x() - 0.77F, k_top + 0.02F, face},
                                .back_to = {at.x() + 0.77F, k_top + 0.02F, face},
                                .front_from = {at.x() - 0.77F, 0.30F, face + 0.02F},
                                .front_to = {at.x() + 0.77F, 0.30F, face + 0.02F},
                                .sag = 0.0F,
                                .droop = 0.0F,
                                .fall = 0.12F,
                                .ripple = 0.022F,
                                .folds = 6,
                                .seed = 66},
                               k_lot_accent_slot);
    }
    {
      BuildingPartMaterial const wood(m_desc, k_building_material_wood);
      m_desc.add_box({at.x(), k_top + 0.02F, at.z()},
                     {0.80F, 0.028F, 0.33F},
                     m_dress.timber_light);
      m_desc.add_box({at.x(), k_top * 0.5F, at.z()},
                     {0.68F, k_top * 0.5F, 0.20F},
                     m_dress.timber_dark);
      for (const float side : {-1.0F, 1.0F}) {
        const float x = at.x() + (side * 1.02F);
        const float z = at.z() - 0.80F;
        BuildingOutline chest{{z - 0.23F, 0.03F}, {z + 0.23F, 0.03F}};
        const BuildingOutline lid =
            Outline::arc({z, 0.38F}, {0.23F, 0.16F}, 0.0F, 180.0F, 10);
        chest.insert(chest.end(), lid.begin(), lid.end());
        m_desc.add_extrusion(chest, {0, x - 0.34F, x + 0.34F}, m_dress.timber);
      }
    }
    BuildingPartMaterial const metal(m_desc, k_building_material_metal);
    const auto coins = [&](float dx, float radius, float height) {
      m_desc.add_axial_mesh(coin_heap,
                            {at.x() + dx, k_top + 0.048F, at.z() + 0.02F},
                            {at.x() + dx, k_top + 0.048F + height, at.z() + 0.02F},
                            radius,
                            k_silver,
                            k_normal);
    };
    coins(-0.36F, 0.17F, 0.10F);
    coins(0.02F, 0.12F, 0.065F);
    coins(0.38F, 0.15F, 0.085F);
  }

  void add_gallic_tent() {
    BuildingPartLabel const label(m_desc, "gallic_tent");
    const float ridge = standing() ? (intact() ? 1.55F : 1.12F) : 0.24F;
    Camp::add_ridge_tent(m_desc,
                         {.foot = k_gallic_tent,
                          .half = 0.96F,
                          .length = 1.0F,
                          .ridge = ridge,
                          .hide = standing() ? k_hide : k_hide * 0.4F,
                          .hem = standing() ? k_hide_dark : k_hide_dark * 0.5F,
                          .pole = m_dress.timber_dark,
                          .seed = 3},
                         BuildingStateMask::All);
  }

  // A mapalia, the hut a Numidian carries with him: woven goat hair over bent rods,
  // like a ship turned keel up.
  void add_numidian_hut() {
    BuildingPartLabel const label(m_desc, "numidian_hut");
    const QVector3D& c = k_numidian_tent;
    const float height = standing() ? (intact() ? 1.30F : 1.02F) : 0.20F;
    constexpr float k_half = 0.86F;
    constexpr float k_length = 1.15F;
    const float dark = standing() ? 1.0F : 0.5F;
    const auto hoop = [&](float grow) {
      BuildingOutline arch =
          Outline::arc({c.x(), 0.0F}, {k_half + grow, height + grow}, 0.0F, 180.0F, 14);
      return arch;
    };
    BuildingPartMaterial const cloth(m_desc, k_building_material_cloth);
    m_desc.add_extrusion(
        hoop(0.0F), {2, c.z() - k_length, c.z() + k_length}, k_goat_hair * dark);
    constexpr int k_ribs = 4;
    for (int i = 0; i < k_ribs; ++i) {
      const float at =
          c.z() - k_length + 0.02F +
          (((2.0F * k_length) - 0.04F) * static_cast<float>(i) / (k_ribs - 1));
      BuildingOutline band = hoop(0.032F);
      const BuildingOutline inner = hoop(-0.03F);
      band.insert(band.end(), inner.rbegin(), inner.rend());
      m_desc.add_extrusion(band, {2, at - 0.055F, at + 0.055F}, k_ochre * dark);
    }
    if (!standing()) {
      return;
    }
    const Outline::Opening way{c.x() - 0.34F, c.x() + 0.34F, height * 0.68F};
    const float front = c.z() + k_length;
    m_desc.add_extrusion(Outline::leaf(way, 0.0F, Outline::Head::Arch),
                         {2, front - 0.01F, front + 0.014F},
                         k_shadow);
    m_desc.add_extrusion(Outline::surround(way, 0.0F, 0.07F, Outline::Head::Arch),
                         {2, front - 0.01F, front + 0.045F},
                         k_madder);
  }

  // A round tent on one pole, two of its breadths tied back towards the fire.
  void add_iberian_tent() {
    BuildingPartLabel const label(m_desc, "iberian_tent");
    const QVector3D& c = k_iberian_tent;
    const float tip = standing() ? (intact() ? 2.05F : 1.45F) : 0.26F;
    const auto at = [&](float t) {
      return c + QVector3D(0.0F, t * tip, 0.0F);
    };
    const float dark = standing() ? 1.0F : 0.4F;
    {
      BuildingPartMaterial const cloth(m_desc, k_building_material_cloth);
      m_desc.add_axial_mesh(tent_cover, c, at(1.0F), 0.98F, k_ochre * dark);
      m_desc.add_axial_mesh(tent_border, at(0.44F), at(0.52F), 0.98F, k_madder * dark);
      m_desc.add_axial_mesh(tent_lining, c, at(0.94F), 0.90F, k_shadow);
      for (const float side : {-1.0F, 1.0F}) {
        const float angle = (-45.0F + (side * 22.5F)) / k_deg;
        const QVector3D radial(std::sin(angle), 0.0F, std::cos(angle));
        m_desc.add_axial_mesh(Basin::strand,
                              at(0.02F) + (radial * 0.972F),
                              at(0.44F) + (radial * 0.530F),
                              0.034F,
                              k_canvas * 0.85F,
                              k_intact);
      }
    }
    if (!standing()) {
      return;
    }
    {
      BuildingPartMaterial const wood(m_desc, k_building_material_wood);
      m_desc.add_cylinder(at(0.95F),
                          at(1.0F) + QVector3D(0.0F, 0.30F, 0.0F),
                          0.030F,
                          m_dress.timber_dark);
    }
    for (int i = 0; i < 3; ++i) {
      const float turn = 60.0F + (34.0F * static_cast<float>(i));
      const QVector3D out(std::sin(turn / k_deg), 0.0F, std::cos(turn / k_deg));
      Armoury::add_shield(m_desc,
                          m_dress,
                          {.at = c + (out * 1.02F) + QVector3D(0.0F, 0.31F, 0.0F),
                           .height = 0.60F,
                           .facing = turn});
    }
  }

  void add_campfire() {
    const QVector3D c = MercenaryCamp::k_fire;
    Camp::add_hearth(m_desc, c, k_fire_ring, m_dress.stone_shade, m_dress.timber_dark);
    if (!standing()) {
      return;
    }
    // Two logs to sit on and an upturned basket.
    BuildingPartMaterial const seats(m_desc, k_building_material_wood);
    const auto log = [&](const QVector3D& from, const QVector3D& to) {
      m_desc.add_axial_mesh(log_seat, c + from, c + to, 0.15F, m_dress.timber);
    };
    log({-1.55F, 0.15F, -0.50F}, {-1.55F, 0.15F, 0.60F});
    log({0.82F, 0.15F, -1.38F}, {1.70F, 0.15F, -0.86F});
    const auto seat = [&](float y) {
      return c + QVector3D(1.35F, y, 0.75F);
    };
    m_desc.add_axial_mesh(basket_seat, seat(0.02F), seat(0.30F), 0.20F, Pal::k_rope);
    m_desc.add_axial_mesh(
        basket_binding, seat(0.026F), seat(0.053F), 0.208F, k_hide_dark);
    m_desc.add_axial_mesh(
        basket_binding, seat(0.253F), seat(0.276F), 0.169F, k_hide_dark);
    for (int jar = 0; jar < 2; ++jar) {
      const QVector3D foot =
          c + QVector3D(-1.45F + (0.34F * static_cast<float>(jar)), 0.03F, -1.15F);
      add_pottery(m_desc,
                  VesselForm::Punic,
                  foot,
                  foot + QVector3D(0.0F, 0.64F, 0.0F),
                  0.145F,
                  weathered(Pal::k_brick, jar, 0.10F),
                  k_ochre,
                  k_intact);
    }
  }

  void add_horse_line() {
    BuildingPartLabel const label(m_desc, "horse_line");
    const float top = standing() ? 1.12F : 0.42F;
    {
      BuildingPartMaterial const wood(m_desc, k_building_material_wood);
      for (const float z : {k_picket_z0, k_picket_z1}) {
        m_desc.add_tapered_box({k_picket_x, top * 0.5F, z},
                               {0.060F, top * 0.5F, 0.060F},
                               BuildingTaper{.top_x = 0.78F, .top_z = 0.78F},
                               m_dress.timber);
      }
      if (standing()) {
        const float middle = (k_picket_z0 + k_picket_z1) * 0.5F;
        const QVector3D low(k_picket_x, 0.90F, middle);
        for (const float z : {k_picket_z0, k_picket_z1}) {
          m_desc.add_axial_mesh(
              Basin::strand, {k_picket_x, 1.02F, z}, low, 0.020F, Pal::k_rope);
        }
      }
    }
    if (!standing()) {
      return;
    }
    const float middle = (k_picket_z0 + k_picket_z1) * 0.5F;
    Dress::add_heap(
        m_desc, {k_picket_x + 0.28F, 0.01F, middle - 0.42F}, 0.32F, 0.24F, k_straw);
    Dress::add_heap(
        m_desc, {k_picket_x + 0.24F, 0.01F, middle + 0.38F}, 0.27F, 0.19F, k_straw);
    Dress::add_straw(
        m_desc, {k_picket_x + 0.45F, 0.02F, middle}, {0.34F, 1.05F}, k_straw, 61);
    Basin::add_pail(m_desc,
                    {k_picket_x + 0.34F, 0.41F, k_picket_z1 + 0.36F},
                    0.15F,
                    m_dress.timber,
                    m_dress.timber_dark);
  }

  void add_ranges() {
    BuildingPartLabel const label(m_desc, "ranges");
    // Ropes on four posts round the ring.
    constexpr float k_reach = k_brawl_radius + 0.10F;
    const auto corner = [&](int post, float y) {
      const float turn = (45.0F + (90.0F * static_cast<float>(post))) / k_deg;
      return k_brawl_ring +
             QVector3D(std::cos(turn) * k_reach, y, std::sin(turn) * k_reach);
    };
    BuildingPartMaterial const wood(m_desc, k_building_material_wood);
    for (int post = 0; post < 4; ++post) {
      m_desc.add_tapered_box(corner(post, 0.32F),
                             {0.050F, 0.32F, 0.050F},
                             BuildingTaper{.top_x = 0.78F, .top_z = 0.78F},
                             m_dress.timber);
      if (standing()) {
        const QVector3D middle =
            ((corner(post, 0.0F) + corner(post + 1, 0.0F)) * 0.5F) +
            QVector3D(0.0F, 0.47F, 0.0F);
        m_desc.add_axial_mesh(
            Basin::strand, corner(post, 0.55F), middle, 0.018F, Pal::k_rope, k_normal);
        m_desc.add_axial_mesh(Basin::strand,
                              corner(post + 1, 0.55F),
                              middle,
                              0.018F,
                              Pal::k_rope,
                              k_normal);
      }
    }
    // The slinger's target on its post.
    m_desc.add_tapered_box(k_sling_target + QVector3D(0.06F, 0.58F, 0.0F),
                           {0.055F, 0.58F, 0.055F},
                           BuildingTaper{.top_x = 0.80F, .top_z = 0.80F},
                           m_dress.timber);
    if (!standing()) {
      return;
    }
    const QVector3D straw = k_sling_target + QVector3D(0.03F, 1.02F, 0.0F);
    {
      BuildingPartMaterial const plant(m_desc, k_building_material_plant);
      m_desc.add_axial_mesh(
          target, straw, straw - QVector3D(0.13F, 0.0F, 0.0F), 0.38F, k_straw);
    }
    BuildingPartMaterial const cloth(m_desc, k_building_material_cloth);
    m_desc.add_cylinder(straw - QVector3D(0.120F, 0.0F, 0.0F),
                        straw - QVector3D(0.140F, 0.0F, 0.0F),
                        0.145F,
                        k_madder,
                        k_normal);
  }

  BuildingArchetypeDesc& m_desc;
  const Dress::Style& m_dress;
  BuildingState m_state;
};

} // namespace

auto build_mercenary_camp_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("carthage_mercenary_camp");
  CampBuilder(desc, state).build();
  return desc;
}

} // namespace Render::GL::Carthage
