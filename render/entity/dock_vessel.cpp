#include "render/entity/dock_vessel.h"

#include <QVector2D>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <numbers>

#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"

namespace Render::GL::Dock {

namespace Vessels = Game::Visuals::Vessels;

namespace {

// The outline of a blade that follows `line` in one smooth sweep. `reach` says how far
// it stands off the line to either side, from 0 at the root to 1 at the tip.
template <typename Reach>
auto ribbon(const BuildingOutline& line, const Reach& reach) -> BuildingOutline {
  constexpr int k_cuts = 3;
  const auto knot = [&](std::ptrdiff_t i) {
    return line[static_cast<std::size_t>(
        std::clamp<std::ptrdiff_t>(i, 0, std::ssize(line) - 1))];
  };
  BuildingOutline sweep;
  for (std::ptrdiff_t i = 0; i + 1 < std::ssize(line); ++i) {
    for (int cut = 0; cut < k_cuts; ++cut) {
      const float t = static_cast<float>(cut) / k_cuts;
      const QVector2D before = knot(i) - knot(i - 1);
      const QVector2D here = knot(i + 1) - knot(i);
      const QVector2D after = knot(i + 2) - knot(i + 1);
      const QVector2D leaving = (before + here) * 0.5F;
      const QVector2D arriving = (here + after) * 0.5F;
      sweep.push_back(knot(i) + (leaving * t) +
                      (((here * 3.0F) - (leaving * 2.0F) - arriving) * t * t) +
                      ((leaving + arriving - (here * 2.0F)) * t * t * t));
    }
  }
  sweep.push_back(line.back());
  const std::size_t last = sweep.size() - 1U;
  BuildingOutline outline(sweep.size() * 2U);
  for (std::size_t i = 0; i <= last; ++i) {
    const QVector2D way =
        (sweep[std::min(i + 1U, last)] - sweep[i == 0U ? 0U : i - 1U]).normalized();
    const QVector2D off = QVector2D(-way.y(), way.x()) *
                          reach(static_cast<float>(i) / static_cast<float>(last));
    outline[i] = sweep[i] + off;
    outline[outline.size() - 1U - i] = sweep[i] - off;
  }
  return outline;
}

} // namespace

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
  const QVector3D sheer_colour = ((m_look.hull + m_look.dress.timber) * 0.5F) * 1.12F;
  for (int index = 0; index < m_lines.sections; ++index) {
    const float t0 = station(index);
    const float t1 = station(index + 1);
    const float tm = (t0 + t1) * 0.5F;
    const float x0 = x_at(t0);
    const float x1 = x_at(t1);
    const float keel = -0.30F + (0.22F * tm * tm);
    const float narrow = std::min(beam(t0), beam(t1));
    const QVector3D pitch = weathered(m_look.hull * 0.80F, index + 40, 0.02F);
    const QVector3D sheer = weathered(sheer_colour, index + 60, 0.02F);
    m_parts.box(x0,
                x1,
                keel,
                std::min(deck(t0), deck(t1)) - 0.03F,
                -(0.60F * narrow) + 0.012F,
                (0.60F * narrow) - 0.012F,
                pitch * 0.9F);
    if (narrow > 0.05F) {
      const float climb = deck(t1) - deck(t0);
      m_desc.add_rotated_box(
          QVector3D((x0 + x1) * 0.5F, ((deck(t0) + deck(t1)) * 0.5F) - 0.016F, 0.0F),
          QVector3D(((x1 - x0) * 0.5F) + 0.004F, 0.016F, narrow - 0.028F),
          QVector3D(0.0F, 0.0F, std::atan2(climb, x1 - x0) * k_deg),
          weathered(m_look.dress.timber_light, index + 80, 0.04F));
    }
    for (const float side : {-1.0F, 1.0F}) {
      plank(t0, t1, side, bilge, wet, 0.040F, 0.0F, Paint{pitch * 0.9F});
      plank(t0, t1, side, wet, boot, 0.040F, 0.0F, Paint{pitch});
      plank(t0, t1, side, boot, turn, 0.040F, 0.0F, Paint{pitch * 1.07F});
      plank(t0, t1, side, turn, wale, 0.050F, 0.010F, Paint{{}, k_lot_accent_slot});
      plank(t0, t1, side, wale, mid, 0.040F, 0.0F, Paint{sheer});
      plank(t0, t1, side, mid, top, 0.040F, 0.0F, Paint{sheer * 1.07F});
      plank(t0, t1, side, top, cap, 0.062F, 0.0F, Paint{m_look.dress.timber_light});
    }
  }
}

