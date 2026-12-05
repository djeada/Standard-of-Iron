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

// A classical Roman column with stepped plinth, shaft, necking ring, and abacus
// capital.
void add_roman_column(Author& a,
                      const QVector3D& foot,
                      float height,
                      float radius,
                      BuildingStateMask states = k_intact) {
  BuildingPartMaterial const stone(a.desc(), k_building_material_stone);
  const float base_h = 0.12F;
  const float cap_h = 0.14F;
  a.box(foot + QVector3D(0.0F, base_h * 0.5F, 0.0F),
        QVector3D(radius * 1.42F, base_h * 0.5F, radius * 1.42F),
        Pal::k_limestone_shade,
        states);
  a.rod(foot + QVector3D(0.0F, base_h, 0.0F),
        foot + QVector3D(0.0F, height - cap_h, 0.0F),
        radius,
        Pal::k_marble,
        states);
  a.rod(foot + QVector3D(0.0F, height - cap_h - 0.04F, 0.0F),
        foot + QVector3D(0.0F, height - cap_h, 0.0F),
        radius * 1.16F,
        Pal::k_limestone,
        states);
  a.box(foot + QVector3D(0.0F, height - cap_h * 0.5F, 0.0F),
        QVector3D(radius * 1.48F, cap_h * 0.5F, radius * 1.48F),
        Pal::k_limestone,
        states);
}

// A leather contubernium tent (papilio) with pitched panels, ridge beam, seam ribs, and
// shadowed triangular doorway.
void add_papilio(Author& a,
                 const QVector3D& c,
                 float half_w,
                 float half_l,
                 float ridge,
                 BuildingState state,
                 int salt) {
  if (state == BuildingState::Destroyed) {
    a.turned(c + QVector3D(0.0F, 0.05F, 0.0F),
             QVector3D(half_w, 0.03F, half_l),
             QVector3D(2.0F, static_cast<float>(salt * 23 % 40) - 20.0F, 3.0F),
             k_leather_dark * 0.6F,
             k_ruin);
    return;
  }
  const float top =
      state == BuildingState::Damaged && salt % 2 == 0 ? ridge * 0.72F : ridge;
  const float slope_len = std::hypot(top, half_w);
  const float slope_deg = std::atan2(top, half_w) * k_deg;
  {
    BuildingPartMaterial const leather(a.desc(), k_building_material_leather);
    for (const float side : {-1.0F, 1.0F}) {
      a.turned(c + QVector3D(side * half_w * 0.5F, top * 0.5F, 0.0F),
               QVector3D(slope_len * 0.52F, 0.028F, half_l),
               QVector3D(0.0F, 0.0F, -side * slope_deg),
               weathered(k_leather, salt * 3 + (side > 0.0F ? 1 : 2), 0.07F),
               k_intact);
      // Stitched leather panel seams across the tent slope.
      for (const float dz : {-half_l * 0.45F, 0.0F, half_l * 0.45F}) {
        a.turned(c + QVector3D(side * half_w * 0.5F, top * 0.5F + 0.015F, dz),
                 QVector3D(slope_len * 0.50F, 0.012F, 0.018F),
                 QVector3D(0.0F, 0.0F, -side * slope_deg),
                 k_leather_dark,
                 k_normal);
      }
    }
    // Back gable leather closure and shadowed front doorway.
    for (int step = 0; step < 3; ++step) {
      const float t = (static_cast<float>(step) + 0.5F) / 3.0F;
      a.box(c + QVector3D(0.0F, top * t, -half_l + 0.018F),
            QVector3D(half_w * (1.0F - t) * 0.92F, top / 6.0F, 0.016F),
            k_leather_dark,
            k_intact);
      a.box(c + QVector3D(0.0F, top * t, half_l - 0.015F),
            QVector3D(half_w * (1.0F - t) * 0.72F, top / 6.0F, 0.014F),
            k_shadow,
            k_intact);
    }
  }
  {
    BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
    a.rod(c + QVector3D(0.0F, top + 0.015F, -half_l - 0.06F),
          c + QVector3D(0.0F, top + 0.015F, half_l + 0.06F),
          0.028F,
          Pal::k_cedar_dark,
          k_intact);
    // Tent upright poles and corner pegs.
    for (const float dz : {-half_l, half_l}) {
      a.rod(c + QVector3D(0.0F, 0.0F, dz),
            c + QVector3D(0.0F, top + 0.06F, dz),
            0.022F,
            Pal::k_cedar_dark,
            k_intact);
    }
    for (const float sx : {-1.0F, 1.0F}) {
      for (const float dz : {-half_l * 0.75F, half_l * 0.75F}) {
        a.rod(c + QVector3D(sx * (half_w + 0.08F), 0.0F, dz),
              c + QVector3D(sx * (half_w + 0.13F), 0.12F, dz),
              0.014F,
              Pal::k_cedar,
              k_normal);
      }
    }
  }
}

