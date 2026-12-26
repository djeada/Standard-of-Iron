#include "render/entity/nations/carthage/mercenary_camp_authoring.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

#include "render/entity/basin.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/mercenary_camp_layout.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/pottery.h"
#include "render/entity/turned_profile.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL::Carthage {

namespace {

using namespace Render::GL::MercenaryCamp;
namespace Pal = BuildingPalette;

constexpr std::uint8_t k_team_slot = 0;
constexpr auto k_all = BuildingStateMask::All;
constexpr auto k_intact = k_building_state_mask_intact;
constexpr auto k_normal = BuildingStateMask::Normal;
constexpr auto k_ruin = BuildingStateMask::Destroyed;
constexpr float k_deg = 57.29578F;

const QVector3D k_earth{0.47F, 0.38F, 0.27F};
const QVector3D k_earth_trod{0.56F, 0.47F, 0.34F};
const QVector3D k_canvas{0.82F, 0.75F, 0.60F};
const QVector3D k_canvas_shade{0.66F, 0.59F, 0.46F};
const QVector3D k_hide{0.47F, 0.33F, 0.21F};
const QVector3D k_hide_dark{0.33F, 0.23F, 0.15F};
const QVector3D k_goat_hair{0.16F, 0.13F, 0.12F};
const QVector3D k_ochre{0.66F, 0.45F, 0.22F};
const QVector3D k_shadow{0.08F, 0.07F, 0.06F};
const QVector3D k_ash{0.20F, 0.18F, 0.17F};
const QVector3D k_straw{0.80F, 0.68F, 0.40F};
const QVector3D k_silver{0.80F, 0.80F, 0.78F};
const QVector3D k_gold{0.86F, 0.68F, 0.30F};
const QVector3D k_iron{0.25F, 0.24F, 0.23F};
const QVector3D k_flame_color{0.98F, 0.52F, 0.14F};

class Author {
public:
  explicit Author(BuildingArchetypeDesc& desc)
      : m_desc(&desc) {}

  void box(const QVector3D& centre,
           const QVector3D& half,
           const QVector3D& color,
           BuildingStateMask states = k_all) {
    m_desc->add_box(centre, half, color, states);
  }
  void turned(const QVector3D& centre,
              const QVector3D& half,
              const QVector3D& euler,
              const QVector3D& color,
              BuildingStateMask states = k_all) {
    m_desc->add_rotated_box(centre, half, euler, color, states);
  }
  void rod(const QVector3D& a,
           const QVector3D& b,
           float radius,
           const QVector3D& color,
           BuildingStateMask states = k_all) {
    m_desc->add_cylinder(a, b, radius, color, states);
  }
  void cone(const QVector3D& base,
            const QVector3D& tip,
            float radius,
            const QVector3D& color,
            BuildingStateMask states = k_all) {
    m_desc->add_cone(base, tip, radius, color, states);
  }
  void team_turned(const QVector3D& centre,
                   const QVector3D& half,
                   const QVector3D& euler,
                   BuildingStateMask states = k_intact) {
    m_desc->add_palette_rotated_box(centre, half, euler, k_team_slot, states);
  }

