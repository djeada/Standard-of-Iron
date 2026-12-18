#pragma once

#include <QQuaternion>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <numbers>

#include "render/creature/humanoid/humanoid_types.h"

namespace Render::Humanoid::humanoid_manifest_detail {

// Secondary motion for ordinary locomotion loops. Apply the head orientation
// in its own bone frame so the neck, helmet and head sockets stay connected.
inline auto gait_detail(GL::HumanoidPose& pose,
                        GL::HumanoidMotionState state,
                        float phase,
                        bool skeletal) -> QQuaternion {
  float const t = phase * 2.0F * std::numbers::pi_v<float>;
  if (state == GL::HumanoidMotionState::Idle) {
    if (skeletal) {
      // An abrupt glance with a long hold, followed by a short settling
      // motion. No breathing motion in the empty rib cage.
      float const scan = std::tanh(3.2F * std::sin(t - 0.62F));
      float const tilt = std::sin(t + 0.51F);
      pose.head_pos += QVector3D(0.010F * scan, -0.009F, 0.011F * tilt);
      return QQuaternion::fromEulerAngles(
          -3.0F + 2.6F * tilt, 10.5F * scan, -5.3F * tilt);
    }
    float const look = std::sin(t - 0.55F);
    return QQuaternion::fromEulerAngles(
        -3.0F + std::sin(t), 4.2F * look * look * look, 1.2F * std::cos(t));
  }
  if (state != GL::HumanoidMotionState::Walk && state != GL::HumanoidMotionState::Run) {
    return {};
  }

  bool const run = state == GL::HumanoidMotionState::Run;
  float const roll = std::sin(t - 0.44F);
  float const contact = std::cos(2.0F * t - 0.92F);
  if (!skeletal) {
    // Keep the eyes on the path through the weight transfer.
    return QQuaternion::fromEulerAngles(
        -2.0F + (run ? 1.65F : 0.85F) * contact, 1.75F * roll, -1.32F * roll);
  }

  // Lead with the skull. The shoulders take the impact a fraction of a
  // stride later. Move the entire arm so the grip keeps its orientation.
  float const sway = std::sin(t);
  float const jolt = std::cos(2.0F * t - 1.52F);
  float const amplitude = run ? 1.0F : 0.74F;
  auto const pull =
      amplitude * QVector3D(0.011F * roll, -0.012F + 0.008F * jolt, 0.021F);
  auto const twist = amplitude * QVector3D(0.0F, 0.014F * sway, 0.020F * roll);
  pose.shoulder_l += pull + twist;
  pose.elbow_l += pull + twist;
  pose.hand_l += pull + twist;
  pose.shoulder_r += pull - twist;
  pose.elbow_r += pull - twist;
  pose.hand_r += pull - twist;
  pose.neck_base += pull;
  pose.head_pos += pull + QVector3D(-0.006F * sway, 0.006F * contact, 0.014F);
  return QQuaternion::fromEulerAngles(
      -5.0F + 3.8F * contact, -3.6F * roll, -3.2F + 2.1F * sway);
}

} // namespace Render::Humanoid::humanoid_manifest_detail
