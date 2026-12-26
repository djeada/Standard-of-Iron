#include "render/creature/humanoid/asset/humanoid_manifest_internal.h"

namespace Render::Humanoid::humanoid_manifest_detail {

auto bake_riding_pose(BakeProfile profile,
                      const HumanoidClipSpec& clip,
                      float phase,
                      const Render::GL::VariationParams& variation,
                      Render::GL::HumanoidPose& pose) -> bool {
  bool grip_oriented = false;
  Render::GL::HumanoidGaitDescriptor hold_gait{};
  hold_gait.state = Render::GL::HumanoidMotionState::Hold;
  hold_gait.cycle_time = 1.8F;
  hold_gait.cycle_phase = 0.0F;
  hold_gait.speed = 0.0F;
  hold_gait.normalized_speed = 0.0F;
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      0U, 0.0F, hold_gait, variation, pose);

  Render::GL::HumanoidAnimationContext anim_ctx_r{};
  anim_ctx_r.variation = variation;
  anim_ctx_r.gait = hold_gait;
  anim_ctx_r.gait.state = Render::GL::HumanoidMotionState::Hold;
  anim_ctx_r.inputs.movement_state =
      (clip.riding_type != BakerRidingType::Idle)
          ? Render::Creature::MovementAnimationState::Walk
          : Render::Creature::MovementAnimationState::Idle;

  auto horse_profile = Render::GL::make_horse_profile(0U, {}, {});
  auto mount = Render::GL::compute_mount_frame(horse_profile);
  Render::GL::tune_mounted_swordsman_frame(horse_profile.dims, mount);

  bool const is_gait_riding = clip.riding_type == BakerRidingType::Charge ||
                              clip.riding_type == BakerRidingType::Reining ||
                              clip.riding_type == BakerRidingType::ChargeBow ||
                              clip.riding_type == BakerRidingType::ReiningBow;
  if (is_gait_riding) {
    float const stride_angle = phase * 2.0F * std::numbers::pi_v<float>;
    float const post_up = std::sin(stride_angle) * 0.018F;
    float const surge_fwd = std::sin(stride_angle - 0.9F) * 0.012F;
    mount.seat_position += mount.seat_up * post_up + mount.seat_forward * surge_fwd;
  }

  bool const is_bow_riding = clip.riding_type == BakerRidingType::IdleBow ||
                             clip.riding_type == BakerRidingType::ChargeBow ||
                             clip.riding_type == BakerRidingType::ReiningBow;