// A piece cut from one board that stands in the plane of the keel, `z` off its middle.
void Vessel::cut(const BuildingOutline& outline,
                 float half_width,
                 const Paint& paint,
                 float z) {
  const ExtrusionRun run{2, z - half_width, z + half_width};
  if (paint.slot >= 0) {
    m_desc.add_palette_extrusion(outline, run, static_cast<std::uint8_t>(paint.slot));
  } else {
    m_desc.add_extrusion(outline, run, paint.colour);
  }
}

// A curved timber in the vessel's centre plane, thinning towards its tip.
void Vessel::timber_curve(float fore,
                          std::initializer_list<Bend> bends,
                          float half_thick,
                          float half_width,
                          const QVector3D& colour) {
  BuildingOutline line;
  for (const Bend& bend : bends) {
    line.push_back(post_point(fore, bend).toVector2D());
  }
  cut(ribbon(line, [&](float share) { return half_thick * (1.0F - (0.45F * share)); }),
      half_width,
      Paint{colour});
}

// The plumes over a stern: each is a blade that bends up on its way inboard.
void Vessel::plumes(const QVector3D& root) {
  struct Plume {
    float rise_deg;
    float length;
  };
  constexpr std::array plumes{Plume{-14.0F, 0.31F},
                              Plume{12.0F, 0.33F},
                              Plume{40.0F, 0.32F},
                              Plume{68.0F, 0.28F}};
  constexpr float k_bend_deg = 46.0F;
  constexpr int k_pieces = 5;
  int index = 0;
  for (const Plume& plume : plumes) {
    BuildingOutline line{root.toVector2D()};
    for (int piece = 0; piece < k_pieces; ++piece) {
      const float share = (static_cast<float>(piece) + 0.5F) / k_pieces;
      const float way = (plume.rise_deg + (k_bend_deg * share)) / k_deg;
      line.push_back(line.back() + (QVector2D(std::cos(way), std::sin(way)) *
                                    (plume.length / k_pieces)));
    }
    cut(ribbon(line,
               [](float share) {
                 return 0.006F + (0.024F * std::sin(std::pow(share, 0.8F) *
                                                    std::numbers::pi_v<float>));
               }),
        0.030F - (0.004F * static_cast<float>(index)),
        (index % 2) == 1 ? Paint{{}, k_lot_accent_slot}
                         : Paint{m_look.dress.timber_light});
    ++index;
  }
}

// The scroll that ends a Roman stem, rolled inboard from the timber's tip.
void Vessel::volute(const QVector3D& tip) {
  constexpr float k_outer = 0.078F;
  constexpr float k_inner = 0.018F;
  constexpr float k_from_deg = 40.0F;
  constexpr float k_turn_deg = 430.0F;
  constexpr int k_pieces = 13;
  const auto spoke = [](float degrees) {
    return QVector2D(std::cos(degrees / k_deg), std::sin(degrees / k_deg));
  };
  const QVector2D centre = tip.toVector2D() - (spoke(k_from_deg) * k_outer);
  BuildingOutline line;
  for (int i = 0; i <= k_pieces; ++i) {
    const float share = static_cast<float>(i) / k_pieces;
    line.push_back(centre + (spoke(k_from_deg + (k_turn_deg * share)) *
                             (k_outer + ((k_inner - k_outer) * share))));
  }
  cut(ribbon(line, [](float share) { return 0.019F - (0.011F * share); }),
      0.022F,
      Paint{m_look.dress.timber_light});
}

