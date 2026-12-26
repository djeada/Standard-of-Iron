#include "render/entity/nations/carthage/elephant_stables_authoring.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "render/entity/basin.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/elephant_stables_layout.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/pottery.h"

namespace Render::GL::Carthage {

namespace {

using namespace Render::GL::ElephantStables;
namespace Pal = BuildingPalette;

constexpr std::uint8_t k_team_slot = 0;
constexpr auto k_all = BuildingStateMask::All;
constexpr auto k_intact = k_building_state_mask_intact;
constexpr auto k_normal = BuildingStateMask::Normal;
constexpr auto k_ruin = BuildingStateMask::Destroyed;

const QVector3D k_straw{0.80F, 0.68F, 0.40F};
const QVector3D k_straw_dark{0.46F, 0.37F, 0.21F};
const QVector3D k_stall_shadow{0.11F, 0.09F, 0.08F};
const QVector3D k_stall_floor{0.30F, 0.24F, 0.17F};
const QVector3D k_sand{0.80F, 0.71F, 0.53F};
const QVector3D k_sand_dark{0.62F, 0.53F, 0.38F};
const QVector3D k_water{0.20F, 0.36F, 0.42F};
const QVector3D k_leaf_dark{0.076F, 0.328F, 0.123F};
const QVector3D k_iron{0.22F, 0.21F, 0.20F};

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
  void span(float x0,
            float x1,
            float y0,
            float y1,
            float z0,
            float z1,
            const QVector3D& color,
            BuildingStateMask states = k_all) {
    m_desc->add_box(QVector3D((x0 + x1) * 0.5F, (y0 + y1) * 0.5F, (z0 + z1) * 0.5F),
                    QVector3D((x1 - x0) * 0.5F, (y1 - y0) * 0.5F, (z1 - z0) * 0.5F),
                    color,
                    states);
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
  void team(const QVector3D& centre,
            const QVector3D& half,
            BuildingStateMask states = k_normal) {
    m_desc->add_palette_box(centre, half, k_team_slot, states);
  }

  auto desc() -> BuildingArchetypeDesc& { return *m_desc; }

private:
  BuildingArchetypeDesc* m_desc;
};

auto stone(int salt, float amount = 0.05F) -> QVector3D {
  return weathered(Pal::k_sandstone, salt, amount);
}

void add_ground(Author& a) {
  {
    BuildingPartMaterial const earth(a.desc(), k_building_material_stone);
    a.span(-k_half_x, k_half_x, -0.12F, 0.03F, k_hall_front_z, k_front_z, k_sand);
    // Trodden ring where the walked elephant goes round.
    for (int step = 0; step < 18; ++step) {
      const float t = static_cast<float>(step) / 18.0F * 6.2831853F;
      const QVector3D at =
          k_walk_centre +
          QVector3D(std::cos(t) * k_walk_radius_x, 0.0F, std::sin(t) * k_walk_radius_z);
      a.turned(QVector3D(at.x(), 0.034F, at.z()),
               QVector3D(0.55F, 0.004F, 0.42F),
               QVector3D(0.0F, -t * 57.29578F, 0.0F),
               weathered(k_sand_dark, step + 5, 0.08F));
    }
    // Flagged apron in front of the stalls.
    a.span(-k_hall_half_x,
           k_hall_half_x,
           0.0F,
           0.05F,
           k_hall_front_z,
           k_hall_front_z + 0.75F,
           weathered(Pal::k_sandstone_shade, 3, 0.05F));
  }
}

void add_hall(Author& a, BuildingState state) {
  const bool ruined = state == BuildingState::Destroyed;
  {
    BuildingPartMaterial const plinth(a.desc(), k_building_material_stone);
    // The stalls are floored at ground level so the elephants stand on it;
    // the basalt plinth runs under the back wall and each pier.
    a.span(-k_hall_half_x - 0.18F,
           k_hall_half_x + 0.18F,
           -0.05F,
           0.16F,
           k_back_z - 0.14F,
           k_back_z + 0.55F,
           Motif::Carthage::k_basalt);
    a.span(-k_hall_half_x - 0.08F,
           k_hall_half_x + 0.08F,
           0.16F,
           k_plinth_top,
           k_back_z - 0.05F,
           k_back_z + 0.46F,
           Motif::Carthage::k_basalt_light);
    for (const float px : k_pier_x) {
      a.span(px - k_pier_half_width - 0.14F,
             px + k_pier_half_width + 0.14F,
             -0.05F,
             0.16F,
             k_back_z,
             k_hall_front_z + 0.14F,
             Motif::Carthage::k_basalt);
      a.span(px - k_pier_half_width - 0.06F,
             px + k_pier_half_width + 0.06F,
             0.16F,
             k_plinth_top,
             k_back_z,
             k_hall_front_z + 0.06F,
             Motif::Carthage::k_basalt_light);
    }
    for (const float bx : k_bay_x) {
      a.span(bx - k_bay_half_width + 0.12F,
             bx + k_bay_half_width - 0.12F,
             -0.05F,
             0.045F,
             k_back_z + 0.4F,
             k_hall_front_z + 0.1F,
             k_stall_floor);
    }
  }

  BuildingPartMaterial const masonry(a.desc(), k_building_material_stone);
  const float wall_top = ruined ? 1.15F : k_wall_top;
  // Back wall, shadowed stall interiors.
  a.span(-k_hall_half_x,
         k_hall_half_x,
         k_plinth_top,
         wall_top,
         k_back_z,
         k_back_z + 0.40F,
         stone(1));
  for (const float bx : k_bay_x) {
    a.span(bx - k_bay_half_width + 0.02F,
           bx + k_bay_half_width - 0.02F,
           0.0F,
           k_bay_top - 0.02F,
           k_back_z + 0.40F,
           k_back_z + 0.44F,
           k_stall_shadow,
           k_intact);
    // Stall ceiling in shadow so the opening reads as deep.
    a.span(bx - k_bay_half_width,
           bx + k_bay_half_width,
           k_bay_top - 0.04F,
           k_bay_top,
           k_back_z + 0.40F,
           k_hall_front_z - 0.2F,
           k_stall_shadow * 1.4F,
           k_intact);
  }
  // Piers and the stall partitions behind them.
  for (std::size_t i = 0; i < k_pier_x.size(); ++i) {
    const float px = k_pier_x[i];
    const float pier_half = k_pier_half_width;
    a.span(px - pier_half,
           px + pier_half,
           k_plinth_top,
           ruined ? 1.38F + 0.22F * static_cast<float>(i % 2) : wall_top,
           k_back_z + 0.06F,
           k_hall_front_z,
           stone(static_cast<int>(i) + 7));
    if (!ruined) {
      // Pilaster with a palm capital band.
      a.span(px - pier_half - 0.06F,
             px + pier_half + 0.06F,
             k_plinth_top,
             k_plinth_top + 0.30F,
             k_hall_front_z - 0.12F,
             k_hall_front_z + 0.06F,
             Motif::Carthage::k_basalt);
      a.span(px - pier_half - 0.08F,
             px + pier_half + 0.08F,
             k_bay_top - 0.24F,
             k_bay_top - 0.06F,
             k_hall_front_z - 0.10F,
             k_hall_front_z + 0.08F,
             Motif::Carthage::k_whitewash,
             k_intact);
      a.span(px - pier_half - 0.04F,
             px + pier_half + 0.04F,
             k_bay_top - 0.31F,
             k_bay_top - 0.24F,
             k_hall_front_z - 0.08F,
             k_hall_front_z + 0.07F,
             Pal::k_teal,
             k_intact);
    }
  }

  if (ruined) {
    // Fallen lintels and blocks across the stall mouths.
    for (int block = 0; block < 9; ++block) {
      const float x = -4.0F + static_cast<float>(block) * 1.0F;
      const float z =
          k_hall_front_z + 0.4F + std::sin(static_cast<float>(block) * 2.3F) * 0.5F;
      a.turned(QVector3D(x, 0.22F, z),
               QVector3D(0.42F, 0.20F, 0.30F),
               QVector3D(std::sin(static_cast<float>(block)) * 14.0F,
                         static_cast<float>(block) * 37.0F,
                         std::cos(static_cast<float>(block)) * 11.0F),
               stone(block + 30, 0.10F),
               k_ruin);
    }
    a.turned(QVector3D(1.2F, 0.38F, k_hall_front_z + 1.4F),
             QVector3D(1.9F, 0.18F, 0.24F),
             QVector3D(0.0F, 18.0F, 6.0F),
             Motif::Carthage::k_whitewash * 0.8F,
             k_ruin);
    a.span(-k_hall_half_x,
           k_hall_half_x,
           k_plinth_top,
           0.55F,
           k_back_z + 0.4F,
           k_hall_front_z - 0.3F,
           Pal::k_earth_dark,
           k_ruin);
    return;
  }

  // Lintel course over the stall mouths with a purple frieze.
  a.span(-k_hall_half_x,
         k_hall_half_x,
         k_bay_top,
         k_wall_top,
         k_hall_front_z - 0.45F,
         k_hall_front_z + 0.03F,
         stone(19),
         k_intact);
  a.span(-k_hall_half_x - 0.02F,
         k_hall_half_x + 0.02F,
         k_bay_top + 0.12F,
         k_bay_top + 0.24F,
         k_hall_front_z - 0.40F,
         k_hall_front_z + 0.02F,
         Motif::Carthage::k_purple,
         k_intact);
  // Stepped corbels: the Punic flat arch.
  for (const float bx : k_bay_x) {
    for (const float side : {-1.0F, 1.0F}) {
      const float edge = bx + side * k_bay_half_width;
      a.span(std::min(edge, edge - side * 0.26F),
             std::max(edge, edge - side * 0.26F),
             k_bay_top - 0.20F,
             k_bay_top,
             k_hall_front_z - 0.40F,
             k_hall_front_z - 0.02F,
             stone(23),
             k_intact);
      a.span(std::min(edge, edge - side * 0.13F),
             std::max(edge, edge - side * 0.13F),
             k_bay_top - 0.38F,
             k_bay_top - 0.20F,
             k_hall_front_z - 0.40F,
             k_hall_front_z - 0.02F,
             stone(29),
             k_intact);
    }
    // Rolled hide curtain above the opening.
    {
      BuildingPartMaterial const leather(a.desc(), k_building_material_leather);
      a.rod(
          QVector3D(
              bx - k_bay_half_width + 0.32F, k_bay_top - 0.12F, k_hall_front_z - 0.05F),
          QVector3D(
              bx + k_bay_half_width - 0.32F, k_bay_top - 0.12F, k_hall_front_z - 0.05F),
          0.10F,
          Pal::k_oxblood * 0.85F,
          k_normal);
    }
  }

  // Egyptian gorge cornice, the hallmark of Punic monuments.
  const float cornice_z = k_hall_front_z + 0.02F;
  a.span(-k_hall_half_x - 0.10F,
         k_hall_half_x + 0.10F,
         k_wall_top,
         k_wall_top + 0.06F,
         k_back_z - 0.08F,
         cornice_z + 0.04F,
         Motif::Carthage::k_whitewash,
         k_intact);
  a.turned(QVector3D(0.0F, k_wall_top + 0.15F, cornice_z + 0.13F),
           QVector3D(k_hall_half_x + 0.16F, 0.15F, 0.035F),
           QVector3D(-38.0F, 0.0F, 0.0F),
           Motif::Carthage::k_whitewash * 0.96F,
           k_intact);
  a.span(-k_hall_half_x - 0.22F,
         k_hall_half_x + 0.22F,
         k_wall_top + 0.25F,
         k_cornice_top,
         k_back_z - 0.14F,
         cornice_z + 0.26F,
         Motif::Carthage::k_whitewash,
         k_intact);
  // Blue and gold torus moulding under the gorge.
  a.rod(QVector3D(-k_hall_half_x - 0.06F, k_wall_top + 0.03F, cornice_z + 0.04F),
        QVector3D(k_hall_half_x + 0.06F, k_wall_top + 0.03F, cornice_z + 0.04F),
        0.045F,
        Pal::k_teal,
        k_intact);
  for (const float side : {-1.0F, 1.0F}) {
    a.turned(QVector3D(side * (k_hall_half_x + 0.13F),
                       k_wall_top + 0.15F,
                       (k_back_z + k_hall_front_z) * 0.5F),
             QVector3D(0.035F, 0.15F, (k_hall_front_z - k_back_z) * 0.5F + 0.1F),
             QVector3D(0.0F, 0.0F, side * 38.0F),
             Motif::Carthage::k_whitewash * 0.93F,
             k_intact);
  }
  // Roof terrace.
  a.span(-k_hall_half_x,
         k_hall_half_x,
         k_wall_top,
         k_cornice_top - 0.02F,
         k_back_z,
         k_hall_front_z,
         stone(41),
         k_intact);

  // Cedar beam ends under the cornice.
  {
    BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
    for (int beam = 0; beam < 25; ++beam) {
      const float x = -k_hall_half_x + 0.22F + static_cast<float>(beam) * 0.4325F;
      a.rod(QVector3D(x, k_wall_top - 0.10F, k_hall_front_z - 0.05F),
            QVector3D(x, k_wall_top - 0.10F, k_hall_front_z + 0.12F),
            0.055F,
            weathered(Motif::Carthage::k_cedar, beam + 17, 0.10F),
            k_intact);
    }
  }
}

void add_stall_fittings(Author& a, BuildingState state) {
  if (state == BuildingState::Destroyed) {
    return;
  }
  for (std::size_t bay = 0; bay < k_bay_x.size(); ++bay) {
    const float bx = k_bay_x[bay];
    {
      BuildingPartMaterial const straw(a.desc(), k_building_material_plant);
      a.span(bx - k_bay_half_width + 0.08F,
             bx + k_bay_half_width - 0.08F,
             0.045F,
             0.075F,
             k_back_z + 0.45F,
             k_hall_front_z - 0.25F,
             weathered(k_straw_dark, static_cast<int>(bay) + 3, 0.08F),
             k_intact);
    }
    BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
    // Manger against the back wall.
    a.span(bx - 0.65F,
           bx + 0.65F,
           0.0F,
           1.05F,
           k_back_z + 0.42F,
           k_back_z + 0.80F,
           Pal::k_wood_dark,
           k_intact);
    a.span(bx - 0.58F,
           bx + 0.58F,
           1.0F,
           1.10F,
           k_back_z + 0.48F,
           k_back_z + 0.74F,
           k_leaf_dark,
           k_normal);
    // Tether ring and chain.
    BuildingPartMaterial const metal(a.desc(), k_building_material_metal);
    a.rod(QVector3D(bx + 0.85F, 1.15F, k_back_z + 0.40F),
          QVector3D(bx + 0.85F, 1.15F, k_back_z + 0.48F),
          0.09F,
          k_iron,
          k_intact);
    a.rod(QVector3D(bx + 0.85F, 1.10F, k_back_z + 0.48F),
          QVector3D(bx + 0.55F, 0.08F, k_back_z + 1.40F),
          0.025F,
          k_iron,
          k_normal);
  }
}

void add_roof_dressing(Author& a, BuildingState state) {
  if (state == BuildingState::Destroyed) {
    return;
  }
  const bool damaged = state == BuildingState::Damaged;
  // Hayloft pavilion on the terrace, its awning in the owner's colour.
  const float loft_x = 2.6F;
  const float loft_z0 = k_back_z + 0.35F;
  const float loft_z1 = -2.75F;
  const float loft_top = k_cornice_top + 1.25F;
  {
    BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
    for (const float px : {-loft_x, 0.0F, loft_x}) {
      for (const float pz : {loft_z0, loft_z1}) {
        a.rod(QVector3D(px, k_cornice_top, pz),
              QVector3D(px, loft_top, pz),
              0.075F,
              Motif::Carthage::k_cedar,
              k_intact);
      }
    }
    a.rod(QVector3D(-loft_x, loft_top, loft_z1),
          QVector3D(loft_x, loft_top, loft_z1),
          0.06F,
          Motif::Carthage::k_cedar,
          k_intact);
  }
  {
    BuildingPartMaterial const straw(a.desc(), k_building_material_plant);
    for (int bale = 0; bale < 7; ++bale) {
      const float x = -2.0F + static_cast<float>(bale % 4) * 1.32F;
      const float y = k_cornice_top + 0.22F + (bale >= 4 ? 0.42F : 0.0F);
      a.turned(QVector3D(x + (bale >= 4 ? 0.6F : 0.0F), y, -3.7F),
               QVector3D(0.55F, 0.21F, 0.34F),
               QVector3D(0.0F, static_cast<float>(bale * 7 % 11) - 5.0F, 0.0F),
               weathered(k_straw, bale + 2, 0.08F),
               k_intact);
    }
  }
  if (!damaged) {
    BuildingPartMaterial const cloth(a.desc(), k_building_material_cloth);
    const float run = loft_z1 - loft_z0;
    for (int strip = 0; strip < 4; ++strip) {
      const float x = -loft_x + 0.59F + static_cast<float>(strip) * 1.175F;
      a.desc().add_palette_rotated_box(
          QVector3D(x, loft_top + 0.10F, (loft_z0 + loft_z1) * 0.5F),
          QVector3D(0.58F, 0.025F, run * 0.5F + 0.22F),
          QVector3D(-8.0F, 0.0F, 0.0F),
          k_team_slot,
          k_normal);
    }
    a.turned(QVector3D(0.0F, loft_top - 0.02F, loft_z1 + 0.2F),
             QVector3D(loft_x + 0.05F, 0.12F, 0.02F),
             QVector3D(-8.0F, 0.0F, 0.0F),
             Motif::Carthage::k_purple,
             k_normal);
  }

  // Ivory tusks crown the centre stall.
  Motif::add_punic_tusks(a.desc(),
                         QVector3D(0.0F, k_cornice_top + 0.02F, k_hall_front_z + 0.1F),
                         3.4F,
                         4.2F);
  {
    BuildingPartMaterial const stone_mat(a.desc(), k_building_material_stone);
    a.box(QVector3D(0.0F, k_cornice_top + 0.18F, k_hall_front_z + 0.1F),
          QVector3D(0.42F, 0.18F, 0.20F),
          Motif::Carthage::k_basalt,
          k_intact);
    a.rod(QVector3D(0.0F, k_cornice_top + 0.42F, k_hall_front_z + 0.12F),
          QVector3D(0.0F, k_cornice_top + 0.42F, k_hall_front_z + 0.34F),
          0.26F,
          Motif::Carthage::k_bronze * 1.1F,
          k_intact);
  }
}

void add_fence(Author& a, BuildingState state) {
  const bool ruined = state == BuildingState::Destroyed;
  const bool damaged = state == BuildingState::Damaged;
  BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
  const auto post = [&](float x, float z, int salt) {
    const float top = ruined && (salt % 3 != 0) ? 0.45F : 1.55F;
    a.rod(QVector3D(x, 0.0F, z),
          QVector3D(x, top, z),
          0.10F,
          weathered(Motif::Carthage::k_cedar, salt, 0.12F));
    if (!ruined) {
      a.box(QVector3D(x, top + 0.03F, z),
            QVector3D(0.13F, 0.03F, 0.13F),
            Motif::Carthage::k_basalt_light,
            k_intact);
    }
  };
  const auto rails = [&](const QVector3D& from, const QVector3D& to, int salt) {
    if (ruined && salt % 2 == 0) {
      return;
    }
    for (int rail = 0; rail < 3; ++rail) {
      if ((damaged && (salt + rail) % 5 == 0) || (ruined && rail > 0)) {
        continue;
      }
      const float y = 0.48F + static_cast<float>(rail) * 0.45F;
      a.rod(QVector3D(from.x(), y, from.z()),
            QVector3D(to.x(), y, to.z()),
            0.065F,
            weathered(Pal::k_wood, salt * 3 + rail, 0.10F));
    }
  };
  // Side fences run from the hall to the front corner.
  for (const float side : {-1.0F, 1.0F}) {
    const float x = side * k_half_x;
    const int posts = 6;
    for (int i = 0; i < posts; ++i) {
      const float z0 = k_hall_front_z + static_cast<float>(i) *
                                            (k_front_z - k_hall_front_z) / (posts - 1);
      post(x, z0, i + (side > 0.0F ? 20 : 0));
      if (i + 1 < posts) {
        const float z1 = k_hall_front_z + static_cast<float>(i + 1) *
                                              (k_front_z - k_hall_front_z) /
                                              (posts - 1);
        rails(
            QVector3D(x, 0.0F, z0), QVector3D(x, 0.0F, z1), i + (side > 0.0F ? 20 : 0));
      }
    }
    // Front fence between the corner and the gate pillar.
    const float inner = side * (k_gate_pillar_x + 0.30F);
    const float mid = (x + inner) * 0.5F;
    post(mid, k_front_z, side > 0.0F ? 41 : 43);
    rails(QVector3D(x, 0.0F, k_front_z),
          QVector3D(mid, 0.0F, k_front_z),
          side > 0.0F ? 44 : 45);
    rails(QVector3D(mid, 0.0F, k_front_z),
          QVector3D(inner, 0.0F, k_front_z),
          side > 0.0F ? 46 : 47);
  }

  // Gate pillars: basalt foot, whitewashed shaft, horned crown.
  {
    BuildingPartMaterial const masonry(a.desc(), k_building_material_stone);
    for (const float side : {-1.0F, 1.0F}) {
      const float x = side * k_gate_pillar_x;
      const float top = ruined ? 0.85F : k_gate_pillar_top;
      a.span(x - 0.32F,
             x + 0.32F,
             0.0F,
             0.40F,
             k_front_z - 0.32F,
             k_front_z + 0.32F,
             Motif::Carthage::k_basalt);
      a.span(x - 0.26F,
             x + 0.26F,
             0.40F,
             top,
             k_front_z - 0.26F,
             k_front_z + 0.26F,
             weathered(Motif::Carthage::k_whitewash, side > 0.0F ? 5 : 9, 0.04F));
      if (!ruined) {
        a.span(x - 0.31F,
               x + 0.31F,
               top,
               top + 0.10F,
               k_front_z - 0.31F,
               k_front_z + 0.31F,
               Motif::Carthage::k_whitewash,
               k_intact);
        a.span(x - 0.27F,
               x + 0.27F,
               top - 0.30F,
               top - 0.22F,
               k_front_z - 0.27F,
               k_front_z + 0.27F,
               Pal::k_teal,
               k_intact);
      }
    }
  }
  if (ruined) {
    return;
  }
  // Heavy gate leaves swung open into the paddock.
  for (const float side : {-1.0F, 1.0F}) {
    const QVector3D hinge(side * (k_gate_pillar_x - 0.28F), 0.0F, k_front_z - 0.10F);
    const float swing = side * 68.0F;
    const float yaw = 90.0F + swing;
    const float rad = yaw * 3.14159265F / 180.0F;
    const QVector3D along(std::sin(rad) * -side, 0.0F, std::cos(rad) * -side);
    for (int bar = 0; bar < 3; ++bar) {
      const float y = 0.42F + static_cast<float>(bar) * 0.46F;
      a.rod(hinge + QVector3D(0.0F, y, 0.0F),
            hinge + QVector3D(0.0F, y, 0.0F) + along * 1.12F,
            0.06F,
            weathered(Pal::k_wood, bar + 61, 0.10F),
            k_intact);
    }
    a.rod(hinge + along * 1.10F,
          hinge + along * 1.10F + QVector3D(0.0F, 1.40F, 0.0F),
          0.07F,
          Pal::k_wood_dark,
          k_intact);
    a.rod(hinge + QVector3D(0.0F, 0.40F, 0.0F),
          hinge + along * 1.10F + QVector3D(0.0F, 1.34F, 0.0F),
          0.05F,
          Pal::k_wood_dark,
          k_intact);
  }
  Motif::add_punic_standard(
      a.desc(), QVector3D(-k_gate_pillar_x - 0.62F, 0.0F, k_front_z + 0.05F), 3.0F);
  Motif::add_punic_stele(a.desc(),
                         QVector3D(k_gate_pillar_x + 0.70F, 0.0F, k_front_z + 0.12F),
                         3.4F,
                         1.0F,
                         4);
}

void add_trough(Author& a, BuildingState state) {
  const bool ruined = state == BuildingState::Destroyed;
  BuildingPartMaterial const masonry(a.desc(), k_building_material_stone);
  // A low bed with a separate curb leaves the drinking surface exposed.
  constexpr float bed = k_trough_top - 0.145F;
  a.span(k_trough_x - 0.36F,
         k_trough_x + 0.36F,
         0.0F,
         ruined ? 0.30F : bed,
         k_trough_z0,
         k_trough_z1,
         Motif::Carthage::k_basalt_light);
  if (!ruined) {
    for (float side : {-1.0F, 1.0F}) {
      float const x = k_trough_x + side * 0.315F;
      float const z = side < 0.0F ? k_trough_z0 : k_trough_z1;
      a.span(x - 0.063F,
             x + 0.063F,
             bed - 0.006F,
             k_trough_top,
             k_trough_z0,
             k_trough_z1,
             Motif::Carthage::k_basalt,
             k_intact);
      a.span(k_trough_x - 0.252F,
             k_trough_x + 0.252F,
             bed - 0.006F,
             k_trough_top,
             z - 0.05F * side - 0.07F,
             z - 0.05F * side + 0.07F,
             Motif::Carthage::k_basalt,
             k_intact);
    }
    BuildingPartMaterial const liquid(a.desc(), k_building_material_metal);
    a.span(k_trough_x - 0.26F,
           k_trough_x + 0.26F,
           bed,
           k_trough_top - 0.052F,
           k_trough_z0 + 0.11F,
           k_trough_z1 - 0.11F,
           k_water,
           k_intact);
  }
  // Cistern head and its sweep for refilling the trough.
  const QVector3D well(k_trough_x - 0.05F, 0.0F, k_trough_z1 + 0.85F);
  a.desc().add_axial_mesh(Basin::curb,
                          well,
                          well + QVector3D(0.0F, 0.70F, 0.0F),
                          0.48F,
                          Motif::Carthage::k_whitewash * 0.92F,
                          k_all);
  if (ruined) {
    return;
  }
  Basin::fill(a.desc(), well + QVector3D(0.0F, 0.43F, 0.0F), 0.48F, k_water, k_intact);
  {
    BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
    QVector3D const pivot = well + QVector3D(-0.5F, 1.78F, 0.42F);
    QVector3D const tip = well + QVector3D(0.0F, 2.25F, 0.0F);
    QVector3D const tail = pivot + (pivot - tip) * 1.20F;
    QVector3D const knot = well + QVector3D(0.0F, 1.28F, 0.0F);
    a.rod(
        pivot - QVector3D(0.0F, 1.78F, 0.0F), pivot, 0.07F, Pal::k_wood_dark, k_intact);
    a.rod(tail, tip, 0.05F, Pal::k_wood, k_normal);
    a.desc().add_axial_mesh(Basin::strand, tip, knot, 0.014F, Pal::k_rope, k_normal);
    Basin::add_pail(a.desc(), knot, 0.145F, Pal::k_wood, Pal::k_rope);
    // A stone tied to the other end balances the pail.
    a.rod(tail, tail - QVector3D(0.0F, 0.13F, 0.0F), 0.024F, Pal::k_rope, k_normal);
    BuildingPartMaterial const weight(a.desc(), k_building_material_stone);
    a.desc().add_tapered_box(tail - QVector3D(0.0F, 0.19F, 0.0F),
                             QVector3D(0.14F, 0.095F, 0.11F),
                             {.top_x = 0.76F, .top_z = 0.78F},
                             Pal::k_sandstone_shade,
                             k_normal);
  }
  for (int jar = 0; jar < 3; ++jar) {
    const QVector3D at(k_trough_x - (jar == 1 ? .055F : .15F),
                       .03F,
                       k_trough_z0 - .45F - static_cast<float>(jar) * .42F);
    add_pottery(a.desc(),
                jar == 1 ? VesselForm::StoreJar : VesselForm::WaterJar,
                at,
                at + QVector3D(0, jar == 1 ? .51F : .65F, 0),
                .17F,
                weathered(Pal::k_brick, jar + 9, .10F),
                Pal::k_brick * .58F,
                k_intact);
  }
}

void add_mounting_ramp(Author& a, BuildingState state) {
  const bool ruined = state == BuildingState::Destroyed;
  BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
  const float x0 = k_ramp_x0;
  const float x1 = k_ramp_x1;
  const float deck = ruined ? 0.6F : k_ramp_deck_top;
  for (const float px : {x0 + 0.1F, x1 - 0.1F}) {
    for (const float pz : {k_ramp_deck_z0 + 0.1F, k_ramp_deck_z1 - 0.1F}) {
      a.rod(QVector3D(px, 0.0F, pz),
            QVector3D(px, deck, pz),
            0.09F,
            Motif::Carthage::k_cedar);
    }
  }
  if (ruined) {
    a.turned(QVector3D((x0 + x1) * 0.5F, 0.35F, 0.6F),
             QVector3D(0.6F, 0.05F, 1.3F),
             QVector3D(22.0F, 8.0F, 14.0F),
             Pal::k_wood_dark,
             k_ruin);
    return;
  }
  a.span(x0,
         x1,
         deck - 0.08F,
         deck,
         k_ramp_deck_z0,
         k_ramp_deck_z1,
         Pal::k_wood_light,
         k_intact);
  // Steps down toward the gate.
  constexpr int k_steps = 8;
  for (int step = 0; step < k_steps; ++step) {
    const float t0 = static_cast<float>(step) / k_steps;
    const float z0 = k_ramp_deck_z1 + t0 * (k_ramp_foot_z - k_ramp_deck_z1);
    const float z1 = z0 + (k_ramp_foot_z - k_ramp_deck_z1) / k_steps;
    const float top = deck * (1.0F - t0) - 0.04F;
    a.span(x0 + 0.06F,
           x1 - 0.06F,
           0.0F,
           std::max(top, 0.06F),
           z0,
           z1,
           weathered(Pal::k_wood, step + 70, 0.08F),
           k_intact);
  }
  // Hand rail on the outer side and the open side.
  a.rod(QVector3D(x0 + 0.05F, deck + 0.8F, k_ramp_deck_z0),
        QVector3D(x0 + 0.05F, deck + 0.8F, k_ramp_deck_z1),
        0.04F,
        Pal::k_wood_dark,
        k_intact);
  a.rod(QVector3D(x0 + 0.05F, deck + 0.8F, k_ramp_deck_z1),
        QVector3D(x0 + 0.05F, 0.80F, k_ramp_foot_z),
        0.04F,
        Pal::k_wood_dark,
        k_intact);
  a.rod(QVector3D(x0 + 0.05F, 0.0F, k_ramp_foot_z),
        QVector3D(x0 + 0.05F, 0.80F, k_ramp_foot_z),
        0.05F,
        Pal::k_wood_dark,
        k_intact);
  a.rod(QVector3D(x0 + 0.05F, deck, k_ramp_deck_z0),
        QVector3D(x0 + 0.05F, deck + 0.8F, k_ramp_deck_z0),
        0.05F,
        Pal::k_wood_dark,
        k_intact);
  // A spare howdah waiting on the deck.
  BuildingPartMaterial const cloth(a.desc(), k_building_material_cloth);
  const float hx = (x0 + x1) * 0.5F;
  const float hz = (k_ramp_deck_z0 + k_ramp_deck_z1) * 0.5F;
  a.span(hx - 0.42F,
         hx + 0.42F,
         deck,
         deck + 0.05F,
         hz - 0.55F,
         hz + 0.55F,
         Pal::k_oxblood,
         k_normal);
  BuildingPartMaterial const wood2(a.desc(), k_building_material_wood);
  for (const float side : {-1.0F, 1.0F}) {
    a.span(hx + side * 0.34F - 0.03F,
           hx + side * 0.34F + 0.03F,
           deck + 0.05F,
           deck + 0.42F,
           hz - 0.44F,
           hz + 0.44F,
           Pal::k_wood,
           k_normal);
    a.span(hx - 0.34F,
           hx + 0.34F,
           deck + 0.05F,
           deck + 0.42F,
           hz + side * 0.44F - 0.03F,
           hz + side * 0.44F + 0.03F,
           Pal::k_wood,
           k_normal);
  }
}

void add_fodder(Author& a, BuildingState state) {
  if (state == BuildingState::Destroyed) {
    BuildingPartMaterial const ash(a.desc(), k_building_material_plant);
    a.span(k_hay_stack.x() - 0.8F,
           k_hay_stack.x() + 0.8F,
           0.0F,
           0.12F,
           k_hay_stack.z() - 0.5F,
           k_hay_stack.z() + 0.5F,
           Pal::k_earth_dark,
           k_ruin);
    return;
  }
  BuildingPartMaterial const plant(a.desc(), k_building_material_plant);
  // Cut palm and olive boughs lie in a low heap for the elephants.
  constexpr QVector3D k_bough{0.36F, 0.42F, 0.19F};
  constexpr QVector3D k_bough_dark{0.25F, 0.32F, 0.15F};
  for (int bough = 0; bough < 6; ++bough) {
    const float angle = static_cast<float>(bough) * 1.05F;
    const QVector3D at =
        k_fodder_heap + QVector3D(std::cos(angle) * 0.30F,
                                  0.07F + static_cast<float>(bough / 2) * 0.11F,
                                  std::sin(angle) * 0.24F);
    a.turned(
        at,
        QVector3D(0.58F, 0.06F, 0.17F),
        QVector3D(0.0F, angle * 57.29578F, static_cast<float>(bough % 3) * 5.0F - 5.0F),
        bough % 2 == 0 ? k_bough : k_bough_dark,
        k_intact);
  }
  // Hay rick under a thatch cap.
  a.desc().add_cylinder(k_hay_stack,
                        k_hay_stack + QVector3D(0.0F, 0.95F, 0.0F),
                        0.62F,
                        k_straw,
                        k_intact);
  a.desc().add_cone(k_hay_stack + QVector3D(0.0F, 0.95F, 0.0F),
                    k_hay_stack + QVector3D(0.0F, 1.65F, 0.0F),
                    0.70F,
                    k_straw_dark,
                    k_intact);
  BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
  a.rod(k_hay_stack + QVector3D(0.0F, 1.5F, 0.0F),
        k_hay_stack + QVector3D(0.0F, 1.95F, 0.0F),
        0.04F,
        Pal::k_wood_dark,
        k_normal);
  // Hay fork and basket by the rick.
  a.rod(k_hay_stack + QVector3D(0.80F, 0.0F, -0.55F),
        k_hay_stack + QVector3D(0.66F, 1.2F, -0.35F),
        0.025F,
        Pal::k_wood,
        k_normal);
  a.desc().add_cylinder(k_fodder_heap + QVector3D(-0.9F, 0.0F, 0.3F),
                        k_fodder_heap + QVector3D(-0.9F, 0.34F, 0.3F),
                        0.24F,
                        Pal::k_rope,
                        k_intact);
}

void add_fires(Author& a, BuildingState state) {
  if (state == BuildingState::Destroyed) {
    return;
  }
  // Incense stands burn the Punic green flame either side of the centre stall.
  for (const float side : {-1.0F, 1.0F}) {
    Motif::add_punic_incense_stand(
        a.desc(), QVector3D(side * k_pier_x[2], 0.05F, k_hall_front_z + 0.60F), 2.6F);
  }
}

} // namespace

auto build_elephant_stables_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("carthage_elephant_stables");
  Author a(desc);
  add_ground(a);
  add_hall(a, state);
  add_stall_fittings(a, state);
  add_roof_dressing(a, state);
  add_fence(a, state);
  add_trough(a, state);
  add_mounting_ramp(a, state);
  add_fodder(a, state);
  add_fires(a, state);
  return desc;
}

} // namespace Render::GL::Carthage
