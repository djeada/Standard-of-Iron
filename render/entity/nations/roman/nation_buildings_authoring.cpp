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

const QVector3D k_turf{0.40F, 0.35F, 0.24F};
const QVector3D k_turf_dark{0.29F, 0.31F, 0.18F};
const QVector3D k_earth{0.42F, 0.34F, 0.25F};
const QVector3D k_ditch{0.24F, 0.20F, 0.15F};
const QVector3D k_leather{0.52F, 0.38F, 0.24F};
const QVector3D k_leather_dark{0.36F, 0.26F, 0.17F};
const QVector3D k_shadow{0.08F, 0.07F, 0.06F};
const QVector3D k_scutum{0.58F, 0.14F, 0.11F};
const QVector3D k_iron{0.25F, 0.24F, 0.23F};
const QVector3D k_iron_hot{0.95F, 0.42F, 0.10F};
const QVector3D k_charcoal{0.10F, 0.09F, 0.09F};
const QVector3D k_brick{0.55F, 0.30F, 0.22F};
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
  a.turned(at + out * 0.03F,
           QVector3D(0.025F, 0.36F, 0.012F),
           QVector3D(-lean, yaw, 0.0F),
           Pal::k_gold,
           BuildingStateMask::Normal);
  a.rod(at + out * 0.03F,
        at + out * 0.07F,
        0.07F,
        Pal::k_bronze,
        BuildingStateMask::Normal);
}

// A leather contubernium tent, ridge along z.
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
      state == BuildingState::Damaged && salt % 2 == 0 ? ridge * 0.7F : ridge;
  BuildingPartMaterial const leather(a.desc(), k_building_material_leather);
  for (const float side : {-1.0F, 1.0F}) {
    a.turned(c + QVector3D(side * half_w * 0.5F, top * 0.5F, 0.0F),
             QVector3D(std::hypot(top, half_w) * 0.5F, 0.025F, half_l),
             QVector3D(0.0F, 0.0F, -side * std::atan2(top, half_w) * k_deg),
             weathered(k_leather, salt * 3 + (side > 0.0F ? 1 : 2), 0.08F),
             k_intact);
  }
  for (int step = 0; step < 3; ++step) {
    const float t = (static_cast<float>(step) + 0.5F) / 3.0F;
    a.box(c + QVector3D(0.0F,
                        top * (static_cast<float>(step) + 0.5F) / 3.0F,
                        half_l - 0.015F),
          QVector3D(half_w * (1.0F - t) * 0.8F, top / 6.0F, 0.012F),
          k_shadow,
          k_intact);
  }
  BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
  a.rod(c + QVector3D(0.0F, top, -half_l - 0.05F),
        c + QVector3D(0.0F, top, half_l + 0.05F),
        0.025F,
        Pal::k_cedar_dark,
        k_intact);
}