void Vessel::goose_head(const QVector3D& neck) {
  const auto placed = [&](std::initializer_list<QVector2D> points) {
    // It looks down at the helmsman.
    constexpr float k_nod = -30.0F / k_deg;
    BuildingOutline outline;
    for (const QVector2D& at : points) {
      outline.emplace_back(
          neck.x() + (at.x() * std::cos(k_nod)) - (at.y() * std::sin(k_nod)),
          neck.y() + (at.x() * std::sin(k_nod)) + (at.y() * std::cos(k_nod)));
    }
    return outline;
  };
  cut(placed({{0.10F, -0.018F},
              {0.19F, -0.014F},
              {0.205F, -0.004F},
              {0.19F, 0.004F},
              {0.10F, 0.024F}}),
      0.018F,
      Paint{k_beak});
  cut(placed({{-0.05F, -0.022F},
              {0.01F, -0.036F},
              {0.06F, -0.038F},
              {0.10F, -0.026F},
              {0.115F, -0.002F},
              {0.10F, 0.028F},
              {0.07F, 0.046F},
              {0.03F, 0.050F},
              {-0.01F, 0.040F},
              {-0.05F, 0.022F}}),
      0.030F,
      Paint{m_look.dress.timber_light});
  const QVector3D eye = neck + QVector3D(0.068F, -0.022F, 0.0F);
  m_parts.cylinder(eye - QVector3D(0.0F, 0.0F, 0.033F),
                   eye + QVector3D(0.0F, 0.0F, 0.033F),
                   0.009F,
                   k_void);
}

// The horse that gave the Punic trader its name, from its breast to its muzzle.
void Vessel::horse_head(const QVector3D& neck, float size) {
  const auto placed = [&](std::initializer_list<QVector2D> points) {
    BuildingOutline outline;
    for (const QVector2D& at : points) {
      outline.push_back(neck.toVector2D() + (at * size));
    }
    return outline;
  };
  const Paint hide{m_look.dress.timber_light};
  cut(placed({{-0.030F, -0.170F},
              {0.008F, -0.105F},
              {0.038F, -0.045F},
              {0.068F, -0.012F},
              {0.100F, -0.016F},
              {0.135F, -0.050F},
              {0.165F, -0.085F},
              {0.190F, -0.090F},
              {0.212F, -0.070F},
              {0.208F, -0.040F},
              {0.175F, 0.005F},
              {0.140F, 0.050F},
              {0.112F, 0.085F},
              {0.075F, 0.112F},
              {0.030F, 0.108F},
              {-0.020F, 0.075F},
              {-0.058F, 0.010F},
              {-0.075F, -0.070F},
              {-0.075F, -0.155F}}),
      0.036F,
      hide);
  const BuildingOutline crest = placed({{0.092F, 0.122F},
                                        {0.032F, 0.126F},
                                        {-0.026F, 0.090F},
                                        {-0.066F, 0.020F},
                                        {-0.086F, -0.066F},
                                        {-0.084F, -0.150F}});
  cut(ribbon(crest,
             [](float share) {
               return 0.010F + (0.016F * std::sin(share * std::numbers::pi_v<float>));
             }),
      0.020F,
      Paint{{}, k_lot_accent_slot});
  for (const float side : {-1.0F, 1.0F}) {
    cut(placed(
            {{0.060F, 0.095F}, {0.104F, 0.090F}, {0.100F, 0.130F}, {0.086F, 0.168F}}),
        0.009F,
        hide,
        side * 0.026F);
  }
  const QVector3D eye = neck + (QVector3D(0.112F, 0.044F, 0.0F) * size);
  m_parts.cylinder(eye - QVector3D(0.0F, 0.0F, 0.039F),
                   eye + QVector3D(0.0F, 0.0F, 0.039F),
                   0.012F,
                   k_void);
}

