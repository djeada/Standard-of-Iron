#include "render/creature/humanoid/runtime/skeleton_evaluator.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>

#include "animation/rig/humanoid_proportions.h"
#include "animation/rig/side.h"
#include "render/creature/humanoid/runtime/pose_primitives.h"
#include "render/creature/skeleton.h"

namespace Render::Humanoid {

namespace {

namespace Creature = Render::Creature;

struct HumanoidProviderContext {
  const Render::GL::HumanoidPose* pose{};
  QVector3D pelvis;
  QVector3D neck_base;
  QVector3D head;
  QVector3D spine_tail;
  QVector3D hip_l;
  QVector3D hip_r;
  QVector3D pelvis_right;
  QVector3D chest_right;
  QVector3D body_up;
};

auto resolved_hand_axis(const Render::GL::HumanoidPose& pose,
                        Render::GL::Side side,
                        const QVector3D& body_up) noexcept -> QVector3D {
  Render::GL::AttachmentFrame const& hand_frame = (side == Render::GL::Side::Left)
                                                      ? pose.body_frames.hand_l
                                                      : pose.body_frames.hand_r;
  QVector3D axis{};
  if (hand_frame.radius > 0.0F && hand_frame.up.lengthSquared() >= 1e-6F) {
    axis = hand_frame.up;
  } else {
    axis = body_up;
  }
  if (axis.lengthSquared() < 1e-6F) {
    axis = QVector3D(0.0F, 1.0F, 0.0F);
  } else {
    axis.normalize();
  }
  return axis;
}

auto shield_outward_hint(const Render::GL::HumanoidPose& pose,
                         const QVector3D& pelvis,
                         const QVector3D& neck_base) noexcept -> QVector3D {
  if (!pose.shield_faces_outward) {
    return {};
  }
  QVector3D const spine = neck_base - pelvis;
  float const along = std::clamp(QVector3D::dotProduct(pose.hand_l - pelvis, spine) /
                                     std::max(spine.lengthSquared(), 1.0e-6F),
                                 0.0F,
                                 1.0F);
  QVector3D outward = pose.hand_l - (pelvis + spine * along);
  outward.setY(0.0F);
  if (outward.lengthSquared() < 1.0e-6F) {
    return {};
  }
  outward.normalize();

  constexpr float k_flank_heading = std::numbers::pi_v<float>;
  constexpr float k_free_turn = std::numbers::pi_v<float> / 3.0F;
  float turn = std::atan2(outward.z(), outward.x()) - k_flank_heading;
  if (turn > std::numbers::pi_v<float>) {
    turn -= 2.0F * std::numbers::pi_v<float>;
  } else if (turn < -std::numbers::pi_v<float>) {
    turn += 2.0F * std::numbers::pi_v<float>;
  }
  if (std::abs(turn) <= k_free_turn) {
    return {};
  }

  float const excess = std::abs(turn) - k_free_turn;
  constexpr float k_ease_angle = std::numbers::pi_v<float> / 9.0F;
  float const t = std::clamp(excess / k_ease_angle, 0.0F, 1.0F);
  float const eased = excess * t * (2.0F - t);
  float const heading = k_flank_heading + std::copysign(eased, turn);
  return {-std::cos(heading), 0.0F, -std::sin(heading)};
}

auto foot_up_axis(float pitch) noexcept -> QVector3D {

  return {0.0F, std::cos(pitch), -std::sin(pitch)};
}

auto humanoid_provider(void* user,
                       Creature::BoneIndex bone) noexcept -> Creature::BoneResolution {
  auto const* ctx = static_cast<const HumanoidProviderContext*>(user);
  auto const* p = ctx->pose;
  auto const b = static_cast<HumanoidBone>(bone);

  Creature::BoneResolution r;
  switch (b) {
  case HumanoidBone::Root:
    r.kind = Creature::BoneBasisKind::FromRootUp;
    r.head = ctx->pelvis;
    break;
  case HumanoidBone::Pelvis: {
    QVector3D pelvis_up = QVector3D(0.0F, 1.0F, 0.0F) -
                          ctx->pelvis_right * (ctx->pelvis_right.y() * 0.65F);
    if (pelvis_up.lengthSquared() < 1.0e-6F) {
      pelvis_up = QVector3D(0.0F, 1.0F, 0.0F);
    } else {
      pelvis_up.normalize();
    }
    r.kind = Creature::BoneBasisKind::FromHeadTail;
    r.head = ctx->pelvis;
    r.tail = ctx->pelvis + pelvis_up * 0.10F;
    r.right_hint = ctx->pelvis_right;
    break;
  }
  case HumanoidBone::Spine:
    r.kind = Creature::BoneBasisKind::FromHeadTail;
    r.head = ctx->pelvis;
    r.tail = ctx->spine_tail;
    r.right_hint = ctx->pelvis_right + ctx->chest_right;
    break;
  case HumanoidBone::Chest:
    r.kind = Creature::BoneBasisKind::FromHeadTail;
    r.head = ctx->spine_tail;
    r.tail = ctx->neck_base;
    r.right_hint = ctx->chest_right;
    break;
  case HumanoidBone::Neck:
    r.kind = Creature::BoneBasisKind::FromHeadTail;
    r.head = ctx->neck_base;
    r.tail = ctx->head;
    break;
  case HumanoidBone::Head:
    r.kind = Creature::BoneBasisKind::FromParent;
    r.head = ctx->head;
    break;
  case HumanoidBone::ShoulderL:
    r.kind = Creature::BoneBasisKind::FromParent;
    r.head = p->shoulder_l;
    break;
  case HumanoidBone::UpperArmL:
    r.kind = Creature::BoneBasisKind::FromHeadTail;
    r.head = p->shoulder_l;
    r.tail = p->elbow_l;
    break;
  case HumanoidBone::ForearmL:
    r.kind = Creature::BoneBasisKind::FromHeadTail;
    r.head = p->elbow_l;
    r.tail = p->hand_l;
    r.inherit_parent_roll = true;
    break;
  case HumanoidBone::HandL:
    r.kind = Creature::BoneBasisKind::FromHeadTail;
    r.head = p->hand_l;
    r.tail = p->hand_l +
             resolved_hand_axis(*p, Render::GL::Side::Left, ctx->body_up) * 0.10F;
    r.right_hint = p->shield_right_l.lengthSquared() > 1.0e-6F
                       ? p->shield_right_l
                       : shield_outward_hint(*p, ctx->pelvis, ctx->neck_base);
    break;
  case HumanoidBone::ShoulderR:
    r.kind = Creature::BoneBasisKind::FromParent;
    r.head = p->shoulder_r;
    break;
  case HumanoidBone::UpperArmR:
    r.kind = Creature::BoneBasisKind::FromHeadTail;
    r.head = p->shoulder_r;
    r.tail = p->elbow_r;
    break;
  case HumanoidBone::ForearmR:
    r.kind = Creature::BoneBasisKind::FromHeadTail;
    r.head = p->elbow_r;
    r.tail = p->hand_r;
    r.inherit_parent_roll = true;
    break;
  case HumanoidBone::HandR:
    r.kind = Creature::BoneBasisKind::FromHeadTail;
    r.head = p->hand_r;
    r.tail = p->hand_r +
             resolved_hand_axis(*p, Render::GL::Side::Right, ctx->body_up) * 0.10F;
    r.right_hint = p->weapon_grip.right;
    break;
  case HumanoidBone::HipL:
    r.kind = Creature::BoneBasisKind::FromHeadTail;
    r.head = ctx->hip_l;
    r.tail = p->knee_l;
    r.right_hint = ctx->pelvis_right;
    break;
  case HumanoidBone::KneeL:
    r.kind = Creature::BoneBasisKind::FromHeadTail;
    r.head = p->knee_l;
    r.tail = p->foot_l;
    break;
  case HumanoidBone::FootL:
    r.kind = Creature::BoneBasisKind::FromHeadTail;
    r.head = p->foot_l;
    r.tail = p->foot_l + foot_up_axis(p->foot_pitch_l) * 0.10F;
    break;
  case HumanoidBone::HipR:
    r.kind = Creature::BoneBasisKind::FromHeadTail;
    r.head = ctx->hip_r;
    r.tail = p->knee_r;
    r.right_hint = ctx->pelvis_right;
    break;
  case HumanoidBone::KneeR:
    r.kind = Creature::BoneBasisKind::FromHeadTail;
    r.head = p->knee_r;
    r.tail = p->foot_r;
    break;
  case HumanoidBone::FootR:
    r.kind = Creature::BoneBasisKind::FromHeadTail;
    r.head = p->foot_r;
    r.tail = p->foot_r + foot_up_axis(p->foot_pitch_r) * 0.10F;
    break;
  case HumanoidBone::Count:
    break;
  }
  return r;
}

} // namespace

void evaluate_skeleton(const Render::GL::HumanoidPose& pose,
                       const QVector3D& right_axis,
                       BonePalette& out_palette) noexcept {
  HumanoidProviderContext ctx;
  ctx.pose = &pose;
  ctx.pelvis = pose.pelvis_pos;
  ctx.neck_base = pose.neck_base;
  ctx.head = pose.head_pos;
  ctx.spine_tail = ctx.pelvis + (ctx.neck_base - ctx.pelvis) * (1.0F / 3.0F);
  ctx.body_up = ctx.neck_base - ctx.pelvis;
  if (ctx.body_up.lengthSquared() < 1.0e-8F) {
    ctx.body_up = QVector3D(0.0F, 1.0F, 0.0F);
  } else {
    ctx.body_up.normalize();
  }

  ctx.hip_l = PosePrimitives::hip_position(ctx.pelvis, Render::GL::Side::Left) +
              pose.hip_l_delta;
  ctx.hip_r = PosePrimitives::hip_position(ctx.pelvis, Render::GL::Side::Right) +
              pose.hip_r_delta;

  QVector3D base_right = right_axis;
  if (base_right.lengthSquared() < 1.0e-6F) {
    base_right = QVector3D(1.0F, 0.0F, 0.0F);
  } else {
    base_right.normalize();
  }

  QVector3D const hip_span =
      base_right * (2.0F * Render::GL::HumanProportions::HIP_LATERAL_OFFSET) +
      (pose.hip_r_delta - pose.hip_l_delta);
  ctx.pelvis_right =
      hip_span.lengthSquared() > 1.0e-6F ? hip_span.normalized() : base_right;

  QVector3D const shoulder_span = pose.shoulder_r - pose.shoulder_l;
  ctx.chest_right =
      shoulder_span.lengthSquared() > 1.0e-6F ? shoulder_span.normalized() : base_right;

  Creature::evaluate_skeleton(
      humanoid_topology(),
      &humanoid_provider,
      &ctx,
      right_axis,
      std::span<QMatrix4x4>(out_palette.data(), out_palette.size()));
}

auto socket_transform(const BonePalette& palette,
                      HumanoidSocket socket) noexcept -> QMatrix4x4 {
  return Creature::socket_transform(
      humanoid_topology(),
      std::span<const QMatrix4x4>(palette.data(), palette.size()),
      static_cast<Creature::SocketIndex>(socket));
}

auto socket_transform(const Render::GL::AttachmentFrame& bone_frame,
                      HumanoidSocket socket) noexcept -> QMatrix4x4 {
  Render::GL::AttachmentFrame const socket_frame =
      Creature::socket_attachment_frame(bone_frame, socket_def(socket));
  QMatrix4x4 m;
  m.setColumn(0, QVector4D(socket_frame.right, 0.0F));
  m.setColumn(1, QVector4D(socket_frame.up, 0.0F));
  m.setColumn(2, QVector4D(socket_frame.forward, 0.0F));
  m.setColumn(3, QVector4D(socket_frame.origin, 1.0F));
  return m;
}

auto socket_position(const BonePalette& palette,
                     HumanoidSocket socket) noexcept -> QVector3D {
  return socket_transform(palette, socket).column(3).toVector3D();
}

auto socket_attachment_frame(const BonePalette& palette, HumanoidSocket socket) noexcept
    -> Render::GL::AttachmentFrame {
  return Creature::socket_attachment_frame(
      humanoid_topology(),
      std::span<const QMatrix4x4>(palette.data(), palette.size()),
      static_cast<Creature::SocketIndex>(socket));
}

auto socket_attachment_frame(const Render::GL::AttachmentFrame& bone_frame,
                             HumanoidSocket socket) noexcept
    -> Render::GL::AttachmentFrame {
  return Creature::socket_attachment_frame(bone_frame, socket_def(socket));
}

} // namespace Render::Humanoid
