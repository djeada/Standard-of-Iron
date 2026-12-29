#include "render/creature/humanoid/runtime/skeleton_evaluator.h"

#include <QQuaternion>
#include <QVector2D>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <span>

#include "animation/bpat/bpat_reader.h"
#include "animation/rig/humanoid_proportions.h"
#include "animation/rig/side.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/runtime/pose_primitives.h"
#include "render/creature/humanoid/schema/blend_profile.h"
#include "render/creature/skeleton.h"

namespace Render::Humanoid {

namespace {

namespace Creature = Render::Creature;

auto chest_origin(const Render::GL::HumanoidPose& pose) noexcept -> QVector3D {
  return pose.pelvis_pos + (pose.neck_base - pose.pelvis_pos) * (1.0F / 3.0F);
}

struct HumanoidProviderContext {
  const Render::GL::HumanoidPose* pose{};
  QVector3D pelvis;
  QVector3D neck_base;
  QVector3D head;
  QVector3D spine_tail;
  QVector3D hip_l;
  QVector3D hip_r;
  QVector3D pelvis_right;
  // The right of a leg below the knee.
  QVector3D stride_right;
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

auto foot_up_axis(float pitch, float yaw) noexcept -> QVector3D {
  return PosePrimitives::turned({0.0F, std::cos(pitch), -std::sin(pitch)}, yaw);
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
    r.right_hint = p->shield_right_l;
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
    r.right_hint = ctx->stride_right;
    break;
  case HumanoidBone::FootL:
    r.kind = Creature::BoneBasisKind::FromHeadTail;
    r.head = p->foot_l;
    r.tail = p->foot_l + foot_up_axis(p->foot_pitch_l, p->stride_yaw) * 0.10F;
    r.right_hint = ctx->stride_right;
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
    r.right_hint = ctx->stride_right;
    break;
  case HumanoidBone::FootR:
    r.kind = Creature::BoneBasisKind::FromHeadTail;
    r.head = p->foot_r;
    r.tail = p->foot_r + foot_up_axis(p->foot_pitch_r, p->stride_yaw) * 0.10F;
    r.right_hint = ctx->stride_right;
    break;
  case HumanoidBone::Count:
    break;
  }
  return r;
}

// Project the entire elliptical sole onto the floor normal. With the normal
// expressed in shoe space, the lowest rim point follows from the two radii.
auto sole_clearance(QVector3D ankle,
                    QQuaternion turn,
                    QVector4D floor) noexcept -> float {
  using HP = Render::GL::HumanProportions;
  auto const normal = floor.toVector3D();
  auto const local = turn.conjugated().rotatedVector(normal);
  float const center = QVector3D::dotProduct(normal, ankle) + floor.w() -
                       HP::FOOT_Y_OFFSET_DEFAULT * local.y() +
                       HP::SOLE_CENTER_Z * local.z();
  return center -
         std::hypot(HP::SOLE_HALF_WIDTH * local.x(), HP::SOLE_HALF_LENGTH * local.z());
}

void fit_legs(std::span<const Creature::Bpat::LocalBonePose> action,
              std::span<Creature::Bpat::LocalBonePose> stride,
              float ground_delta,
              QVector4D floor) noexcept {
  if (action.size() < k_bone_count || stride.size() < k_bone_count) {
    return;
  }
  using Bone = HumanoidBone;
  constexpr auto root = static_cast<std::size_t>(Bone::Root);
  constexpr auto pelvis = static_cast<std::size_t>(Bone::Pelvis);
  auto const body = action[root].matrix() * action[pelvis].matrix();
  bool const fitting_floor = floor.y() > 0.0F;
  auto const walk =
      fitting_floor ? body : stride[root].matrix() * stride[pelvis].matrix();
  auto const body_turn = action[root].rotation * action[pelvis].rotation;
  auto const walk_turn =
      fitting_floor ? body_turn : stride[root].rotation * stride[pelvis].rotation;

  auto fit = [&](Bone thigh, Bone shin, Bone ankle, float side) {
    auto const h = static_cast<std::size_t>(thigh);
    auto const k = static_cast<std::size_t>(shin);
    auto const f = static_cast<std::size_t>(ankle);
    auto const hip = body.map(action[h].translation);
    auto const upper = walk_turn * stride[h].rotation;
    auto const lower = upper * stride[k].rotation;
    auto const thigh_axis = upper.rotatedVector(stride[k].translation);
    auto const shin_axis = lower.rotatedVector(stride[f].translation);
    auto foot = walk.map(stride[h].translation) + thigh_axis + shin_axis;
    float const a = stride[k].translation.length();
    float const b = stride[f].translation.length();
    if (a < 1.0e-5F || b < 1.0e-5F) {
      return;
    }
    if (fitting_floor) {
      auto const turn = lower * stride[f].rotation;
      float const gap = sole_clearance(foot, turn, floor);
      float const target = foot.y() - gap;
      // Preserve the stride and use only the bend already available to
      // reach downhill. Never pull a swinging foot down to meet the floor.
      if (gap >= -1.0e-4F) {
        constexpr float planted = 0.004F;
        QVector4D const level(0.0F, 1.0F, 0.0F, floor.w());
        if (gap <= 1.0e-4F || sole_clearance(foot, turn, level) > planted) {
          return;
        }
        auto const step = foot - hip;
        float const reach = a + b - 1.0e-4F;
        float const drop = std::sqrt(
            std::max(0.0F, reach * reach - step.x() * step.x() - step.z() * step.z()));
        float const lowered = std::max(target, hip.y() - drop);
        if (lowered >= foot.y() - 1.0e-4F) {
          return;
        }
        foot.setY(lowered);
      } else {
        // A steep uphill stride can put the toe above its hip. Shorten it
        // along the same line until the leg can bend without inverting.
        float const highest = hip.y() - (std::abs(a - b) + 1.0e-3F);
        if (target > highest) {
          auto const step = foot - hip;
          float const rise = -(floor.x() * step.x() + floor.z() * step.z());
          if (rise > 0.0F) {
            foot = hip + step * std::max(0.0F, 1.0F - (target - highest) / rise);
          }
        }
        foot.setY(std::min(target, highest));
      }
    } else {
      foot.setY(foot.y() + ground_delta);
      // A lunge moves the pelvis. Shorten an unreachable step along the
      // ground instead of stretching the shin or lifting a toe.
      float const reach = 0.995F * (a + b);
      auto const offset = foot - hip;
      if (offset.lengthSquared() > reach * reach) {
        float const height = std::clamp(offset.y(), -reach, reach);
        float const radius = std::sqrt(std::max(0.0F, reach * reach - height * height));
        foot = hip + QVector3D(offset.x(), 0.0F, offset.z()).normalized() * radius;
        foot.setY(hip.y() + height);
      }
    }
    // A knee bends the way its toes point.
    auto const right =
        (lower * stride[f].rotation).rotatedVector(QVector3D(1.0F, 0.0F, 0.0F));
    auto const toes = QVector3D(-right.z(), 0.0F, right.x()).normalized();
    auto const knee =
        PosePrimitives::solve_knee_ik(hip,
                                      foot,
                                      {.upper_leg_len = a,
                                       .lower_leg_len = b,
                                       .bend_preference = toes + right * side * 0.12F});

    // Carry the gait's ankle pitch and leg roll over to the solved chain.
    auto const thigh_turn = QQuaternion::rotationTo(thigh_axis, knee - hip) * upper;
    auto const shin_turn = QQuaternion::rotationTo(shin_axis, foot - knee) * lower;
    stride[h].translation = action[h].translation;
    stride[h].rotation = body_turn.conjugated() * thigh_turn;
    stride[k].rotation = thigh_turn.conjugated() * shin_turn;
    stride[f].rotation = shin_turn.conjugated() * lower * stride[f].rotation;
  };
  fit(Bone::HipL, Bone::KneeL, Bone::FootL, -1.0F);
  fit(Bone::HipR, Bone::KneeR, Bone::FootR, 1.0F);
}

} // namespace

void fit_stride_to_pelvis(std::span<const Creature::Bpat::LocalBonePose> action,
                          std::span<Creature::Bpat::LocalBonePose> stride,
                          float ground_delta) noexcept {
  fit_legs(action, stride, ground_delta, {});
}

void fit_feet_to_floor(std::span<Creature::Bpat::LocalBonePose> pose,
                       QVector4D floor) noexcept {
  fit_legs(pose, pose, 0.0F, floor);
}

namespace {

// A joint from the hips up, and how much of a turn of the trunk it takes.
struct TrunkJoint {
  HumanoidBone bone;
  float share;
};

// Turns the trunk about an axis of the figure, joint by joint, whatever way each of
// them is bent already.
void rotate_trunk(std::span<Creature::Bpat::LocalBonePose> pose,
                  std::span<const TrunkJoint> joints,
                  const QVector3D& axis,
                  float degrees) noexcept {
  auto const turn_of = [&](HumanoidBone bone) -> QQuaternion& {
    return pose[static_cast<std::size_t>(bone)].rotation;
  };
  auto below = turn_of(HumanoidBone::Root) * turn_of(HumanoidBone::Pelvis);
  for (auto const& joint : joints) {
    auto& turn = turn_of(joint.bone);
    turn = QQuaternion::fromAxisAndAngle(below.conjugated().rotatedVector(axis),
                                         degrees * joint.share) *
           turn;
    below = below * turn;
  }
}

} // namespace

void bend_trunk(std::span<Creature::Bpat::LocalBonePose> pose,
                QVector2D degrees) noexcept {
  float const bend = degrees.length();
  if (pose.size() < k_bone_count || bend <= 0.0F) {
    return;
  }
  constexpr std::array k_joints{TrunkJoint{HumanoidBone::Spine, 0.45F},
                                TrunkJoint{HumanoidBone::Chest, 0.25F},
                                TrunkJoint{HumanoidBone::Neck, 0.10F},
                                TrunkJoint{HumanoidBone::Head, 0.20F}};
  rotate_trunk(pose, k_joints, {degrees.y(), 0.0F, -degrees.x()}, bend);
}

void turn_trunk(std::span<Creature::Bpat::LocalBonePose> pose, float degrees) noexcept {
  if (pose.size() < k_bone_count || degrees == 0.0F) {
    return;
  }
  // The shoulders take all of it, so a blade passes where its trace says.
  constexpr std::array k_joints{TrunkJoint{HumanoidBone::Spine, 0.5F},
                                TrunkJoint{HumanoidBone::Chest, 0.5F}};
  rotate_trunk(pose, k_joints, {0.0F, 1.0F, 0.0F}, degrees);
}

void constrain_shoulders(Render::GL::HumanoidPose& pose) noexcept {
  auto const bind_offset = [](HumanoidBone shoulder) {
    auto const bind = humanoid_bind_palette();
    return bind[static_cast<std::size_t>(HumanoidBone::Chest)].inverted().map(
        bind[static_cast<std::size_t>(shoulder)].column(3).toVector3D());
  };
  static const auto left = bind_offset(HumanoidBone::ShoulderL);
  static const auto right = bind_offset(HumanoidBone::ShoulderR);
  auto const chest = Creature::make_bone_basis(
      chest_origin(pose), pose.neck_base, pose.shoulder_r - pose.shoulder_l);
  auto const anchor_l = chest.map(left);
  auto const anchor_r = chest.map(right);
  auto const delta_l = pose.shoulder_l - anchor_l;
  auto const delta_r = pose.shoulder_r - anchor_r;
  // Keep the shrug and reach inside the shoulder cap. Scaling both offsets
  // together preserves the authored turn used to orient the chest.
  constexpr float k_travel = 0.4F * Render::GL::HumanProportions::UPPER_ARM_R;
  float const travel = std::max(delta_l.length(), delta_r.length());
  if (travel > k_travel) {
    pose.shoulder_l = anchor_l + delta_l * (k_travel / travel);
    pose.shoulder_r = anchor_r + delta_r * (k_travel / travel);
  }
}

void evaluate_skeleton(const Render::GL::HumanoidPose& pose,
                       const QVector3D& right_axis,
                       BonePalette& out_palette) noexcept {
  HumanoidProviderContext ctx;
  ctx.pose = &pose;
  ctx.pelvis = pose.pelvis_pos;
  ctx.neck_base = pose.neck_base;
  ctx.head = pose.head_pos;
  ctx.spine_tail = chest_origin(pose);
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
  ctx.stride_right = PosePrimitives::turned(base_right, pose.stride_yaw);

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
