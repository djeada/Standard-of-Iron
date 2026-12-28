#pragma once

#include <QQuaternion>
#include <QVector3D>

#include <array>

#include "render/creature/wildlife/wildlife_rig.h"

namespace Render::Wildlife {

// Where an animal's joints are when it stands still, in metres, facing +z. Everything
// about its build lives here; the pose solver and the skins read nothing else.
struct Anatomy {
  QVector3D hips{};
  QVector3D chest{};
  std::array<LegJoints, k_leg_count> legs{};
  QVector3D withers{};
  QVector3D poll{};
  QVector3D muzzle{};
  QVector3D jaw_hinge{};
  QVector3D jaw_tip{};
  QVector3D ear_base{};
  QVector3D ear_tip{};
  // The ears' other set: flat back for a wolf, pricked forward for a sheep.
  QVector3D ear_turned{0.3F, 0.3F, -0.9F};
  QVector3D tail_base{};
  QVector3D tail_mid{};
  QVector3D tail_tip{};
};

// Mirrored legs from one side: the order is front left, front right, back left, back
// right, and left is -x.
[[nodiscard]] constexpr auto mirrored(const QVector3D& point) noexcept -> QVector3D {
  return {-point.x(), point.y(), point.z()};
}

[[nodiscard]] constexpr auto
mirrored_legs(const LegJoints& front,
              const LegJoints& back) noexcept -> std::array<LegJoints, k_leg_count> {
  auto left = [](const LegJoints& leg) {
    return LegJoints{mirrored(leg.shoulder),
                     mirrored(leg.knee),
                     mirrored(leg.foot),
                     mirrored(leg.toe)};
  };
  return {left(front), front, left(back), back};
}

struct Foot {
  // From where the foot rests to where it is now.
  QVector3D shift{};
  // How far the shoulder or hip slides after the foot.
  float reach{0.0F};
  // Paw folded back, in radians.
  float flex{0.0F};
  // The knee or elbow turned out to the side, in radians.
  float swing{0.0F};
  // Any other way to hold the paw than flat on the ground, as hands do.
  QQuaternion turn{};
};

// How an animal is holding itself, as offsets from its anatomy. Angles are in radians;
// a positive pitch looks up, a positive yaw looks to its +x side.
struct Posture {
  QVector3D hips{};
  QVector3D chest{};
  float spine_arch{0.0F};
  float roll{0.0F};

  float neck_pitch{0.0F};
  float neck_yaw{0.0F};
  float head_pitch{0.0F};
  float head_yaw{0.0F};
  float head_roll{0.0F};
  float jaw{0.0F};
  float ears_turned{0.0F};
  float ear_swivel{0.0F};

  float tail_lift{0.0F};
  float tail_curl{0.0F};
  float tail_sway{0.0F};

  std::array<Foot, k_leg_count> feet{};
};

[[nodiscard]] auto pose_animal(const Anatomy& anatomy,
                               const Posture& posture) noexcept -> RigPose;

// Turns the whole standing animal about its spine and moves it by `shift`. Feet stop at
// the ground, so the legs fold under a body that sinks past them.
void roll_over(Posture& posture,
               const Anatomy& anatomy,
               float roll,
               const QVector3D& shift) noexcept;

} // namespace Render::Wildlife
