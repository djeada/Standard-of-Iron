#include "render/creature/wildlife/wildlife_anatomy.h"

#include <QQuaternion>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace Render::Wildlife {

namespace {

constexpr float k_degrees = 57.2957795F;
constexpr QVector3D k_right(1.0F, 0.0F, 0.0F);
constexpr QVector3D k_up(0.0F, 1.0F, 0.0F);
constexpr QVector3D k_forward(0.0F, 0.0F, 1.0F);

auto turn(const QVector3D& axis, float radians) -> QQuaternion {
  return QQuaternion::fromAxisAndAngle(axis, radians * k_degrees);
}

auto look(float pitch, float yaw, float roll) -> QQuaternion {
  return turn(k_up, yaw) * turn(k_right, -pitch) * turn(k_forward, roll);
}

// How a length of spine has turned since the bind pose.
auto swing_between(const QVector3D& from,
                   const QVector3D& to,
                   const QVector3D& right) -> QQuaternion {
  QVector3D const ahead = to.normalized();
  QVector3D const above = QVector3D::crossProduct(ahead, right).normalized();
  return QQuaternion::fromAxes(QVector3D::crossProduct(above, ahead), above, ahead) *
         QQuaternion::fromAxes(k_right,
                               QVector3D::crossProduct(from, k_right).normalized(),
                               from.normalized())
             .conjugated();
}

struct Segment {
  QVector3D bind_joint{};
  QVector3D joint{};
  QQuaternion turned{};

  [[nodiscard]] auto carry(const QVector3D& point) const -> QVector3D {
    return joint + turned.rotatedVector(point - bind_joint);
  }
};

auto unit_or(const QVector3D& v, const QVector3D& fallback) -> QVector3D {
  return v.lengthSquared() > 1.0e-12F ? v.normalized() : fallback;
}

// Places the ankle a given distance from the hip while keeping the toe where it is: at
// full stretch the heel lifts and the paw rolls over its toes. A toe out of even that
// reach leaves leg and paw in one straight line towards it.
auto lifted_heel(const QVector3D& hip,
                 const QVector3D& ankle,
                 const QVector3D& toe,
                 const QVector3D& right,
                 float leg) -> QVector3D {
  float const paw = (ankle - toe).length();
  QVector3D const line = toe - hip;
  float const gap = line.length();
  QVector3D const along = line / gap;
  float const beside =
      std::min(leg, ((gap * gap) + (leg * leg) - (paw * paw)) / (2.0F * gap));
  float const off = std::sqrt((leg * leg) - (beside * beside));
  QVector3D const across = QVector3D::crossProduct(along, right).normalized() * off;
  QVector3D const middle = hip + (along * beside);
  float const side =
      QVector3D::dotProduct(ankle - middle, across) < 0.0F ? -1.0F : 1.0F;
  return middle + (across * side);
}

auto pose_leg(const LegJoints& rest,
              const Foot& foot,
              const QVector3D& hip,
              const QQuaternion& roll) -> LegJoints {
  QVector3D const right = roll.rotatedVector(k_right);
  QQuaternion const held = roll * foot.turn;
  float const upper = (rest.knee - rest.shoulder).length();
  float const lower = (rest.foot - rest.knee).length();
  QVector3D const rest_line = (rest.foot - rest.shoulder).normalized();
  float const bend =
      QVector3D::dotProduct(rest.knee - rest.shoulder,
                            QVector3D::crossProduct(rest_line, k_right)) < 0.0F
          ? -1.0F
          : 1.0F;

  LegJoints leg;
  leg.shoulder = hip;
  leg.toe = rest.toe + foot.shift;
  leg.foot =
      leg.toe + (held * turn(k_right, foot.flex)).rotatedVector(rest.foot - rest.toe);

  float const reach = (upper + lower) * 0.999F;
  if ((leg.foot - hip).length() > reach) {
    QVector3D const paw = leg.toe - leg.foot;
    leg.foot = lifted_heel(hip, leg.foot, leg.toe, right, reach);
    leg.toe = leg.foot + (unit_or(leg.toe - leg.foot, -k_up) * paw.length());
  }

  QVector3D const span = leg.foot - hip;
  float const length = std::max(span.length(), std::fabs(upper - lower) + 1.0e-4F);
  QVector3D const along = unit_or(span, -k_up);
  float const beside =
      ((length * length) + (upper * upper) - (lower * lower)) / (2.0F * length);
  float const off = std::sqrt(std::max(0.0F, (upper * upper) - (beside * beside)));
  float const outwards = rest.shoulder.x() < 0.0F ? 1.0F : -1.0F;
  leg.hinge = turn(along, outwards * bend * foot.swing).rotatedVector(right);
  leg.paw_right = held.rotatedVector(k_right);
  leg.knee =
      hip + (along * beside) +
      (unit_or(QVector3D::crossProduct(along, leg.hinge), k_forward) * (off * bend));
  return leg;
}

void pose_head(const Anatomy& anatomy, const Posture& posture, RigPose& pose) {
  QQuaternion const roll = turn(k_forward, posture.roll);
  QQuaternion const neck = roll * look(posture.neck_pitch, posture.neck_yaw, 0.0F);
  QQuaternion const head =
      neck * look(posture.head_pitch, posture.head_yaw, posture.head_roll);

  pose.poll = pose.withers + neck.rotatedVector(anatomy.poll - anatomy.withers);
  Segment const skull{anatomy.poll, pose.poll, head};
  pose.muzzle = skull.carry(anatomy.muzzle);
  pose.jaw_hinge = skull.carry(anatomy.jaw_hinge);
  pose.jaw_tip =
      Segment{anatomy.jaw_hinge, pose.jaw_hinge, head * turn(k_right, posture.jaw)}
          .carry(anatomy.jaw_tip);
  pose.head_right = head.rotatedVector(k_right);

  QVector3D const erect = anatomy.ear_tip - anatomy.ear_base;
  QVector3D const turned = anatomy.ear_turned.normalized() * erect.length();
  QVector3D const ear =
      ((erect * (1.0F - posture.ears_turned)) + (turned * posture.ears_turned))
          .normalized() *
      erect.length();
  // The ear nearer a sound turns further than the other.
  auto swivelled = [&](float side) {
    float const lead = posture.ear_swivel * side > 0.0F ? 1.0F : 0.45F;
    return turn(k_up, posture.ear_swivel * lead)
        .rotatedVector(side < 0.0F ? mirrored(ear) : ear);
  };
  pose.ear_base_r = skull.carry(anatomy.ear_base);
  pose.ear_base_l = skull.carry(mirrored(anatomy.ear_base));
  pose.ear_tip_r = pose.ear_base_r + head.rotatedVector(swivelled(1.0F));
  pose.ear_tip_l = pose.ear_base_l + head.rotatedVector(swivelled(-1.0F));
}

} // namespace