  auto desc() -> BuildingArchetypeDesc& { return *m_desc; }

private:
  BuildingArchetypeDesc* m_desc;
};

// A sloped sheet between two eave/ridge lines running along x.
void add_slope_x(Author& a,
                 float half_x,
                 float ridge_y,
                 float eave_y,
                 float ridge_z,
                 float eave_z,
                 const QVector3D& color,
                 BuildingStateMask states,
                 bool team = false) {
  const float rise = ridge_y - eave_y;
  const float run = eave_z - ridge_z;
  const float length = std::hypot(rise, run);
  const float angle =
      std::atan2(rise, std::abs(run)) * k_deg * (run > 0.0F ? 1.0F : -1.0F);
  const QVector3D centre(0.0F, (ridge_y + eave_y) * 0.5F, (ridge_z + eave_z) * 0.5F);
  const QVector3D half(half_x, 0.03F, length * 0.5F);
  if (team) {
    a.team_turned(centre, half, QVector3D(angle, 0.0F, 0.0F), states);
  } else {
    a.turned(centre, half, QVector3D(angle, 0.0F, 0.0F), color, states);
  }
}

void add_ground(Author& a, BuildingState state) {
  BuildingPartMaterial const earth(a.desc(), k_building_material_stone);
  a.box(QVector3D(0.0F, -0.06F, 0.0F),
        QVector3D(k_half_x - 0.2F, 0.08F, k_front_z - 0.3F),
        k_earth);
  for (int patch = 0; patch < 11; ++patch) {
    const float angle = static_cast<float>(patch) * 2.4F;
    const float radius = 0.8F + static_cast<float>(patch % 4) * 0.75F;
    a.turned(QVector3D(std::cos(angle) * radius * 1.1F,
                       0.025F,
                       std::sin(angle) * radius * 0.85F),
             QVector3D(0.9F, 0.006F, 0.55F),
             QVector3D(0.0F, angle * k_deg, 0.0F),
             weathered(k_earth_trod, patch + 2, 0.08F));
  }
  // Packed sand of the brawling ring.
  a.rod(k_brawl_ring + QVector3D(0.0F, 0.0F, 0.0F),
        k_brawl_ring + QVector3D(0.0F, 0.04F, 0.0F),
        k_brawl_radius + 0.12F,
        weathered(Pal::k_sandstone_shade, 4, 0.05F));
  // Sharpened stakes (sudes) close the back and the flanks.
  BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
  const bool ruined = state == BuildingState::Destroyed;
  const auto stake = [&](float x, float z, float yaw, int salt) {
    if (ruined && salt % 3 == 0) {
      return;
    }
    for (const float lean : {-38.0F, 38.0F}) {
      a.turned(QVector3D(x, 0.30F, z),
               QVector3D(0.035F, 0.36F, 0.035F),
               QVector3D(0.0F, yaw, lean),
               weathered(Pal::k_palisade, salt, 0.12F));
    }
  };
  for (int i = 0; i < 12; ++i) {
    stake(-k_half_x + 0.15F + static_cast<float>(i) * 0.72F, k_back_z + 0.05F, 0.0F, i);
  }
  for (const float side : {-1.0F, 1.0F}) {
    for (int i = 1; i < 7; ++i) {
      stake(side * (k_half_x - 0.05F),
            k_back_z + static_cast<float>(i) * 0.72F,
            90.0F,
            i + (side > 0.0F ? 30 : 50));
    }
  }
}

void add_pavilion(Author& a, BuildingState state) {
  const QVector3D c = k_pavilion;
  const float hx = k_pavilion_half_x;
  const float hz = k_pavilion_half_z;
  if (state == BuildingState::Destroyed) {
    // Pulled down and burnt.
    a.turned(c + QVector3D(0.2F, 0.12F, 0.1F),
             QVector3D(hx, 0.04F, hz * 0.9F),
             QVector3D(4.0F, 12.0F, -6.0F),
             k_ash,
             k_ruin);
    a.turned(c + QVector3D(-0.6F, 0.30F, 0.4F),
             QVector3D(0.06F, 0.06F, 1.3F),
             QVector3D(0.0F, 30.0F, 18.0F),
             Pal::k_wood_dark,
             k_ruin);
    return;
  }
  const bool damaged = state == BuildingState::Damaged;
  const float ridge = damaged ? k_pavilion_ridge - 0.45F : k_pavilion_ridge;
  {
    BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
    for (const float sx : {-1.0F, 0.0F, 1.0F}) {
      for (const float sz : {-1.0F, 1.0F}) {
        a.rod(c + QVector3D(sx * hx, 0.0F, sz * hz),
              c + QVector3D(sx * hx, k_pavilion_eave, sz * hz),
              0.05F,
              Pal::k_wood_dark,
              k_intact);
      }
      a.rod(c + QVector3D(sx * hx, 0.0F, 0.0F),
            c + QVector3D(sx * hx, ridge + 0.12F, 0.0F),
            0.06F,
            Pal::k_wood_dark,
            k_intact);
    }
    a.rod(c + QVector3D(-hx - 0.1F, ridge, 0.0F),
          c + QVector3D(hx + 0.1F, ridge, 0.0F),
          0.05F,
          Pal::k_wood_dark,
          k_intact);
  }
  BuildingPartMaterial const cloth(a.desc(), k_building_material_cloth);
  // Roof in the paymaster's colours with purple seams.
  for (const float side : {-1.0F, 1.0F}) {
    add_slope_x(a,
                hx + 0.12F,
                ridge,
                k_pavilion_eave - 0.08F,
                c.z(),
                c.z() + side * (hz + 0.22F),
                k_canvas,
                k_intact,
                true);
    for (int seam = -2; seam <= 2; ++seam) {
      const float x = static_cast<float>(seam) * 0.62F;
      const float rise = ridge - k_pavilion_eave + 0.08F;
      const float run = hz + 0.22F;
      a.turned(QVector3D(x,
                         (ridge + k_pavilion_eave - 0.08F) * 0.5F + 0.035F,
                         c.z() + side * run * 0.5F),
               QVector3D(0.05F, 0.012F, std::hypot(rise, run) * 0.5F),
               QVector3D(std::atan2(rise, run) * k_deg * side, 0.0F, 0.0F),
               Motif::Carthage::k_purple,
               k_intact);
    }
  }
  // Canvas walls on the back and the flanks; the front stands open.
  a.box(c + QVector3D(0.0F, k_pavilion_eave * 0.5F, -hz),
        QVector3D(hx, k_pavilion_eave * 0.5F, 0.02F),
        k_canvas_shade,
        k_intact);
  for (const float side : {-1.0F, 1.0F}) {
    a.box(c + QVector3D(side * hx, k_pavilion_eave * 0.5F, 0.0F),
          QVector3D(0.02F, k_pavilion_eave * 0.5F, hz),
          k_canvas,
          k_intact);
    // Gable stepped toward the ridge.
    for (int step = 0; step < 4; ++step) {
      const float t = (static_cast<float>(step) + 0.5F) / 4.0F;
      const float y0 =
          k_pavilion_eave + (ridge - k_pavilion_eave) * static_cast<float>(step) / 4.0F;
      const float y1 = y0 + (ridge - k_pavilion_eave) / 4.0F;
      a.box(c + QVector3D(side * hx, (y0 + y1) * 0.5F, 0.0F),
            QVector3D(0.02F, (y1 - y0) * 0.5F, hz * (1.0F - t) + 0.02F),
            k_canvas,
            k_intact);
    }
  }
  // Interior in shade so the open front reads.
  a.box(c + QVector3D(0.0F, 0.02F, 0.0F),
        QVector3D(hx - 0.05F, 0.02F, hz - 0.05F),
        weathered(Pal::k_oxblood, 7, 0.05F) * 0.7F,
        k_intact);
  a.box(c + QVector3D(0.0F, k_pavilion_eave * 0.5F, -hz + 0.04F),
        QVector3D(hx - 0.06F, k_pavilion_eave * 0.5F - 0.02F, 0.02F),
        k_shadow * 2.0F,
        k_intact);
  if (!damaged) {
    // Awning on two spears over the pay table.
    BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
    for (const float side : {-1.0F, 1.0F}) {
      a.rod(c + QVector3D(side * (hx - 0.25F), 0.0F, hz + 0.85F),
            c + QVector3D(side * (hx - 0.25F), 1.95F, hz + 0.85F),
            0.035F,
            Pal::k_wood,
            k_normal);
      a.cone(c + QVector3D(side * (hx - 0.25F), 1.95F, hz + 0.85F),
             c + QVector3D(side * (hx - 0.25F), 2.15F, hz + 0.85F),
             0.045F,
             k_iron,
             k_normal);
    }
    add_slope_x(a,
                hx - 0.15F,
                k_pavilion_eave + 0.05F,
                1.82F,
                c.z() + hz,
                c.z() + hz + 0.92F,
                Motif::Carthage::k_purple,
                k_normal);
  }
  // Pay table: silver in chests, a pile of coin, the scales.
  BuildingPartMaterial const wood(a.desc(), k_building_material_wood);
  const QVector3D table = c + QVector3D(0.0F, 0.0F, 0.45F);
  a.box(table + QVector3D(0.0F, 0.72F, 0.0F),
        QVector3D(0.75F, 0.04F, 0.32F),
        Pal::k_wood_light,
        k_intact);
  for (const float sx : {-1.0F, 1.0F}) {
    for (const float sz : {-1.0F, 1.0F}) {
      a.box(table + QVector3D(sx * 0.66F, 0.35F, sz * 0.24F),
            QVector3D(0.035F, 0.35F, 0.035F),
            Pal::k_wood_dark,
            k_intact);
    }
  }
  for (const float sx : {-1.0F, 1.0F}) {
    const QVector3D chest = c + QVector3D(sx * 0.95F, 0.0F, -0.35F);
    a.box(chest + QVector3D(0.0F, 0.26F, 0.0F),
          QVector3D(0.34F, 0.26F, 0.24F),
          Pal::k_wood_dark,
          k_intact);
    BuildingPartMaterial const metal(a.desc(), k_building_material_metal);
    a.box(chest + QVector3D(0.0F, 0.53F, 0.0F),
          QVector3D(0.36F, 0.025F, 0.26F),
          Motif::Carthage::k_bronze,
          k_intact);
    a.box(chest + QVector3D(0.0F, 0.57F, 0.0F),
          QVector3D(0.26F, 0.04F, 0.16F),
          k_silver,
          k_normal);
  }
  {
    BuildingPartMaterial const metal(a.desc(), k_building_material_metal);
    for (int pile = 0; pile < 5; ++pile) {
      const float x = -0.45F + static_cast<float>(pile) * 0.18F;
      const float h = 0.03F + static_cast<float>((pile * 7) % 4) * 0.02F;
      a.rod(table + QVector3D(x, 0.76F, 0.05F),
            table + QVector3D(x, 0.76F + h, 0.05F),
            0.06F,
            pile % 2 == 0 ? k_silver : k_gold,
            k_normal);
    }
    a.rod(table + QVector3D(0.45F, 0.76F, 0.0F),
          table + QVector3D(0.45F, 1.12F, 0.0F),
          0.015F,
          Motif::Carthage::k_bronze,
          k_normal);
    a.rod(table + QVector3D(0.25F, 1.10F, 0.0F),
          table + QVector3D(0.65F, 1.10F, 0.0F),
          0.012F,
          Motif::Carthage::k_bronze,
          k_normal);
    for (const float x : {0.27F, 0.63F}) {
      a.rod(table + QVector3D(x, 0.96F, 0.0F),
            table + QVector3D(x, 0.98F, 0.0F),
            0.07F,
            Motif::Carthage::k_bronze,
            k_normal);
    }
  }
  Motif::add_punic_standard(
      a.desc(), c + QVector3D(hx + 0.35F, 0.0F, hz + 0.45F), 2.7F);
}

void add_gallic_tent(Author& a, BuildingState state) {
  const QVector3D c = k_gallic_tent;
  if (state == BuildingState::Destroyed) {
    a.turned(c + QVector3D(0.0F, 0.08F, 0.0F),
             QVector3D(0.9F, 0.04F, 1.0F),
             QVector3D(3.0F, 20.0F, 4.0F),
             k_hide_dark * 0.6F,
             k_ruin);
    return;
  }
  const float ridge = state == BuildingState::Damaged ? 1.15F : 1.55F;
  const float half_w = 0.95F;
  const float half_l = 1.0F;
  BuildingPartMaterial const leather(a.desc(), k_building_material_leather);
  for (const float side : {-1.0F, 1.0F}) {
    const float rise = ridge;
    const float run = half_w;
    a.turned(c + QVector3D(side * run * 0.5F, rise * 0.5F, 0.0F),
             QVector3D(std::hypot(rise, run) * 0.5F, 0.03F, half_l),
             QVector3D(0.0F, 0.0F, -side * std::atan2(rise, run) * k_deg),
             weathered(k_hide, side > 0.0F ? 3 : 8, 0.08F),
             k_intact);
  }
  // Dark doorway in the front gable, hide flap thrown back.
  for (int step = 0; step < 4; ++step) {
    const float t = (static_cast<float>(step) + 0.5F) / 4.0F;
    a.box(c + QVector3D(0.0F,
                        ridge * (static_cast<float>(step) + 0.5F) / 4.0F,
                        half_l - 0.02F),
          QVector3D(half_w * (1.0F - t) * 0.55F, ridge / 8.0F, 0.015F),
          k_shadow,
          k_intact);
  }
  a.turned(c + QVector3D(0.42F, 0.55F, half_l + 0.05F),
           QVector3D(0.30F, 0.55F, 0.02F),
           QVector3D(0.0F, 40.0F, -10.0F),
           k_hide_dark,
           k_normal);
  BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
  a.rod(c + QVector3D(0.0F, ridge, -half_l - 0.1F),
        c + QVector3D(0.0F, ridge, half_l + 0.1F),
        0.04F,
        Pal::k_wood_dark,
        k_intact);
  for (const float sz : {-1.0F, 1.0F}) {
    a.rod(c + QVector3D(0.0F, 0.0F, sz * (half_l + 0.08F)),
          c + QVector3D(0.0F, ridge + 0.15F, sz * (half_l + 0.08F)),
          0.04F,
          Pal::k_wood_dark,
          k_intact);
  }
  // Boar standard and long oval shields leaning on the tent.
  const QVector3D pole = c + QVector3D(1.05F, 0.0F, 1.25F);
  a.rod(pole, pole + QVector3D(0.0F, 2.3F, 0.0F), 0.035F, Pal::k_wood_dark, k_intact);
  {
    BuildingPartMaterial const metal(a.desc(), k_building_material_metal);
    const QVector3D boar = pole + QVector3D(0.0F, 2.42F, 0.0F);
    a.box(boar,
          QVector3D(0.20F, 0.09F, 0.07F),
          Motif::Carthage::k_bronze * 0.9F,
          k_intact);
    a.box(boar + QVector3D(0.22F, -0.02F, 0.0F),
          QVector3D(0.06F, 0.05F, 0.045F),
          Motif::Carthage::k_bronze * 0.9F,
          k_intact);
    a.box(boar + QVector3D(0.0F, 0.12F, 0.0F),
          QVector3D(0.17F, 0.04F, 0.012F),
          Motif::Carthage::k_bronze * 1.1F,
          k_intact);
    for (const float lx : {-0.13F, 0.13F}) {
      a.box(boar + QVector3D(lx, -0.14F, 0.0F),
            QVector3D(0.02F, 0.06F, 0.02F),
            Motif::Carthage::k_bronze * 0.9F,
            k_intact);
    }
  }
  const std::array<QVector3D, 3> paint{
      QVector3D(0.55F, 0.16F, 0.10F), QVector3D(0.22F, 0.36F, 0.20F), k_ochre};
  for (int shield = 0; shield < 3; ++shield) {
    const QVector3D at =
        c +
        QVector3D(half_w + 0.12F, 0.52F, -0.55F + static_cast<float>(shield) * 0.48F);
    a.turned(at,
             QVector3D(0.03F, 0.52F, 0.22F),
             QVector3D(0.0F, 0.0F, 18.0F),
             paint[static_cast<std::size_t>(shield)],
             k_intact);
    a.turned(at + QVector3D(0.035F, 0.0F, 0.0F),
             QVector3D(0.03F, 0.12F, 0.07F),
             QVector3D(0.0F, 0.0F, 18.0F),
             k_iron,
             k_normal);
  }
}

void add_numidian_tent(Author& a, BuildingState state) {
  // Mapalia: a long low hut of black goat hair, curved like an upturned keel.
  const QVector3D c = k_numidian_tent;
  if (state == BuildingState::Destroyed) {
    a.turned(c + QVector3D(0.0F, 0.07F, 0.0F),
             QVector3D(1.2F, 0.04F, 0.8F),
             QVector3D(-2.0F, -14.0F, 3.0F),
             k_goat_hair,
             k_ruin);
    return;
  }
  const float height = state == BuildingState::Damaged ? 1.0F : 1.30F;
  const float half_w = 0.85F;
  const float half_l = 1.15F;
  BuildingPartMaterial const cloth(a.desc(), k_building_material_cloth);
  constexpr int k_strips = 7;
  for (int strip = 0; strip < k_strips; ++strip) {
    const float a0 = static_cast<float>(strip) / k_strips * 3.14159F;
    const float a1 = static_cast<float>(strip + 1) / k_strips * 3.14159F;
    const QVector3D p0(std::cos(a0) * half_w, std::sin(a0) * height, 0.0F);
    const QVector3D p1(std::cos(a1) * half_w, std::sin(a1) * height, 0.0F);
    const QVector3D mid = (p0 + p1) * 0.5F;
    const QVector3D d = p1 - p0;
    a.turned(
        c + QVector3D(mid.x(), mid.y(), 0.0F),
        QVector3D(d.length() * 0.5F + 0.02F, 0.035F, half_l),
        QVector3D(0.0F, 0.0F, std::atan2(d.y(), d.x()) * k_deg),
        weathered(strip % 2 == 0 ? k_goat_hair : k_goat_hair * 1.35F, strip + 4, 0.06F),
        k_intact);
  }
  // Woven end walls, the front one open.
  a.box(c + QVector3D(0.0F, height * 0.42F, -half_l),
        QVector3D(half_w * 0.85F, height * 0.42F, 0.02F),
        weathered(k_ochre, 3, 0.06F) * 0.7F,
        k_intact);
  a.box(c + QVector3D(0.0F, height * 0.35F, half_l),
        QVector3D(half_w * 0.45F, height * 0.35F, 0.02F),
        k_shadow,
        k_intact);
  // Saddle cloths drying on a rail, javelins stacked.
  BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
  const QVector3D rail = c + QVector3D(-1.25F, 0.0F, 1.2F);
  for (const float dx : {-0.45F, 0.45F}) {
    a.rod(rail + QVector3D(dx, 0.0F, 0.0F),
          rail + QVector3D(dx, 0.95F, 0.0F),
          0.03F,
          Pal::k_wood_dark,
          k_intact);
  }
  a.rod(rail + QVector3D(-0.5F, 0.92F, 0.0F),
        rail + QVector3D(0.5F, 0.92F, 0.0F),
        0.03F,
        Pal::k_wood_dark,
        k_intact);
  a.turned(rail + QVector3D(-0.18F, 0.72F, 0.0F),
           QVector3D(0.22F, 0.22F, 0.02F),
           QVector3D(0.0F, 0.0F, 0.0F),
           QVector3D(0.62F, 0.18F, 0.12F),
           k_normal);
  a.turned(rail + QVector3D(0.22F, 0.74F, 0.0F),
           QVector3D(0.18F, 0.20F, 0.02F),
           QVector3D(0.0F, 0.0F, 0.0F),
           weathered(k_ochre, 9, 0.05F),
           k_normal);
  for (int jav = 0; jav < 5; ++jav) {
    const float spread = (static_cast<float>(jav) - 2.0F) * 0.07F;
    a.rod(c + QVector3D(half_w + 0.35F + spread, 0.0F, 0.9F),
          c + QVector3D(half_w + 0.30F - spread, 1.55F, 0.95F),
          0.014F,
          Pal::k_wood,
          k_intact);
  }
}

// Leave two lower panels open towards the campfire. On a vertical axial mesh
// the starting meridian is +Z, increasing towards +X.
auto tent_cover() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("camp/cover"), [] {
        constexpr std::array<ProfileRing, 6> rings{{
            {0, 1}, {.06F, .98F}, {.44F, .54F}, {.52F, .45F}, {.80F, .18F}, {1, .03F},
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
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("camp/border"), [] {
        constexpr std::array<ProfileRing, 2> rings{{{0, .548F}, {1, .458F}}};
        return turned_profile(rings, 16, false);
      });
  return mesh;
}

void add_iberian_tent(Author& a, BuildingState state) {
  const QVector3D c = k_iberian_tent;
  if (state == BuildingState::Destroyed) {
    a.turned(c + QVector3D(0.0F, 0.06F, 0.0F),
             QVector3D(0.9F, 0.04F, 0.9F),
             QVector3D(4.0F, 50.0F, -3.0F),
             weathered(k_ochre, 2, 0.06F) * 0.5F,
             k_ruin);
    return;
  }
  const float tip = state == BuildingState::Damaged ? 1.45F : 2.05F;
  BuildingPartMaterial const cloth(a.desc(), k_building_material_cloth);
  const auto at = [&](float t) { return c + QVector3D(0, t * tip, 0); };
  a.desc().add_axial_mesh(
      tent_cover, c, at(1), .98F, weathered(k_ochre, 6, .05F), k_intact);
  a.desc().add_axial_mesh(
      tent_border, at(.44F), at(.52F), .98F, QVector3D(.48F, .14F, .10F), k_normal);
  // Recess the dim interior behind the hems. Both folded edges follow the
  // pegged skirt and the pitch of the cloth, even when the pole sags.
  a.cone(c, at(.94F), .82F, k_shadow, k_intact);
  for (float side : {-1.F, 1.F}) {
    float const angle = (-45.F + side * 22.5F) / k_deg;
    QVector3D const radial(std::sin(angle), 0, std::cos(angle));
    a.desc().add_axial_mesh(Basin::strand,
                            at(.04F) + radial * .966F,
                            at(.44F) + radial * .530F,
                            .031F,
                            k_canvas_shade,
                            k_intact);
    a.rod(c + radial * .98F, at(.068F) + radial * .96F, .025F, k_hide_dark, k_intact);
  }
  BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
  a.rod(c + QVector3D(0.0F, tip - 0.1F, 0.0F),
        c + QVector3D(0.0F, tip + 0.35F, 0.0F),
        0.03F,
        Pal::k_wood_dark,
        k_intact);
  // Round caetra shields and a falcata rack.
  for (int shield = 0; shield < 3; ++shield) {
    const float angle = (200.0F + static_cast<float>(shield) * 32.0F) / k_deg;
    const QVector3D at =
        c + QVector3D(std::cos(angle) * 1.05F, 0.30F, std::sin(angle) * 1.05F);
    const QVector3D out(std::cos(angle), 0.0F, std::sin(angle));
    a.rod(at,
          at + out * 0.05F,
          0.27F,
          shield == 1 ? QVector3D(0.24F, 0.20F, 0.16F)
                      : weathered(k_hide, shield, 0.08F),
          k_intact);
    a.rod(
        at + out * 0.05F, at + out * 0.09F, 0.08F, Motif::Carthage::k_bronze, k_normal);
  }
}

auto cauldron() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("camp/cauldron"), [] {
        constexpr std::array<ProfileRing, 11> rings{{
            {0, .21F},    {.07F, .54F}, {.25F, .86F}, {.48F, 1},
            {.68F, .99F}, {.86F, .87F}, {.93F, .95F}, {1, .94F},
            {1, .80F},    {.86F, .77F}, {.46F, .84F},
        }};
        return turned_profile(rings, 12);
      });
  return mesh;
}