// A pyramidal terracotta-tiled watchtower roof matching roman_barracks.
void add_roman_tower_roof(Author& a,
                          const QVector3D& center,
                          float eave_y,
                          float peak_y,
                          float half_span,
                          BuildingStateMask states = k_intact) {
  BuildingPartMaterial const tiles(a.desc(), k_building_material_ceramic);
  const float rise = peak_y - eave_y;
  const float slope_len = std::hypot(rise, half_span);
  const float tilt = std::atan2(rise, half_span) * k_deg;
  for (const float side : {-1.0F, 1.0F}) {
    a.turned(QVector3D(center.x(),
                       eave_y + rise * 0.5F,
                       center.z() + side * half_span * 0.5F),
             QVector3D(half_span, 0.042F, slope_len * 0.52F),
             QVector3D(side * tilt, 0.0F, 0.0F),
             Pal::k_terracotta,
             states);
    a.turned(QVector3D(center.x() + side * half_span * 0.5F,
                       eave_y + rise * 0.5F,
                       center.z()),
             QVector3D(slope_len * 0.52F, 0.042F, half_span),
             QVector3D(0.0F, 0.0F, -side * tilt),
             Pal::k_terracotta_dark,
             states);
  }
  a.cone(QVector3D(center.x(), eave_y + rise * 0.72F, center.z()),
         QVector3D(center.x(), peak_y + 0.14F, center.z()),
         half_span * 0.32F,
         Pal::k_terracotta_dark,
         states);
  BuildingPartMaterial const metal(a.desc(), k_building_material_metal);
  a.rod(QVector3D(center.x(), peak_y + 0.08F, center.z()),
        QVector3D(center.x(), peak_y + 0.28F, center.z()),
        0.022F,
        Pal::k_gold,
        k_normal);
}

