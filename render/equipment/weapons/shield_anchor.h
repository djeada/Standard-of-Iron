#pragma once

#include <QMatrix4x4>
#include <QVector4D>

#include <memory>

#include "animation/guard_manifest.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/runtime/skeleton_evaluator.h"

namespace Render::GL {

[[nodiscard]] auto shield_dome_mesh() -> Mesh*;

// The origin is the centre of the palm. The two feet lie at (+/-x, 0, depth)
// on the inner surface of the shield.
[[nodiscard]] auto
create_shield_grip(float x, float depth, float slope = 0.0F) -> std::unique_ptr<Mesh>;

[[nodiscard]] inline auto
attachment_frame_transform(const AttachmentFrame& frame) -> QMatrix4x4 {
  QMatrix4x4 transform;
  transform.setColumn(0, QVector4D(frame.right, 0.0F));
  transform.setColumn(1, QVector4D(frame.up, 0.0F));
  transform.setColumn(2, QVector4D(frame.forward, 0.0F));
  transform.setColumn(3, QVector4D(frame.origin, 1.0F));
  return transform;
}

[[nodiscard]] inline auto
resolve_left_shield_frame(const BodyFrames& frames) -> AttachmentFrame {
  if (frames.shield_l.radius > 0.0F) {
    return frames.shield_l;
  }
  if (frames.grip_l.radius > 0.0F) {
    return frames.grip_l;
  }
  // Legacy equipment callers supply only a bare hand. Give them a side
  // carry. The animated grip already includes the turn towards the threat.
  auto grip = Render::Humanoid::socket_attachment_frame(
      frames.hand_l, Render::Humanoid::HumanoidSocket::GripL);
  auto const right = grip.right;
  grip.right = grip.forward;
  grip.forward = -right;
  return grip;
}

// GripL faces back along the hand. The handle fixes the board's tilt in
// the palm, so raising a shield only moves the arm and turns the wrist.
[[nodiscard]] inline auto
shield_pose_at_grip(const QVector3D& handle,
                    Animation::ShieldFormationPose pose_type =
                        Animation::ShieldFormationPose::None) -> QMatrix4x4 {
  QMatrix4x4 pose;
  pose.rotate(180.0F, 0.0F, 1.0F, 0.0F);
  pose.rotate(Animation::guard_shield_pitch_degrees(pose_type), 1.0F, 0.0F, 0.0F);
  pose.translate(-handle);
  return pose;
}

[[nodiscard]] inline auto bind_left_shield_pose_calibration() -> QMatrix4x4 {
  auto const& bind_frames = Render::Humanoid::humanoid_bind_body_frames();
  QMatrix4x4 const bind_shield = attachment_frame_transform(bind_frames.shield_l);
  QMatrix4x4 const bind_legacy = attachment_frame_transform(bind_frames.grip_l);
  bool invertible = false;
  QMatrix4x4 const bind_shield_inverse = bind_shield.inverted(&invertible);
  if (!invertible) {
    return QMatrix4x4{};
  }
  return bind_shield_inverse * bind_legacy;
}

} // namespace Render::GL