void Vessel::stem_and_stern(bool galley) {
  BuildingPartMaterial const timber(m_desc, k_building_material_wood);
  const QVector3D post = m_look.hull * 0.9F;
  const float foot = -(m_lines.freeboard + m_lines.stern_sheer + 0.06F);
  const float fore_foot = -(m_lines.freeboard + m_lines.bow_sheer + 0.06F);
  if (galley || m_look.dress.punic()) {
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
    plumes(post_point(-1.0F, {-0.10F, 0.64F + lift}));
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
  if (m_look.dress.punic()) {
    timber_curve(1.0F,
                 {{-0.18F, fore_foot},
                  {0.02F, fore_foot * 0.42F},
                  {0.10F, 0.06F},
                  {0.13F, 0.30F},
                  {0.20F, 0.48F}},
                 0.036F,
                 0.042F,
                 post);
    horse_head(post_point(1.0F, {0.20F, 0.48F}), 1.2F);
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
    volute(post_point(1.0F, {-0.02F, 0.40F}));
  }
}

void Vessel::oculus(float t) {
  for (const float side : {-1.0F, 1.0F}) {
    const float run = (x_at(t + 0.03F) - x_at(t - 0.03F));
    const float turn = side * (beam(t + 0.03F) - beam(t - 0.03F));
    const float norm = std::hypot(run, turn);
    const QVector3D normal(side * -turn / norm, 0.0F, side * run / norm);
    const QVector3D at =
        QVector3D(x_at(t), rail(t) - 0.13F, (side * beam(t))) + (normal * 0.018F);
    m_parts.cylinder(at, at + (normal * 0.014F), 0.050F, k_eye);
    m_parts.cylinder(at, at + (normal * 0.020F), 0.022F, k_void);
  }
}

void Vessel::steering_oars(float t) {
  BuildingPartMaterial const timber(m_desc, k_building_material_wood);
  const float x = x_at(t);
  for (const float side : {-1.0F, 1.0F}) {
    const QVector3D grip(x + 0.14F, rail(t) + 0.26F, (side * (beam(t) + 0.05F)));
    const float foot_t = t_at(x - 0.34F);
    const QVector3D foot(x - 0.34F, -0.16F, (side * (beam(foot_t) + 0.08F)));
    m_parts.cylinder(foot, grip, 0.016F, m_look.dress.timber_light);
    const QVector3D run = grip - foot;
    m_desc.add_rotated_box(foot + (run * 0.20F),
                           QVector3D(0.20F, 0.055F, 0.010F),
                           QVector3D(0.0F, 0.0F, std::atan2(run.y(), run.x()) * k_deg),
                           m_look.dress.timber_light * 0.92F);
    m_parts.cylinder(
        grip,
        QVector3D(grip.x() + 0.06F, grip.y() - 0.03F, (side * (beam(t) - 0.10F))),
        0.012F,
        m_look.dress.timber);
  }
  m_parts.box(x - 0.03F,
              x + 0.03F,
              rail(t) + 0.02F,
              rail(t) + 0.05F,
              -beam(t) - 0.07F,
              beam(t) + 0.07F,
              m_look.dress.timber);
}

// What ties a ship to the bollards of its dock, and the plank between them.
void Vessel::moor_ship(float plank_x) {
  const float quay = -(m_lines.half_beam + m_lines.quay_gap);
  BuildingPartMaterial const timber(m_desc, k_building_material_wood);
  const float t = t_at(plank_x);
  const QVector3D ashore(plank_x, Vessels::k_quay + 0.022F, quay - 0.16F);
  const QVector3D aboard(plank_x, rail(t) + 0.036F, -beam(t) + 0.07F);
  const QVector3D run = aboard - ashore;
  m_desc.add_rotated_box(
      (ashore + aboard) * 0.5F,
      QVector3D(0.095F, 0.011F, run.length() * 0.5F),
      QVector3D(-std::asin(run.y() / run.length()) * k_deg, 0.0F, 0.0F),
      m_look.dress.timber_light);
  for (const float end : {-1.0F, 1.0F}) {
    const QVector3D fairlead =
        on_rail(end * 0.80F, -1.0F, 0.02F) + QVector3D(0.0F, 0.024F, 0.0F);
    const QVector3D bollard((end * k_bollard) - Vessels::k_ship_berth,
                            Vessels::k_quay + 0.09F,
                            quay - 0.20F);
    const QVector3D middle =
        (fairlead + bollard) * 0.5F - QVector3D(0.0F, 0.035F, 0.0F);
    rope(fairlead, middle);
    rope(middle, bollard);
  }
}

// A boat has only a line from either end to the edge of the quay.
void Vessel::moor_boat() {
  const float quay = -(m_lines.half_beam + m_lines.quay_gap);
  for (const float end : {-1.0F, 1.0F}) {
    const QVector3D cleat =
        on_rail(end * 0.72F, -1.0F, 0.01F) + QVector3D(0.0F, 0.020F, 0.0F);
    const QVector3D ring(cleat.x() + (end * 0.10F), Vessels::k_quay - 0.05F, quay);
    const QVector3D middle = (cleat + ring) * 0.5F - QVector3D(0.0F, 0.030F, 0.0F);
    rope(cleat, middle);
    rope(middle, ring);
  }
}

void Vessel::pennant(const QVector3D& truck) {
  BuildingPartMaterial const cloth(m_desc, k_building_material_cloth);
  const QVector2D head = truck.toVector2D();
  cut(ribbon({head + QVector2D(0.0F, 0.035F),
              head + QVector2D(0.09F, 0.050F),
              head + QVector2D(0.18F, 0.018F),
              head + QVector2D(0.27F, 0.022F),
              head + QVector2D(0.36F, -0.016F)},
             [](float share) { return 0.036F - (0.030F * share); }),
      0.004F,
      Paint{{}, k_lot_team_slot},
      truck.z());
}

// The mast with its yard braced along the keel, as a ship lies in harbour.
// Returns the masthead.
auto Vessel::mast_and_yard(float mast_x, float top, float yard_half) -> QVector3D {
  const float foot = deck_under(mast_x);
  {
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    const float waist = foot + ((top - foot) * 0.55F);
    m_parts.post(mast_x, 0.0F, foot, waist, 0.040F, m_look.dress.timber);
    m_parts.post(mast_x, 0.0F, waist - 0.01F, top, 0.031F, m_look.dress.timber);
    m_parts.box(mast_x - 0.07F,
                mast_x + 0.07F,
                foot,
                foot + 0.06F,
                -0.07F,
                0.07F,
                m_look.dress.timber_dark);
    for (const float share : {0.22F, 0.55F, 0.80F}) {
      const float y = foot + ((top - foot) * share);
      m_parts.post(mast_x, 0.0F, y, y + 0.028F, 0.045F, k_rope);
    }
  }
  const QVector3D head(mast_x, top - 0.05F, 0.0F);
  const float yard_y = top - 0.34F;
  {
    BuildingPartMaterial const timber(m_desc, k_building_material_wood);
    for (const float end : {-1.0F, 1.0F}) {
      const QVector3D mid(mast_x, yard_y, 0.045F);
      const QVector3D arm(mast_x + (end * yard_half * 0.72F), yard_y, 0.045F);
      const QVector3D tip(mast_x + (end * yard_half), yard_y, 0.045F);
      m_parts.cylinder(mid, arm, 0.024F, m_look.dress.timber_light);
      m_desc.add_cone(arm, tip, 0.024F, m_look.dress.timber_light);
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
  const float z = 0.045F;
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
  const float z = 0.045F;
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