void add_castra_rampart(Author& a, BuildingState state) {
  using namespace RomanCastra;
  const bool ruined = state == BuildingState::Destroyed;
  const float outer = k_half + k_rampart_half_width;
  {
    BuildingPartMaterial const stone(a.desc(), k_building_material_stone);
    // Trampled camp ground, outer fossa ditch, and crisp stone-curbed via praetoria &
    // via principalis crossing the camp interior.
    a.span(-k_half, k_half, -0.08F, 0.02F, -k_half, k_half, k_earth);
    for (const float side : {-1.0F, 1.0F}) {
      a.span(-outer - 0.45F,
             outer + 0.45F,
             -0.10F,
             0.012F,
             side * (outer + 0.22F) - 0.22F,
             side * (outer + 0.22F) + 0.22F,
             k_ditch);
      a.span(side * (outer + 0.22F) - 0.22F,
             side * (outer + 0.22F) + 0.22F,
             -0.10F,
             0.012F,
             -outer,
             outer,
             k_ditch);
    }
    // Flagged limestone camp roads (Via Praetoria from gate to Praetorium, Via
    // Principalis across the middle).
    a.span(-0.78F,
           0.78F,
           0.018F,
           0.055F,
           k_praetorium.z() + 0.65F,
           outer + 0.20F,
           weathered(Pal::k_limestone_shade, 2, 0.04F));
    a.span(-k_half + 0.35F,
           k_half - 0.35F,
           0.016F,
           0.050F,
           -0.38F,
           0.38F,
           weathered(Pal::k_limestone_shade, 5, 0.04F));
    // Stone road curbs flanking the Via Praetoria.
    for (const float sx : {-1.0F, 1.0F}) {
      a.span(sx * 0.78F - 0.06F,
             sx * 0.78F + 0.06F,
             0.02F,
             0.085F,
             k_praetorium.z() + 0.65F,
             k_half - 0.25F,
             Motif::Rome::k_tufa,
             k_intact);
    }
  }

  const float top = ruined ? 0.32F : k_rampart_top;
  const float w = k_rampart_half_width;

  // Tufa stone revetment plinth at the base of the agger rampart so it reads as solid
  // Roman field-engineering rather than bare green boxes.
  {
    BuildingPartMaterial const stone(a.desc(), k_building_material_stone);
    a.span(-outer - 0.05F,
           outer + 0.05F,
           -0.02F,
           0.26F,
           -k_half - w - 0.05F,
           -k_half + w + 0.05F,
           Motif::Rome::k_tufa);
    a.span(-k_half - w - 0.05F,
           -k_half + w + 0.05F,
           -0.02F,
           0.26F,
           -k_half + w + 0.05F,
           k_half + w + 0.05F,
           Motif::Rome::k_tufa);
    a.span(k_half - w - 0.05F,
           k_half + w + 0.05F,
           -0.02F,
           0.26F,
           -k_half + w + 0.05F,
           k_half + w + 0.05F,
           Motif::Rome::k_tufa);
    a.span(-k_half + w + 0.05F,
           -k_gate_half + 0.05F,
           -0.02F,
           0.26F,
           k_half - w - 0.05F,
           k_half + w + 0.05F,
           Motif::Rome::k_tufa);
    a.span(k_gate_half - 0.05F,
           k_half - w - 0.05F,
           -0.02F,
           0.26F,
           k_half - w - 0.05F,
           k_half + w + 0.05F,
           Motif::Rome::k_tufa);
  }

  {
    BuildingPartMaterial const turf(a.desc(), k_building_material_plant);
    const auto bank = [&](float x0, float x1, float z0, float z1, int salt) {
      a.span(x0, x1, 0.24F, top, z0, z1, weathered(k_turf, salt, 0.05F));
      a.span(x0 + 0.05F,
             x1 - 0.05F,
             top,
             top + 0.06F,
             z0 + 0.05F,
             z1 - 0.05F,
             weathered(k_turf_dark, salt + 1, 0.05F),
             k_intact);
    };
    bank(-outer, outer, -k_half - w, -k_half + w, 1);
    bank(-k_half - w, -k_half + w, -k_half + w, k_half + w, 2);
    bank(k_half - w, k_half + w, -k_half + w, k_half + w, 3);
    bank(-k_half + w, -k_gate_half, k_half - w, k_half + w, 4);
    bank(k_gate_half, k_half - w, k_half - w, k_half + w, 5);
  }

  // Timber revetment buttresses, wall-walk duckboard, horizontal palisade rail, and
  // sharpened pila muralia stakes along the crest.
  BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
  const auto stakes = [&](const QVector3D& from, const QVector3D& to, int salt) {
    const float length = (to - from).length();
    const int count = static_cast<int>(length / 0.22F);
    if (!ruined) {
      // Continuous horizontal binding rail uniting the palisade.
      a.rod(from + QVector3D(0.0F, top + 0.56F, 0.0F),
            to + QVector3D(0.0F, top + 0.56F, 0.0F),
            0.042F,
            Pal::k_cedar_dark,
            k_intact);
      a.rod(from + QVector3D(0.0F, top + 0.16F, 0.0F),
            to + QVector3D(0.0F, top + 0.16F, 0.0F),
            0.042F,
            Pal::k_cedar_dark,
            k_intact);
    }
    for (int i = 0; i <= count; ++i) {
      if (ruined && (i + salt) % 3 != 0) {
        continue;
      }
      const QVector3D at =
          from + (to - from) * (static_cast<float>(i) / static_cast<float>(count));
      const float height = (ruined ? 0.35F : k_palisade_top - top) +
                           0.05F * std::sin(static_cast<float>(i * 7 + salt));
      const bool heavy_post = (i % 5 == 0);
      a.rod(
          at + QVector3D(0.0F, heavy_post ? 0.15F : top, 0.0F),
          at + QVector3D(0.0F, top + height + (heavy_post ? 0.12F : 0.0F), 0.0F),
          heavy_post ? 0.072F : 0.054F,
          weathered(heavy_post ? Pal::k_cedar_dark : Pal::k_palisade, i + salt, 0.10F));
      if (!ruined) {
        a.cone(at + QVector3D(0.0F, top + height + (heavy_post ? 0.12F : 0.0F), 0.0F),
               at + QVector3D(0.0F, top + height + (heavy_post ? 0.26F : 0.14F), 0.0F),
               heavy_post ? 0.072F : 0.054F,
               Pal::k_palisade_light,
               k_intact);
      }
    }
  };
  const float s = k_half;
  stakes(QVector3D(-s, 0.0F, -s), QVector3D(s, 0.0F, -s), 0);
  stakes(QVector3D(-s, 0.0F, -s + 0.22F), QVector3D(-s, 0.0F, s), 7);
  stakes(QVector3D(s, 0.0F, -s + 0.22F), QVector3D(s, 0.0F, s), 13);
  stakes(QVector3D(-s + 0.22F, 0.0F, s), QVector3D(-k_gate_half - 0.55F, 0.0F, s), 19);
  stakes(QVector3D(k_gate_half + 0.55F, 0.0F, s), QVector3D(s - 0.22F, 0.0F, s), 23);

  // Corner fortified bastions anchoring the four corners of the camp.
  if (!ruined) {
    BuildingPartMaterial const stone(a.desc(), k_building_material_stone);
    for (const float sx : {-1.0F, 1.0F}) {
      for (const float sz : {-1.0F, 1.0F}) {
        const QVector3D corner(sx * s, 0.0F, sz * s);
        a.span(corner.x() - 0.44F,
               corner.x() + 0.44F,
               0.0F,
               top + 0.22F,
               corner.z() - 0.44F,
               corner.z() + 0.44F,
               Motif::Rome::k_tufa_dark,
               k_intact);
        a.span(corner.x() - 0.48F,
               corner.x() + 0.48F,
               top + 0.22F,
               top + 0.32F,
               corner.z() - 0.48F,
               corner.z() + 0.48F,
               Pal::k_limestone_shade,
               k_intact);
      }
    }
  }
}

