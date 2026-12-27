#include "render/entity/dock_ship.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>

#include "render/entity/building_ornaments.h"
#include "render/entity/dock_vessel.h"
#include "render/entity/market_lot.h"
#include "render/entity/pottery.h"

namespace Render::GL {
namespace Dock {

namespace {

// Use the Kyrenia coastal trader's approximate 14.5:4 proportions as
// a reference for the body, while preserving the berth and quay clearance.
constexpr HullLines k_merchantman{
    0.30F, 0.14F, 1.95F, 0.54F, 0.46F, 0.20F, 0.30F, 2.3F, 0.11F, 18};
constexpr HullLines k_galley{
    0.30F, 0.40F, 2.40F, 0.30F, 0.30F, 0.10F, 0.40F, 2.0F, 0.06F, 16};
constexpr HullLines k_boat{
    0.42F, 0.10F, 0.74F, 0.24F, 0.21F, 0.10F, 0.08F, 2.2F, 0.07F, 8};

} // namespace

void Vessel::build(DockVessel vessel) {
  BuildingPartLabel const label(m_desc, vessel == DockVessel::Boat ? "boat" : "ship");
  hull();
  if (m_state == BuildingState::Destroyed) {
    return;
  }
  switch (vessel) {
  case DockVessel::Merchantman:
    fit_merchantman();
    break;
  case DockVessel::Galley:
    fit_galley();
    break;
  case DockVessel::Boat:
    fit_boat();
    break;
  }
}

// The round ship of the grain and oil trade: a cabin aft under the sternpost,
// the hold open amidships, one tall mast.
void Vessel::fit_merchantman() {
  const float mast_x = m_lines.centre_x + 0.15F;
  const float mast_top = intact() ? k_quay + 2.55F : k_quay + 1.00F;
  stem_and_stern(false);
  oculus(0.80F);
  steering_oars(-0.68F);
  deckhouse();
  hold_and_cargo(mast_x);
  const QVector3D head = mast_and_yard(mast_x, mast_top, 1.05F);
  moor(m_lines.centre_x - 0.62F);
  if (!intact()) {
    return;
  }
  brailed_sail(mast_x, mast_top - 0.34F, 1.05F, 6);
  standing_rigging(
      head, mast_x, m_look.dress.punic() ? Bend{0.13F, 0.30F} : Bend{0.08F, 0.28F});
  pennant(QVector3D(mast_x, mast_top, m_zc));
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
  m_parts.box(x0, x1, floor, eaves, m_zc - 0.21F, m_zc + 0.21F, m_look.dress.timber);
  m_parts.box(x1,
              x1 + 0.006F,
              floor + 0.03F,
              floor + 0.22F,
              m_zc - 0.065F,
              m_zc + 0.065F,
              k_void);
  if (!m_look.dress.punic()) {
    m_parts.box(x0 + 0.01F,
                x1 - 0.01F,
                eaves,
                eaves + 0.055F,
                m_zc - 0.10F,
                m_zc + 0.10F,
                m_look.dress.timber);
    for (const float side : {-1.0F, 1.0F}) {
      m_desc.add_rotated_box(
          QVector3D((x0 + x1) * 0.5F, eaves + 0.048F, m_zc + (side * 0.125F)),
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
              m_zc - 0.24F,
              m_zc + 0.24F,
              m_look.dress.timber_dark);
  for (const float side : {-1.0F, 1.0F}) {
    m_parts.post(x1 + 0.34F,
                 m_zc + (side * 0.20F),
                 deck_under(x1 + 0.34F),
                 eaves + 0.01F,
                 0.012F,
                 m_look.dress.timber_light);
  }
  m_desc.add_palette_cloth({.back_from = {x1 + 0.02F, eaves + 0.030F, m_zc + 0.22F},
                            .back_to = {x1 + 0.02F, eaves + 0.030F, m_zc - 0.22F},
                            .front_from = {x1 + 0.35F, eaves + 0.012F, m_zc + 0.21F},
                            .front_to = {x1 + 0.35F, eaves + 0.012F, m_zc - 0.21F},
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
                  m_zc + (side * 0.235F) - 0.015F,
                  m_zc + (side * 0.235F) + 0.015F,
                  m_look.dress.timber_light);
    }
    for (const float x : {hold_x0, hold_x1}) {
      m_parts.box(x - 0.015F,
                  x + 0.015F,
                  sill,
                  hold_y + 0.036F,
                  m_zc - 0.25F,
                  m_zc + 0.25F,
                  m_look.dress.timber_light);
    }
    const float mid = (hold_x0 + hold_x1) * 0.5F;
    m_desc.add_rotated_box(QVector3D(mid, lining(mid) - 0.006F, m_zc),
                           QVector3D((hold_x1 - hold_x0) * 0.5F, 0.006F, 0.22F),
                           QVector3D(0.0F, 0.0F, std::atan(slope) * k_deg),
                           k_void);
    for (int divider = 1; divider < 4; ++divider) {
      const float x = hold_x0 + 0.155F * static_cast<float>(divider);
      m_parts.box(x - 0.012F,
                  x + 0.012F,
                  lining(x) - 0.005F,
                  lining(x) + 0.083F,
                  m_zc - 0.22F,
                  m_zc + 0.22F,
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
          m_zc - 0.19F + (along * 0.1F),
          m_zc - 0.02F + (along * 0.1F),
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
                     m_zc - 0.09F + (0.18F * static_cast<float>(row)),
                     lining(x),
                     0.9F);
  }
  BuildingPartMaterial const cloth(m_desc, k_building_material_cloth);
  const float sack_x = mast_x - 0.36F;
  const float sack_y = deck_under(sack_x);
  m_parts.box(sack_x,
              sack_x + 0.24F,
              sack_y,
              sack_y + 0.075F,
              m_zc + 0.05F,
              m_zc + 0.26F,
              k_sack);
  m_parts.box(sack_x + 0.03F,
              sack_x + 0.21F,
              sack_y + 0.075F,
              sack_y + 0.14F,
              m_zc + 0.07F,
              m_zc + 0.23F,
              k_sack * 0.93F);
}

// The little raked foremast a Roman merchantman carried over her bows.
void Vessel::artemon() {
  BuildingPartMaterial const timber(m_desc, k_building_material_wood);
  const float bow = x_at(1.0F);
  const QVector3D heel(bow - 0.50F, deck_under(bow - 0.50F), m_zc);
  const QVector3D peak(bow + 0.20F, rail(1.0F) + 0.66F, m_zc);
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
  const float mast_x = m_lines.centre_x + 0.30F;
  const float mast_top = intact() ? k_quay + 1.95F : k_quay + 0.80F;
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
  moor(m_lines.centre_x - 0.50F);
  if (!intact()) {
    return;
  }
  furled_sail(mast_x, mast_top - 0.34F, 0.82F);
  standing_rigging(
      head, mast_x, m_look.dress.punic() ? Bend{0.13F, 0.30F} : Bend{0.08F, 0.28F});
  pennant(QVector3D(mast_x, mast_top, m_zc));
}

// A cloth over a ridge pole keeps the sun off the man at the oars.
void Vessel::helmsman_tent(float x0, float x1) {
  const float foot = deck(-0.76F) + 0.030F;
  const float ridge = foot + 0.150F;
  {
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    for (const float x : {x0 + 0.02F, x1 - 0.02F}) {
      m_parts.post(x, m_zc, foot - 0.08F, ridge, 0.010F, m_look.dress.timber_dark);
    }
    m_parts.cylinder(QVector3D(x0 - 0.03F, ridge - 0.008F, m_zc),
                     QVector3D(x1 + 0.03F, ridge - 0.008F, m_zc),
                     0.009F,
                     m_look.dress.timber_dark);
  }
  for (const float side : {-1.0F, 1.0F}) {
    const float from = side > 0.0F ? x0 : x1;
    const float to = side > 0.0F ? x1 : x0;
    m_desc.add_palette_cloth({.back_from = {from, ridge, m_zc},
                              .back_to = {to, ridge, m_zc},
                              .front_from = {from, foot, m_zc + (side * 0.15F)},
                              .front_to = {to, foot, m_zc + (side * 0.15F)},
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
  m_desc.add_cone(QVector3D(bow - 0.34F, k_waterline + 0.03F, m_zc),
                  QVector3D(bow + 0.36F, k_waterline + 0.05F, m_zc),
                  0.090F,
                  k_bronze);
  m_desc.add_cone(QVector3D(bow - 0.12F, rail(1.0F) - 0.13F, m_zc),
                  QVector3D(bow + 0.17F, rail(1.0F) - 0.13F, m_zc),
                  0.036F,
                  k_bronze);
}

void Vessel::rowing_deck() {
  BuildingPartMaterial const timber(m_desc, k_building_material_wood);
  const float beam_mid = m_lines.half_beam;
  const float rail_mid = rail(0.0F);
  const float row0 = x_at(-0.56F);
  const float row1 = x_at(0.54F);
  for (const float side : {-1.0F, 1.0F}) {
    const float z = m_zc + (side * (beam_mid + 0.045F));
    m_parts.box(row0,
                row1,
                rail_mid - 0.045F,
                rail_mid + 0.012F,
                z - 0.022F,
                z + 0.022F,
                m_look.dress.timber);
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
                m_zc - reach,
                m_zc + reach,
                weathered(m_look.dress.timber, index + 7, 0.08F));
    m_parts.box(x - (pitch * 0.5F) - 0.004F,
                x + (pitch * 0.5F) + 0.004F,
                floor + 0.004F,
                floor + 0.044F,
                m_zc - 0.075F,
                m_zc + 0.075F,
                m_look.dress.timber_light);
    const QVector3D thole(x, rail_mid - 0.065F, m_zc + beam_mid + 0.03F);
    const QVector3D blade(x - 0.17F, rail_mid + 0.15F, m_zc + beam_mid + 0.74F);
    m_parts.cylinder(thole, blade, 0.010F, m_look.dress.timber_light);
    m_parts.cylinder(thole + ((blade - thole) * 0.78F),
                     blade,
                     0.021F,
                     m_look.dress.timber_light * 1.08F);
  }
  for (int spare = 0; spare < 3; ++spare) {
    const float z = m_zc - 0.14F - (0.030F * static_cast<float>(spare));
    m_parts.cylinder(QVector3D(x_at(-0.40F), deck(0.0F) + 0.045F, z),
                     QVector3D(x_at(0.28F), deck(0.0F) + 0.045F, z),
                     0.011F,
                     m_look.dress.timber_light);
  }
}

void Vessel::shield_rows() {
  const float beam_mid = m_lines.half_beam;
  const float boss_y = rail(0.0F) + 0.045F;
  for (int index = 0; index < 9; ++index) {
    const float x = x_at(-0.48F + (0.12F * static_cast<float>(index)));
    for (const float side : {-1.0F, 1.0F}) {
      const float face = m_zc + (side * (beam_mid + 0.069F));
      {
        BuildingPartMaterial const leather(m_desc, k_building_material_leather);
        m_desc.add_palette_cylinder(QVector3D(x, boss_y, face - (side * 0.004F)),
                                    QVector3D(x, boss_y, face + (side * 0.012F)),
                                    0.072F,
                                    (index % 3) == 1 ? k_lot_accent_slot
                                                     : k_lot_team_slot);
      }
      BuildingPartMaterial const metal(m_desc, k_building_material_metal);
      m_parts.cylinder(QVector3D(x, boss_y, face),
                       QVector3D(x, boss_y, face + (side * 0.022F)),
                       0.018F,
                       k_bronze);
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
  m_parts.post(pole_x, m_zc, foot, foot + 0.86F, 0.028F, m_look.dress.timber);
  const QVector3D hinge(pole_x + 0.05F, foot + 0.12F, m_zc);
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
  rope(QVector3D(pole_x, foot + 0.84F, m_zc), far);
  BuildingPartMaterial const metal(m_desc, k_building_material_metal);
  m_desc.add_cone(far - (reach * 0.05F),
                  far - (reach * 0.05F) + QVector3D(0.13F, -0.07F, 0.0F),
                  0.022F,
                  k_bronze);
}

void Vessel::fit_boat() {
  const float cx = m_lines.centre_x;
  const float floor = deck(0.0F);
  {
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    const QVector3D post = m_look.hull * 0.9F;
    const float foot = -(m_lines.freeboard + 0.10F);
    for (const float fore : {-1.0F, 1.0F}) {
      timber_curve(fore,
                   {{-0.08F, foot}, {0.01F, -0.06F}, {0.03F, 0.10F}},
                   0.022F,
                   0.026F,
                   post);
    }
    for (const float along : {-0.30F, 0.12F}) {
      const float reach = beam(t_at(cx + along)) - 0.03F;
      m_parts.box(cx + along - 0.045F,
                  cx + along + 0.045F,
                  floor + 0.035F,
                  floor + 0.052F,
                  m_zc - reach,
                  m_zc + reach,
                  m_look.dress.timber_light);
    }
    for (const float side : {-1.0F, 1.0F}) {
      // Two loose sweeps stowed across the thwarts, blades toward the bow.
      const float y = floor + 0.063F;
      const float z = m_zc + side * 0.082F;
      m_parts.cylinder(QVector3D(cx - 0.46F, y, z),
                       QVector3D(cx + 0.29F, y, z),
                       0.010F,
                       m_look.dress.timber_light);
      m_parts.box(cx + 0.26F,
                  cx + 0.49F,
                  y - 0.007F,
                  y + 0.007F,
                  z - 0.032F,
                  z + 0.032F,
                  m_look.dress.timber_light);
      for (const float along : {-0.30F, 0.12F}) {
        const float t = t_at(cx + along);
        m_parts.post(cx + along,
                     m_zc + side * beam(t),
                     rail(t) + 0.01F,
                     rail(t) + 0.083F,
                     0.011F,
                     m_look.dress.timber_dark);
      }
    }
    m_parts.post(cx + 0.36F,
                 m_zc,
                 floor,
                 floor + 0.075F,
                 0.065F,
                 weathered(m_look.dress.timber_light, 13, 0.08F));
  }
  rope(on_rail(-0.8F, -1.0F, 0.01F) + QVector3D(0.0F, 0.02F, 0.0F),
       QVector3D(x_at(-0.8F) + 0.10F, k_quay + 0.08F, MarketLot::k_half + 0.045F),
       0.006F);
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

void add_dock_vessel(BuildingArchetypeDesc& desc,
                     const DockLook& look,
                     BuildingState state,
                     DockVessel vessel) {
  const Dock::HullLines& lines =
      vessel == DockVessel::Merchantman
          ? Dock::k_merchantman
          : (vessel == DockVessel::Galley ? Dock::k_galley : Dock::k_boat);
  Dock::Vessel(desc, look, state, lines).build(vessel);
}

} // namespace Render::GL