auto pose_animal(const Anatomy& anatomy, const Posture& posture) noexcept -> RigPose {
  RigPose pose;
  QQuaternion const roll = turn(k_forward, posture.roll);
  pose.body_right = roll.rotatedVector(k_right);
  pose.spine_arch = posture.spine_arch;
  pose.body_rear = anatomy.hips + posture.hips;
  pose.body_front = anatomy.chest + posture.chest;
  pose.root = (posture.hips + posture.chest) * 0.5F;

  QVector3D const bind_spine = anatomy.chest - anatomy.hips;
  QVector3D const middle = spine_middle(pose);
  Segment const pelvis{
      anatomy.hips,
      pose.body_rear,
      swing_between(bind_spine, middle - pose.body_rear, pose.body_right)};
  Segment const ribs{
      anatomy.chest,
      pose.body_front,
      swing_between(bind_spine, pose.body_front - middle, pose.body_right)};

  pose.withers = ribs.carry(anatomy.withers);
  pose_head(anatomy, posture, pose);

  for (std::size_t i = 0; i < k_leg_count; ++i) {
    Segment const& trunk = i < 2U ? ribs : pelvis;
    QVector3D const hip = trunk.carry(anatomy.legs[i].shoulder) +
                          QVector3D(0.0F, 0.0F, posture.feet[i].reach);
    pose.legs[i] = pose_leg(anatomy.legs[i], posture.feet[i], hip, roll);
  }

  QQuaternion const tail =
      pelvis.turned * look(-posture.tail_lift, posture.tail_sway, 0.0F);
  QQuaternion const tip = tail * look(-posture.tail_curl, posture.tail_sway, 0.0F);
  pose.tail_base = pelvis.carry(anatomy.tail_base);
  pose.tail_mid =
      pose.tail_base + tail.rotatedVector(anatomy.tail_mid - anatomy.tail_base);
  pose.tail_tip =
      pose.tail_mid + tip.rotatedVector(anatomy.tail_tip - anatomy.tail_mid);
  return pose;
}

void roll_over(Posture& posture,
               const Anatomy& anatomy,
               float roll,
               const QVector3D& shift) noexcept {
  QVector3D const spine = (anatomy.hips + anatomy.chest) * 0.5F;
  QQuaternion const turned = turn(k_forward, roll);
  auto moved = [&](const QVector3D& point) {
    return spine + turned.rotatedVector(point - spine) + shift - point;
  };
  posture.roll += roll;
  posture.hips += moved(anatomy.hips);
  posture.chest += moved(anatomy.chest);
  for (std::size_t i = 0; i < k_leg_count; ++i) {
    QVector3D step = moved(anatomy.legs[i].toe);
    step.setY(std::max(step.y(), 0.0F));
    posture.feet[i].shift += step;
  }
}

} // namespace Render::Wildlife