void add_castra_rampart(Author& a, BuildingState state) {
  using namespace RomanCastra;
  const bool ruined = state == BuildingState::Destroyed;
  const float outer = k_half + k_rampart_half_width;
  {
    BuildingPartMaterial const earth(a.desc(), k_building_material_stone);
    // Trampled camp ground and the ditch outside the rampart.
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
  }
  const float top = ruined ? 0.30F : k_rampart_top;
  BuildingPartMaterial const turf(a.desc(), k_building_material_plant);
  // The turf rampart (agger): back, flanks, and the front split by the gate.
  const auto bank = [&](float x0, float x1, float z0, float z1, int salt) {
    a.span(x0, x1, 0.0F, top, z0, z1, weathered(k_turf, salt, 0.06F));
    a.span(x0 + 0.06F,
           x1 - 0.06F,
           top,
           top + 0.06F,
           z0 + 0.06F,
           z1 - 0.06F,
           weathered(k_turf_dark, salt + 1, 0.06F),
           k_intact);
  };
  const float w = k_rampart_half_width;
  bank(-outer, outer, -k_half - w, -k_half + w, 1);
  bank(-k_half - w, -k_half + w, -k_half + w, k_half + w, 2);
  bank(k_half - w, k_half + w, -k_half + w, k_half + w, 3);
  bank(-k_half + w, -k_gate_half, k_half - w, k_half + w, 4);
  bank(k_gate_half, k_half - w, k_half - w, k_half + w, 5);

  // Stake palisade (pila muralia) along the crest.
  BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
  const auto stakes = [&](const QVector3D& from, const QVector3D& to, int salt) {
    const float length = (to - from).length();
    const int count = static_cast<int>(length / 0.24F);
    for (int i = 0; i <= count; ++i) {
      if (ruined && (i + salt) % 3 != 0) {
        continue;
      }
      const QVector3D at =
          from + (to - from) * (static_cast<float>(i) / static_cast<float>(count));
      const float height = (ruined ? 0.35F : k_palisade_top - top) +
                           0.06F * std::sin(static_cast<float>(i * 7 + salt));
      a.rod(at + QVector3D(0.0F, top, 0.0F),
            at + QVector3D(0.0F, top + height, 0.0F),
            0.055F,
            weathered(Pal::k_palisade, i + salt, 0.12F));
      if (!ruined) {
        a.cone(at + QVector3D(0.0F, top + height, 0.0F),
               at + QVector3D(0.0F, top + height + 0.14F, 0.0F),
               0.055F,
               Pal::k_palisade_light,
               k_intact);
      }
    }
  };
  const float s = k_half;
  stakes(QVector3D(-s, 0.0F, -s), QVector3D(s, 0.0F, -s), 0);
  stakes(QVector3D(-s, 0.0F, -s + 0.24F), QVector3D(-s, 0.0F, s), 7);
  stakes(QVector3D(s, 0.0F, -s + 0.24F), QVector3D(s, 0.0F, s), 13);
  stakes(QVector3D(-s + 0.24F, 0.0F, s), QVector3D(-k_gate_half - 0.45F, 0.0F, s), 19);
  stakes(QVector3D(k_gate_half + 0.45F, 0.0F, s), QVector3D(s - 0.24F, 0.0F, s), 23);
}

void add_castra_gate(Author& a, BuildingState state) {
  using namespace RomanCastra;
  const bool ruined = state == BuildingState::Destroyed;
  BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
  for (const float side : {-1.0F, 1.0F}) {
    const float x = side * k_tower_x;
    const float deck = ruined ? 0.7F : k_tower_deck;
    for (const float dx : {-0.38F, 0.38F}) {
      for (const float dz : {-0.38F, 0.38F}) {
        if (ruined && dx * dz > 0.0F) {
          continue;
        }
        a.rod(QVector3D(x + dx, 0.0F, k_half + dz),
              QVector3D(x + dx, deck + 0.8F, k_half + dz),
              0.07F,
              Pal::k_cedar_dark);
      }
    }
    if (ruined) {
      a.turned(QVector3D(x, 0.25F, k_half + 0.9F),
               QVector3D(0.5F, 0.05F, 0.4F),
               QVector3D(14.0F, 30.0F * side, 8.0F),
               Pal::k_cedar_dark * 0.6F,
               k_ruin);
      continue;
    }
    a.span(x - 0.48F,
           x + 0.48F,
           deck - 0.06F,
           deck,
           k_half - 0.48F,
           k_half + 0.48F,
           Pal::k_cedar_light,
           k_intact);
    // Wicker breastwork round the fighting deck.
    for (const float dz : {-0.46F, 0.46F}) {
      a.span(x - 0.47F,
             x + 0.47F,
             deck,
             deck + 0.55F,
             k_half + dz - 0.03F,
             k_half + dz + 0.03F,
             weathered(Pal::k_palisade, side > 0.0F ? 3 : 5, 0.08F),
             k_intact);
    }
    a.span(x + side * 0.44F,
           x + side * 0.50F,
           deck,
           deck + 0.55F,
           k_half - 0.43F,
           k_half + 0.43F,
           weathered(Pal::k_palisade, side > 0.0F ? 4 : 6, 0.08F),
           k_intact);
    // Cross bracing.
    a.rod(QVector3D(x - 0.38F, 0.2F, k_half + 0.40F),
          QVector3D(x + 0.38F, deck - 0.1F, k_half + 0.40F),
          0.035F,
          Pal::k_cedar,
          k_intact);
  }
  if (ruined) {
    return;
  }
  // Walkway over the gate and the open leaves.
  a.span(-k_tower_x + 0.48F,
         k_tower_x - 0.48F,
         k_tower_deck - 0.08F,
         k_tower_deck,
         k_half - 0.25F,
         k_half + 0.25F,
         Pal::k_cedar,
         k_intact);
  for (const float dz : {-0.24F, 0.24F}) {
    a.span(-k_tower_x + 0.48F,
           k_tower_x - 0.48F,
           k_tower_deck,
           k_tower_deck + 0.42F,
           k_half + dz - 0.025F,
           k_half + dz + 0.025F,
           Pal::k_palisade,
           k_intact);
  }
  for (const float side : {-1.0F, 1.0F}) {
    // Leaves swung 70 degrees into the camp.
    const QVector3D hinge(side * (k_gate_half - 0.02F), 0.0F, k_half + 0.12F);
    const float open = 70.0F / k_deg;
    const QVector3D along(-side * std::cos(open), 0.0F, -std::sin(open));
    a.turned(hinge + along * 0.40F + QVector3D(0.0F, 0.75F, 0.0F),
             QVector3D(0.40F, 0.72F, 0.04F),
             QVector3D(0.0F, side > 0.0F ? 110.0F : 70.0F, 0.0F),
             weathered(Pal::k_cedar, side > 0.0F ? 8 : 9, 0.08F),
             k_intact);
  }
  // A raven on the gate walk.
  Motif::add_roman_raven(
      a.desc(), QVector3D(0.35F, k_tower_deck + 0.42F, k_half - 0.24F), 160.0F, 2.6F);
}