  Render::GL::MountedPoseController ctrl(pose, anim_ctx_r);
  if ((profile == BakeProfile::SwordReady || profile == BakeProfile::Skeleton) &&
      !is_bow_riding && clip.riding_type != BakerRidingType::BowShot &&
      clip.riding_type != BakerRidingType::SpearThrust) {
    Render::GL::MountedPoseController::MountedRiderPoseRequest request{};
    request.dims = horse_profile.dims;
    request.weapon_pose =
        Render::GL::MountedPoseController::MountedWeaponPose::SwordIdle;
    request.shield_pose = Render::GL::MountedPoseController::MountedShieldPose::Guard;
    request.left_hand_on_reins = false;
    request.right_hand_on_reins = false;

    switch (clip.riding_type) {
    case BakerRidingType::Idle:
      request.seat_pose = Render::GL::MountedPoseController::MountedSeatPose::Neutral;
      break;
    case BakerRidingType::Charge:
      request.seat_pose = Render::GL::MountedPoseController::MountedSeatPose::Forward;
      request.forward_bias = 0.30F;
      request.clearance_forward = 1.15F;
      break;
    case BakerRidingType::Reining:
      request.seat_pose = Render::GL::MountedPoseController::MountedSeatPose::Defensive;
      request.forward_bias = -0.15F;
      request.rein_tension_left = 0.55F;
      request.rein_tension_right = 0.55F;
      break;
    case BakerRidingType::SwordStrike:
      request.weapon_pose =
          Render::GL::MountedPoseController::MountedWeaponPose::SwordStrike;
      request.action_phase = phase;
      break;
    case BakerRidingType::BowShot:
    default:
      break;
    }

    ctrl.apply_pose(mount, request);
    // The cut already aims the head. A neutral sync would erase that aim
    // on the sword and skeleton profiles before the clip reaches the bake.
    if (clip.riding_type != BakerRidingType::SwordStrike) {
      ctrl.finalize_head_sync(mount, "sword_ready_riding");
    }
  } else {
    ctrl.mount_on_horse(mount);

    switch (clip.riding_type) {
    case BakerRidingType::Idle:
    case BakerRidingType::IdleBow:
      ctrl.riding_idle(mount);
      break;
    case BakerRidingType::Charge:
    case BakerRidingType::ChargeBow:
      ctrl.riding_charging(mount, 1.0F);
      break;
    case BakerRidingType::Reining:
    case BakerRidingType::ReiningBow:
      ctrl.riding_reining(mount, 0.7F, 0.7F);
      break;
    case BakerRidingType::BowShot:
      ctrl.riding_bow_shot(mount, phase);
      break;
    case BakerRidingType::SwordStrike:
      ctrl.riding_melee_strike(mount, phase);
      break;
    case BakerRidingType::SpearThrust:
      ctrl.riding_spear_thrust(mount, phase);
      break;
    default:
      break;
    }

    if (is_bow_riding) {
      float const rein_tension =
          clip.riding_type == BakerRidingType::ReiningBow
              ? 0.75F
              : (clip.riding_type == BakerRidingType::ChargeBow ? 0.55F : 0.25F);
      float const rein_slack =
          clip.riding_type == BakerRidingType::IdleBow ? 0.40F : 0.18F;
      ctrl.hold_reins(mount, rein_slack, rein_slack, rein_tension, rein_tension);
      float const forward_carry =
          clip.riding_type == BakerRidingType::ChargeBow ? 0.26F : 0.20F;
      QVector3D const bow_hand = mount.seat_position +
                                 mount.seat_forward * forward_carry +
                                 mount.seat_right * 0.26F + mount.seat_up * 0.24F;
      QVector3D const clamped_bow_hand =
          Render::Humanoid::PosePrimitives::clamp_to_reach(
              pose.shoulder_r,
              bow_hand,
              Render::Humanoid::PosePrimitives::humanoid_arm_reach_limit(
                  1.0F, Render::Humanoid::PosePrimitives::k_seated_arm_reach_fraction));
      pose.hand_r = clamped_bow_hand;
      pose.elbow_r = Render::Humanoid::PosePrimitives::solve_elbow_ik(
          pose.shoulder_r,
          pose.hand_r,
          Render::Humanoid::PosePrimitives::compute_outward_dir(
              pose, Render::GL::Side::Right),
          0.46F,
          0.16F,
          -0.06F,
          1.0F);
      QVector3D const bow_dir = (mount.seat_up * 0.82F + mount.seat_forward * 0.48F -
                                 mount.seat_right * 0.30F)
                                    .normalized();
      pose.weapon_grip = Render::Humanoid::grip_for_weapon_direction(
          bow_dir, QVector3D(0.0F, 1.0F, 0.0F), true);
      grip_oriented = true;
    } else if (profile == BakeProfile::SpearReady) {
      switch (clip.riding_type) {
      case BakerRidingType::Idle:
      case BakerRidingType::Reining:
        ctrl.grip_spear(mount, Render::GL::SpearGrip::UPRIGHT);
        grip_oriented = true;
        break;
      case BakerRidingType::Charge:
        ctrl.grip_spear(mount, Render::GL::SpearGrip::COUCHED);
        grip_oriented = true;
        break;
      default:
        break;
      }
    }
  }
  if (clip.riding_type == BakerRidingType::Idle ||
      clip.riding_type == BakerRidingType::IdleBow) {

    Render::GL::HumanoidPoseController breath_ctrl(pose, anim_ctx_r);
    breath_ctrl.apply_idle_breath(phase, true);
  }
  return grip_oriented;
}

} // namespace Render::Humanoid::humanoid_manifest_detail
