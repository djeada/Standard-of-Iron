#include "render/entity/dock_ship.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <string>

#include "render/entity/armoury.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/dock_vessel.h"
#include "render/entity/market_lot.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/pottery.h"

namespace Render::GL {
namespace Dock {

namespace Vessels = Game::Visuals::Vessels;

void Vessel::build() {
  const bool boat = m_kind == Vessels::Kind::Boat;
  BuildingPartLabel const label(m_desc, boat ? "boat" : "ship");
  hull();
  switch (m_kind) {
  case Vessels::Kind::Merchantman:
    fit_merchantman();
    break;
  case Vessels::Kind::Galley:
    fit_galley();
    break;
  case Vessels::Kind::Boat:
    fit_boat();
    break;
  }
}

// The round ship of the grain and oil trade: a cabin aft under the sternpost,
// the hold open amidships, one tall mast.
void Vessel::fit_merchantman() {
  const float mast_x = 0.15F;
  const float mast_top = 2.97F;
  stem_and_stern(false);
  oculus(0.80F);
  steering_oars(-0.68F);
  deckhouse();
  hold_and_cargo(mast_x);
  const QVector3D head = mast_and_yard(mast_x, mast_top, 1.05F);
  brailed_sail(mast_x, mast_top - 0.34F, 1.05F, 6);
  standing_rigging(
      head, mast_x, m_look.dress.punic() ? Bend{0.13F, 0.30F} : Bend{0.08F, 0.28F});
  pennant(QVector3D(mast_x, mast_top, 0.0F));
  if (!m_look.dress.punic()) {
    artemon();
  }
}

void Vessel::deckhouse() {
  BuildingPartMaterial const timber(m_desc, k_building_material_wood);
  const float stern = x_at(-1.0F);
  const float x0 = stern + 0.50F;
  const float x1 = stern + 1.02F;
  const float floor = deck_under(x1) - 0.02F;
  const float eaves = deck_under(x0) + 0.25F;
  m_parts.box(x0, x1, floor, eaves, -0.21F, 0.21F, m_look.dress.timber);
  m_parts.box(x1, x1 + 0.006F, floor + 0.03F, floor + 0.22F, -0.065F, 0.065F, k_void);
  if (!m_look.dress.punic()) {
    m_parts.box(x0 + 0.01F,
                x1 - 0.01F,
                eaves,
                eaves + 0.055F,
                -0.10F,
                0.10F,
                m_look.dress.timber);
    for (const float side : {-1.0F, 1.0F}) {
      m_desc.add_rotated_box(
          QVector3D((x0 + x1) * 0.5F, eaves + 0.048F, (side * 0.125F)),
          QVector3D(((x1 - x0) * 0.5F) + 0.04F, 0.012F, 0.145F),
          QVector3D(side * 22.0F, 0.0F, 0.0F),
          m_look.dress.timber_dark);
    }
    return;
  }
  m_parts.box(x0 - 0.03F,
              x1 + 0.03F,
              eaves,
              eaves + 0.025F,
              -0.24F,
              0.24F,
              m_look.dress.timber_dark);
  for (const float side : {-1.0F, 1.0F}) {
    m_parts.post(x1 + 0.34F,
                 (side * 0.20F),
                 deck_under(x1 + 0.34F),
                 eaves + 0.01F,
                 0.012F,
                 m_look.dress.timber_light);
  }
  m_desc.add_palette_cloth({.back_from = {x1 + 0.02F, eaves + 0.030F, 0.22F},
                            .back_to = {x1 + 0.02F, eaves + 0.030F, -0.22F},
                            .front_from = {x1 + 0.35F, eaves + 0.012F, 0.21F},
                            .front_to = {x1 + 0.35F, eaves + 0.012F, -0.21F},
                            .sag = 0.035F,
                            .droop = 0.030F,
                            .fall = 0.045F,
                            .ripple = 0.006F,
                            .folds = 3,
                            .seed = 73},
                           k_lot_cloth_slot);
}

void Vessel::hold_and_cargo(float mast_x) {
  const float hold_x0 = mast_x + 0.30F;
  const float hold_x1 = mast_x + 0.92F;
  const float hold_y = std::max(deck_under(hold_x0), deck_under(hold_x1));
  const float sill = std::min(deck_under(hold_x0), deck_under(hold_x1)) - 0.015F;
  // A dark hatch lining and crosspieces cradle the pointed jars. Follow the
  // rising deck instead of suspending the aft row at the forward rim height.
  const float slope = (deck_under(hold_x1) - deck_under(hold_x0)) / (hold_x1 - hold_x0);
  const auto lining = [&](float x) {
    return deck_under(hold_x0) + slope * (x - hold_x0) + 0.009F;
  };
  {
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    for (const float side : {-1.0F, 1.0F}) {
      m_parts.box(hold_x0,
                  hold_x1,
                  sill,
                  hold_y + 0.035F,
                  (side * 0.235F) - 0.015F,
                  (side * 0.235F) + 0.015F,
                  m_look.dress.timber_light);
    }
    for (const float x : {hold_x0, hold_x1}) {
      m_parts.box(x - 0.015F,
                  x + 0.015F,
                  sill,
                  hold_y + 0.036F,
                  -0.25F,
                  0.25F,
                  m_look.dress.timber_light);
    }
    const float mid = (hold_x0 + hold_x1) * 0.5F;
    m_desc.add_rotated_box(QVector3D(mid, lining(mid) - 0.006F, 0.0F),
                           QVector3D((hold_x1 - hold_x0) * 0.5F, 0.006F, 0.22F),
                           QVector3D(0.0F, 0.0F, std::atan(slope) * k_deg),
                           k_void);
    for (int divider = 1; divider < 4; ++divider) {
      const float x = hold_x0 + 0.155F * static_cast<float>(divider);
      m_parts.box(x - 0.012F,
                  x + 0.012F,
                  lining(x) - 0.005F,
                  lining(x) + 0.083F,
                  -0.22F,
                  0.22F,
                  m_look.dress.timber);
    }
    for (const float along : {-0.62F, -0.40F}) {
      const float x = mast_x + along;
      const float base = deck_under(x + 0.08F);
      m_parts.box(
          x,
          x + 0.17F,
          base,
          base + 0.15F,
          -0.19F + (along * 0.1F),
          -0.02F + (along * 0.1F),
          weathered(m_look.dress.timber_light, static_cast<int>(along * 50.0F), 0.10F));
    }
  }
  BuildingPartLabel const cargo(m_desc, "cargo");
  for (int jar = 0; jar < 8; ++jar) {
    const int row = jar / 4;
    const float x = hold_x0 + (static_cast<float>(jar % 4) + 0.5F) * 0.155F;
    add_dock_amphora(m_desc,
                     weathered(m_look.goods.clay, jar + 60, 0.10F),
                     x,
                     -0.09F + (0.18F * static_cast<float>(row)),
                     lining(x),
                     0.9F);
  }
  BuildingPartMaterial const cloth(m_desc, k_building_material_cloth);
  const float sack_x = mast_x - 0.36F;
  const float sack_y = deck_under(sack_x);
  m_parts.box(sack_x, sack_x + 0.24F, sack_y, sack_y + 0.075F, 0.05F, 0.26F, k_sack);
  m_parts.box(sack_x + 0.03F,
              sack_x + 0.21F,
              sack_y + 0.075F,
              sack_y + 0.14F,
              0.07F,
              0.23F,
              k_sack * 0.93F);
}

// The little raked foremast a Roman merchantman carried over her bows.
void Vessel::artemon() {
  BuildingPartMaterial const timber(m_desc, k_building_material_wood);
  const float bow = x_at(1.0F);
  const QVector3D heel(bow - 0.50F, deck_under(bow - 0.50F), 0.0F);
  const QVector3D peak(bow + 0.20F, rail(1.0F) + 0.66F, 0.0F);
  m_parts.cylinder(heel, peak, 0.022F, m_look.dress.timber);
  const QVector3D cross = heel + ((peak - heel) * 0.84F);
  m_parts.cylinder(cross - QVector3D(0.0F, 0.0F, 0.27F),
                   cross + QVector3D(0.0F, 0.0F, 0.27F),
                   0.014F,
                   m_look.dress.timber_light);
  BuildingPartMaterial const cloth(m_desc, k_building_material_cloth);
  m_parts.cylinder(cross + QVector3D(-0.012F, -0.034F, -0.23F),
                   cross + QVector3D(-0.012F, -0.034F, 0.23F),
                   0.028F,
                   k_linen);
}

// The war galley: long, low and narrow, a bronze ram at the waterline, the
// seaward oars run out to dry and the crew's shields along the rail.
void Vessel::fit_galley() {
  const float stern = x_at(-1.0F);
  const float mast_x = 0.30F;
  const float mast_top = 2.37F;
  stem_and_stern(true);
  oculus(0.86F);
  steering_oars(-0.74F);
  ram();
  rowing_deck();
  shield_rows();
  helmsman_tent(stern + 0.38F, stern + 0.82F);
  if (!m_look.dress.punic()) {
    boarding_bridge();
  }
  const QVector3D head = mast_and_yard(mast_x, mast_top, 0.82F);
  furled_sail(mast_x, mast_top - 0.34F, 0.82F);
  standing_rigging(
      head, mast_x, m_look.dress.punic() ? Bend{0.13F, 0.30F} : Bend{0.08F, 0.28F});
  pennant(QVector3D(mast_x, mast_top, 0.0F));
}

// A cloth over a ridge pole keeps the sun off the man at the oars.
void Vessel::helmsman_tent(float x0, float x1) {
  const float foot = deck(-0.76F) + 0.030F;
  const float ridge = foot + 0.150F;
  {
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    for (const float x : {x0 + 0.02F, x1 - 0.02F}) {
      m_parts.post(x, 0.0F, foot - 0.08F, ridge, 0.010F, m_look.dress.timber_dark);
    }
    m_parts.cylinder(QVector3D(x0 - 0.03F, ridge - 0.008F, 0.0F),
                     QVector3D(x1 + 0.03F, ridge - 0.008F, 0.0F),
                     0.009F,
                     m_look.dress.timber_dark);
  }
  for (const float side : {-1.0F, 1.0F}) {
    const float from = side > 0.0F ? x0 : x1;
    const float to = side > 0.0F ? x1 : x0;
    m_desc.add_palette_cloth({.back_from = {from, ridge, 0.0F},
                              .back_to = {to, ridge, 0.0F},
                              .front_from = {from, foot, (side * 0.15F)},
                              .front_to = {to, foot, (side * 0.15F)},
                              .sag = 0.018F,
                              .droop = 0.012F,
                              .fall = 0.020F,
                              .ripple = 0.006F,
                              .folds = 4,
                              .ties = 3,
                              .seed = side > 0.0F ? 74 : 75,
                              .dyed = true},
                             k_lot_cloth_slot);
  }
}

void Vessel::ram() {
  BuildingPartMaterial const metal(m_desc, k_building_material_metal);
  const float bow = x_at(1.0F);
  m_desc.add_cone(QVector3D(bow - 0.34F, 0.03F, 0.0F),
                  QVector3D(bow + 0.36F, 0.05F, 0.0F),
                  0.090F,
                  k_bronze);
  m_desc.add_cone(QVector3D(bow - 0.12F, rail(1.0F) - 0.13F, 0.0F),
                  QVector3D(bow + 0.17F, rail(1.0F) - 0.13F, 0.0F),
                  0.036F,
                  k_bronze);
}

void Vessel::rowing_deck() {
  BuildingPartMaterial const timber(m_desc, k_building_material_wood);
  const float beam_mid = m_lines.half_beam;
  const float rail_mid = rail(0.0F);
  const float row0 = x_at(-0.56F);
  const float row1 = x_at(0.54F);
  // The outside stringer follows the same stations as the gunwale. A
  // straight bar at the midships beam leaves the ends hanging in the air.
  const Edge low{1.0F, rail_mid - 0.045F, 1.0F};
  const Edge high{1.0F, rail_mid + 0.012F, 1.0F};
  for (int i = 0; i < m_lines.sections; ++i) {
    const float t0 = std::max(station(i), t_at(row0));
    const float t1 = std::min(station(i + 1), t_at(row1));
    if (t0 < t1) {
      for (const float side : {-1.0F, 1.0F}) {
        plank(t0, t1, side, low, high, 0.044F, 0.042F, Paint{m_look.dress.timber});
      }
    }
  }
  constexpr int k_oars = 13;
  const float pitch = (row1 - row0 - 0.12F) / static_cast<float>(k_oars - 1);
  for (int index = 0; index < k_oars; ++index) {
    const float x = row0 + 0.06F + (pitch * static_cast<float>(index));
    const float floor = deck_under(x);
    const float reach = std::min(beam_mid, beam(t_at(x))) - 0.04F;
    m_parts.box(x - 0.028F,
                x + 0.028F,
                floor,
                floor + 0.030F,
                -reach,
                reach,
                weathered(m_look.dress.timber, index + 7, 0.08F));
    // Leave a narrow seam over the deck. Overlapping the sides of
    // adjacent treads puts two wood grains on the same plane.
    const float half_tread = (pitch - 0.002F) * 0.5F;
    m_parts.box(x - half_tread,
                x + half_tread,
                floor + 0.004F,
                floor + 0.044F,
                -0.075F,
                0.075F,
                m_look.dress.timber_light);
    const QVector3D thole(x, rail_mid - 0.065F, beam_mid + 0.03F);
    const QVector3D blade(x - 0.17F, rail_mid + 0.15F, beam_mid + 0.74F);
    m_parts.cylinder(thole, blade, 0.010F, m_look.dress.timber_light);
    m_parts.cylinder(thole + ((blade - thole) * 0.78F),
                     blade,
                     0.021F,
                     m_look.dress.timber_light * 1.08F);
  }
  for (int spare = 0; spare < 3; ++spare) {
    const float z = -0.14F - (0.030F * static_cast<float>(spare));
    m_parts.cylinder(QVector3D(x_at(-0.40F), deck(0.0F) + 0.045F, z),
                     QVector3D(x_at(0.28F), deck(0.0F) + 0.045F, z),
                     0.011F,
                     m_look.dress.timber_light);
  }
}

// A solid cylinder exposes end grain across the entire shield. Cut the
// round backing from staves so the grain follows the wood from rim to rim.
static void add_shield_back(BuildingArchetypeDesc& desc,
                            const QVector3D& centre,
                            const QVector3D& wood) {
  constexpr float radius = 0.073F;
  constexpr int boards = 5;
  constexpr float width = 2.0F * radius / boards;
  constexpr float joint = 0.00055F;
  for (int i = 0; i < boards; ++i) {
    const float left = -radius + static_cast<float>(i) * width + joint;
    const float right = left + width - 2.0F * joint;
    BuildingOutline plank;
    for (const float side : {-1.0F, 1.0F}) {
      for (int step = 0; step <= 3; ++step) {
        const float u = static_cast<float>(step) / 3.0F;
        const float x = std::lerp(left, right, side < 0.0F ? u : 1.0F - u);
        const float height = std::sqrt(radius * radius - x * x);
        plank.emplace_back(centre.x() + x, centre.y() + side * height);
      }
    }
    desc.add_extrusion(plank,
                       {2, centre.z() - 0.0065F, centre.z() + 0.0065F},
                       weathered(wood, 91 + i, 0.13F));
  }
}

void Vessel::shield_rows() {
  // The metal facing and boss face out to sea. On deck the crew see
  // the wooden back and the leather loop hooked over the cap rail.
  const bool round = m_look.dress.punic();
  const auto facing = round ? Carthage::BuildingPalette::k_teal_dark : m_look.hull;
  for (int index = 0; index < 9; ++index) {
    const float t = -0.48F + (0.12F * static_cast<float>(index));
    const auto wood = weathered(m_look.dress.timber_light, index + 29, 0.08F);
    for (const float side : {-1.0F, 1.0F}) {
      const auto rail_point = on_rail(t, side);
      const auto at = [&](float up, float out) {
        return rail_point + QVector3D(0.0F, up, side * out);
      };
      constexpr float centre = 0.041F;
      Armoury::add_shield(m_desc,
                          m_look.dress,
                          {.at = at(centre, 0.062F),
                           .height = 0.16F,
                           .facing = side > 0.0F ? 0.0F : 180.0F,
                           .metal_facing = weathered(facing, index + 10, 0.09F)},
                          BuildingStateMask::All);
      {
        BuildingPartMaterial const timber(m_desc, k_building_material_wood);
        if (round) {
          add_shield_back(m_desc, at(centre, 0.0615F), wood);
        } else {
          m_desc.add_box(at(centre, 0.062F), {0.042F, 0.078F, 0.007F}, wood);
        }
      }
      if (round) {
        BuildingPartMaterial const metal(m_desc, k_building_material_metal);
        m_parts.cylinder(at(centre, 0.058F), at(centre, 0.064F), 0.078F, k_bronze);
      }
      {
        BuildingPartMaterial const leather(m_desc, k_building_material_leather);
        const auto hide = m_look.dress.timber_dark;
        m_desc.add_box(at(0.060F, 0.049F), {0.010F, 0.038F, 0.007F}, hide);
        m_desc.add_box(at(0.028F, 0.006F), {0.010F, 0.005F, 0.043F}, hide);
        m_desc.add_box(at(0.011F, -0.033F), {0.010F, 0.017F, 0.005F}, hide);
      }
      BuildingPartMaterial const metal(m_desc, k_building_material_metal);
      m_parts.cylinder(at(0.087F, 0.039F), at(0.087F, 0.046F), 0.005F, k_bronze);
      for (const float pin : {-0.028F, 0.028F}) {
        const QVector3D offset(pin, 0, 0);
        m_parts.cylinder(
            at(0.070F, 0.053F) + offset, at(0.070F, 0.057F) + offset, 0.003F, k_bronze);
      }
    }
  }
}

// The boarding bridge Rome hung in the bows of its galleys, triced up to its
// pole with the spike that bites the enemy's deck.
void Vessel::boarding_bridge() {
  BuildingPartMaterial const timber(m_desc, k_building_material_wood);
  constexpr float k_raise_deg = 62.0F;
  const float pole_x = x_at(1.0F) - 0.66F;
  const float foot = deck_under(pole_x);
  m_parts.post(pole_x, 0.0F, foot, foot + 0.86F, 0.028F, m_look.dress.timber);
  const QVector3D hinge(pole_x + 0.05F, foot + 0.12F, 0.0F);
  const QVector3D reach(
      std::cos(k_raise_deg / k_deg), std::sin(k_raise_deg / k_deg), 0.0F);
  const QVector3D far = hinge + (reach * 0.84F);
  m_desc.add_rotated_box(hinge + (reach * 0.42F),
                         QVector3D(0.42F, 0.012F, 0.080F),
                         QVector3D(0.0F, 0.0F, k_raise_deg),
                         m_look.dress.timber_light);
  for (const float side : {-1.0F, 1.0F}) {
    m_desc.add_rotated_box(hinge + (reach * 0.42F) +
                               QVector3D(-0.02F, 0.012F, side * 0.078F),
                           QVector3D(0.40F, 0.028F, 0.008F),
                           QVector3D(0.0F, 0.0F, k_raise_deg),
                           m_look.dress.timber);
  }
  rope(QVector3D(pole_x, foot + 0.84F, 0.0F), far);
  BuildingPartMaterial const metal(m_desc, k_building_material_metal);
  m_desc.add_cone(far - (reach * 0.05F),
                  far - (reach * 0.05F) + QVector3D(0.13F, -0.07F, 0.0F),
                  0.022F,
                  k_bronze);
}

// An open boat with a bench for each of its rowers. Whoever is taken across stands
// behind them. The Punic ones were called horses, after the heads they carried.
void Vessel::fit_boat() {
  BuildingPartMaterial const timber(m_desc, k_building_material_wood);
  const QVector3D post = m_look.hull * 0.9F;
  const float foot = -(m_lines.freeboard + 0.10F);
  timber_curve(-1.0F,
               {{-0.10F, foot}, {0.01F, -0.06F}, {0.04F, 0.08F}, {0.03F, 0.18F}},
               0.024F,
               0.028F,
               post);
  if (m_look.dress.punic()) {
    timber_curve(1.0F,
                 {{-0.10F, foot}, {0.02F, -0.05F}, {0.06F, 0.12F}, {0.11F, 0.24F}},
                 0.024F,
                 0.028F,
                 post);
    horse_head(post_point(1.0F, {0.11F, 0.24F}), 0.74F);
  } else {
    timber_curve(1.0F,
                 {{-0.10F, foot}, {0.02F, -0.05F}, {0.07F, 0.12F}, {0.02F, 0.25F}},
                 0.024F,
                 0.028F,
                 post);
    volute(post_point(1.0F, {0.02F, 0.25F}));
  }
  for (const float bench : Vessels::k_benches) {
    const float t = t_at(bench);
    const float reach = beam(t) - 0.03F;
    m_parts.box(bench - 0.060F,
                bench + 0.060F,
                deck(t) + Vessels::k_bench - 0.020F,
                deck(t) + Vessels::k_bench,
                -reach,
                reach,
                m_look.dress.timber_light);
    const float tholes = bench - Vessels::k_reach;
    for (const float side : {-1.0F, 1.0F}) {
      m_parts.post(tholes,
                   side * (beam(t_at(tholes)) - 0.005F),
                   rail(t_at(tholes)) + 0.01F,
                   rail(t_at(tholes)) + 0.075F,
                   0.012F,
                   m_look.dress.timber_dark);
    }
  }
  // The boards he stands on, and what the last freight left behind.
  m_parts.box(x_at(-0.72F),
              x_at(-0.24F),
              deck(-0.5F) + 0.002F,
              deck(-0.5F) + Vessels::k_boards,
              -0.15F,
              0.15F,
              m_look.dress.timber_light * 1.08F);
  const float store = t_at(0.70F);
  m_parts.post(0.70F,
               0.05F,
               deck(store),
               deck(store) + 0.11F,
               0.060F,
               weathered(m_look.dress.timber_light, 13, 0.08F));
  add_dock_amphora(m_desc, m_look.goods.clay, 0.66F, -0.10F, deck(store), 0.55F);
}

} // namespace Dock

void add_dock_amphora(BuildingArchetypeDesc& desc,
                      const QVector3D& clay,
                      float x,
                      float z,
                      float base,
                      float scale) {
  add_pottery(desc,
              VesselForm::Italic,
              {x, base, z},
              {x, base + .315F * scale, z},
              .055F * scale,
              clay,
              clay * .67F,
              BuildingStateMask::All);
}

auto vessel_archetype_name(const DockLook& look,
                           Game::Visuals::Vessels::Kind kind,
                           bool moored) -> std::string {
  return std::string(look.vessel_prefix) + std::to_string(static_cast<int>(kind)) +
         (moored ? "_moored" : "_afloat");
}

auto build_vessel_desc(const DockLook& look,
                       Game::Visuals::Vessels::Kind kind,
                       bool moored) -> BuildingArchetypeDesc {
  using Game::Visuals::Vessels::Kind;
  BuildingArchetypeDesc desc(vessel_archetype_name(look, kind, moored));
  Dock::Vessel vessel(desc, look, kind);
  vessel.build();
  if (moored) {
    switch (kind) {
    case Kind::Merchantman:
      vessel.moor_ship(-0.62F);
      break;
    case Kind::Galley:
      vessel.moor_ship(-0.50F);
      break;
    case Kind::Boat:
      vessel.moor_boat();
      break;
    }
  }
  return desc;
}

// It lies across the rail at 0, its blade out at +z and flat on the water.
auto build_oar_desc(const DockLook& look) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(look.vessel_prefix) + "oar");
  LotParts parts(desc);
  BuildingPartMaterial const timber(desc, k_building_material_wood);
  // Turn the end down to fit inside the leather grip carried by the rower.
  constexpr float k_end = -Game::Visuals::Vessels::k_oar_loom;
  constexpr float k_neck = k_end + 0.044F;
  parts.cylinder(
      {0.0F, 0.0F, k_end}, {0.0F, 0.0F, k_neck}, 0.0045F, look.dress.timber_light);
  parts.cylinder(
      {0.0F, 0.0F, k_neck}, {0.0F, 0.0F, 0.46F}, 0.011F, look.dress.timber_light);
  desc.add_palette_box({0.0F, 0.0F, 0.58F}, {0.034F, 0.007F, 0.14F}, k_lot_accent_slot);
  return desc;
}

} // namespace Render::GL
