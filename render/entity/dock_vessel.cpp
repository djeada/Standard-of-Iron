#include "render/entity/dock_vessel.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>

#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"

namespace Render::GL::Dock {

using MarketLot::k_half;

// A plank between two stations, turned to the hull's plan, pitched to its
// sheer and rolled to its flare.
void Vessel::plank(float t0,
                   float t1,
                   float side,
                   const Edge& low,
                   const Edge& high,
                   float thickness,
                   float proud,
                   const Paint& paint) {
  const QVector3D a0 = edge(t0, side, low);
  const QVector3D a1 = edge(t0, side, high);
  const QVector3D b0 = edge(t1, side, low);
  const QVector3D b1 = edge(t1, side, high);
  const QVector3D along = ((b0 + b1) - (a0 + a1)) * 0.5F;
  const QVector3D up = ((a1 + b1) - (a0 + b0)) * 0.5F;
  const float length = along.length();
  if (length < 1.0e-4F || up.length() < 1.0e-4F) {
    return;
  }
  const float yaw = -std::asin(std::clamp(along.z() / length, -1.0F, 1.0F));
  const float pitch = std::atan2(along.y(), along.x());
  const QVector3D flat(-std::sin(pitch), std::cos(pitch), 0.0F);
  const QVector3D out(
      std::sin(yaw) * std::cos(pitch), std::sin(yaw) * std::sin(pitch), std::cos(yaw));
  const float rise = QVector3D::dotProduct(up, flat);
  const float lean = QVector3D::dotProduct(up, out);
  QVector3D centre = (a0 + a1 + b0 + b1) * 0.25F;
  centre.setZ(centre.z() + (side * proud));
  slab(centre,
       QVector3D((length * 0.5F) + 0.006F,
                 (std::hypot(rise, lean) * 0.5F) + 0.004F,
                 thickness * 0.5F),
       QVector3D(std::atan2(lean, rise), yaw, pitch) * k_deg,
       paint);
}

void Vessel::hull() {
  BuildingPartMaterial const timber(m_desc, k_building_material_wood);
  const float f = m_lines.freeboard;
  // The strakes are kept narrower than a section is long: a timber's grain
  // runs along its longest side, and a plank's has to run along the hull.
  const Edge bilge{0.60F, -0.30F, 0.0F};
  const Edge wet{0.90F, -0.07F, 0.30F};
  const Edge boot{0.955F, f * 0.14F, 0.50F};
  const Edge turn{0.985F, f * 0.37F, 0.65F};
  const Edge wale{1.0F, f * 0.56F, 0.85F};
  const Edge mid{1.0F, f * 0.78F, 0.93F};
  const Edge top{1.0F, f, 1.0F};
  const Edge cap{1.0F, f + 0.024F, 1.0F};
  const QVector3D sheer_colour = ((m_look.hull + m_look.timber) * 0.5F) * 1.12F;
  for (int index = 0; index < m_lines.sections; ++index) {
    const float t0 = station(index);
    const float t1 = station(index + 1);
    const float tm = (t0 + t1) * 0.5F;
    const float x0 = x_at(t0);
    const float x1 = x_at(t1);
    const float keel = k_keel + (0.22F * tm * tm);
    if (m_state == BuildingState::Destroyed) {
      if ((index % 2) == 0) {
        const float xm = (x0 + x1) * 0.5F;
        m_parts.box(xm - 0.045F,
                    xm + 0.045F,
                    keel,
                    keel + 0.30F + (0.20F * decay_hash((index * 83) + 11)),
                    m_zc - beam(tm),
                    m_zc + beam(tm),
                    k_charred * 1.3F);
      }
      continue;
    }
    const float narrow = std::min(beam(t0), beam(t1));
    const QVector3D pitch = weathered(m_look.hull * 0.80F, index + 40, 0.02F);
    const QVector3D sheer = weathered(sheer_colour, index + 60, 0.02F);
    m_parts.box(x0,
                x1,
                keel,
                std::min(deck(t0), deck(t1)) - 0.03F,
                m_zc - (0.60F * narrow) + 0.012F,
                m_zc + (0.60F * narrow) - 0.012F,
                pitch * 0.9F);
    if (narrow > 0.05F) {
      const float climb = deck(t1) - deck(t0);
      m_desc.add_rotated_box(
          QVector3D((x0 + x1) * 0.5F, ((deck(t0) + deck(t1)) * 0.5F) - 0.016F, m_zc),
          QVector3D(((x1 - x0) * 0.5F) + 0.004F, 0.016F, narrow - 0.028F),
          QVector3D(0.0F, 0.0F, std::atan2(climb, x1 - x0) * k_deg),
          weathered(m_look.deck, index + 80, 0.04F));
    }
    for (const float side : {-1.0F, 1.0F}) {
      plank(t0, t1, side, bilge, wet, 0.040F, 0.0F, Paint{pitch * 0.9F});
      plank(t0, t1, side, wet, boot, 0.040F, 0.0F, Paint{pitch});
      plank(t0, t1, side, boot, turn, 0.040F, 0.0F, Paint{pitch * 1.07F});
      plank(t0, t1, side, turn, wale, 0.050F, 0.010F, Paint{{}, k_lot_accent_slot});
      plank(t0, t1, side, wale, mid, 0.040F, 0.0F, Paint{sheer});
      plank(t0, t1, side, mid, top, 0.040F, 0.0F, Paint{sheer * 1.07F});
      plank(t0, t1, side, top, cap, 0.062F, 0.0F, Paint{m_look.timber_light});
    }
  }
}

// A curved timber in the vessel's centre plane, thinning towards its tip.
void Vessel::timber_curve(float fore,
                          std::initializer_list<Bend> bends,
                          float half_thick,
                          float half_width,
                          const QVector3D& colour) {
  const auto count = static_cast<float>(bends.size() - 1);
  const Bend* previous = nullptr;
  float index = 0.0F;
  for (const Bend& bend : bends) {
    if (previous != nullptr) {
      const QVector3D a = post_point(fore, *previous);
      const QVector3D b = post_point(fore, bend);
      const QVector3D run = b - a;
      const float taper = 1.0F - (0.45F * (index / count));
      m_desc.add_rotated_box(
          (a + b) * 0.5F,
          QVector3D((run.length() * 0.5F) + (half_thick * 0.6F),
                    half_thick * taper,
                    half_width * taper),
          QVector3D(0.0F, 0.0F, std::atan2(run.y(), run.x()) * k_deg),
          colour);
    }
    previous = &bend;
    index += 1.0F;
  }
}

void Vessel::fan(const QVector3D& root, std::initializer_list<float> angles_deg) {
  int index = 0;
  for (const float angle : angles_deg) {
    const float rad = angle / k_deg;
    const QVector3D reach(std::cos(rad) * 0.13F, std::sin(rad) * 0.13F, 0.0F);
    slab(root + reach,
         QVector3D(0.13F, 0.013F, 0.028F),
         QVector3D(0.0F, 0.0F, angle),
         (index % 2) == 1 ? Paint{{}, k_lot_accent_slot} : Paint{m_look.timber_light});
    ++index;
  }
}

void Vessel::volute(const QVector3D& at, float radius) {
  m_parts.cylinder(at - QVector3D(0.0F, 0.0F, 0.040F),
                   at + QVector3D(0.0F, 0.0F, 0.040F),
                   radius,
                   m_look.timber_light);
  m_desc.add_palette_cylinder(at - QVector3D(0.0F, 0.0F, 0.046F),
                              at + QVector3D(0.0F, 0.0F, 0.046F),
                              radius * 0.5F,
                              k_lot_accent_slot);
}

void Vessel::goose_head(const QVector3D& neck) {
  m_parts.cylinder(neck + QVector3D(-0.02F, 0.01F, 0.0F),
                   neck + QVector3D(0.08F, -0.04F, 0.0F),
                   0.036F,
                   m_look.timber_light);
  m_desc.add_cone(neck + QVector3D(0.07F, -0.035F, 0.0F),
                  neck + QVector3D(0.18F, -0.09F, 0.0F),
                  0.024F,
                  k_beak);
  m_parts.cylinder(neck + QVector3D(0.035F, 0.0F, -0.038F),
                   neck + QVector3D(0.035F, 0.0F, 0.038F),
                   0.009F,
                   k_void);
}

void Vessel::horse_head(const QVector3D& neck) {
  const QVector3D hide = m_look.timber_light;
  m_desc.add_rotated_box(neck + QVector3D(0.09F, 0.02F, 0.0F),
                         QVector3D(0.105F, 0.045F, 0.040F),
                         QVector3D(0.0F, 0.0F, -40.0F),
                         hide);
  m_desc.add_rotated_box(neck + QVector3D(0.165F, -0.055F, 0.0F),
                         QVector3D(0.050F, 0.032F, 0.032F),
                         QVector3D(0.0F, 0.0F, -40.0F),
                         hide * 0.92F);
  for (const float side : {-1.0F, 1.0F}) {
    m_desc.add_cone(neck + QVector3D(0.01F, 0.06F, side * 0.022F),
                    neck + QVector3D(-0.01F, 0.15F, side * 0.030F),
                    0.016F,
                    hide);
  }
  m_parts.cylinder(neck + QVector3D(0.085F, 0.035F, -0.043F),
                   neck + QVector3D(0.085F, 0.035F, 0.043F),
                   0.012F,
                   k_void);
  m_desc.add_palette_rotated_box(neck + QVector3D(-0.075F, -0.10F, 0.0F),
                                 QVector3D(0.012F, 0.11F, 0.014F),
                                 QVector3D(0.0F, 0.0F, -18.0F),
                                 k_lot_accent_slot);
}

void Vessel::stem_and_stern(bool galley) {
  BuildingPartMaterial const timber(m_desc, k_building_material_wood);
  const QVector3D post = m_look.hull * 0.9F;
  const float foot = -(m_lines.freeboard + m_lines.stern_sheer + 0.06F);
  const float fore_foot = -(m_lines.freeboard + m_lines.bow_sheer + 0.06F);
  if (galley || !m_look.tiled_roof) {
    const float lift = galley ? 0.10F : 0.0F;
    timber_curve(-1.0F,
                 {{-0.20F, foot},
                  {0.0F, foot * 0.45F},
                  {0.10F, 0.04F},
                  {0.11F, 0.32F + lift},
                  {0.03F, 0.54F + lift},
                  {-0.13F, 0.66F + lift}},
                 0.036F,
                 0.042F,
                 post);
    fan(post_point(-1.0F, {-0.11F, 0.65F + lift}), {-6.0F, 22.0F, 50.0F, 78.0F});
  } else {
    timber_curve(-1.0F,
                 {{-0.20F, foot},
                  {0.0F, foot * 0.45F},
                  {0.10F, 0.04F},
                  {0.11F, 0.34F},
                  {0.04F, 0.58F},
                  {-0.12F, 0.72F},
                  {-0.30F, 0.72F},
                  {-0.40F, 0.64F}},
                 0.036F,
                 0.042F,
                 post);
    goose_head(post_point(-1.0F, {-0.40F, 0.64F}));
  }
  if (m_look.horse_prow) {
    timber_curve(1.0F,
                 {{-0.18F, fore_foot},
                  {0.02F, fore_foot * 0.42F},
                  {0.10F, 0.06F},
                  {0.13F, 0.30F},
                  {0.20F, 0.48F}},
                 0.036F,
                 0.042F,
                 post);
    horse_head(post_point(1.0F, {0.20F, 0.48F}));
  } else {
    timber_curve(1.0F,
                 {{-0.18F, fore_foot},
                  {0.02F, fore_foot * 0.42F},
                  {0.09F, 0.06F},
                  {0.08F, 0.28F},
                  {-0.02F, 0.40F}},
                 0.036F,
                 0.042F,
                 post);
    volute(post_point(1.0F, {-0.04F, 0.40F}), 0.058F);
  }
}

void Vessel::oculus(float t) {
  for (const float side : {-1.0F, 1.0F}) {
    const float run = (x_at(t + 0.03F) - x_at(t - 0.03F));
    const float turn = side * (beam(t + 0.03F) - beam(t - 0.03F));
    const float norm = std::hypot(run, turn);
    const QVector3D normal(side * -turn / norm, 0.0F, side * run / norm);
    const QVector3D at = QVector3D(x_at(t), rail(t) - 0.13F, m_zc + (side * beam(t))) +
                         (normal * 0.018F);
    m_parts.cylinder(at, at + (normal * 0.014F), 0.050F, k_eye);
    m_parts.cylinder(at, at + (normal * 0.020F), 0.022F, k_void);
  }
}

void Vessel::steering_oars(float t) {
  BuildingPartMaterial const timber(m_desc, k_building_material_wood);
  const float x = x_at(t);
  for (const float side : {-1.0F, 1.0F}) {
    const QVector3D grip(x + 0.14F, rail(t) + 0.26F, m_zc + (side * (beam(t) + 0.05F)));
    const float foot_t = t_at(x - 0.34F);
    const QVector3D foot(
        x - 0.34F, k_waterline - 0.16F, m_zc + (side * (beam(foot_t) + 0.08F)));
    m_parts.cylinder(foot, grip, 0.016F, m_look.timber_light);
    const QVector3D run = grip - foot;
    m_desc.add_rotated_box(foot + (run * 0.20F),
                           QVector3D(0.20F, 0.055F, 0.010F),
                           QVector3D(0.0F, 0.0F, std::atan2(run.y(), run.x()) * k_deg),
                           m_look.timber_light * 0.92F);
    m_parts.cylinder(grip,
                     QVector3D(grip.x() + 0.06F,
                               grip.y() - 0.03F,
                               m_zc + (side * (beam(t) - 0.10F))),
                     0.012F,
                     m_look.timber);
  }
  m_parts.box(x - 0.03F,
              x + 0.03F,
              rail(t) + 0.02F,
              rail(t) + 0.05F,
              m_zc - beam(t) - 0.07F,
              m_zc + beam(t) + 0.07F,
              m_look.timber);
}

void Vessel::moor(float plank_x) {
  BuildingPartMaterial const timber(m_desc, k_building_material_wood);
  const float t = t_at(plank_x);
  const QVector3D ashore(plank_x, k_quay + 0.022F, k_half - 0.16F);
  const QVector3D aboard(plank_x, rail(t) + 0.036F, m_zc - beam(t) + 0.07F);
  const QVector3D run = aboard - ashore;
  m_desc.add_rotated_box(
      (ashore + aboard) * 0.5F,
      QVector3D(0.095F, 0.011F, run.length() * 0.5F),
      QVector3D(-std::asin(run.y() / run.length()) * k_deg, 0.0F, 0.0F),
      m_look.timber_light);
  for (const float end : {-1.0F, 1.0F}) {
    const float cleat = end * 0.80F;
    const QVector3D fairlead =
        on_rail(cleat, -1.0F, 0.02F) + QVector3D(0.0F, 0.024F, 0.0F);
    const QVector3D bollard(end * 0.80F, k_quay + 0.09F, k_half - 0.20F);
    const QVector3D middle =
        (fairlead + bollard) * 0.5F - QVector3D(0.0F, 0.035F, 0.0F);
    rope(fairlead, middle);
    rope(middle, bollard);
  }
}

void Vessel::pennant(const QVector3D& truck) {
  BuildingPartMaterial const cloth(m_desc, k_building_material_cloth);
  m_desc.add_palette_rotated_box(truck + QVector3D(0.10F, 0.035F, 0.0F),
                                 QVector3D(0.10F, 0.034F, 0.004F),
                                 QVector3D(0.0F, 0.0F, -7.0F),
                                 k_lot_team_slot);
  m_desc.add_palette_rotated_box(truck + QVector3D(0.26F, 0.0F, 0.0F),
                                 QVector3D(0.075F, 0.022F, 0.004F),
                                 QVector3D(0.0F, 0.0F, -19.0F),
                                 k_lot_team_slot);
}

// The mast with its yard braced along the keel, as a ship lies in harbour.
// Returns the masthead.
auto Vessel::mast_and_yard(float mast_x, float top, float yard_half) -> QVector3D {
  const float foot = deck_under(mast_x);
  {
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    const float waist = foot + ((top - foot) * 0.55F);
    m_parts.post(mast_x, m_zc, foot, waist, 0.040F, m_look.timber);
    m_parts.post(mast_x, m_zc, waist - 0.01F, top, 0.031F, m_look.timber);
    m_parts.box(mast_x - 0.07F,
                mast_x + 0.07F,
                foot,
                foot + 0.06F,
                m_zc - 0.07F,
                m_zc + 0.07F,
                m_look.timber_dark);
    for (const float share : {0.22F, 0.55F, 0.80F}) {
      const float y = foot + ((top - foot) * share);
      m_parts.post(mast_x, m_zc, y, y + 0.028F, 0.045F, k_rope);
    }
  }
  const QVector3D head(mast_x, top - 0.05F, m_zc);
  if (!intact()) {
    return head;
  }
  const float yard_y = top - 0.34F;
  {
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    for (const float end : {-1.0F, 1.0F}) {
      const QVector3D mid(mast_x, yard_y, m_zc + 0.045F);
      const QVector3D arm(mast_x + (end * yard_half * 0.72F), yard_y, m_zc + 0.045F);
      const QVector3D tip(mast_x + (end * yard_half), yard_y, m_zc + 0.045F);
      m_parts.cylinder(mid, arm, 0.024F, m_look.timber_light);
      m_desc.add_cone(arm, tip, 0.024F, m_look.timber_light);
      rope(head, tip + QVector3D(-end * 0.06F, 0.0F, 0.0F));
    }
  }
  return head;
}

// The sail hauled up to its yard on the brails: it hangs in swags between
// them, and the clews hang off the yardarms.
void Vessel::brailed_sail(float mast_x, float yard_y, float yard_half, int swags) {
  BuildingPartMaterial const cloth(m_desc, k_building_material_cloth);
  const float reach = yard_half * 0.90F;
  const float width = (2.0F * reach) / static_cast<float>(swags);
  const float z = m_zc + 0.045F;
  const float hang = yard_y - 0.052F;
  // The foot gathers against the yard. Each brail passes over the spar
  // and comes down on the inboard side of the gathered linen.
  for (int line = 0; line <= swags; ++line) {
    const float x = mast_x - reach + width * static_cast<float>(line);
    const QVector3D over(x, yard_y + 0.023F, z);
    rope(QVector3D(x, hang - 0.032F, z + 0.036F), over, 0.005F);
    rope(over, on_rail(t_at(x), -1.0F, 0.025F), 0.0045F);
  }
  for (int index = 0; index < swags; ++index) {
    const float x0 = mast_x - reach + (width * static_cast<float>(index));
    const bool outer = index == 0 || index == swags - 1;
    const float drop = outer ? 0.045F : 0.075F;
    const QVector3D linen = weathered(k_linen, index + 34, 0.045F);
    const float belly = outer ? 0.042F : 0.052F;
    const QVector3D a(x0 - 0.01F, hang, z);
    const QVector3D b(x0 + (width * 0.30F), hang - drop, z);
    const QVector3D c(x0 + (width * 0.70F), hang - drop, z);
    const QVector3D d(x0 + width + 0.01F, hang, z);
    m_parts.cylinder(a, b + QVector3D(0.012F, 0.0F, 0.0F), belly, linen);
    m_parts.cylinder(b, c, belly, linen * 0.96F);
    m_parts.cylinder(c - QVector3D(0.012F, 0.0F, 0.0F), d, belly, linen);
  }
  for (const float end : {-1.0F, 1.0F}) {
    const float x = mast_x + (end * reach);
    m_parts.cylinder(QVector3D(x, hang, z),
                     QVector3D(x + (end * 0.03F), hang - 0.24F, z),
                     0.030F,
                     k_linen);
  }
}

void Vessel::furled_sail(float mast_x, float yard_y, float yard_half) {
  BuildingPartMaterial const cloth(m_desc, k_building_material_cloth);
  const float reach = yard_half * 0.86F;
  const float z = m_zc + 0.045F;
  m_desc.add_palette_cylinder(QVector3D(mast_x - reach, yard_y - 0.05F, z),
                              QVector3D(mast_x + reach, yard_y - 0.05F, z),
                              0.044F,
                              k_lot_cloth_slot);
  for (int band = 0; band < 6; ++band) {
    const float x = mast_x - reach + (reach * 0.4F * (static_cast<float>(band) + 0.0F));
    m_parts.cylinder(QVector3D(x - 0.012F, yard_y - 0.05F, z),
                     QVector3D(x + 0.012F, yard_y - 0.05F, z),
                     0.049F,
                     k_rope);
  }
}

void Vessel::standing_rigging(const QVector3D& head,
                              float mast_x,
                              const Bend& stem_top) {
  rope(head, post_point(1.0F, stem_top));
  rope(head, post_point(-1.0F, {0.10F, 0.30F}));
  for (const float side : {-1.0F, 1.0F}) {
    for (const float back : {0.12F, 0.30F, 0.48F}) {
      rope(head - QVector3D(0.0F, 0.30F, 0.0F),
           on_rail(t_at(mast_x - back), side, 0.02F));
    }
  }
}

} // namespace Render::GL::Dock
