#include <algorithm>
#include <cmath>
#include <cstdint>

#include "render/creature/humanoid/runtime/pose_controller_internal.h"
#include "render/creature/humanoid/runtime/skeleton_evaluator.h"

namespace Render::GL {

namespace pose_controller_detail {

auto to_qvec(const Animation::PoseVec3& value) -> QVector3D {
  return {value.x, value.y, value.z};
}

auto baked_spear_direction() -> QVector3D {
  return resolve_spear_direction(AnimationInputs{});
}

void aim_held_weapon(HumanoidPose& pose,
                     const QVector3D& wanted_direction,
                     const QVector3D& baked_direction) {
  pose.weapon_grip = Render::Humanoid::grip_for_weapon_direction(
      wanted_direction, baked_direction, true);
}

auto to_pose_vec(const QVector3D& value) -> Animation::PoseVec3 {
  return {value.x(), value.y(), value.z()};
}

[[nodiscard]] auto
is_running_locomotion(const HumanoidAnimationContext& anim_ctx) noexcept -> bool {
  return Render::Creature::is_running_animation(anim_ctx.inputs.movement_state) ||
         anim_ctx.gait.state == HumanoidMotionState::Run ||
         anim_ctx.gait.run_blend > 0.5F;
}

void apply_hip_yaw_twist(HumanoidPose& pose, float hip_twist) {
  if (std::abs(hip_twist) <= 1.0e-5F) {
    return;
  }
  using HP = HumanProportions;
  float const clamped = std::clamp(hip_twist, -0.65F, 0.65F);
  float const cos_a = std::cos(clamped) - 1.0F;
  float const sin_a = std::sin(clamped);
  float const half_span = HP::HIP_LATERAL_OFFSET;
  pose.hip_r_delta += QVector3D(half_span * cos_a, 0.0F, half_span * sin_a);
  pose.hip_l_delta += QVector3D(-half_span * cos_a, 0.0F, -half_span * sin_a);
}

void apply_weapon_attack_body_deltas(
    HumanoidPose& pose, const Animation::HumanoidWeaponAttackPoseSample& sample) {
  pose.shoulder_l.setX(pose.shoulder_l.x() + sample.shoulder_l_x_delta);
  pose.shoulder_r.setX(pose.shoulder_r.x() + sample.shoulder_r_x_delta);
  pose.shoulder_l.setY(pose.shoulder_l.y() + sample.shoulder_l_y_delta);
  pose.shoulder_r.setY(pose.shoulder_r.y() + sample.shoulder_r_y_delta);
  pose.shoulder_l.setZ(pose.shoulder_l.z() + sample.shoulder_l_z_delta);
  pose.shoulder_r.setZ(pose.shoulder_r.z() + sample.shoulder_r_z_delta);
  pose.neck_base.setY(pose.neck_base.y() + sample.neck_y_delta);
  pose.neck_base.setZ(pose.neck_base.z() + sample.neck_z_delta);
  pose.head_pos.setY(pose.head_pos.y() + sample.head_y_delta);
  pose.head_pos.setZ(pose.head_pos.z() + sample.head_z_delta);
  pose.pelvis_pos.setX(pose.pelvis_pos.x() + sample.pelvis_x_delta);
  pose.pelvis_pos.setY(pose.pelvis_pos.y() + sample.pelvis_y_delta);
  pose.pelvis_pos.setZ(pose.pelvis_pos.z() + sample.pelvis_z_delta);
  apply_hip_yaw_twist(pose, sample.hip_twist);
  pose.foot_l.setX(pose.foot_l.x() + sample.foot_l_x_delta);
  pose.foot_l.setY(pose.foot_l.y() + sample.foot_l_y_delta);
  pose.foot_l.setZ(pose.foot_l.z() + sample.foot_l_z_delta);
  pose.knee_l.setZ(pose.knee_l.z() + sample.knee_l_z_delta);
  pose.foot_r.setX(pose.foot_r.x() + sample.foot_r_x_delta);
  pose.foot_r.setY(pose.foot_r.y() + sample.foot_r_y_delta);
  pose.foot_r.setZ(pose.foot_r.z() + sample.foot_r_z_delta);
  pose.knee_r.setZ(pose.knee_r.z() + sample.knee_r_z_delta);
  pose.foot_pitch_l += sample.foot_pitch_l_delta;
  pose.foot_pitch_r += sample.foot_pitch_r_delta;
}

void apply_bow_draw_body_deltas(HumanoidPose& pose,
                                const Animation::HumanoidBowDrawPoseSample& sample) {
  pose.shoulder_l.setY(pose.shoulder_l.y() + sample.shoulder_l_y_delta);
  pose.shoulder_r.setY(pose.shoulder_r.y() + sample.shoulder_r_y_delta);
  pose.shoulder_l.setZ(pose.shoulder_l.z() + sample.shoulder_l_z_delta);
  pose.shoulder_r.setZ(pose.shoulder_r.z() + sample.shoulder_r_z_delta);
  pose.neck_base.setY(pose.neck_base.y() + sample.neck_y_delta);
  pose.neck_base.setZ(pose.neck_base.z() + sample.neck_z_delta);
  pose.head_pos.setZ(pose.head_pos.z() + sample.head_z_delta);
  pose.pelvis_pos.setZ(pose.pelvis_pos.z() + sample.pelvis_z_delta);
}

void apply_construction_body_deltas(
    HumanoidPose& pose, const Animation::HumanoidConstructionPoseSample& sample) {
  pose.shoulder_l.setX(pose.shoulder_l.x() + sample.shoulder_l_x_delta);
  pose.shoulder_r.setX(pose.shoulder_r.x() + sample.shoulder_r_x_delta);
  pose.shoulder_l.setY(pose.shoulder_l.y() + sample.shoulder_l_y_delta);
  pose.shoulder_r.setY(pose.shoulder_r.y() + sample.shoulder_r_y_delta);
  pose.shoulder_l.setZ(pose.shoulder_l.z() + sample.shoulder_l_z_delta);
  pose.shoulder_r.setZ(pose.shoulder_r.z() + sample.shoulder_r_z_delta);
  pose.neck_base.setZ(pose.neck_base.z() + sample.neck_z_delta);
  pose.head_pos.setY(pose.head_pos.y() + sample.head_y_delta);
  pose.head_pos.setZ(pose.head_pos.z() + sample.head_z_delta);
  pose.pelvis_pos.setX(pose.pelvis_pos.x() + sample.pelvis_x_delta);
  pose.pelvis_pos.setY(pose.pelvis_pos.y() + sample.pelvis_y_delta);
  pose.pelvis_pos.setZ(pose.pelvis_pos.z() + sample.pelvis_z_delta);
  pose.foot_l.setZ(pose.foot_l.z() + sample.foot_l_z_delta);
  pose.foot_r.setZ(pose.foot_r.z() + sample.foot_r_z_delta);
  pose.knee_l.setZ(pose.knee_l.z() + sample.knee_l_z_delta);
  pose.knee_r.setZ(pose.knee_r.z() + sample.knee_r_z_delta);
}

void apply_held_pose_body_deltas(HumanoidPose& pose,
                                 const Animation::HumanoidHeldPoseSample& sample) {
  pose.shoulder_l.setX(pose.shoulder_l.x() + sample.shoulder_l_x_delta);
  pose.shoulder_r.setX(pose.shoulder_r.x() + sample.shoulder_r_x_delta);
  pose.shoulder_l.setY(pose.shoulder_l.y() + sample.shoulder_l_y_delta);
  pose.shoulder_r.setY(pose.shoulder_r.y() + sample.shoulder_r_y_delta);
  pose.shoulder_l.setZ(pose.shoulder_l.z() + sample.shoulder_l_z_delta);
  pose.shoulder_r.setZ(pose.shoulder_r.z() + sample.shoulder_r_z_delta);
  pose.neck_base.setZ(pose.neck_base.z() + sample.neck_z_delta);
  pose.head_pos.setY(pose.head_pos.y() + sample.head_y_delta);
  pose.head_pos.setZ(pose.head_pos.z() + sample.head_z_delta);
}

void apply_ambient_pose_sample(HumanoidPose& pose,
                               const Animation::HumanoidAmbientPoseSample& sample) {
  pose.pelvis_pos.setX(pose.pelvis_pos.x() + sample.pelvis_x_delta);
  pose.pelvis_pos.setY(pose.pelvis_pos.y() + sample.pelvis_y_delta);
  pose.pelvis_pos.setZ(pose.pelvis_pos.z() + sample.pelvis_z_delta);
  pose.shoulder_l.setX(pose.shoulder_l.x() + sample.shoulder_l_x_delta);
  pose.shoulder_l.setY(pose.shoulder_l.y() + sample.shoulder_l_y_delta);
  pose.shoulder_l.setZ(pose.shoulder_l.z() + sample.shoulder_l_z_delta);
  pose.shoulder_r.setX(pose.shoulder_r.x() + sample.shoulder_r_x_delta);
  pose.shoulder_r.setY(pose.shoulder_r.y() + sample.shoulder_r_y_delta);
  pose.shoulder_r.setZ(pose.shoulder_r.z() + sample.shoulder_r_z_delta);
  pose.neck_base.setX(pose.neck_base.x() + sample.neck_x_delta);
  pose.neck_base.setY(pose.neck_base.y() + sample.neck_y_delta);
  pose.neck_base.setZ(pose.neck_base.z() + sample.neck_z_delta);
  pose.head_pos.setX(pose.head_pos.x() + sample.head_x_delta);
  pose.head_pos.setY(pose.head_pos.y() + sample.head_y_delta);
  pose.head_pos.setZ(pose.head_pos.z() + sample.head_z_delta);
  pose.knee_l.setY(pose.knee_l.y() + sample.knee_l_y_delta);
  pose.knee_l.setZ(pose.knee_l.z() + sample.knee_l_z_delta);
  pose.knee_r.setY(pose.knee_r.y() + sample.knee_r_y_delta);
  pose.knee_r.setZ(pose.knee_r.z() + sample.knee_r_z_delta);
  pose.foot_l.setX(pose.foot_l.x() + sample.foot_l_x_delta);
  pose.foot_l.setY(pose.foot_l.y() + sample.foot_l_y_delta);
  pose.foot_l.setZ(pose.foot_l.z() + sample.foot_l_z_delta);
  pose.foot_r.setX(pose.foot_r.x() + sample.foot_r_x_delta);
  pose.foot_r.setY(pose.foot_r.y() + sample.foot_r_y_delta);
  pose.foot_r.setZ(pose.foot_r.z() + sample.foot_r_z_delta);
  pose.hand_l.setX(pose.hand_l.x() + sample.hand_l_x_delta);
  pose.hand_l.setY(pose.hand_l.y() + sample.hand_l_y_delta);
  pose.hand_l.setZ(pose.hand_l.z() + sample.hand_l_z_delta);
  pose.hand_r.setX(pose.hand_r.x() + sample.hand_r_x_delta);
  pose.hand_r.setY(pose.hand_r.y() + sample.hand_r_y_delta);
  pose.hand_r.setZ(pose.hand_r.z() + sample.hand_r_z_delta);
  pose.elbow_l.setX(pose.elbow_l.x() + sample.elbow_l_x_delta);
  pose.elbow_l.setY(pose.elbow_l.y() + sample.elbow_l_y_delta);
  pose.elbow_l.setZ(pose.elbow_l.z() + sample.elbow_l_z_delta);
  pose.elbow_r.setX(pose.elbow_r.x() + sample.elbow_r_x_delta);
  pose.elbow_r.setY(pose.elbow_r.y() + sample.elbow_r_y_delta);
  pose.elbow_r.setZ(pose.elbow_r.z() + sample.elbow_r_z_delta);
}

void apply_posture_delta_sample(HumanoidPose& pose,
                                const Animation::HumanoidPostureDeltaSample& sample) {
  bool const upper_limb_moved = std::abs(sample.shoulder_l_x_delta) > 1.0e-6F ||
                                std::abs(sample.shoulder_l_y_delta) > 1.0e-6F ||
                                std::abs(sample.shoulder_l_z_delta) > 1.0e-6F ||
                                std::abs(sample.shoulder_r_x_delta) > 1.0e-6F ||
                                std::abs(sample.shoulder_r_y_delta) > 1.0e-6F ||
                                std::abs(sample.shoulder_r_z_delta) > 1.0e-6F ||
                                std::abs(sample.hand_l_y_delta) > 1.0e-6F ||
                                std::abs(sample.hand_l_z_delta) > 1.0e-6F ||
                                std::abs(sample.hand_r_y_delta) > 1.0e-6F ||
                                std::abs(sample.hand_r_z_delta) > 1.0e-6F;

  QVector3D const pole_l = pose.elbow_l - (pose.shoulder_l + pose.hand_l) * 0.5F;
  QVector3D const pole_r = pose.elbow_r - (pose.shoulder_r + pose.hand_r) * 0.5F;
  bool const has_elbow_l = pose.shoulder_l.lengthSquared() > 1.0e-5F &&
                           pose.elbow_l.lengthSquared() > 1.0e-5F &&
                           pose.hand_l.lengthSquared() > 1.0e-5F;
  bool const has_elbow_r = pose.shoulder_r.lengthSquared() > 1.0e-5F &&
                           pose.elbow_r.lengthSquared() > 1.0e-5F &&
                           pose.hand_r.lengthSquared() > 1.0e-5F;

  pose.pelvis_pos.setX(pose.pelvis_pos.x() + sample.pelvis_x_delta);
  pose.pelvis_pos.setY(pose.pelvis_pos.y() + sample.pelvis_y_delta);
  pose.pelvis_pos.setZ(pose.pelvis_pos.z() + sample.pelvis_z_delta);
  pose.shoulder_l.setX(pose.shoulder_l.x() + sample.shoulder_l_x_delta);
  pose.shoulder_l.setY(pose.shoulder_l.y() + sample.shoulder_l_y_delta);
  pose.shoulder_l.setZ(pose.shoulder_l.z() + sample.shoulder_l_z_delta);
  pose.shoulder_r.setX(pose.shoulder_r.x() + sample.shoulder_r_x_delta);
  pose.shoulder_r.setY(pose.shoulder_r.y() + sample.shoulder_r_y_delta);
  pose.shoulder_r.setZ(pose.shoulder_r.z() + sample.shoulder_r_z_delta);
  pose.neck_base.setX(pose.neck_base.x() + sample.neck_x_delta);
  pose.neck_base.setY(pose.neck_base.y() + sample.neck_y_delta);
  pose.neck_base.setZ(pose.neck_base.z() + sample.neck_z_delta);
  pose.head_pos.setX(pose.head_pos.x() + sample.head_x_delta);
  pose.head_pos.setY(pose.head_pos.y() + sample.head_y_delta);
  pose.head_pos.setZ(pose.head_pos.z() + sample.head_z_delta);
  pose.hand_l.setY(pose.hand_l.y() + sample.hand_l_y_delta);
  pose.hand_l.setZ(pose.hand_l.z() + sample.hand_l_z_delta);
  pose.hand_r.setY(pose.hand_r.y() + sample.hand_r_y_delta);
  pose.hand_r.setZ(pose.hand_r.z() + sample.hand_r_z_delta);
  pose.knee_l.setY(pose.knee_l.y() + sample.knee_l_y_delta);
  pose.knee_l.setZ(pose.knee_l.z() + sample.knee_l_z_delta);
  pose.knee_r.setZ(pose.knee_r.z() + sample.knee_r_z_delta);
  pose.foot_l.setZ(pose.foot_l.z() + sample.foot_l_z_delta);
  pose.foot_r.setZ(pose.foot_r.z() + sample.foot_r_z_delta);
  pose.body_frames.torso.origin += to_qvec(sample.torso_frame_origin_delta);
  pose.body_frames.head.origin += to_qvec(sample.head_frame_origin_delta);

  if (upper_limb_moved) {
    using HP = HumanProportions;
    float const max_reach =
        Render::Humanoid::PosePrimitives::humanoid_arm_reach_limit();
    if (has_elbow_l) {
      pose.hand_l = Render::Humanoid::PosePrimitives::clamp_to_reach(
          pose.shoulder_l, pose.hand_l, max_reach);
      pose.elbow_l = Render::Humanoid::PosePrimitives::solve_arm_ik(
          pose.shoulder_l,
          pose.hand_l,
          {.upper_arm_len = HP::UPPER_ARM_LEN,
           .fore_arm_len = HP::FORE_ARM_LEN,
           .bend_preference = pole_l.lengthSquared() > 1.0e-6F
                                  ? pole_l
                                  : QVector3D(-0.3F, -0.8F, -0.2F)});
    }
    if (has_elbow_r) {
      pose.hand_r = Render::Humanoid::PosePrimitives::clamp_to_reach(
          pose.shoulder_r, pose.hand_r, max_reach);
      pose.elbow_r = Render::Humanoid::PosePrimitives::solve_arm_ik(
          pose.shoulder_r,
          pose.hand_r,
          {.upper_arm_len = HP::UPPER_ARM_LEN,
           .fore_arm_len = HP::FORE_ARM_LEN,
           .bend_preference = pole_r.lengthSquared() > 1.0e-6F
                                  ? pole_r
                                  : QVector3D(0.3F, -0.8F, -0.2F)});
    }
  }
}

auto weapon_attack_pose_inputs(Animation::HumanoidWeaponAttackKind kind,
                               const HumanoidAnimationContext& anim_ctx,
                               float attack_phase,
                               std::uint8_t variant,
                               float reach_scale,
                               float hold_depth)
    -> Animation::HumanoidWeaponAttackPoseInputs {
  using HP = HumanProportions;
  return {
      .kind = kind,
      .attack_phase = attack_phase,
      .variant = variant,
      .reach_scale = reach_scale,
      .hold_depth = hold_depth,
      .attack_emphasis = anim_ctx.attack_emphasis,
      .finisher_attack = anim_ctx.finisher_attack,
      .shoulder_y = HP::SHOULDER_Y,
      .waist_y = HP::WAIST_Y,
  };
}

void apply_weapon_attack_sample(
    HumanoidPoseController& controller,
    HumanoidPose& pose,
    const Animation::HumanoidWeaponAttackPoseSample& sample) {
  apply_weapon_attack_body_deltas(pose, sample);
  if (sample.spear_grip.active()) {
    controller.place_spear_grip(to_qvec(sample.right_hand),
                                to_qvec(sample.spear_grip.direction),
                                sample.spear_grip.spacing);
    return;
  }
  auto clamp_to_attack_reach = [](const QVector3D& shoulder, const QVector3D& target) {
    return Render::Humanoid::PosePrimitives::clamp_to_reach(
        shoulder,
        target,
        Render::Humanoid::PosePrimitives::humanoid_arm_reach_limit(
            1.0F, Render::Humanoid::PosePrimitives::k_committed_arm_reach_fraction));
  };
  controller.place_hand_at(
      Side::Right, clamp_to_attack_reach(pose.shoulder_r, to_qvec(sample.right_hand)));
  controller.place_hand_at(
      Side::Left, clamp_to_attack_reach(pose.shoulder_l, to_qvec(sample.left_hand)));

  if (sample.has_blade_direction) {
    aim_held_weapon(pose, to_qvec(sample.blade_direction), baked_sword_direction());
  }
}

void apply_held_pose_sample(HumanoidPoseController& controller,
                            HumanoidPose& pose,
                            const Animation::HumanoidHeldPoseSample& sample) {
  apply_held_pose_body_deltas(pose, sample);
  if (sample.spear_grip.active()) {
    controller.place_spear_grip(to_qvec(sample.right_hand),
                                to_qvec(sample.spear_grip.direction),
                                sample.spear_grip.spacing);
  } else {
    controller.place_hand_at(Side::Right, to_qvec(sample.right_hand));
    controller.place_hand_at(Side::Left, to_qvec(sample.left_hand));
  }
  if (sample.has_blade_direction) {
    aim_held_weapon(pose, to_qvec(sample.blade_direction), baked_sword_direction());
  }
  if (sample.has_offhand_axis) {
    pose.grip_axis_l = to_qvec(sample.offhand_axis).normalized();
  }
}

} // namespace pose_controller_detail

using namespace pose_controller_detail;

auto baked_sword_direction() -> QVector3D {

  auto const& grip = Render::Humanoid::humanoid_bind_body_frames().grip_r;
  QVector3D direction = (grip.right * k_sword_blade_axis_in_grip.x()) +
                        (grip.up * k_sword_blade_axis_in_grip.y()) +
                        (grip.forward * k_sword_blade_axis_in_grip.z());
  if (direction.lengthSquared() < 1.0e-8F) {
    return {0.0F, 1.0F, 0.0F};
  }
  direction.normalize();
  return direction;
}

HumanoidPoseController::HumanoidPoseController(HumanoidPose& pose,
                                               const HumanoidAnimationContext& anim_ctx)
    : m_pose(pose)
    , m_anim_ctx(anim_ctx) {
}

void HumanoidPoseController::stand_idle() {
}

void HumanoidPoseController::apply_idle_breath(float phase, bool mounted) {
  auto const sample = Animation::resolve_humanoid_idle_breath_pose({
      .phase = phase,
      .mounted = mounted,
  });
  apply_posture_delta_sample(m_pose, sample);
}

void HumanoidPoseController::apply_ambient_idle_explicit(AmbientIdleType idle_type,
                                                         float phase) {
  auto const sample = Animation::resolve_humanoid_ambient_pose({
      .type = idle_type,
      .phase = phase,
      .airborne = m_anim_ctx.gait.is_airborne,
  });
  apply_ambient_pose_sample(m_pose, sample);
}

void HumanoidPoseController::apply_showcase_move(Animation::HumanoidShowcaseMove move,
                                                 float phase) {
  auto const sample = Animation::resolve_humanoid_showcase_pose({
      .move = move,
      .phase = phase,
      .height_scale = 1.0F,
  });
  if (!sample.active) {
    return;
  }
  m_pose.pelvis_pos = to_qvec(sample.pelvis);
  m_pose.neck_base = to_qvec(sample.neck_base);
  m_pose.head_pos = to_qvec(sample.head);
  m_pose.shoulder_l = to_qvec(sample.shoulder_l);
  m_pose.shoulder_r = to_qvec(sample.shoulder_r);
  m_pose.elbow_l = to_qvec(sample.elbow_l);
  m_pose.elbow_r = to_qvec(sample.elbow_r);
  m_pose.hand_l = to_qvec(sample.hand_l);
  m_pose.hand_r = to_qvec(sample.hand_r);
  m_pose.knee_l = to_qvec(sample.knee_l);
  m_pose.knee_r = to_qvec(sample.knee_r);
  m_pose.foot_l = to_qvec(sample.foot_l);
  m_pose.foot_r = to_qvec(sample.foot_r);
  m_pose.foot_y_offset = 0.0F;
  if (sample.has_grip_axis) {
    m_pose.weapon_grip = {.up = to_qvec(sample.grip_axis_r).normalized(), .right = {}};
  }
}

void HumanoidPoseController::apply_death_collapse(
    Animation::HumanoidDeathCollapse collapse, float phase) {
  auto const sample = Animation::resolve_humanoid_death_pose({
      .collapse = collapse,
      .phase = phase,
      .height_scale = 1.0F,
  });
  if (!sample.active) {
    return;
  }
  m_pose.pelvis_pos = to_qvec(sample.pelvis);
  m_pose.neck_base = to_qvec(sample.neck_base);
  m_pose.head_pos = to_qvec(sample.head);
  m_pose.shoulder_l = to_qvec(sample.shoulder_l);
  m_pose.shoulder_r = to_qvec(sample.shoulder_r);
  m_pose.elbow_l = to_qvec(sample.elbow_l);
  m_pose.elbow_r = to_qvec(sample.elbow_r);
  m_pose.hand_l = to_qvec(sample.hand_l);
  m_pose.hand_r = to_qvec(sample.hand_r);
  m_pose.knee_l = to_qvec(sample.knee_l);
  m_pose.knee_r = to_qvec(sample.knee_r);
  m_pose.foot_l = to_qvec(sample.foot_l);
  m_pose.foot_r = to_qvec(sample.foot_r);
  m_pose.foot_pitch_l = sample.foot_pitch_l;
  m_pose.foot_pitch_r = sample.foot_pitch_r;
  m_pose.foot_y_offset = 0.0F;
}

void HumanoidPoseController::kneel(float depth) {
  using HP = HumanProportions;

  auto const sample = Animation::resolve_humanoid_kneel_pose({
      .depth = depth,
      .waist_y = HP::WAIST_Y,
      .ground_y = HP::GROUND_Y,
      .lower_leg_len = HP::LOWER_LEG_LEN,
      .foot_y_offset = m_pose.foot_y_offset,
      .knee_radius = HP::LOWER_LEG_R,
  });
  if (!sample.active) {
    return;
  }

  m_pose.pelvis_pos.setY(sample.pelvis.y);
  m_pose.knee_l = to_qvec(sample.knee_l);
  m_pose.foot_l = to_qvec(sample.foot_l);
  m_pose.knee_r = to_qvec(sample.knee_r);
  m_pose.foot_r = to_qvec(sample.foot_r);
  apply_posture_delta_sample(m_pose, sample.upper_body);
}

void HumanoidPoseController::lean(const QVector3D& direction, float amount) {
  auto const sample = Animation::resolve_humanoid_lean_pose({
      .direction = to_pose_vec(direction),
      .amount = amount,
  });
  apply_posture_delta_sample(m_pose, sample);
}

void HumanoidPoseController::place_hand_at(Side side,
                                           const QVector3D& requested_position) {
  const QVector3D& shoulder = get_shoulder(side);

  QVector3D const target_position = Render::Humanoid::PosePrimitives::clamp_to_reach(
      shoulder,
      requested_position,
      Render::Humanoid::PosePrimitives::humanoid_arm_reach_limit());
  get_hand(side) = target_position;

  const QVector3D outward_dir = compute_outward_dir(side);

  float const along_frac = (side == Side::Left) ? 0.45F : 0.48F;
  float const lateral_offset = (side == Side::Left) ? 0.15F : 0.12F;
  float const y_bias = (side == Side::Left) ? -0.08F : 0.02F;
  float const outward_sign = 1.0F;

  get_elbow(side) = solve_elbow_ik(side,
                                   shoulder,
                                   target_position,
                                   outward_dir,
                                   along_frac,
                                   lateral_offset,
                                   y_bias,
                                   outward_sign);
}

auto HumanoidPoseController::solve_elbow_ik(Side,
                                            const QVector3D& shoulder,
                                            const QVector3D& hand,
                                            const QVector3D& outward_dir,
                                            float along_frac,
                                            float lateral_offset,
                                            float y_bias,
                                            float outward_sign) const -> QVector3D {
  return Render::Humanoid::PosePrimitives::solve_elbow_ik(
      shoulder, hand, outward_dir, along_frac, lateral_offset, y_bias, outward_sign);
}

auto HumanoidPoseController::solve_knee_ik(Side side,
                                           const QVector3D& hip,
                                           const QVector3D& foot,
                                           float height_scale) const -> QVector3D {
  using HP = HumanProportions;
  return Render::Humanoid::PosePrimitives::solve_knee_ik(
      hip,
      foot,
      {.upper_leg_len = HP::UPPER_LEG_LEN * height_scale,
       .lower_leg_len = HP::LOWER_LEG_LEN * height_scale,
       .knee_floor = HP::GROUND_Y + m_pose.foot_y_offset * 0.5F,
       .bend_preference = (side == Side::Left) ? QVector3D(-0.24F, 0.0F, 0.95F)
                                               : QVector3D(0.24F, 0.0F, 0.95F),
       .clamp_to_hip_height = true});
}

auto HumanoidPoseController::get_shoulder(Side side) const -> const QVector3D& {
  return (side == Side::Left) ? m_pose.shoulder_l : m_pose.shoulder_r;
}

auto HumanoidPoseController::get_hand(Side side) -> QVector3D& {
  return (side == Side::Left) ? m_pose.hand_l : m_pose.hand_r;
}

auto HumanoidPoseController::get_hand(Side side) const -> const QVector3D& {
  return (side == Side::Left) ? m_pose.hand_l : m_pose.hand_r;
}

auto HumanoidPoseController::get_elbow(Side side) -> QVector3D& {
  return (side == Side::Left) ? m_pose.elbow_l : m_pose.elbow_r;
}

auto HumanoidPoseController::compute_right_axis() const -> QVector3D {
  return Render::Humanoid::PosePrimitives::compute_right_axis(m_pose);
}

auto HumanoidPoseController::compute_outward_dir(Side side) const -> QVector3D {
  return Render::Humanoid::PosePrimitives::compute_outward_dir(m_pose, side);
}

auto HumanoidPoseController::get_shoulder_y(Side side) const -> float {
  return (side == Side::Left) ? m_pose.shoulder_l.y() : m_pose.shoulder_r.y();
}

auto HumanoidPoseController::get_pelvis_y() const -> float {
  return m_pose.pelvis_pos.y();
}

namespace {

[[nodiscard]] auto rotate_about_spine(const QVector3D& point,
                                      const QVector3D& spine,
                                      float angle) -> QVector3D {
  float const dx = point.x() - spine.x();
  float const dz = point.z() - spine.z();
  float const cos_a = std::cos(angle);
  float const sin_a = std::sin(angle);
  return {spine.x() + (dx * cos_a) - (dz * sin_a),
          point.y(),
          spine.z() + (dx * sin_a) + (dz * cos_a)};
}

void apply_melee_body_solve(HumanoidPoseController& controller,
                            HumanoidPose& pose,
                            const Animation::MeleeBodySolveSample& solved,
                            float weight,
                            const QVector3D& baked_weapon_axis) {
  QVector3D const spine(pose.pelvis_pos.x(), 0.0F, pose.pelvis_pos.z());
  float const chest_twist = solved.spine_twist * weight;
  float const hip_twist = solved.pelvis_twist * weight;

  for (QVector3D* joint :
       {&pose.shoulder_l, &pose.shoulder_r, &pose.neck_base, &pose.head_pos}) {
    *joint = rotate_about_spine(*joint, spine, chest_twist);
  }
  for (QVector3D* joint : {&pose.knee_l, &pose.knee_r, &pose.foot_l, &pose.foot_r}) {
    *joint = rotate_about_spine(*joint, spine, hip_twist);
  }

  QVector3D const chest_travel(
      solved.lateral_lean * weight, 0.0F, solved.forward_lean * weight);
  pose.shoulder_l += chest_travel;
  pose.shoulder_r += chest_travel;
  pose.neck_base += chest_travel * 0.85F;
  pose.head_pos += chest_travel * 0.70F;
  pose.pelvis_pos += chest_travel * 0.35F;

  QVector3D const grip(solved.grip.x, solved.grip.y, solved.grip.z);
  QVector3D const towards_grip = (grip - pose.shoulder_r).normalized();
  pose.shoulder_r += towards_grip * (solved.shoulder_drive * weight);

  pose.foot_r.setZ(pose.foot_r.z() - (solved.back_foot_brace * weight));
  pose.knee_r.setZ(pose.knee_r.z() - (solved.back_foot_brace * weight * 0.6F));
  pose.foot_l.setZ(pose.foot_l.z() + (solved.front_foot_advance * weight));
  pose.knee_l.setZ(pose.knee_l.z() + (solved.front_foot_advance * weight * 0.6F));

  auto reach_limited = [](const QVector3D& shoulder, const QVector3D& target) {
    return Render::Humanoid::PosePrimitives::clamp_to_reach(
        shoulder,
        target,
        Render::Humanoid::PosePrimitives::humanoid_arm_reach_limit(
            1.0F, Render::Humanoid::PosePrimitives::k_committed_arm_reach_fraction));
  };

  QVector3D const offhand(solved.offhand.x, solved.offhand.y, solved.offhand.z);
  controller.place_hand_at(
      Side::Right,
      reach_limited(pose.shoulder_r, pose.hand_r + ((grip - pose.hand_r) * weight)));
  controller.place_hand_at(
      Side::Left,
      reach_limited(pose.shoulder_l, pose.hand_l + ((offhand - pose.hand_l) * weight)));

  QVector3D const blade(
      solved.blade_direction.x, solved.blade_direction.y, solved.blade_direction.z);
  aim_held_weapon(pose, blade, baked_weapon_axis);
}

} // namespace

void HumanoidPoseController::steer_melee_swing(float attack_phase,
                                               const Animation::MeleeIntent& anchor,
                                               float offhand_along_weapon,
                                               const QVector3D& baked_weapon_axis) {

  if (!m_anim_ctx.inputs.melee_intent_valid) {
    return;
  }

  using HP = HumanProportions;
  float const arm_reach = Render::Humanoid::PosePrimitives::humanoid_arm_reach_limit(
      1.0F, Render::Humanoid::PosePrimitives::k_committed_arm_reach_fraction);

  auto const live =
      Animation::melee_intent_about_anchor(m_anim_ctx.inputs.melee_intent, anchor);

  constexpr float k_full_authority_radians = 0.785F;
  float const weight = std::clamp(Animation::melee_intent_strike_delta(anchor, live) /
                                      k_full_authority_radians,
                                  0.0F,
                                  1.0F);
  if (weight <= 0.001F) {
    return;
  }

  auto const solved = Animation::resolve_melee_body_solve({
      .swing =
          {
              .intent = live,
              .phase = attack_phase,
              .shoulder_y = HP::SHOULDER_Y,
              .arm_reach = arm_reach,
              .rest = m_anim_ctx.inputs.melee_rest,
              .has_rest = m_anim_ctx.inputs.melee_rest_valid,
          },
      .offhand_along_weapon = offhand_along_weapon,
  });
  apply_melee_body_solve(*this, m_pose, solved, weight, baked_weapon_axis);
}

namespace {

// The rear hand lies in the intersection of two reach spheres. The second
// shoulder is translated by the required space between the fists.
[[nodiscard]] auto reachable_grip(const QVector3D& requested,
                                  const QVector3D& rear,
                                  const QVector3D& front,
                                  float reach) -> QVector3D {
  using Render::Humanoid::PosePrimitives::clamp_to_reach;
  auto const from_rear = clamp_to_reach(rear, requested, reach);
  if ((from_rear - front).lengthSquared() <= reach * reach) {
    return from_rear;
  }
  auto const from_front = clamp_to_reach(front, requested, reach);
  if ((from_front - rear).lengthSquared() <= reach * reach) {
    return from_front;
  }
  // Both arms are extended. Project onto the circle shared by the spheres.
  QVector3D const between = front - rear;
  QVector3D const normal = between.normalized();
  QVector3D const mid = (front + rear) * 0.5F;
  float const radius =
      std::sqrt(std::max(0.0F, reach * reach - 0.25F * between.lengthSquared()));
  QVector3D const radial = requested - mid;
  return mid + (radial - normal * QVector3D::dotProduct(radial, normal)).normalized() *
                   radius;
}

auto spear_palm_offset(const HumanoidPose& pose) -> QVector3D {
  return -0.014F * Render::Humanoid::PosePrimitives::compute_right_axis(pose);
}

} // namespace

void HumanoidPoseController::place_spear_grip(const QVector3D& right_hand,
                                              const QVector3D& direction,
                                              float offhand_along) {
  namespace Ik = Render::Humanoid::PosePrimitives;
  float const reach =
      Ik::humanoid_arm_reach_limit(1.0F, Ik::k_braced_arm_reach_fraction);
  QVector3D const axis = direction.normalized();
  QVector3D const slide = offhand_along < 0.0F ? -axis : axis;
  float const spacing = std::min(
      std::abs(offhand_along),
      offhand_along < 0.0F ? Animation::Rig::IssueWeapon::spear_butt_behind_grip - 0.02F
                           : 1.05F);
  float const closest = std::min(spacing, offhand_along < 0.0F ? 0.20F : 0.16F);
  // Lead with the supporting shoulder by turning the rib cage. Fit both
  // hands to the shaft only once the arm roots are on the turned chest.
  float const drive =
      std::clamp((m_pose.shoulder_r.z() - m_pose.shoulder_l.z()) / 0.16F, 0.0F, 1.0F);
  float const stance_twist = offhand_along < 0.0F ? -0.63F : -0.50F + 0.25F * drive;
  for (auto* shoulder : {&m_pose.shoulder_l, &m_pose.shoulder_r}) {
    *shoulder = rotate_about_spine(*shoulder, m_pose.neck_base, stance_twist);
  }
  Render::Humanoid::constrain_shoulders(m_pose);
  QVector3D const palm = spear_palm_offset(m_pose);

  QVector3D const grip = reachable_grip(
      right_hand, m_pose.shoulder_r, m_pose.shoulder_l - palm - slide * closest, reach);
  // Slide the supporting hand along the shaft as far as the arm can reach.
  QVector3D const rel = grip + palm - m_pose.shoulder_l;
  float const b = QVector3D::dotProduct(rel, slide);
  float const available =
      std::sqrt(std::max(0.0F, b * b + reach * reach - rel.lengthSquared())) - b;
  place_hand_at(Side::Right, grip);
  place_hand_at(Side::Left,
                grip + palm + slide * std::clamp(available, closest, spacing));
  aim_held_weapon(m_pose, axis, baked_spear_direction());
  m_pose.grip_axis_l = axis;
}

void HumanoidPoseController::spear_thrust_variant(float attack_phase,
                                                  std::uint8_t variant) {
  auto const sample = Animation::resolve_humanoid_weapon_attack_pose(
      weapon_attack_pose_inputs(Animation::HumanoidWeaponAttackKind::SpearThrust,
                                m_anim_ctx,
                                attack_phase,
                                variant,
                                1.0F));
  apply_weapon_attack_sample(*this, m_pose, sample);

  constexpr float k_spear_leading_hand_reach = 0.34F;
  steer_melee_swing(
      attack_phase,
      Animation::melee_intent_from_strike_angle(Animation::k_melee_thrust_angle, 1.0F),
      k_spear_leading_hand_reach,
      baked_spear_direction());
}

void HumanoidPoseController::crouch(float depth) {
  if (depth <= 0.0005F) {
    return;
  }
  m_pose.pelvis_pos.setY(m_pose.pelvis_pos.y() - depth);
  Animation::HumanoidPostureDeltaSample drop{};
  drop.shoulder_l_y_delta = -depth;
  drop.shoulder_r_y_delta = -depth;
  drop.neck_y_delta = -depth;
  drop.head_y_delta = -depth;
  drop.hand_l_y_delta = -depth;
  drop.hand_r_y_delta = -depth;
  drop.torso_frame_origin_delta = {0.0F, -depth, 0.0F};
  drop.head_frame_origin_delta = {0.0F, -depth, 0.0F};
  apply_posture_delta_sample(m_pose, drop);

  QVector3D const hip_l =
      Render::Humanoid::PosePrimitives::hip_position(m_pose.pelvis_pos, Side::Left) +
      m_pose.hip_l_delta;
  QVector3D const hip_r =
      Render::Humanoid::PosePrimitives::hip_position(m_pose.pelvis_pos, Side::Right) +
      m_pose.hip_r_delta;
  m_pose.knee_l = solve_knee_ik(Side::Left, hip_l, m_pose.foot_l, 1.0F);
  m_pose.knee_r = solve_knee_ik(Side::Right, hip_r, m_pose.foot_r, 1.0F);
}

namespace {

void turn_carried_weapon(HumanoidPose& pose, float twist) {
  if (std::abs(twist) <= 1.0e-5F) {
    return;
  }
  QVector3D const spine(pose.pelvis_pos.x(), 0.0F, pose.pelvis_pos.z());
  for (auto* joint : {&pose.shoulder_l,
                      &pose.shoulder_r,
                      &pose.neck_base,
                      &pose.head_pos,
                      &pose.hand_l,
                      &pose.hand_r}) {
    *joint = rotate_about_spine(*joint, spine, twist);
  }
  for (auto* axis : {&pose.weapon_grip.up,
                     &pose.weapon_grip.right,
                     &pose.grip_axis_l,
                     &pose.shield_right_l}) {
    *axis = rotate_about_spine(*axis, {}, twist);
  }
}

void align_carried_spear(HumanoidPose& pose, Animation::HumanoidReadyWeapon weapon) {
  if (weapon != Animation::HumanoidReadyWeapon::Spear) {
    return;
  }
  // The supporting hand moves independently when struck. Rebuild the
  // weapon frame through both palms after crouching and clamping reach.
  auto const shaft = (pose.hand_l - pose.hand_r - spear_palm_offset(pose)).normalized();
  aim_held_weapon(pose, shaft, baked_spear_direction());
  pose.grip_axis_l = shaft;
}

void apply_ready_weapon_carriage(HumanoidPoseController& controller,
                                 Animation::HumanoidReadyWeapon weapon,
                                 float weapon_phase,
                                 float reach_scale) {
  switch (weapon) {
  case Animation::HumanoidReadyWeapon::SwordAndShield:
    controller.combat_sword_slash_variant(weapon_phase, 0U, reach_scale);
    break;
  case Animation::HumanoidReadyWeapon::Spear:
    controller.spear_thrust_variant(weapon_phase, 0U);
    break;
  case Animation::HumanoidReadyWeapon::None:
    break;
  }
}

} // namespace

void HumanoidPoseController::raise_shield_guard(float amount) {
  using HP = HumanProportions;
  auto const sample = Animation::resolve_humanoid_guard_stance_pose({
      .pose = ShieldFormationPose::GuardDefault,
      .amount = amount,
      .shoulder_y = HP::SHOULDER_Y,
  });
  if (!sample.active) {
    return;
  }
  QVector3D const target = to_qvec(sample.left_hand);
  QVector3D const blended_left =
      m_pose.hand_l + (target - m_pose.hand_l) * sample.blend_amount;
  QVector3D const preserved_right = m_pose.hand_r;
  m_pose.shoulder_l += to_qvec(sample.shoulder_l_delta);
  m_pose.shoulder_r += to_qvec(sample.shoulder_r_delta) * 0.5F;
  m_pose.neck_base += to_qvec(sample.neck_delta) * 0.6F;
  m_pose.head_pos += to_qvec(sample.head_delta) * 0.6F;
  place_hand_at(Side::Left, blended_left);
  place_hand_at(Side::Right, preserved_right);
}

void HumanoidPoseController::combat_ready_stance(float phase,
                                                 Animation::HumanoidReadyWeapon weapon,
                                                 float reach_scale) {
  auto const sample = Animation::resolve_humanoid_ready_stance({
      .phase = phase,
      .weapon = weapon,
  });
  apply_ready_weapon_carriage(*this, weapon, sample.weapon_phase, reach_scale);
  if (weapon == Animation::HumanoidReadyWeapon::SwordAndShield &&
      sample.shield_raise > 0.0F) {
    raise_shield_guard(sample.shield_raise);
  }
  turn_carried_weapon(m_pose, sample.torso_twist);
  apply_hip_yaw_twist(m_pose, sample.hip_twist);
  m_pose.foot_l += to_qvec(sample.foot_l_delta);
  m_pose.foot_r += to_qvec(sample.foot_r_delta);
  tilt_torso(sample.torso_side, sample.torso_forward);
  m_pose.pelvis_pos.setX(m_pose.pelvis_pos.x() + sample.sway_x);
  m_pose.pelvis_pos.setZ(m_pose.pelvis_pos.z() + sample.sway_z);
  place_hand_at(Side::Left, m_pose.hand_l);
  place_hand_at(Side::Right, m_pose.hand_r);
  crouch(sample.crouch);
  align_carried_spear(m_pose, weapon);
}

void HumanoidPoseController::melee_reaction(Animation::HitReactionKind kind,
                                            float phase,
                                            Animation::HumanoidReadyWeapon weapon,
                                            float reach_scale) {
  auto const sample = Animation::resolve_humanoid_reaction_pose({
      .kind = kind,
      .phase = phase,
      .weapon = weapon,
  });
  apply_ready_weapon_carriage(*this, weapon, sample.weapon_phase, reach_scale);
  if (weapon == Animation::HumanoidReadyWeapon::SwordAndShield) {
    float const base_guard = 0.55F * (1.0F - sample.envelope);
    float const guard = std::clamp(base_guard + sample.shield_raise, 0.0F, 1.0F);
    if (guard > 0.0F) {
      raise_shield_guard(guard);
    }
  }
  if (sample.flinch > 0.0F) {
    hit_flinch(sample.flinch);
  }

  QVector3D const right_axis = compute_right_axis();
  QVector3D const forward_axis = m_anim_ctx.heading_forward();
  auto const to_world = [&](const Animation::PoseVec3& delta) {
    return right_axis * delta.x + QVector3D(0.0F, delta.y, 0.0F) +
           forward_axis * delta.z;
  };

  QVector3D const pelvis_shift = to_world(sample.pelvis_delta);
  m_pose.pelvis_pos += pelvis_shift;
  m_pose.shoulder_l += pelvis_shift * 0.85F;
  m_pose.shoulder_r += pelvis_shift * 0.85F;
  m_pose.neck_base += pelvis_shift * 0.85F;
  m_pose.head_pos += pelvis_shift * 0.85F;
  m_pose.hand_l += pelvis_shift * 0.75F;
  m_pose.hand_r += pelvis_shift * 0.75F;

  m_pose.foot_l += to_world(sample.foot_l_delta);
  m_pose.foot_r += to_world(sample.foot_r_delta);
  m_pose.foot_pitch_l += sample.foot_pitch_l;
  m_pose.foot_pitch_r += sample.foot_pitch_r;
  apply_hip_yaw_twist(m_pose, sample.hip_twist);

  turn_carried_weapon(m_pose, sample.torso_twist);
  tilt_torso(sample.torso_side, sample.torso_forward);
  if (std::abs(sample.head_back) > 1.0e-5F) {
    Animation::HumanoidPostureDeltaSample head{};
    head.head_z_delta = -sample.head_back;
    head.neck_z_delta = -sample.head_back * 0.5F;
    head.head_frame_origin_delta = {0.0F, 0.0F, -sample.head_back};
    apply_posture_delta_sample(m_pose, head);
  }
  QVector3D const hand_l = m_pose.hand_l + to_world(sample.hand_l_delta);
  QVector3D const hand_r = m_pose.hand_r + to_world(sample.hand_r_delta);
  place_hand_at(Side::Left, hand_l);
  place_hand_at(Side::Right, hand_r);
  crouch(sample.crouch);
  align_carried_spear(m_pose, weapon);
}

void HumanoidPoseController::tilt_torso(float side_tilt, float forward_tilt) {
  auto const sample = Animation::resolve_humanoid_torso_tilt_pose({
      .heading_right = to_pose_vec(m_anim_ctx.heading_right()),
      .heading_forward = to_pose_vec(m_anim_ctx.heading_forward()),
      .side_tilt = side_tilt,
      .forward_tilt = forward_tilt,
  });
  apply_posture_delta_sample(m_pose, sample);
}

} // namespace Render::GL