void add_castra_gate(Author& a, BuildingState state) {
  using namespace RomanCastra;
  const bool ruined = state == BuildingState::Destroyed;

  // Twin Roman stone-and-plaster Porta Praetoria watchtowers with oxblood dado,
  // limestone stringcourses, timber fighting decks, shields on the parapet, and
  // terracotta pyramidal roofs (matching roman_barracks's tower!).
  for (const float side : {-1.0F, 1.0F}) {
    const float x = side * k_tower_x;
    const float deck = ruined ? 0.85F : k_tower_deck;
    const QVector3D center(x, 0.0F, k_half);

    {
      BuildingPartMaterial const stone(a.desc(), k_building_material_stone);
      // Tufa plinth base.
      a.span(x - 0.52F,
             x + 0.52F,
             -0.02F,
             0.36F,
             k_half - 0.52F,
             k_half + 0.52F,
             Motif::Rome::k_tufa);
      // Lower oxblood dado band + warm plaster tower shaft.
      a.span(x - 0.45F,
             x + 0.45F,
             0.36F,
             ruined ? 0.72F : 0.82F,
             k_half - 0.45F,
             k_half + 0.45F,
             Motif::Rome::k_oxblood);
      if (!ruined) {
        a.span(x - 0.48F,
               x + 0.48F,
               0.82F,
               0.90F,
               k_half - 0.48F,
               k_half + 0.48F,
               Pal::k_limestone_shade,
               k_intact);
        a.span(x - 0.44F,
               x + 0.44F,
               0.90F,
               deck - 0.10F,
               k_half - 0.44F,
               k_half + 0.44F,
               weathered(Pal::k_plaster, side > 0.0F ? 2 : 5, 0.04F),
               k_intact);
        // Dark recessed arrow-slit embrasures on the front & outer flank.
        a.span(x - 0.07F,
               x + 0.07F,
               1.18F,
               1.62F,
               k_half + 0.43F,
               k_half + 0.46F,
               k_shadow,
               k_intact);
        a.span(x + side * 0.43F,
               x + side * 0.46F,
               1.18F,
               1.62F,
               k_half - 0.07F,
               k_half + 0.07F,
               k_shadow,
               k_intact);
        // Corbelled limestone cornice beneath the fighting gallery.
        a.span(x - 0.53F,
               x + 0.53F,
               deck - 0.14F,
               deck - 0.04F,
               k_half - 0.53F,
               k_half + 0.53F,
               Pal::k_limestone,
               k_intact);
      }
    }

    if (ruined) {
      BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
      a.turned(QVector3D(x, 0.25F, k_half + 0.9F),
               QVector3D(0.5F, 0.05F, 0.4F),
               QVector3D(14.0F, 30.0F * side, 8.0F),
               Pal::k_cedar_dark * 0.6F,
               k_ruin);
      continue;
    }

    {
      BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
      // Timber fighting deck and corner roof posts.
      a.span(x - 0.54F,
             x + 0.54F,
             deck - 0.04F,
             deck,
             k_half - 0.54F,
             k_half + 0.54F,
             Pal::k_cedar_light,
             k_intact);
      const float roof_eave = deck + 1.12F;
      for (const float dx : {-0.46F, 0.46F}) {
        for (const float dz : {-0.46F, 0.46F}) {
          a.rod(QVector3D(x + dx, deck, k_half + dz),
                QVector3D(x + dx, roof_eave, k_half + dz),
                0.052F,
                Pal::k_cedar_dark,
                k_intact);
        }
      }
      // Solid timber-and-plaster gallery parapet around the fighting deck.
      for (const float dz : {-0.50F, 0.50F}) {
        a.span(x - 0.52F,
               x + 0.52F,
               deck,
               deck + 0.52F,
               k_half + dz - 0.04F,
               k_half + dz + 0.04F,
               weathered(Pal::k_limestone, side > 0.0F ? 3 : 5, 0.05F),
               k_intact);
        a.span(x - 0.54F,
               x + 0.54F,
               deck + 0.50F,
               deck + 0.56F,
               k_half + dz - 0.055F,
               k_half + dz + 0.055F,
               Pal::k_cedar_dark,
               k_intact);
      }
      a.span(x + side * 0.47F,
             x + side * 0.55F,
             deck,
             deck + 0.52F,
             k_half - 0.48F,
             k_half + 0.48F,
             weathered(Pal::k_limestone, side > 0.0F ? 4 : 6, 0.05F),
             k_intact);
      // Team-colored legionary banner plaque on the front parapet.
      a.desc().add_palette_rotated_box(QVector3D(x, deck + 0.26F, k_half + 0.56F),
                                       QVector3D(0.24F, 0.16F, 0.016F),
                                       QVector3D(0.0F, 0.0F, 0.0F),
                                       k_team_slot,
                                       k_normal);
      // Eave beams supporting the terracotta hip roof.
      a.span(x - 0.56F,
             x + 0.56F,
             roof_eave - 0.06F,
             roof_eave + 0.02F,
             k_half - 0.56F,
             k_half + 0.56F,
             Pal::k_cedar_dark,
             k_intact);
      add_roman_tower_roof(a, center, roof_eave, roof_eave + 0.58F, 0.68F, k_intact);
    }
  }

  if (ruined) {
    return;
  }

  // Gatehouse bridge deck, parapet, oxblood lintel frieze, and bronze bucranium.
  {
    BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
    a.span(-k_tower_x + 0.48F,
           k_tower_x - 0.48F,
           k_tower_deck - 0.12F,
           k_tower_deck,
           k_half - 0.34F,
           k_half + 0.34F,
           Pal::k_cedar,
           k_intact);
    for (const float dz : {-0.32F, 0.32F}) {
      a.span(-k_tower_x + 0.48F,
             k_tower_x - 0.48F,
             k_tower_deck,
             k_tower_deck + 0.46F,
             k_half + dz - 0.035F,
             k_half + dz + 0.035F,
             Pal::k_limestone,
             k_intact);
      a.span(-k_tower_x + 0.48F,
             k_tower_x - 0.48F,
             k_tower_deck + 0.44F,
             k_tower_deck + 0.50F,
             k_half + dz - 0.048F,
             k_half + dz + 0.048F,
             Pal::k_cedar_dark,
             k_intact);
    }
    // Oxblood decorative frieze across the gate lintel.
    a.span(-k_tower_x + 0.48F,
           k_tower_x - 0.48F,
           k_tower_deck - 0.24F,
           k_tower_deck - 0.12F,
           k_half + 0.30F,
           k_half + 0.36F,
           Motif::Rome::k_oxblood,
           k_intact);
    // Open iron-banded oak gate leaves.
    for (const float side : {-1.0F, 1.0F}) {
      const QVector3D hinge(side * (k_gate_half - 0.02F), 0.0F, k_half + 0.12F);
      const float open = 70.0F / k_deg;
      const QVector3D along(-side * std::cos(open), 0.0F, -std::sin(open));
      a.turned(hinge + along * 0.40F + QVector3D(0.0F, 0.78F, 0.0F),
               QVector3D(0.40F, 0.76F, 0.045F),
               QVector3D(0.0F, side > 0.0F ? 110.0F : 70.0F, 0.0F),
               weathered(Pal::k_cedar, side > 0.0F ? 8 : 9, 0.08F),
               k_intact);
      for (const float hy : {0.35F, 0.78F, 1.22F}) {
        a.turned(hinge + along * 0.40F + QVector3D(0.0F, hy, 0.0F),
                 QVector3D(0.41F, 0.04F, 0.055F),
                 QVector3D(0.0F, side > 0.0F ? 110.0F : 70.0F, 0.0F),
                 k_iron,
                 k_normal);
      }
    }
  }

  // Twin bronze braziers flanking the Porta Praetoria approach + raven on the parapet.
  for (const float side : {-1.0F, 1.0F}) {
    add_roman_brazier(a, QVector3D(side * (k_tower_x + 0.55F), 0.0F, k_half + 0.78F));
  }
  Motif::add_roman_bucranium(
      a.desc(), QVector3D(0.0F, k_tower_deck + 0.22F, k_half + 0.37F), 2.0F, 1.0F);
  Motif::add_roman_raven(
      a.desc(), QVector3D(0.35F, k_tower_deck + 0.50F, k_half - 0.32F), 160.0F, 2.6F);
}