auto basket_seat() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("camp/basket"), [] {
        constexpr std::array<ProfileRing, 8> rings{{
            {0, .97F},    {.08F, 1},    {.17F, .96F}, {.41F, .92F},
            {.45F, .89F}, {.50F, .91F}, {.94F, .77F}, {1, .70F},
        }};
        return turned_profile(rings, 12);
      });
  return mesh;
}

auto basket_binding() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("camp/basket_binding"), [] {
        constexpr std::array<ProfileRing, 4> rings{{
            {0, .93F}, {.17F, 1}, {.78F, .99F}, {1, .90F},
        }};
        return turned_profile(rings, 12, false);
      });
  return mesh;
}

void add_campfire(Author& a, BuildingState state) {
  const QVector3D c = MercenaryCamp::k_fire;
  {
    BuildingPartMaterial const stone(a.desc(), k_building_material_stone);
    for (int s = 0; s < 10; ++s) {
      const float angle = static_cast<float>(s) / 10.0F * 6.2831853F;
      a.turned(c + QVector3D(std::cos(angle) * k_fire_ring,
                             0.06F,
                             std::sin(angle) * k_fire_ring),
               QVector3D(0.10F, 0.07F, 0.08F),
               QVector3D(0.0F, angle * k_deg, 0.0F),
               weathered(Motif::Carthage::k_basalt_light, s + 11, 0.12F));
    }
    a.rod(c, c + QVector3D(0.0F, 0.03F, 0.0F), k_fire_ring - 0.05F, k_ash);
  }
  if (state == BuildingState::Destroyed) {
    return;
  }
  BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
  for (int log = 0; log < 4; ++log) {
    const float angle = static_cast<float>(log) * 0.785F;
    const QVector3D d(std::cos(angle) * 0.26F, 0.0F, std::sin(angle) * 0.26F);
    a.rod(c - d + QVector3D(0.0F, 0.07F, 0.0F),
          c + d + QVector3D(0.0F, 0.12F, 0.0F),
          0.045F,
          weathered(Pal::k_wood_dark, log, 0.1F) * 0.7F,
          k_intact);
  }
  {
    BuildingPartLabel const flame(a.desc(), std::string(Motif::k_fire_label));
    a.cone(c + QVector3D(0.0F, 0.12F, 0.0F),
           c + QVector3D(0.0F, 0.62F, 0.0F),
           Motif::k_fire_radius * 3.2F,
           k_flame_color,
           k_normal);
  }
  // Iron tripod and cauldron.
  BuildingPartMaterial const metal(a.desc(), k_building_material_metal);
  const QVector3D apex = c + QVector3D(0.0F, 1.25F, 0.0F);
  for (int leg = 0; leg < 3; ++leg) {
    const float angle = static_cast<float>(leg) * 2.094F + 0.3F;
    a.rod(c + QVector3D(std::cos(angle) * 0.62F, 0.0F, std::sin(angle) * 0.62F),
          apex,
          0.02F,
          k_iron,
          k_intact);
  }
  const auto at = [&](float y) { return c + QVector3D(0, y, 0); };
  a.desc().add_axial_mesh(cauldron, at(.52F), at(.84F), .20F, k_iron * .76F, k_normal);
  a.rod(at(.70F), at(.72F), .184F, k_hide_dark * .55F, k_normal);
  // A bent iron bail takes the weight on opposite sides below the rolled lip.
  auto const wire = [&](const QVector3D& start, const QVector3D& end) {
    a.desc().add_axial_mesh(Basin::strand, start, end, .010F, k_iron, k_normal);
  };
  wire(apex, at(1.02F));
  for (float side : {-1.F, 1.F}) {
    QVector3D const reach(.153F * side, 0, .12F * side);
    auto const elbow = at(.953F) + reach * .79F;
    wire(at(1.02F), elbow);
    wire(elbow, at(.76F) + reach);
  }
  // Seats: two logs and an upturned basket.
  BuildingPartMaterial const seats(a.desc(), k_building_material_wood);
  a.rod(c + QVector3D(-1.55F, 0.16F, -0.45F),
        c + QVector3D(-1.55F, 0.16F, 0.55F),
        0.15F,
        weathered(Pal::k_wood, 31, 0.08F),
        k_intact);
  a.rod(c + QVector3D(0.85F, 0.16F, -1.35F),
        c + QVector3D(1.65F, 0.16F, -0.90F),
        0.15F,
        weathered(Pal::k_wood, 33, 0.08F),
        k_intact);
  const auto seat = [&](float y) { return c + QVector3D(1.35F, y, .75F); };
  a.desc().add_axial_mesh(
      basket_seat, seat(.02F), seat(.30F), .20F, Pal::k_rope, k_intact);
  a.desc().add_axial_mesh(
      basket_binding, seat(.026F), seat(.053F), .208F, k_hide_dark, k_intact);
  a.desc().add_axial_mesh(
      basket_binding, seat(.253F), seat(.276F), .169F, k_hide_dark, k_intact);
  // Two jars on stands and one on its side, clear of the fire.
  for (int jar = 0; jar < 3; ++jar) {
    const bool fallen = jar == 2;
    const auto foot = c + QVector3D(-1.45F + static_cast<float>(jar) * .35F,
                                    fallen ? .175F : .03F,
                                    jar == 1 ? -1.26F : -1.15F);
    const auto axis = fallen ? QVector3D(.42F, 0, .25F) : QVector3D(0, .64F, 0);
    add_pottery(a.desc(),
                VesselForm::Punic,
                foot,
                foot + axis,
                .145F,
                weathered(Pal::k_brick, jar, .10F),
                k_ochre,
                fallen ? k_normal : k_intact);
  }
}

