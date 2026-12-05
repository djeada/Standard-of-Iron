#include <QVector3D>

#include <array>
#include <cmath>
#include <cstdint>
#include <string>

#include "render/entity/building_ornaments.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/entity/nations/roman/military_building_parts.h"
#include "render/entity/nations/roman/nation_buildings_authoring.h"
#include "render/entity/roman_nation_buildings_layout.h"

namespace Render::GL::Roman {

namespace {

namespace Pal = BuildingPalette;
using namespace MilitaryBuilding;

void add_fabrica_hall(Author& a, BuildingState state) {
  using namespace RomanFabrica;
  const bool ruined = state == BuildingState::Destroyed;
  const float hx = k_half_x - 0.12F;
  const float plinth_y = 0.24F;
  const float wall_top = ruined ? 1.0F : k_hall_eave;

  {
    BuildingPartMaterial const stone(a.desc(), k_building_material_stone);
    // Stepped tufa plinth under the workshop hall and a crisp travertine-flagged yard
    // with low stone perimeter curbs (cohesive with roman_barracks &
    // roman_marketplace).
    a.span(-hx - 0.18F,
           hx + 0.18F,
           -0.06F,
           0.10F,
           k_back_z - 0.18F,
           k_front_z + 0.04F,
           Motif::Rome::k_tufa_dark);
    a.span(-hx - 0.10F,
           hx + 0.10F,
           0.10F,
           plinth_y,
           k_back_z - 0.10F,
           k_hall_front_z + 0.16F,
           Motif::Rome::k_tufa);
    // Flagged limestone workshop yard + front steps up to the hall.
    a.span(-hx - 0.06F,
           hx + 0.06F,
           0.04F,
           0.12F,
           k_hall_front_z + 0.16F,
           k_front_z - 0.06F,
           weathered(Pal::k_limestone_shade, 4, 0.04F));
    // Low stone yard enclosure curbs on the left, right, and front corners.
    for (const float side : {-1.0F, 1.0F}) {
      a.span(side > 0.0F ? hx - 0.12F : -hx - 0.08F,
             side > 0.0F ? hx + 0.08F : -hx + 0.12F,
             0.10F,
             0.36F,
             k_hall_front_z + 0.16F,
             k_front_z - 0.06F,
             Motif::Rome::k_tufa,
             k_intact);
      // Front corner stone bollards framing the yard entry.
      a.span(side * (hx - 0.06F) - 0.18F,
             side * (hx - 0.06F) + 0.18F,
             0.10F,
             0.62F,
             k_front_z - 0.34F,
             k_front_z - 0.02F,
             Pal::k_limestone,
             k_intact);
      a.span(side * (hx - 0.06F) - 0.22F,
             side * (hx - 0.06F) + 0.22F,
             0.62F,
             0.70F,
             k_front_z - 0.38F,
             k_front_z + 0.02F,
             Pal::k_limestone_shade,
             k_intact);
    }

    // Back and side walls: Pompeian oxblood lower dado + travertine belt + warm Roman
    // plaster.
    const float dado_y = ruined ? 0.72F : 0.92F;
    a.span(
        -hx, hx, plinth_y, dado_y, k_back_z, k_back_z + 0.32F, Motif::Rome::k_oxblood);
    if (!ruined) {
      a.span(-hx + 0.28F,
             hx - 0.28F,
             dado_y,
             dado_y + 0.08F,
             k_back_z - 0.03F,
             k_back_z + 0.335F,
             Pal::k_limestone,
             k_intact);
      a.span(-hx,
             hx,
             dado_y + 0.08F,
             wall_top,
             k_back_z,
             k_back_z + 0.32F,
             weathered(Pal::k_plaster, 2, 0.04F),
             k_intact);
    }

    for (const float side : {-1.0F, 1.0F}) {
      const float wx0 = side > 0.0F ? hx - 0.32F : -hx;
      const float wx1 = side > 0.0F ? hx : -hx + 0.32F;
      a.span(wx0,
             wx1,
             plinth_y,
             dado_y,
             k_back_z + 0.32F,
             k_hall_front_z,
             Motif::Rome::k_oxblood);
      if (!ruined) {
        a.span(wx0 - 0.03F,
               wx1 + 0.03F,
               dado_y,
               dado_y + 0.08F,
               k_back_z + 0.30F,
               k_hall_front_z + 0.03F,
               Pal::k_limestone,
               k_intact);
        a.span(wx0,
               wx1,
               dado_y + 0.08F,
               wall_top,
               k_back_z + 0.32F,
               k_hall_front_z,
               weathered(Pal::k_plaster, side > 0.0F ? 6 : 7, 0.04F),
               k_intact);
        // Recessed side ventilation window with stone sill & lintel.
        const float mid_w_z = (k_back_z + k_hall_front_z) * 0.5F;
        const float outer_x = side > 0.0F ? hx : -hx;
        a.span(outer_x - 0.03F,
               outer_x + 0.03F,
               1.22F,
               1.66F,
               mid_w_z - 0.36F,
               mid_w_z + 0.36F,
               k_shadow,
               k_intact);
        a.span(outer_x - 0.06F,
               outer_x + 0.06F,
               1.16F,
               1.22F,
               mid_w_z - 0.44F,
               mid_w_z + 0.44F,
               Pal::k_limestone,
               k_intact);
        a.span(outer_x - 0.06F,
               outer_x + 0.06F,
               1.66F,
               1.73F,
               mid_w_z - 0.44F,
               mid_w_z + 0.44F,
               Pal::k_limestone,
               k_intact);
      }
      // Corner travertine pilasters framing the facade and rear.
      for (const float pz : {k_back_z + 0.14F, k_hall_front_z - 0.14F}) {
        a.span(side * (hx - 0.12F) - 0.16F,
               side * (hx - 0.12F) + 0.16F,
               plinth_y,
               wall_top - 0.02F,
               pz - 0.16F,
               pz + 0.16F,
               Pal::k_limestone,
               k_intact);
      }
    }

    // Open workshop arcade across the front: heavy moulded limestone piers with bases &
    // capitals.
    for (const float px : {-hx + 1.56F, 0.0F, hx - 1.56F}) {
      a.span(px - 0.22F,
             px + 0.22F,
             plinth_y,
             plinth_y + 0.16F,
             k_hall_front_z - 0.34F,
             k_hall_front_z + 0.04F,
             Pal::k_limestone_shade);
      a.span(px - 0.17F,
             px + 0.17F,
             plinth_y + 0.16F,
             ruined ? 0.65F : wall_top - 0.14F,
             k_hall_front_z - 0.30F,
             k_hall_front_z,
             weathered(Pal::k_limestone, static_cast<int>(px * 10.0F) + 30, 0.04F));
      if (!ruined) {
        a.span(px - 0.23F,
               px + 0.23F,
               wall_top - 0.14F,
               wall_top,
               k_hall_front_z - 0.35F,
               k_hall_front_z + 0.05F,
               Pal::k_limestone,
               k_intact);
      }
    }

    // Shadowed workshop interior so the open arcade reads deep and warm against the
    // forges.
    a.span(-hx + 0.32F,
           hx - 0.32F,
           plinth_y,
           plinth_y + 0.02F,
           k_back_z + 0.32F,
           k_hall_front_z,
           k_charcoal * 2.4F,
           k_intact);
    a.span(-hx + 0.33F,
           hx - 0.33F,
           plinth_y + 0.02F,
           wall_top - 0.02F,
           k_back_z + 0.34F,
           k_back_z + 0.36F,
           k_shadow * 2.2F,
           k_intact);

    if (!ruined) {
      // Heavy limestone entablature + Pompeian oxblood frieze + team banner accent.
      a.span(-hx - 0.10F,
             hx + 0.10F,
             wall_top - 0.12F,
             wall_top + 0.04F,
             k_hall_front_z - 0.36F,
             k_hall_front_z + 0.09F,
             Pal::k_limestone,
             k_intact);
      a.span(-hx - 0.06F,
             hx + 0.06F,
             wall_top - 0.28F,
             wall_top - 0.12F,
             k_hall_front_z - 0.03F,
             k_hall_front_z + 0.068F,
             Motif::Rome::k_oxblood,
             k_intact);
      // Team-colored legionary workshop plaques flanking the central bucranium.
      for (const float sx : {-1.0F, 1.0F}) {
        a.desc().add_palette_rotated_box(
            QVector3D(sx * 0.85F, wall_top - 0.20F, k_hall_front_z + 0.082F),
            QVector3D(0.32F, 0.065F, 0.014F),
            QVector3D(0.0F, 0.0F, 0.0F),
            k_team_slot,
            k_normal);
      }
    }
  }

  if (ruined) {
    BuildingPartMaterial const tiles(a.desc(), k_building_material_ceramic);
    for (int heap = 0; heap < 6; ++heap) {
      a.turned(QVector3D(-2.4F + static_cast<float>(heap) * 0.95F,
                         0.35F,
                         -1.7F + std::sin(static_cast<float>(heap) * 1.9F) * 0.6F),
               QVector3D(0.45F, 0.12F, 0.35F),
               QVector3D(static_cast<float>(heap * 11 % 25),
                         static_cast<float>(heap * 47),
                         6.0F),
               weathered(Pal::k_terracotta_dark, heap, 0.1F),
               k_ruin);
    }
    return;
  }

  // Timber roof truss tie-beams, knee-braces, and overhanging rafter tails.
  const float ridge =
      state == BuildingState::Damaged ? k_hall_ridge - 0.22F : k_hall_ridge;
  const float mid_z = (k_back_z + k_hall_front_z) * 0.5F;
  const float half_depth = (k_hall_front_z - k_back_z) * 0.5F + 0.38F;
  {
    BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
    for (const float px : {-hx + 1.56F, 0.0F, hx - 1.56F}) {
      for (const float dir : {-1.0F, 1.0F}) {
        a.rod(QVector3D(px, wall_top - 0.44F, k_hall_front_z - 0.14F),
              QVector3D(px + dir * 0.34F, wall_top - 0.12F, k_hall_front_z - 0.14F),
              0.042F,
              Pal::k_cedar_dark,
              k_intact);
      }
    }
    // Exposed dark cedar rafter tails projecting under the front & back eaves.
    for (int r = 0; r < 11; ++r) {
      const float rx =
          -hx + 0.10F + static_cast<float>(r) * ((2.0F * hx - 0.20F) / 10.0F);
      a.rod(QVector3D(rx, wall_top - 0.03F, k_back_z - 0.32F),
            QVector3D(rx, wall_top - 0.03F, k_hall_front_z + 0.32F),
            0.035F,
            Pal::k_cedar_dark,
            k_normal);
    }
  }

  // Ribbed Roman terracotta roof + raised louvered smoke clerestory monitor along the
  // ridge!
  {
    BuildingPartMaterial const tiles(a.desc(), k_building_material_ceramic);
    const float rise = ridge - k_hall_eave;
    const float angle = std::atan2(rise, half_depth) * k_deg;
    for (const float side : {-1.0F, 1.0F}) {
      a.turned(QVector3D(0.0F,
                         k_hall_eave + rise * 0.5F + 0.03F,
                         mid_z + side * half_depth * 0.5F),
               QVector3D(hx + 0.30F, 0.05F, std::hypot(rise, half_depth) * 0.5F),
               QVector3D(side * angle, 0.0F, 0.0F),
               Pal::k_terracotta,
               k_intact);
      for (int rib = 0; rib < 15; ++rib) {
        const float x =
            -hx - 0.10F + static_cast<float>(rib) * ((2.0F * hx + 0.20F) / 14.0F);
        a.turned(QVector3D(x,
                           k_hall_eave + rise * 0.5F + 0.085F,
                           mid_z + side * half_depth * 0.5F),
                 QVector3D(0.044F, 0.030F, std::hypot(rise, half_depth) * 0.5F),
                 QVector3D(side * angle, 0.0F, 0.0F),
                 weathered(Pal::k_terracotta_dark, rib, 0.08F),
                 k_normal);
      }
    }
    a.span(-hx - 0.32F,
           hx + 0.32F,
           ridge,
           ridge + 0.09F,
           mid_z - 0.09F,
           mid_z + 0.09F,
           Pal::k_terracotta_dark,
           k_intact);

    // Raised timber-louvered forge ventilation clerestory centered on the roof ridge.
    const float cl_hx = 1.15F;
    const float cl_y0 = ridge + 0.02F;
    const float cl_y1 = ridge + 0.42F;
    {
      BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
      a.span(-cl_hx,
             cl_hx,
             cl_y0,
             cl_y1,
             mid_z - 0.34F,
             mid_z + 0.34F,
             k_shadow,
             k_intact);
      for (int p = 0; p < 5; ++p) {
        const float px = -cl_hx + static_cast<float>(p) * (2.0F * cl_hx / 4.0F);
        for (const float sz : {-0.34F, 0.34F}) {
          a.rod(QVector3D(px, cl_y0, mid_z + sz),
                QVector3D(px, cl_y1 + 0.04F, mid_z + sz),
                0.036F,
                Pal::k_cedar_dark,
                k_intact);
        }
      }
    }
    for (const float side : {-1.0F, 1.0F}) {
      a.turned(QVector3D(0.0F, cl_y1 + 0.12F, mid_z + side * 0.24F),
               QVector3D(cl_hx + 0.16F, 0.035F, 0.32F),
               QVector3D(side * 24.0F, 0.0F, 0.0F),
               Pal::k_terracotta,
               k_intact);
    }
    a.span(-cl_hx - 0.18F,
           cl_hx + 0.18F,
           cl_y1 + 0.22F,
           cl_y1 + 0.29F,
           mid_z - 0.06F,
           mid_z + 0.06F,
           Pal::k_terracotta_dark,
           k_intact);

    // Gable infill on left & right ends with limestone raking cornice.
    for (const float side : {-1.0F, 1.0F}) {
      for (int step = 0; step < 4; ++step) {
        const float y0 =
            k_hall_eave + (ridge - k_hall_eave) * static_cast<float>(step) / 4.0F;
        const float y1 =
            k_hall_eave + (ridge - k_hall_eave) * static_cast<float>(step + 1) / 4.0F;
        const float half =
            (half_depth - 0.34F) * (1.0F - static_cast<float>(step) / 4.0F);
        a.span(side * hx - 0.16F,
               side * hx + 0.16F,
               y0,
               y1,
               mid_z - half,
               mid_z + half,
               weathered(Pal::k_plaster, 11 + step, 0.04F),
               k_intact);
      }
    }
  }

  for (const float side : {-1.0F, 1.0F}) {
    Motif::add_roman_acroterion(
        a.desc(), QVector3D(side * (hx + 0.12F), ridge + 0.09F, mid_z), 2.4F, false);
  }
  Motif::add_roman_acroterion(
      a.desc(), QVector3D(0.0F, ridge + 0.72F, mid_z), 2.0F, true);
  Motif::add_roman_bucranium(
      a.desc(),
      QVector3D(0.0F, k_hall_eave - 0.20F, k_hall_front_z + 0.06F),
      2.6F,
      1.0F);
}

void add_fabrica_forges(Author& a, BuildingState state) {
  using namespace RomanFabrica;
  const bool ruined = state == BuildingState::Destroyed;
  for (std::size_t i = 0; i < k_forges.size(); ++i) {
    const QVector3D f = k_forges[i];
    {
      BuildingPartMaterial const brick(a.desc(), k_building_material_stone);
      // Stepped Roman brick hearth with tufa stone workbench mantel.
      a.span(f.x() - 0.62F,
             f.x() + 0.62F,
             0.24F,
             0.84F,
             f.z() - 0.50F,
             f.z() + 0.48F,
             weathered(k_brick, static_cast<int>(i) + 3, 0.06F));
      a.span(f.x() - 0.66F,
             f.x() + 0.66F,
             0.84F,
             0.90F,
             f.z() - 0.54F,
             f.z() + 0.52F,
             Motif::Rome::k_tufa,
             k_intact);
      a.span(f.x() - 0.40F,
             f.x() + 0.40F,
             0.90F,
             0.94F,
             f.z() - 0.30F,
             f.z() + 0.30F,
             k_charcoal,
             k_intact);
      if (!ruined) {
        // Corbelled brick forge hood supported by twin brick cheek piers.
        for (const float side : {-1.0F, 1.0F}) {
          a.span(f.x() + side * 0.48F - 0.08F,
                 f.x() + side * 0.48F + 0.08F,
                 0.90F,
                 1.48F,
                 f.z() - 0.44F,
                 f.z() + 0.42F,
                 weathered(k_brick_dark, 21 + static_cast<int>(i), 0.06F),
                 k_intact);
        }
        a.span(f.x() - 0.58F,
               f.x() + 0.58F,
               1.46F,
               1.72F,
               f.z() - 0.52F,
               f.z() + 0.46F,
               weathered(k_brick, static_cast<int>(i) + 7, 0.06F),
               k_intact);
        a.span(f.x() - 0.44F,
               f.x() + 0.44F,
               1.72F,
               1.96F,
               f.z() - 0.46F,
               f.z() + 0.28F,
               weathered(k_brick_dark, static_cast<int>(i) + 8, 0.06F),
               k_intact);
        // Ashlar-trimmed chimney stack rising cleanly through the terracotta roof with
        // limestone collar & cornice cap.
        const float chim_top = k_hall_ridge + 0.88F;
        a.span(f.x() - 0.28F,
               f.x() + 0.28F,
               1.96F,
               chim_top,
               f.z() - 0.42F,
               f.z() + 0.12F,
               weathered(k_brick, static_cast<int>(i) + 9, 0.05F),
               k_intact);
        a.span(f.x() - 0.34F,
               f.x() + 0.34F,
               chim_top - 0.14F,
               chim_top - 0.06F,
               f.z() - 0.48F,
               f.z() + 0.18F,
               Pal::k_limestone,
               k_intact);
        a.span(f.x() - 0.36F,
               f.x() + 0.36F,
               chim_top,
               chim_top + 0.10F,
               f.z() - 0.50F,
               f.z() + 0.20F,
               Motif::Rome::k_tufa_dark,
               k_intact);
      }
    }
    if (ruined) {
      continue;
    }
    {
      BuildingPartLabel const flame(a.desc(), std::string(Motif::k_fire_label));
      a.cone(f + QVector3D(0.0F, 0.92F, 0.0F),
             f + QVector3D(0.0F, 1.38F, 0.0F),
             Motif::k_fire_radius * 3.1F,
             k_fire,
             k_normal);
    }
    // Framed leather bellows feeding the forge.
    const float side = i == 0 ? -1.0F : 1.0F;
    {
      BuildingPartMaterial const wood(a.desc(), k_building_material_wood);
      a.rod(f + QVector3D(side * 0.88F, 0.24F, -0.20F),
            f + QVector3D(side * 0.88F, 0.60F, -0.05F),
            0.032F,
            Pal::k_cedar_dark,
            k_intact);
      a.rod(f + QVector3D(side * 0.88F, 0.24F, 0.12F),
            f + QVector3D(side * 0.88F, 0.60F, -0.05F),
            0.032F,
            Pal::k_cedar_dark,
            k_intact);
    }
    {
      BuildingPartMaterial const leather(a.desc(), k_building_material_leather);
      a.turned(f + QVector3D(side * 0.88F, 0.60F, -0.05F),
               QVector3D(0.24F, 0.11F, 0.34F),
               QVector3D(8.0F, 0.0F, 0.0F),
               k_leather_dark,
               k_intact);
    }
    // Iron-banded oak anvil block & horned Roman anvil in the yard.
    const QVector3D anvil = k_anvils[i];
    {
      BuildingPartMaterial const wood(a.desc(), k_building_material_wood);
      a.rod(anvil + QVector3D(0.0F, 0.08F, 0.0F),
            anvil + QVector3D(0.0F, 0.46F, 0.0F),
            0.18F,
            Pal::k_cedar_dark,
            k_intact);
    }
    {
      BuildingPartMaterial const metal(a.desc(), k_building_material_metal);
      a.rod(anvil + QVector3D(0.0F, 0.36F, 0.0F),
            anvil + QVector3D(0.0F, 0.42F, 0.0F),
            0.19F,
            k_iron,
            k_normal);
      a.box(anvil + QVector3D(0.0F, 0.54F, 0.0F),
            QVector3D(0.22F, 0.085F, 0.11F),
            k_iron,
            k_intact);
      a.cone(anvil + QVector3D(0.20F, 0.56F, 0.0F),
             anvil + QVector3D(0.42F, 0.58F, 0.0F),
             0.065F,
             k_iron,
             k_intact);
      a.box(anvil + QVector3D(-0.02F, 0.635F, 0.0F),
            QVector3D(0.17F, 0.012F, 0.028F),
            k_iron_hot,
            k_normal);
    }
  }
}

void add_fabrica_yard(Author& a, BuildingState state) {
  using namespace RomanFabrica;
  if (state == BuildingState::Destroyed) {
    return;
  }

  // Stone-rimmed quenching cistern with cool water & bronze-hooped water barrel.
  {
    BuildingPartMaterial const stone(a.desc(), k_building_material_stone);
    a.span(k_quench.x() - 0.52F,
           k_quench.x() + 0.52F,
           0.08F,
           0.48F,
           k_quench.z() - 0.26F,
           k_quench.z() + 0.26F,
           Motif::Rome::k_tufa_dark);
    a.span(k_quench.x() - 0.56F,
           k_quench.x() + 0.56F,
           0.44F,
           0.50F,
           k_quench.z() - 0.30F,
           k_quench.z() + 0.30F,
           Pal::k_limestone_shade,
           k_intact);
    a.span(k_quench.x() - 0.42F,
           k_quench.x() + 0.42F,
           0.42F,
           0.46F,
           k_quench.z() - 0.18F,
           k_quench.z() + 0.18F,
           QVector3D(0.16F, 0.30F, 0.34F),
           k_intact);
  }

  // Covered timber-and-terracotta weapon & armor rack bays along both yard flanks!
  for (const float side : {-1.0F, 1.0F}) {
    const float x = side * (k_half_x - 0.44F);
    {
      BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
      for (const float pz : {0.28F, 1.62F}) {
        a.rod(QVector3D(x, 0.08F, pz),
              QVector3D(x, 1.68F, pz),
              0.048F,
              Pal::k_cedar_dark,
              k_intact);
        a.rod(QVector3D(x + side * 0.28F, 0.08F, pz),
              QVector3D(x + side * 0.28F, 1.88F, pz),
              0.048F,
              Pal::k_cedar_dark,
              k_intact);
      }
      a.rod(QVector3D(x, 1.18F, 0.28F),
            QVector3D(x, 1.18F, 1.62F),
            0.036F,
            Pal::k_cedar,
            k_intact);
      a.rod(QVector3D(x, 1.66F, 0.26F),
            QVector3D(x, 1.66F, 1.64F),
            0.042F,
            Pal::k_cedar_dark,
            k_intact);
    }
    // Terracotta lean-to awning sheltering each weapon rack.
    {
      BuildingPartMaterial const tiles(a.desc(), k_building_material_ceramic);
      a.turned(QVector3D(x + side * 0.14F, 1.80F, 0.95F),
               QVector3D(0.38F, 0.035F, 0.78F),
               QVector3D(0.0F, 0.0F, side * 24.0F),
               Pal::k_terracotta,
               k_intact);
      for (int rib = 0; rib < 5; ++rib) {
        const float rz = 0.28F + static_cast<float>(rib) * (1.34F / 4.0F);
        a.turned(QVector3D(x + side * 0.14F, 1.84F, rz),
                 QVector3D(0.37F, 0.022F, 0.030F),
                 QVector3D(0.0F, 0.0F, side * 24.0F),
                 Pal::k_terracotta_dark,
                 k_normal);
      }
    }
  }

  for (int shield = 0; shield < 3; ++shield) {
    add_scutum(
        a,
        QVector3D(-k_half_x + 0.54F, 0.50F, 0.52F + static_cast<float>(shield) * 0.44F),
        90.0F,
        12.0F);
  }
  {
    BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
    for (int pilum = 0; pilum < 7; ++pilum) {
      const float z = 0.44F + static_cast<float>(pilum) * 0.165F;
      a.rod(QVector3D(k_half_x - 0.60F, 0.08F, z),
            QVector3D(k_half_x - 0.46F, 1.48F, z),
            0.015F,
            Pal::k_cedar_light,
            k_intact);
    }
    BuildingPartMaterial const metal(a.desc(), k_building_material_metal);
    for (int pilum = 0; pilum < 7; ++pilum) {
      const float z = 0.44F + static_cast<float>(pilum) * 0.165F;
      a.rod(QVector3D(k_half_x - 0.46F, 1.48F, z),
            QVector3D(k_half_x - 0.43F, 1.82F, z),
            0.009F,
            k_iron_bright,
            k_normal);
    }
  }

  // Grindstone on its timber A-frame.
  {
    BuildingPartMaterial const stone(a.desc(), k_building_material_stone);
    a.rod(k_grindstone + QVector3D(-0.07F, 0.66F, 0.0F),
          k_grindstone + QVector3D(0.07F, 0.66F, 0.0F),
          0.34F,
          Motif::Rome::k_tufa,
          k_intact);
    BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
    for (const float dx : {-0.19F, 0.19F}) {
      a.rod(k_grindstone + QVector3D(dx, 0.08F, -0.32F),
            k_grindstone + QVector3D(dx, 0.66F, 0.0F),
            0.032F,
            Pal::k_cedar_dark,
            k_intact);
      a.rod(k_grindstone + QVector3D(dx, 0.08F, 0.32F),
            k_grindstone + QVector3D(dx, 0.66F, 0.0F),
            0.032F,
            Pal::k_cedar_dark,
            k_intact);
    }
    a.rod(k_grindstone + QVector3D(-0.26F, 0.66F, 0.0F),
          k_grindstone + QVector3D(0.26F, 0.66F, 0.0F),
          0.025F,
          k_iron,
          k_normal);
  }

  // Walled charcoal bunker & stacked iron/bronze ingots on timber pallets.
  {
    BuildingPartMaterial const stone(a.desc(), k_building_material_stone);
    a.span(k_charcoal.x() - 0.62F,
           k_charcoal.x() + 0.62F,
           0.08F,
           0.32F,
           k_charcoal.z() - 0.56F,
           k_charcoal.z() + 0.56F,
           Motif::Rome::k_tufa_dark,
           k_intact);
    a.cone(k_charcoal + QVector3D(0.0F, 0.12F, 0.0F),
           k_charcoal + QVector3D(0.0F, 0.64F, 0.0F),
           0.58F,
           k_charcoal);
    BuildingPartMaterial const metal(a.desc(), k_building_material_metal);
    for (int bar = 0; bar < 6; ++bar) {
      a.box(QVector3D(1.48F + static_cast<float>(bar % 3) * 0.15F,
                      0.14F + (bar >= 3 ? 0.085F : 0.0F),
                      2.02F),
            QVector3D(0.055F, 0.042F, 0.34F),
            bar % 2 == 0 ? k_iron_bright : Pal::k_bronze,
            k_intact);
    }
  }

  // Detailed Roman supply cart with side-rails, iron wheel hubs, and loaded scuta.
  {
    BuildingPartMaterial const wood(a.desc(), k_building_material_wood);
    const QVector3D cart(-1.05F, 0.08F, 2.15F);
    a.span(cart.x() - 0.58F,
           cart.x() + 0.58F,
           0.40F,
           0.48F,
           cart.z() - 0.38F,
           cart.z() + 0.38F,
           Pal::k_cedar_light,
           k_intact);
    // Plank side rails.
    for (const float sz : {-0.37F, 0.37F}) {
      a.span(cart.x() - 0.56F,
             cart.x() + 0.56F,
             0.48F,
             0.64F,
             cart.z() + sz - 0.025F,
             cart.z() + sz + 0.025F,
             Pal::k_cedar,
             k_intact);
    }
    for (const float side : {-1.0F, 1.0F}) {
      a.rod(cart + QVector3D(0.0F, 0.33F, side * 0.40F),
            cart + QVector3D(0.0F, 0.33F, side * 0.48F),
            0.33F,
            Pal::k_cedar_dark,
            k_intact);
      a.rod(cart + QVector3D(0.0F, 0.33F, side * 0.47F),
            cart + QVector3D(0.0F, 0.33F, side * 0.52F),
            0.08F,
            k_iron,
            k_normal);
    }
    a.rod(cart + QVector3D(0.58F, 0.44F, -0.14F),
          cart + QVector3D(1.36F, 0.14F, -0.14F),
          0.028F,
          Pal::k_cedar_dark,
          k_intact);
    a.rod(cart + QVector3D(0.58F, 0.44F, 0.14F),
          cart + QVector3D(1.36F, 0.14F, 0.14F),
          0.028F,
          Pal::k_cedar_dark,
          k_intact);
    add_scutum(a, cart + QVector3D(-0.18F, 0.72F, 0.0F), 180.0F, 72.0F, k_normal);
    add_scutum(a, cart + QVector3D(0.24F, 0.76F, 0.0F), 180.0F, 72.0F, k_normal);
  }

  // Twin Roman bronze braziers flanking the Fabrica courtyard entry.
  for (const float side : {-1.0F, 1.0F}) {
    add_roman_brazier(a, QVector3D(side * 1.85F, 0.08F, k_front_z - 0.22F));
  }
}

} // namespace

auto build_fabrica_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("roman_fabrica");
  MilitaryBuilding::Author a(desc);
  add_fabrica_hall(a, state);
  add_fabrica_forges(a, state);
  add_fabrica_yard(a, state);
  return desc;
}

} // namespace Render::GL::Roman