void add_castra_interior(Author& a, BuildingState state) {
  using namespace RomanCastra;
  for (std::size_t i = 0; i < k_tents.size(); ++i) {
    add_papilio(a, k_tents[i], 0.42F, 0.55F, 0.78F, state, static_cast<int>(i) + 3);
  }
  // Praetorium: the general's tent, red-trimmed, with the standards before it.
  const QVector3D p = k_praetorium;
  if (state == BuildingState::Destroyed) {
    a.turned(p + QVector3D(0.0F, 0.07F, 0.0F),
             QVector3D(0.9F, 0.04F, 0.8F),
             QVector3D(-3.0F, 12.0F, 5.0F),
             k_leather_dark * 0.5F,
             k_ruin);
  } else {
    const float ridge = state == BuildingState::Damaged ? 1.25F : 1.55F;
    BuildingPartMaterial const cloth(a.desc(), k_building_material_cloth);
    a.span(p.x() - 0.85F,
           p.x() + 0.85F,
           0.0F,
           0.95F,
           p.z() - 0.65F,
           p.z() + 0.65F,
           weathered(Pal::k_plaster, 3, 0.04F),
           k_intact);
    for (const float side : {-1.0F, 1.0F}) {
      const float rise = ridge - 0.95F;
      const float run = 0.75F;
      a.desc().add_palette_rotated_box(
          p + QVector3D(0.0F, 0.95F + rise * 0.5F, side * run * 0.5F),
          QVector3D(0.95F, 0.025F, std::hypot(rise, run) * 0.5F),
          QVector3D(side * std::atan2(rise, run) * k_deg, 0.0F, 0.0F),
          k_team_slot,
          k_intact);
    }
    for (int step = 0; step < 3; ++step) {
      const float y0 = 0.95F + (ridge - 0.95F) * static_cast<float>(step) / 3.0F;
      const float y1 = 0.95F + (ridge - 0.95F) * static_cast<float>(step + 1) / 3.0F;
      for (const float sx : {-1.0F, 1.0F}) {
        a.span(p.x() + sx * 0.85F - 0.012F,
               p.x() + sx * 0.85F + 0.012F,
               y0,
               y1,
               p.z() - 0.65F * (1.0F - static_cast<float>(step) / 3.0F),
               p.z() + 0.65F * (1.0F - static_cast<float>(step) / 3.0F),
               weathered(Pal::k_plaster, 5 + step, 0.04F),
               k_intact);
      }
    }
    a.span(p.x() - 0.35F,
           p.x() + 0.35F,
           0.0F,
           0.85F,
           p.z() + 0.65F,
           p.z() + 0.67F,
           k_shadow,
           k_intact);
    a.span(p.x() - 0.86F,
           p.x() + 0.86F,
           0.80F,
           0.92F,
           p.z() + 0.655F,
           p.z() + 0.675F,
           Pal::k_blue_accent,
           k_normal);
  }
  if (state == BuildingState::Destroyed) {
    return;
  }
  // Standards (signa) planted before the praetorium.
  BuildingPartMaterial const metal(a.desc(), k_building_material_metal);
  for (int sig = 0; sig < 3; ++sig) {
    const QVector3D foot =
        p + QVector3D(-0.6F + static_cast<float>(sig) * 0.6F, 0.0F, 1.05F);
    a.rod(foot, foot + QVector3D(0.0F, 2.1F, 0.0F), 0.03F, Pal::k_cedar_dark, k_intact);
    for (int disc = 0; disc < 3; ++disc) {
      const float y = 1.15F + static_cast<float>(disc) * 0.25F;
      a.rod(foot + QVector3D(0.0F, y, -0.02F),
            foot + QVector3D(0.0F, y, 0.02F),
            0.09F,
            Pal::k_gold,
            k_normal);
    }
    if (sig == 1) {
      // The eagle.
      a.box(foot + QVector3D(0.0F, 2.22F, 0.0F),
            QVector3D(0.06F, 0.08F, 0.05F),
            Pal::k_gold,
            k_intact);
      for (const float wing : {-1.0F, 1.0F}) {
        a.turned(foot + QVector3D(wing * 0.13F, 2.28F, 0.0F),
                 QVector3D(0.11F, 0.025F, 0.03F),
                 QVector3D(0.0F, 0.0F, wing * 28.0F),
                 Pal::k_gold,
                 k_intact);
      }
    } else {
      a.desc().add_palette_rotated_box(foot + QVector3D(0.0F, 1.88F, 0.03F),
                                       QVector3D(0.18F, 0.20F, 0.01F),
                                       QVector3D(0.0F, 0.0F, 0.0F),
                                       k_team_slot,
                                       k_normal);
      a.rod(foot + QVector3D(-0.2F, 2.08F, 0.0F),
            foot + QVector3D(0.2F, 2.08F, 0.0F),
            0.015F,
            Pal::k_cedar_dark,
            k_intact);
    }
  }
  Motif::add_roman_trophy(a.desc(), p + QVector3D(1.35F, 0.0F, 0.85F), 2.2F, 3);

  // Cook fire, kettle, and shields and pila stacked by the tents.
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
  const float hx = k_half_x - 0.15F;
  {
    BuildingPartMaterial const stone(a.desc(), k_building_material_stone);
    // Tufa plinth under the hall and a flagged yard before it.
    a.span(-hx - 0.1F,
           hx + 0.1F,
           -0.05F,
           0.22F,
           k_back_z - 0.1F,
           k_hall_front_z + 0.12F,
           Motif::Rome::k_tufa);
    a.span(-hx,
           hx,
           -0.05F,
           0.05F,
           k_hall_front_z + 0.12F,
           k_front_z - 0.1F,
           weathered(Pal::k_limestone_shade, 4, 0.05F));
    const float wall_top = ruined ? 1.0F : k_hall_eave;
    // Back and side walls in rendered brick; the front stands open on piers.
    a.span(-hx,
           hx,
           0.22F,
           wall_top,
           k_back_z,
           k_back_z + 0.32F,
           weathered(Pal::k_plaster, 2, 0.04F));
    for (const float side : {-1.0F, 1.0F}) {
      a.span(side > 0.0F ? hx - 0.32F : -hx,
             side > 0.0F ? hx : -hx + 0.32F,
             0.22F,
             ruined ? 0.8F : wall_top,
             k_back_z + 0.32F,
             k_hall_front_z,
             weathered(Pal::k_plaster, side > 0.0F ? 6 : 7, 0.04F));
    }
    for (const float px : {-hx + 0.16F + 1.42F, 0.0F, hx - 0.16F - 1.42F}) {
      a.span(px - 0.17F,
             px + 0.17F,
             0.22F,
             ruined ? 0.6F : wall_top,
             k_hall_front_z - 0.30F,
             k_hall_front_z,
             weathered(Pal::k_limestone, static_cast<int>(px * 10.0F) + 30, 0.04F));
    }
    // Shadowed interior so the open front reads deep.
    a.span(-hx + 0.32F,
           hx - 0.32F,
           0.22F,
           0.23F,
           k_back_z + 0.32F,
           k_hall_front_z,
           k_charcoal * 2.5F,
           k_intact);
    a.span(-hx + 0.33F,
           hx - 0.33F,
           0.23F,
           wall_top - 0.02F,
           k_back_z + 0.32F,
           k_back_z + 0.34F,
           k_shadow * 2.2F,
           k_intact);
    if (!ruined) {
      // Oxblood dado band along the front.
      a.span(-hx - 0.01F,
             hx + 0.01F,
             k_hall_eave - 0.32F,
             k_hall_eave - 0.18F,
             k_hall_front_z - 0.02F,
             k_hall_front_z + 0.01F,
             Motif::Rome::k_oxblood,
             k_intact);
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
  // Tiled roof, ridge along x.
  const float ridge =
      state == BuildingState::Damaged ? k_hall_ridge - 0.25F : k_hall_ridge;
  const float mid_z = (k_back_z + k_hall_front_z) * 0.5F;
  const float half_depth = (k_hall_front_z - k_back_z) * 0.5F + 0.32F;
  BuildingPartMaterial const tiles(a.desc(), k_building_material_ceramic);
  for (const float side : {-1.0F, 1.0F}) {
    const float rise = ridge - k_hall_eave;
    const float angle = std::atan2(rise, half_depth) * k_deg;
    a.turned(QVector3D(0.0F,
                       k_hall_eave + rise * 0.5F + 0.02F,
                       mid_z + side * half_depth * 0.5F),
             QVector3D(hx + 0.25F, 0.05F, std::hypot(rise, half_depth) * 0.5F),
             QVector3D(side * angle, 0.0F, 0.0F),
             Pal::k_terracotta,
             k_intact);
    // Imbrex ribs.
    for (int rib = 0; rib < 15; ++rib) {
      const float x =
          -hx + 0.05F + static_cast<float>(rib) * ((2.0F * hx - 0.1F) / 14.0F);
      a.turned(QVector3D(x,
                         k_hall_eave + rise * 0.5F + 0.075F,
                         mid_z + side * half_depth * 0.5F),
               QVector3D(0.045F, 0.03F, std::hypot(rise, half_depth) * 0.5F),
               QVector3D(side * angle, 0.0F, 0.0F),
               weathered(Pal::k_terracotta_dark, rib, 0.08F),
               k_normal);
    }
  }
  a.span(-hx - 0.26F,
         hx + 0.26F,
         ridge,
         ridge + 0.09F,
         mid_z - 0.08F,
         mid_z + 0.08F,
         Pal::k_terracotta_dark,
         k_intact);
  // Gable infill.
  for (const float side : {-1.0F, 1.0F}) {
    for (int step = 0; step < 3; ++step) {
      const float y0 =
          k_hall_eave + (ridge - k_hall_eave) * static_cast<float>(step) / 3.0F;
      const float y1 =
          k_hall_eave + (ridge - k_hall_eave) * static_cast<float>(step + 1) / 3.0F;
      const float half =
          (half_depth - 0.32F) * (1.0F - static_cast<float>(step) / 3.0F);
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
  for (const float side : {-1.0F, 1.0F}) {
    Motif::add_roman_acroterion(
        a.desc(), QVector3D(side * (hx + 0.1F), ridge + 0.08F, mid_z), 2.4F, false);
  }
  Motif::add_roman_bucranium(
      a.desc(),
      QVector3D(0.0F, k_hall_eave - 0.48F, k_hall_front_z + 0.02F),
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
      // Hearth, hood and chimney through the roof.
      a.span(f.x() - 0.55F,
             f.x() + 0.55F,
             0.22F,
             0.85F,
             f.z() - 0.45F,
             f.z() + 0.45F,
             weathered(k_brick, static_cast<int>(i) + 3, 0.06F));
      a.span(f.x() - 0.36F,
             f.x() + 0.36F,
             0.85F,
             0.88F,
             f.z() - 0.28F,
             f.z() + 0.28F,
             k_charcoal,
             k_intact);
      if (!ruined) {
        a.span(f.x() - 0.50F,
               f.x() + 0.50F,
               1.45F,
               1.75F,
               f.z() - 0.50F,
               f.z() + 0.40F,
               weathered(k_brick, static_cast<int>(i) + 7, 0.06F),
               k_intact);
        a.span(f.x() - 0.24F,
               f.x() + 0.24F,
               1.75F,
               k_hall_ridge + 0.75F,
               f.z() - 0.40F,
               f.z() + 0.05F,
               weathered(k_brick, static_cast<int>(i) + 9, 0.06F),
               k_intact);
        a.span(f.x() - 0.30F,
               f.x() + 0.30F,
               k_hall_ridge + 0.75F,
               k_hall_ridge + 0.85F,
               f.z() - 0.46F,
               f.z() + 0.11F,
               Motif::Rome::k_tufa_dark,
               k_intact);
        for (const float side : {-1.0F, 1.0F}) {
          a.span(f.x() + side * 0.45F - 0.05F,
                 f.x() + side * 0.45F + 0.05F,
                 0.85F,
                 1.45F,
                 f.z() + 0.30F,
                 f.z() + 0.40F,
                 weathered(k_brick, 21, 0.06F),
                 k_intact);
        }
      }
    }
    if (ruined) {
      continue;
    }
    {
      BuildingPartLabel const flame(a.desc(), std::string(Motif::k_fire_label));
      a.cone(f + QVector3D(0.0F, 0.88F, 0.0F),
             f + QVector3D(0.0F, 1.30F, 0.0F),
             Motif::k_fire_radius * 3.0F,
             k_fire,
             k_normal);
    }
    // Bellows.
    BuildingPartMaterial const leather(a.desc(), k_building_material_leather);
    const float side = i == 0 ? -1.0F : 1.0F;
    a.turned(f + QVector3D(side * 0.85F, 0.55F, -0.05F),
             QVector3D(0.22F, 0.10F, 0.32F),
             QVector3D(8.0F, 0.0F, 0.0F),
             k_leather_dark,
             k_intact);
    // Anvil on its block in the yard.
    const QVector3D anvil = k_anvils[i];
    BuildingPartMaterial const wood(a.desc(), k_building_material_wood);
    a.rod(anvil,
          anvil + QVector3D(0.0F, 0.42F, 0.0F),
          0.17F,
          Pal::k_cedar_dark,
          k_intact);
    BuildingPartMaterial const metal(a.desc(), k_building_material_metal);
    a.box(anvil + QVector3D(0.0F, 0.50F, 0.0F),
          QVector3D(0.20F, 0.08F, 0.10F),
          k_iron,
          k_intact);
    a.cone(anvil + QVector3D(0.19F, 0.52F, 0.0F),
           anvil + QVector3D(0.38F, 0.54F, 0.0F),
           0.06F,
           k_iron,
           k_intact);
    // A blade glowing on the anvil.
    a.box(anvil + QVector3D(-0.02F, 0.59F, 0.0F),
          QVector3D(0.16F, 0.01F, 0.025F),
          k_iron_hot,
          k_normal);
  }
}

void add_fabrica_yard(Author& a, BuildingState state) {
  using namespace RomanFabrica;
  if (state == BuildingState::Destroyed) {
    return;
  }
  {
    // Quench trough.
    BuildingPartMaterial const stone(a.desc(), k_building_material_stone);
    a.span(k_quench.x() - 0.45F,
           k_quench.x() + 0.45F,
           0.0F,
           0.42F,
           k_quench.z() - 0.22F,
           k_quench.z() + 0.22F,
           Motif::Rome::k_tufa_dark);
    a.span(k_quench.x() - 0.38F,
           k_quench.x() + 0.38F,
           0.36F,
           0.39F,
           k_quench.z() - 0.15F,
           k_quench.z() + 0.15F,
           QVector3D(0.18F, 0.28F, 0.30F),
           k_intact);
  }
  {
    // Racks of finished scuta and pila along the yard flanks.
    BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
    for (const float side : {-1.0F, 1.0F}) {
      const float x = side * (k_half_x - 0.35F);
      a.rod(QVector3D(x, 0.0F, 0.35F),
            QVector3D(x, 1.2F, 0.35F),
            0.04F,
            Pal::k_cedar_dark,
            k_intact);
      a.rod(QVector3D(x, 0.0F, 1.55F),
            QVector3D(x, 1.2F, 1.55F),
            0.04F,
            Pal::k_cedar_dark,
            k_intact);
      a.rod(QVector3D(x, 1.15F, 0.35F),
            QVector3D(x, 1.15F, 1.55F),
            0.035F,
            Pal::k_cedar_dark,
            k_intact);
    }
  }
  for (int shield = 0; shield < 3; ++shield) {
    add_scutum(
        a,
        QVector3D(-k_half_x + 0.45F, 0.42F, 0.55F + static_cast<float>(shield) * 0.42F),
        90.0F,
        12.0F);
  }
  {
    BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
    for (int pilum = 0; pilum < 7; ++pilum) {
      const float z = 0.45F + static_cast<float>(pilum) * 0.16F;
      a.rod(QVector3D(k_half_x - 0.55F, 0.0F, z),
            QVector3D(k_half_x - 0.40F, 1.5F, z),
            0.014F,
            Pal::k_cedar_light,
            k_intact);
    }
    BuildingPartMaterial const metal(a.desc(), k_building_material_metal);
    for (int pilum = 0; pilum < 7; ++pilum) {
      const float z = 0.45F + static_cast<float>(pilum) * 0.16F;
      a.rod(QVector3D(k_half_x - 0.40F, 1.5F, z),
            QVector3D(k_half_x - 0.37F, 1.85F, z),
            0.008F,
            k_iron * 1.6F,
            k_normal);
    }
  }
  {
    // Grindstone on its frame.
    BuildingPartMaterial const stone(a.desc(), k_building_material_stone);
    a.rod(k_grindstone + QVector3D(-0.06F, 0.62F, 0.0F),
          k_grindstone + QVector3D(0.06F, 0.62F, 0.0F),
          0.32F,
          Motif::Rome::k_tufa,
          k_intact);
    BuildingPartMaterial const timber(a.desc(), k_building_material_wood);
    for (const float dx : {-0.18F, 0.18F}) {
      a.rod(k_grindstone + QVector3D(dx, 0.0F, -0.3F),
            k_grindstone + QVector3D(dx, 0.62F, 0.0F),
            0.03F,
            Pal::k_cedar_dark,
            k_intact);
      a.rod(k_grindstone + QVector3D(dx, 0.0F, 0.3F),
            k_grindstone + QVector3D(dx, 0.62F, 0.0F),
            0.03F,
            Pal::k_cedar_dark,
            k_intact);
    }
  }
  {
    // Charcoal heap, bar iron and a handcart.
    BuildingPartMaterial const plant(a.desc(), k_building_material_stone);
    a.cone(k_charcoal, k_charcoal + QVector3D(0.0F, 0.55F, 0.0F), 0.62F, k_charcoal);
    BuildingPartMaterial const metal(a.desc(), k_building_material_metal);
    for (int bar = 0; bar < 6; ++bar) {
      a.box(QVector3D(1.55F + static_cast<float>(bar % 3) * 0.14F,
                      0.04F + (bar >= 3 ? 0.08F : 0.0F),
                      1.95F),
            QVector3D(0.05F, 0.04F, 0.32F),
            k_iron * 1.3F,
            k_intact);
    }
  }
  BuildingPartMaterial const wood(a.desc(), k_building_material_wood);
  const QVector3D cart(-1.05F, 0.0F, 2.15F);
  a.span(cart.x() - 0.55F,
         cart.x() + 0.55F,
         0.42F,
         0.50F,
         cart.z() - 0.38F,
         cart.z() + 0.38F,
         Pal::k_cedar_light,
         k_intact);
  for (const float side : {-1.0F, 1.0F}) {
    a.rod(cart + QVector3D(0.0F, 0.33F, side * 0.40F),
          cart + QVector3D(0.0F, 0.33F, side * 0.48F),
          0.33F,
          Pal::k_cedar_dark,
          k_intact);
  }
  a.rod(cart + QVector3D(0.55F, 0.46F, 0.0F),
        cart + QVector3D(1.35F, 0.12F, 0.0F),
        0.03F,
        Pal::k_cedar_dark,
        k_intact);
  add_scutum(a, cart + QVector3D(-0.15F, 0.72F, 0.0F), 180.0F, 70.0F, k_normal);
  add_scutum(a, cart + QVector3D(0.25F, 0.76F, 0.0F), 180.0F, 70.0F, k_normal);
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