void add_horse_line(Author& a, BuildingState state) {
  BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
  const bool ruined = state == BuildingState::Destroyed;
  for (const float z : {k_picket_z0, k_picket_z1}) {
    a.rod(QVector3D(k_picket_x, 0.0F, z),
          QVector3D(k_picket_x, ruined ? 0.4F : 1.15F, z),
          0.06F,
          Pal::k_wood_dark);
  }
  if (ruined) {
    return;
  }
  a.rod(QVector3D(k_picket_x, 1.05F, k_picket_z0),
        QVector3D(k_picket_x, 1.0F, k_picket_z1),
        0.02F,
        Pal::k_rope,
        k_intact);
  BuildingPartMaterial const plant(a.desc(), k_building_material_plant);
  a.turned(QVector3D(k_picket_x + 0.2F, 0.10F, (k_picket_z0 + k_picket_z1) * 0.5F),
           QVector3D(0.22F, 0.10F, 0.65F),
           QVector3D(0.0F, 4.0F, 0.0F),
           k_straw,
           k_intact);
  a.rod(QVector3D(k_picket_x + 0.35F, 0.0F, k_picket_z1 + 0.35F),
        QVector3D(k_picket_x + 0.35F, 0.30F, k_picket_z1 + 0.35F),
        0.17F,
        Pal::k_wood,
        k_intact);
}