void add_castra_interior(Author& a, BuildingState state) {
  using namespace RomanCastra;
  for (std::size_t i = 0; i < k_tents.size(); ++i) {
    add_papilio(a, k_tents[i], 0.42F, 0.55F, 0.78F, state, static_cast<int>(i) + 3);
  }

  // Praetorium / Principia headquarters pavilion: stepped tufa podium, oxblood dado,
  // warm Roman plaster walls, colonnaded front portico, ribbed terracotta tiled roof,
  // and team-colored imperial awning valance.
  const QVector3D p = k_praetorium;
  if (state == BuildingState::Destroyed) {
    a.turned(p + QVector3D(0.0F, 0.07F, 0.0F),
             QVector3D(0.95F, 0.05F, 0.85F),
             QVector3D(-3.0F, 12.0F, 5.0F),
             k_leather_dark * 0.5F,
             k_ruin);
    return;
  }

  const float podium_y = 0.20F;
  const float eave_y = state == BuildingState::Damaged ? 1.28F : 1.42F;
  const float ridge_y = state == BuildingState::Damaged ? 1.72F : 2.02F;
  {
    BuildingPartMaterial const stone(a.desc(), k_building_material_stone);
    // Raised tufa podium + two front entrance steps.
    a.span(p.x() - 1.12F,
           p.x() + 1.12F,
           -0.02F,
           podium_y,
           p.z() - 0.82F,
           p.z() + 0.96F,
           Motif::Rome::k_tufa);
    a.span(p.x() - 0.62F,
           p.x() + 0.62F,
           -0.02F,
           podium_y * 0.55F,
           p.z() + 0.96F,
           p.z() + 1.12F,
           Pal::k_limestone_shade,
           k_intact);

    // Main command hall walls: Pompeian oxblood dado + travertine molding + cream
    // plaster.
    a.span(p.x() - 0.96F,
           p.x() + 0.96F,
           podium_y,
           podium_y + 0.46F,
           p.z() - 0.72F,
           p.z() + 0.46F,
           Motif::Rome::k_oxblood,
           k_intact);
    a.span(p.x() - 0.98F,
           p.x() + 0.98F,
           podium_y + 0.46F,
           podium_y + 0.52F,
           p.z() - 0.74F,
           p.z() + 0.47F,
           Pal::k_limestone,
           k_intact);
    a.span(p.x() - 0.95F,
           p.x() + 0.95F,
           podium_y + 0.52F,
           eave_y,
           p.z() - 0.71F,
           p.z() + 0.45F,
           weathered(Pal::k_plaster, 3, 0.04F),
           k_intact);

    // Corner pilasters.
    for (const float sx : {-1.0F, 1.0F}) {
      for (const float sz : {-0.71F, 0.45F}) {
        a.span(p.x() + sx * 0.95F - 0.07F,
               p.x() + sx * 0.95F + 0.07F,
               podium_y,
               eave_y - 0.02F,
               p.z() + sz - 0.07F,
               p.z() + sz + 0.07F,
               Pal::k_limestone,
               k_intact);
      }
    }

    // Shadowed ceremonial doorway with stone lintel.
    a.span(p.x() - 0.34F,
           p.x() + 0.34F,
           podium_y,
           podium_y + 0.88F,
           p.z() + 0.45F,
           p.z() + 0.495F,
           k_shadow,
           k_intact);
    a.span(p.x() - 0.42F,
           p.x() + 0.42F,
           podium_y + 0.88F,
           podium_y + 0.96F,
           p.z() + 0.42F,
           p.z() + 0.51F,
           Pal::k_limestone,
           k_intact);

    // Colonnaded front portico (4 classical columns supporting the front architrave).
    for (const float cx : {-0.90F, -0.34F, 0.34F, 0.90F}) {
      add_roman_column(
          a, QVector3D(p.x() + cx, podium_y, p.z() + 0.82F), eave_y - podium_y, 0.068F);
    }
    // Stone architrave & team-colored frieze across the front portico.
    a.span(p.x() - 1.04F,
           p.x() + 1.04F,
           eave_y - 0.06F,
           eave_y + 0.06F,
           p.z() + 0.69F,
           p.z() + 0.95F,
           Pal::k_limestone,
           k_intact);
    a.desc().add_palette_rotated_box(QVector3D(p.x(), eave_y - 0.14F, p.z() + 0.92F),
                                     QVector3D(0.96F, 0.08F, 0.02F),
                                     QVector3D(0.0F, 0.0F, 0.0F),
                                     k_team_slot,
                                     k_normal);
  }

  // Ribbed Roman terracotta roof over the Praetorium + acroteria.
  {
    BuildingPartMaterial const tiles(a.desc(), k_building_material_ceramic);
    const float mid_z = p.z() + 0.08F;
    const float half_d = 0.96F;
    const float rise = ridge_y - eave_y;
    const float slope_len = std::hypot(rise, half_d);
    const float tilt = std::atan2(rise, half_d) * k_deg;
    for (const float side : {-1.0F, 1.0F}) {
      a.turned(
          QVector3D(p.x(), eave_y + rise * 0.5F + 0.03F, mid_z + side * half_d * 0.5F),
          QVector3D(1.16F, 0.045F, slope_len * 0.52F),
          QVector3D(side * tilt, 0.0F, 0.0F),
          Pal::k_terracotta,
          k_intact);
      for (int rib = 0; rib < 9; ++rib) {
        const float rx = p.x() - 1.04F + static_cast<float>(rib) * (2.08F / 8.0F);
        a.turned(
            QVector3D(rx, eave_y + rise * 0.5F + 0.075F, mid_z + side * half_d * 0.5F),
            QVector3D(0.036F, 0.025F, slope_len * 0.51F),
            QVector3D(side * tilt, 0.0F, 0.0F),
            weathered(Pal::k_terracotta_dark, rib, 0.07F),
            k_normal);
      }
    }
    a.span(p.x() - 1.18F,
           p.x() + 1.18F,
           ridge_y,
           ridge_y + 0.08F,
           mid_z - 0.07F,
           mid_z + 0.07F,
           Pal::k_terracotta_dark,
           k_intact);
    // Gable infill on left & right ends.
    for (const float sx : {-1.0F, 1.0F}) {
      for (int step = 0; step < 3; ++step) {
        const float y0 = eave_y + rise * static_cast<float>(step) / 3.0F;
        const float y1 = eave_y + rise * static_cast<float>(step + 1) / 3.0F;
        const float half = (half_d - 0.14F) * (1.0F - static_cast<float>(step) / 3.0F);
        a.span(p.x() + sx * 0.95F - 0.05F,
               p.x() + sx * 0.95F + 0.05F,
               y0,
               y1,
               mid_z - half,
               mid_z + half,
               weathered(Pal::k_plaster, 7 + step, 0.04F),
               k_intact);
      }
    }
    Motif::add_roman_acroterion(
        a.desc(), QVector3D(p.x(), ridge_y + 0.08F, mid_z), 2.2F, true);
  }

  // Standards (aquila & vexilla) planted before the Praetorium.
  {
    BuildingPartMaterial const metal(a.desc(), k_building_material_metal);
    for (int sig = 0; sig < 3; ++sig) {
      const QVector3D foot =
          p + QVector3D(-0.62F + static_cast<float>(sig) * 0.62F, 0.0F, 1.18F);
      a.rod(foot,
            foot + QVector3D(0.0F, 2.25F, 0.0F),
            0.032F,
            Pal::k_cedar_dark,
            k_intact);
      for (int disc = 0; disc < 3; ++disc) {
        const float y = 1.22F + static_cast<float>(disc) * 0.26F;
        a.rod(foot + QVector3D(0.0F, y, -0.022F),
              foot + QVector3D(0.0F, y, 0.022F),
              0.095F,
              Pal::k_gold,
              k_normal);
      }
      if (sig == 1) {
        a.box(foot + QVector3D(0.0F, 2.38F, 0.0F),
              QVector3D(0.065F, 0.085F, 0.052F),
              Pal::k_gold,
              k_intact);
        for (const float wing : {-1.0F, 1.0F}) {
          a.turned(foot + QVector3D(wing * 0.14F, 2.44F, 0.0F),
                   QVector3D(0.12F, 0.028F, 0.032F),
                   QVector3D(0.0F, 0.0F, wing * 28.0F),
                   Pal::k_gold,
                   k_intact);
        }
      } else {
        a.desc().add_palette_rotated_box(foot + QVector3D(0.0F, 2.00F, 0.03F),
                                         QVector3D(0.19F, 0.22F, 0.012F),
                                         QVector3D(0.0F, 0.0F, 0.0F),
                                         k_team_slot,
                                         k_normal);
        a.rod(foot + QVector3D(-0.22F, 2.22F, 0.0F),
              foot + QVector3D(0.22F, 2.22F, 0.0F),
              0.016F,
              Pal::k_gold,
              k_intact);
      }
    }
  }
  Motif::add_roman_trophy(a.desc(), p + QVector3D(1.42F, 0.0F, 0.85F), 2.3F, 3);

  // Cook fire, kettle, and neatly stacked shields & pila along the camp roads.
  {
    BuildingPartMaterial const stone(a.desc(), k_building_material_stone);
    for (int s = 0; s < 8; ++s) {
      const float angle = static_cast<float>(s) * 0.785F;
      a.turned(k_fire +
                   QVector3D(std::cos(angle) * 0.34F, 0.05F, std::sin(angle) * 0.34F),
               QVector3D(0.08F, 0.06F, 0.07F),
               QVector3D(0.0F, angle * k_deg, 0.0F),
               weathered(Pal::k_limestone_dark, s, 0.1F),
               k_intact);
    }
  }
  {
    BuildingPartLabel const flame(a.desc(), std::string(Motif::k_fire_label));
    a.cone(k_fire + QVector3D(0.0F, 0.08F, 0.0F),
           k_fire + QVector3D(0.0F, 0.52F, 0.0F),
           Motif::k_fire_radius * 2.8F,
           k_fire,
           k_normal);
  }
  for (int leg = 0; leg < 3; ++leg) {
    const float angle = static_cast<float>(leg) * 2.094F;
    a.rod(k_fire + QVector3D(std::cos(angle) * 0.5F, 0.0F, std::sin(angle) * 0.5F),
          k_fire + QVector3D(0.0F, 1.05F, 0.0F),
          0.018F,
          k_iron,
          k_intact);
  }
  a.rod(k_fire + QVector3D(0.0F, 0.52F, 0.0F),
        k_fire + QVector3D(0.0F, 0.70F, 0.0F),
        0.16F,
        k_iron * 0.8F,
        k_normal);
  BuildingPartMaterial const wood(a.desc(), k_building_material_wood);
  for (const QVector3D& stack :
       {QVector3D(-2.55F, 0.0F, 2.25F), QVector3D(0.75F, 0.0F, -0.55F)}) {
    for (int pilum = 0; pilum < 3; ++pilum) {
      const float angle = static_cast<float>(pilum) * 2.094F;
      a.rod(stack + QVector3D(std::cos(angle) * 0.28F, 0.0F, std::sin(angle) * 0.28F),
            stack +
                QVector3D(-std::cos(angle) * 0.06F, 1.55F, -std::sin(angle) * 0.06F),
            0.016F,
            Pal::k_cedar_light,
            k_intact);
    }
  }
  add_scutum(a, QVector3D(-1.05F, 0.40F, 0.55F), 90.0F, 14.0F);
  add_scutum(a, QVector3D(1.05F, 0.40F, 0.55F), -90.0F, 14.0F);
  add_scutum(a, QVector3D(2.05F, 0.40F, 1.45F), 0.0F, 14.0F);
}

} // namespace

auto build_castra_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("roman_castra");
  MilitaryBuilding::Author a(desc);
  add_castra_rampart(a, state);
  add_castra_gate(a, state);
  add_castra_interior(a, state);
  return desc;
}

} // namespace Render::GL::Roman
