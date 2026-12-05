#include "render/entity/nations/roman/nation_buildings_authoring.h"

#include <QVector3D>

#include <array>
#include <cmath>
#include <cstdint>
#include <string>

#include "render/entity/building_ornaments.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/entity/roman_nation_buildings_layout.h"

namespace Render::GL::Roman {

namespace {

namespace Pal = BuildingPalette;

constexpr auto k_all = BuildingStateMask::All;
constexpr auto k_intact = k_building_state_mask_intact;
constexpr auto k_normal = BuildingStateMask::Normal;
constexpr auto k_ruin = BuildingStateMask::Destroyed;
constexpr std::uint8_t k_team_slot = 0;
constexpr float k_deg = 57.29578F;

const QVector3D k_turf{0.37F, 0.34F, 0.22F};
const QVector3D k_turf_dark{0.26F, 0.29F, 0.17F};
const QVector3D k_earth{0.44F, 0.37F, 0.28F};
const QVector3D k_ditch{0.23F, 0.19F, 0.14F};
const QVector3D k_leather{0.56F, 0.40F, 0.24F};
const QVector3D k_leather_dark{0.36F, 0.25F, 0.16F};
const QVector3D k_shadow{0.08F, 0.07F, 0.06F};
const QVector3D k_scutum{0.58F, 0.14F, 0.11F};
const QVector3D k_iron{0.24F, 0.24F, 0.25F};
const QVector3D k_iron_bright{0.46F, 0.46F, 0.48F};
const QVector3D k_iron_hot{0.96F, 0.44F, 0.10F};
const QVector3D k_charcoal{0.10F, 0.09F, 0.09F};
const QVector3D k_brick{0.56F, 0.29F, 0.20F};
const QVector3D k_brick_dark{0.41F, 0.20F, 0.15F};
const QVector3D k_fire{0.98F, 0.50F, 0.12F};

class Author {
public:
  explicit Author(BuildingArchetypeDesc& desc)
      : m_desc(&desc) {}
  void box(const QVector3D& c,
           const QVector3D& h,
           const QVector3D& color,
           BuildingStateMask s = k_all) {
    m_desc->add_box(c, h, color, s);
  }
  void span(float x0,
            float x1,
            float y0,
            float y1,
            float z0,
            float z1,
            const QVector3D& color,
            BuildingStateMask s = k_all) {
    m_desc->add_box(QVector3D((x0 + x1) * 0.5F, (y0 + y1) * 0.5F, (z0 + z1) * 0.5F),
                    QVector3D((x1 - x0) * 0.5F, (y1 - y0) * 0.5F, (z1 - z0) * 0.5F),
                    color,
                    s);
  }
  void turned(const QVector3D& c,
              const QVector3D& h,
              const QVector3D& e,
              const QVector3D& color,
              BuildingStateMask s = k_all) {
    m_desc->add_rotated_box(c, h, e, color, s);
  }
  void rod(const QVector3D& a,
           const QVector3D& b,
           float r,
           const QVector3D& color,
           BuildingStateMask s = k_all) {
    m_desc->add_cylinder(a, b, r, color, s);
  }
  void cone(const QVector3D& a,
            const QVector3D& b,
            float r,
            const QVector3D& color,
            BuildingStateMask s = k_all) {
    m_desc->add_cone(a, b, r, color, s);
  }
  auto desc() -> BuildingArchetypeDesc& { return *m_desc; }

private:
  BuildingArchetypeDesc* m_desc;
};

// A Roman bronze tripod brazier with glowing embers (matching barracks & marketplace).
void add_roman_brazier(Author& a,
                       const QVector3D& at,
                       BuildingStateMask states = k_intact) {
  {
    BuildingPartMaterial const metal(a.desc(), k_building_material_metal);
    for (int leg = 0; leg < 3; ++leg) {
      const float angle = static_cast<float>(leg) * 2.0944F + 0.4F;
      a.rod(at + QVector3D(std::cos(angle) * 0.16F, 0.0F, std::sin(angle) * 0.16F),
            at + QVector3D(std::cos(angle) * 0.10F, 0.72F, std::sin(angle) * 0.10F),
            0.018F,
            Pal::k_bronze,
            states);
    }
    a.rod(at + QVector3D(0.0F, 0.68F, 0.0F),
          at + QVector3D(0.0F, 0.80F, 0.0F),
          0.17F,
          Pal::k_bronze,
          states);
    a.rod(at + QVector3D(0.0F, 0.80F, 0.0F),
          at + QVector3D(0.0F, 0.84F, 0.0F),
          0.19F,
          Pal::k_gold * 0.82F,
          states);
  }
  {
    BuildingPartLabel const flame(a.desc(), std::string(Motif::k_fire_label));
    a.cone(at + QVector3D(0.0F, 0.82F, 0.0F),
           at + QVector3D(0.0F, 1.12F, 0.0F),
           Motif::k_fire_radius * 1.45F,
           k_fire,
           k_normal);
  }
}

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

// A red legionary shield leaning on something, boss outward.
void add_scutum(Author& a,
                const QVector3D& at,
                float yaw,
                float lean,
                BuildingStateMask states = k_intact) {
  const float rad = yaw / k_deg;
  const QVector3D out(std::sin(rad), 0.0F, std::cos(rad));
  a.turned(at,
           QVector3D(0.24F, 0.40F, 0.025F),
           QVector3D(-lean, yaw, 0.0F),
           k_scutum,
           states);
  a.turned(at + out * 0.028F,
           QVector3D(0.25F, 0.022F, 0.014F),
           QVector3D(-lean, yaw, 0.0F),
           Pal::k_gold,
           BuildingStateMask::Normal);
  a.turned(at + out * 0.028F,
           QVector3D(0.025F, 0.38F, 0.014F),
           QVector3D(-lean, yaw, 0.0F),
           Pal::k_gold,
           BuildingStateMask::Normal);
  a.rod(at + out * 0.03F,
        at + out * 0.075F,
        0.072F,
        Pal::k_bronze,
        BuildingStateMask::Normal);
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

// ----------------------------------------------------------------- castra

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

// ---------------------------------------------------------------- fabrica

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

auto build_castra_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("roman_castra");
  Author a(desc);
  add_castra_rampart(a, state);
  add_castra_gate(a, state);
  add_castra_interior(a, state);
  return desc;
}

auto build_fabrica_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("roman_fabrica");
  Author a(desc);
  add_fabrica_hall(a, state);
  add_fabrica_forges(a, state);
  add_fabrica_yard(a, state);
  return desc;
}

} // namespace Render::GL::Roman