void add_ranges(Author& a, BuildingState state) {
  BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
  const bool ruined = state == BuildingState::Destroyed;
  // Rope ring on four short posts.
  for (int post = 0; post < 4; ++post) {
    const float angle = 0.785F + static_cast<float>(post) * 1.5708F;
    const QVector3D at =
        k_brawl_ring + QVector3D(std::cos(angle) * (k_brawl_radius + 0.1F),
                                 0.0F,
                                 std::sin(angle) * (k_brawl_radius + 0.1F));
    a.rod(at, at + QVector3D(0.0F, 0.62F, 0.0F), 0.04F, Pal::k_wood_dark);
    if (!ruined) {
      const float next = angle + 1.5708F;
      const QVector3D to =
          k_brawl_ring + QVector3D(std::cos(next) * (k_brawl_radius + 0.1F),
                                   0.0F,
                                   std::sin(next) * (k_brawl_radius + 0.1F));
      a.rod(at + QVector3D(0.0F, 0.55F, 0.0F),
            to + QVector3D(0.0F, 0.55F, 0.0F),
            0.015F,
            Pal::k_rope,
            k_normal);
    }
  }
  // The slinger's mark and his straw target.
  a.rod(k_sling_target,
        k_sling_target + QVector3D(0.0F, 1.1F, 0.0F),
        0.05F,
        Pal::k_wood_dark);
  if (ruined) {
    return;
  }
  BuildingPartMaterial const plant(a.desc(), k_building_material_plant);
  a.rod(k_sling_target + QVector3D(-0.05F, 1.05F, 0.0F),
        k_sling_target + QVector3D(0.05F, 1.05F, 0.0F),
        0.36F,
        k_straw,
        k_intact);
  a.rod(k_sling_target + QVector3D(-0.07F, 1.05F, 0.0F),
        k_sling_target + QVector3D(-0.055F, 1.05F, 0.0F),
        0.20F,
        QVector3D(0.55F, 0.16F, 0.10F),
        k_normal);
  a.rod(k_sling_target + QVector3D(-0.08F, 1.05F, 0.0F),
        k_sling_target + QVector3D(-0.065F, 1.05F, 0.0F),
        0.08F,
        k_straw,
        k_normal);
  BuildingPartMaterial const stone(a.desc(), k_building_material_stone);
  for (int pebble = 0; pebble < 6; ++pebble) {
    a.box(k_sling_mark + QVector3D(-0.35F + static_cast<float>(pebble % 3) * 0.06F,
                                   0.03F,
                                   0.25F + (pebble >= 3 ? 0.06F : 0.0F)),
          QVector3D(0.03F, 0.03F, 0.03F),
          Motif::Carthage::k_basalt_light,
          k_intact);
  }
}

} // namespace

auto build_mercenary_camp_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("carthage_mercenary_camp");
  Author a(desc);
  add_ground(a, state);
  add_pavilion(a, state);
  add_gallic_tent(a, state);
  add_numidian_tent(a, state);
  add_iberian_tent(a, state);
  add_campfire(a, state);
  add_horse_line(a, state);
  add_ranges(a, state);
  return desc;
}

} // namespace Render::GL::Carthage
