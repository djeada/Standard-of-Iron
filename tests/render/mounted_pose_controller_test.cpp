#include <QVector3D>

#include <cmath>
#include <gtest/gtest.h>

#include "animation/rig/humanoid_proportions.h"
#include "render/creature/horse/horse_renderer_base.h"
#include "render/creature/humanoid/runtime/body_frame_resolver.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/mounted_pose_controller.h"
#include "render/creature/humanoid/runtime/skeleton_evaluator.h"

using namespace Render::GL;

class MountedPoseControllerTest : public ::testing::Test {
protected:
  void SetUp() override {
    using HP = HumanProportions;

    pose = HumanoidPose{};
    float const head_center_y = HP::HEAD_CENTER_Y;
    float const half_shoulder = 0.5F * HP::SHOULDER_WIDTH;
    pose.head_pos = QVector3D(0.0F, head_center_y, 0.0F);
    pose.head_r = HP::HEAD_RADIUS;
    pose.neck_base = QVector3D(0.0F, HP::NECK_BASE_Y, 0.0F);
    pose.shoulder_l = QVector3D(-half_shoulder, HP::SHOULDER_Y, 0.0F);
    pose.shoulder_r = QVector3D(half_shoulder, HP::SHOULDER_Y, 0.0F);
    pose.pelvis_pos = QVector3D(0.0F, HP::WAIST_Y, 0.0F);
    pose.hand_l = QVector3D(-0.05F, HP::SHOULDER_Y + 0.05F, 0.55F);
    pose.hand_r = QVector3D(0.15F, HP::SHOULDER_Y + 0.15F, 0.20F);
    pose.elbow_l = QVector3D(-0.15F, HP::SHOULDER_Y - 0.15F, 0.25F);
    pose.elbow_r = QVector3D(0.25F, HP::SHOULDER_Y - 0.10F, 0.10F);
    pose.knee_l = QVector3D(-0.10F, HP::KNEE_Y, 0.05F);
    pose.knee_r = QVector3D(0.10F, HP::KNEE_Y, -0.05F);
    pose.foot_l = QVector3D(-0.14F, HP::FOOT_Y_OFFSET_DEFAULT, 0.06F);
    pose.foot_r = QVector3D(0.14F, HP::FOOT_Y_OFFSET_DEFAULT, -0.06F);
    pose.foot_y_offset = HP::FOOT_Y_OFFSET_DEFAULT;

    anim_ctx = HumanoidAnimationContext{};
    anim_ctx.inputs.time = 0.0F;
    anim_ctx.inputs.movement_state = Render::Creature::MovementAnimationState::Idle;
    anim_ctx.inputs.is_attacking = false;
    anim_ctx.variation = VariationParams::from_seed(12345);
    anim_ctx.gait.state = HumanoidMotionState::Idle;

    mount = MountedAttachmentFrame{};
    mount.saddle_center = QVector3D(0.0F, 1.20F, 0.0F);
    mount.seat_position = QVector3D(0.0F, 1.25F, 0.0F);
    mount.seat_forward = QVector3D(0.0F, 0.0F, 1.0F);
    mount.seat_right = QVector3D(1.0F, 0.0F, 0.0F);
    mount.seat_up = QVector3D(0.0F, 1.0F, 0.0F);
    mount.ground_offset = QVector3D(0.0F, 0.0F, 0.0F);

    mount.stirrup_attach_left = QVector3D(-0.35F, 1.05F, 0.15F);
    mount.stirrup_attach_right = QVector3D(0.35F, 1.05F, 0.15F);
    mount.stirrup_bottom_left = QVector3D(-0.40F, 0.75F, 0.20F);
    mount.stirrup_bottom_right = QVector3D(0.40F, 0.75F, 0.20F);

    mount.rein_bit_left = QVector3D(-0.12F, 1.48F, 0.95F);
    mount.rein_bit_right = QVector3D(0.12F, 1.48F, 0.95F);
    mount.bridle_base = QVector3D(0.0F, 1.50F, 0.85F);
  }

  HumanoidPose pose;
  HumanoidAnimationContext anim_ctx;
  MountedAttachmentFrame mount;

  bool approx_equal(const QVector3D& a, const QVector3D& b, float epsilon = 0.01F) {
    return std::abs(a.x() - b.x()) < epsilon && std::abs(a.y() - b.y()) < epsilon &&
           std::abs(a.z() - b.z()) < epsilon;
  }
};

TEST_F(MountedPoseControllerTest, ConstructorInitializesCorrectly) {
  MountedPoseController const controller(pose, anim_ctx);

  EXPECT_FLOAT_EQ(pose.pelvis_pos.y(), HumanProportions::WAIST_Y);
}

TEST_F(MountedPoseControllerTest, MountOnHorsePositionsPelvisOnSaddle) {
  MountedPoseController controller(pose, anim_ctx);

  controller.mount_on_horse(mount);

  EXPECT_TRUE(approx_equal(pose.pelvis_pos, mount.seat_position));
}

TEST_F(MountedPoseControllerTest, MountOnHorsePlacesFeetInStirrups) {
  MountedPoseController controller(pose, anim_ctx);

  controller.mount_on_horse(mount);

  EXPECT_NEAR(pose.foot_l.y(), mount.stirrup_bottom_left.y(), 0.01F);
  EXPECT_NEAR(pose.foot_l.z(), mount.stirrup_bottom_left.z(), 0.01F);
  EXPECT_LT(pose.foot_l.x(), mount.stirrup_bottom_left.x());

  EXPECT_NEAR(pose.foot_r.y(), mount.stirrup_bottom_right.y(), 0.01F);
  EXPECT_NEAR(pose.foot_r.z(), mount.stirrup_bottom_right.z(), 0.01F);
  EXPECT_GT(pose.foot_r.x(), mount.stirrup_bottom_right.x());
}

TEST_F(MountedPoseControllerTest, MountOnHorseLiftsUpperBody) {
  MountedPoseController controller(pose, anim_ctx);

  float const original_shoulder_y = pose.shoulder_l.y();
  float const original_head_y = pose.head_pos.y();

  controller.mount_on_horse(mount);

  EXPECT_GT(pose.shoulder_l.y(), original_shoulder_y);
  EXPECT_GT(pose.shoulder_r.y(), original_shoulder_y);
  EXPECT_GT(pose.head_pos.y(), original_head_y);
  EXPECT_GT(pose.head_pos.y(), pose.pelvis_pos.y() + 0.60F);
}

TEST_F(MountedPoseControllerTest, DismountRestoresStandingPosition) {
  MountedPoseController controller(pose, anim_ctx);

  controller.mount_on_horse(mount);
  controller.dismount();

  EXPECT_NEAR(pose.pelvis_pos.y(), HumanProportions::WAIST_Y, 0.01F);
}

TEST_F(MountedPoseControllerTest, RidingIdleSetsHandsToRestPosition) {
  MountedPoseController controller(pose, anim_ctx);

  controller.riding_idle(mount);

  EXPECT_LT(pose.hand_l.y(), mount.seat_position.y());
  EXPECT_LT(pose.hand_r.y(), mount.seat_position.y());
}

TEST_F(MountedPoseControllerTest, RidingLeaningForwardMovesTorso) {
  MountedPoseController controller(pose, anim_ctx);

  controller.riding_idle(mount);
  QVector3D const original_shoulder_z = pose.shoulder_l;

  controller.riding_leaning(mount, 1.0F, 0.0F);

  EXPECT_GT(pose.shoulder_l.z(), original_shoulder_z.z());
  EXPECT_GT(pose.shoulder_r.z(), original_shoulder_z.z());
}

TEST_F(MountedPoseControllerTest, RidingLeaningSidewaysMovesTorso) {
  MountedPoseController controller(pose, anim_ctx);

  controller.riding_idle(mount);
  QVector3D const original_shoulder_x = pose.shoulder_l;

  controller.riding_leaning(mount, 0.0F, 1.0F);

  EXPECT_GT(pose.shoulder_r.x(), original_shoulder_x.x());
}

TEST_F(MountedPoseControllerTest, RidingLeaningClampsInputs) {
  MountedPoseController controller(pose, anim_ctx);

  EXPECT_NO_THROW(controller.riding_leaning(mount, 2.0F, -2.0F));
}

TEST_F(MountedPoseControllerTest, RidingChargingLeansForward) {
  MountedPoseController controller(pose, anim_ctx);

  controller.riding_idle(mount);
  QVector3D const original_shoulder = pose.shoulder_l;

  controller.riding_charging(mount, 1.0F);

  EXPECT_GT(pose.shoulder_l.z(), original_shoulder.z());
  EXPECT_LT(pose.shoulder_l.y(), original_shoulder.y());
}

TEST_F(MountedPoseControllerTest, RidingReiningPullsHandsBack) {
  MountedPoseController controller(pose, anim_ctx);

  controller.riding_idle(mount);
  float const idle_left_z = pose.hand_l.z();
  float const idle_right_z = pose.hand_r.z();

  controller.riding_reining(mount, 1.0F, 1.0F);

  EXPECT_LT(pose.hand_l.z(), idle_left_z);
  EXPECT_LT(pose.hand_r.z(), idle_right_z);
}

TEST_F(MountedPoseControllerTest, RidingReiningLeansTorsoBack) {
  MountedPoseController controller(pose, anim_ctx);

  controller.riding_idle(mount);
  QVector3D const original_shoulder = pose.shoulder_l;

  controller.riding_reining(mount, 1.0F, 1.0F);

  EXPECT_LT(pose.shoulder_l.z(), original_shoulder.z());
}

TEST_F(MountedPoseControllerTest, RidingMeleeStrikeAnimatesCorrectly) {
  MountedPoseController controller(pose, anim_ctx);

  controller.riding_melee_strike(mount, 0.15F);
  float const chamber_y = pose.hand_r.y();
  float const chamber_x = pose.hand_r.x();
  float const chamber_neck_y = pose.neck_base.y();
  float const chamber_neck_z = pose.neck_base.z();
  float const chamber_head_z = pose.head_pos.z();

  controller.riding_melee_strike(mount, 0.25F);
  float const apex_y = pose.hand_r.y();

  controller.riding_melee_strike(mount, 0.62F);
  float const strike_x = pose.hand_r.x();
  float const strike_y = pose.hand_r.y();
  float const strike_z = pose.hand_r.z();
  float const strike_neck_y = pose.neck_base.y();
  float const strike_neck_z = pose.neck_base.z();
  float const strike_head_z = pose.head_pos.z();

  EXPECT_GT(apex_y, chamber_y);
  EXPECT_GT(strike_x, chamber_x + 0.10F);
  EXPECT_LT(strike_y, chamber_y);
  EXPECT_GT(strike_z, 0.45F);
  EXPECT_LT(strike_z, 0.65F);
  EXPECT_GT(strike_neck_z, chamber_neck_z);
  EXPECT_GT(strike_neck_y, chamber_neck_y - 0.03F);
  EXPECT_GT(strike_head_z, strike_neck_z + 0.02F);
  EXPECT_GT(strike_head_z, chamber_head_z + 0.02F);
}

TEST_F(MountedPoseControllerTest, RidingMeleeStrikeTiltsGripIntoSlash) {
  MountedPoseController controller(pose, anim_ctx);

  controller.riding_melee_strike(mount, 0.62F);
  Render::Humanoid::rebuild_humanoid_frames(pose, QVector3D(1.0F, 1.0F, 1.0F), 1.0F);

  QVector3D swing_axis = pose.hand_r - pose.elbow_r;
  ASSERT_GT(swing_axis.lengthSquared(), 1e-6F);
  swing_axis.normalize();

  auto const sword_grip = Render::Humanoid::socket_attachment_frame(
      pose.body_frames.hand_r, Render::Humanoid::HumanoidSocket::GripR);
  QVector3D grip_axis = sword_grip.up;
  ASSERT_GT(grip_axis.lengthSquared(), 1e-6F);
  grip_axis.normalize();

  EXPECT_NEAR(pose.weapon_grip.right.length(), 1.0F, 0.001F);
  EXPECT_NEAR(QVector3D::dotProduct(pose.weapon_grip.right, grip_axis), 0.0F, 0.001F);

  // At the cut the blade lies along the slash -- forward, out to the sword side
  // and down -- with the wrist turned off the forearm, not along the arm.
  QVector3D const slash =
      (mount.seat_forward * 0.82F + mount.seat_right * 0.46F - mount.seat_up * 0.34F)
          .normalized();
  EXPECT_GT(QVector3D::dotProduct(grip_axis, slash), 0.85F);
  EXPECT_GT(QVector3D::dotProduct(grip_axis, swing_axis), 0.70F);
}

TEST_F(MountedPoseControllerTest, RidingSpearThrustAnimatesCorrectly) {
  MountedPoseController controller(pose, anim_ctx);

  controller.riding_spear_thrust(mount, 0.25F);
  float const couch_z = pose.hand_r.z();

  controller.riding_spear_thrust(mount, 0.45F);
  float const thrust_z = pose.hand_r.z();

  EXPECT_GT(thrust_z, couch_z);
}

TEST_F(MountedPoseControllerTest, ChargingReinHandsRespectArmLength) {
  MountedPoseController controller(pose, anim_ctx);
  controller.riding_charging(mount, 1.0F);

  constexpr float k_max_arm_reach =
      (HumanProportions::UPPER_ARM_LEN + HumanProportions::FORE_ARM_LEN) * 0.75F;
  EXPECT_LE((pose.hand_l - pose.shoulder_l).length(), k_max_arm_reach + 1.0e-5F);
  EXPECT_LE((pose.hand_r - pose.shoulder_r).length(), k_max_arm_reach + 1.0e-5F);
}

TEST_F(MountedPoseControllerTest, RidingBowShotAnimatesCorrectly) {
  MountedPoseController controller(pose, anim_ctx);

  controller.riding_bow_shot(mount, 0.10F);
  QVector3D const draw_start = pose.hand_r;

  controller.riding_bow_shot(mount, 0.40F);
  QVector3D const draw_end = pose.hand_r;

  float const dist_moved = (draw_end - draw_start).length();
  EXPECT_GT(dist_moved, 0.05F);
}

TEST_F(MountedPoseControllerTest, RidingShieldDefenseRaisesHand) {
  MountedPoseController controller(pose, anim_ctx);

  controller.riding_shield_defense(mount, false);
  float const lowered_y = pose.hand_l.y();

  controller.riding_shield_defense(mount, true);
  float const raised_y = pose.hand_l.y();

  EXPECT_GT(raised_y, lowered_y);
}

TEST_F(MountedPoseControllerTest, HoldReinsPositionsHandsCorrectly) {
  MountedPoseController controller(pose, anim_ctx);

  controller.mount_on_horse(mount);
  controller.hold_reins(mount, 0.5F, 0.5F, 0.3F, 0.3F);

  EXPECT_LT(std::abs(pose.hand_l.x()), mount.seat_position.x() + 0.30F);
  EXPECT_LT(std::abs(pose.hand_r.x()), mount.seat_position.x() + 0.30F);
  EXPECT_LT(pose.hand_l.y(), pose.shoulder_l.y());
  EXPECT_LT(pose.hand_r.y(), pose.shoulder_r.y());
}

TEST_F(MountedPoseControllerTest, HoldReinsSlackAffectsHandPosition) {
  MountedPoseController controller(pose, anim_ctx);

  controller.mount_on_horse(mount);
  controller.hold_reins(mount, 0.0F, 0.0F, 1.0F, 1.0F);
  QVector3D const tight_left = pose.hand_l;

  controller.hold_reins(mount, 1.0F, 1.0F, 0.0F, 0.0F);
  QVector3D const slack_left = pose.hand_l;

  EXPECT_LT(slack_left.y(), tight_left.y());
}

TEST_F(MountedPoseControllerTest, HoldSpearOverhandRaisesHand) {
  MountedPoseController controller(pose, anim_ctx);

  controller.hold_spear_mounted(mount, SpearGrip::OVERHAND);

  EXPECT_GT(pose.hand_r.y(), mount.seat_position.y() + 0.40F);
}

TEST_F(MountedPoseControllerTest, HoldSpearCouchedLowersHand) {
  MountedPoseController controller(pose, anim_ctx);

  controller.hold_spear_mounted(mount, SpearGrip::COUCHED);

  EXPECT_LT(pose.hand_r.y(), mount.seat_position.y() + 0.20F);
}

TEST_F(MountedPoseControllerTest, HoldSpearTwoHandedUsesBothHands) {
  MountedPoseController controller(pose, anim_ctx);

  controller.hold_spear_mounted(mount, SpearGrip::TWO_HANDED);

  float const hand_separation = (pose.hand_r - pose.hand_l).length();
  EXPECT_GT(hand_separation, 0.15F);
  EXPECT_LT(hand_separation, 0.35F);
}

TEST_F(MountedPoseControllerTest, HoldBowMountedPositionsHandsCorrectly) {
  MountedPoseController controller(pose, anim_ctx);

  controller.hold_bow_mounted(mount);

  EXPECT_GT(pose.hand_l.z(), mount.seat_position.z());

  EXPECT_GT(pose.hand_r.z(), pose.hand_l.z() + 0.17F);
  EXPECT_LT((pose.hand_r - pose.hand_l).length(), 0.33F);
  EXPECT_LT(pose.weapon_grip.up.x(), -0.4F);
}

TEST_F(MountedPoseControllerTest, KneePositionValidForMountedRiding) {
  MountedPoseController controller(pose, anim_ctx);

  controller.mount_on_horse(mount);

  QVector3D const calf_l = pose.knee_l - pose.foot_l;
  QVector3D const calf_r = pose.knee_r - pose.foot_r;
  QVector3D const calf_center_l = (pose.knee_l + pose.foot_l) * 0.5F;
  QVector3D const calf_center_r = (pose.knee_r + pose.foot_r) * 0.5F;
  float const stirrup_half_spread =
      0.5F *
      std::abs(QVector3D::dotProduct(
          mount.stirrup_bottom_right - mount.stirrup_bottom_left, mount.seat_right));
  float const left_calf_lateral =
      std::abs(QVector3D::dotProduct(calf_l, mount.seat_right));
  float const right_calf_lateral =
      std::abs(QVector3D::dotProduct(calf_r, mount.seat_right));
  float const left_calf_forward = QVector3D::dotProduct(calf_l, mount.seat_forward);
  float const right_calf_forward = QVector3D::dotProduct(calf_r, mount.seat_forward);
  float const left_calf_out =
      QVector3D::dotProduct(calf_center_l - mount.saddle_center, -mount.seat_right);
  float const right_calf_out =
      QVector3D::dotProduct(calf_center_r - mount.saddle_center, mount.seat_right);

  EXPECT_LT(pose.knee_l.y(), pose.pelvis_pos.y());
  EXPECT_GT(pose.knee_l.y(), pose.foot_l.y());
  EXPECT_GT(pose.knee_l.z(), pose.foot_l.z());
  EXPECT_GT(left_calf_forward, left_calf_lateral * 1.5F);
  EXPECT_GT(left_calf_out, stirrup_half_spread * 0.95F);

  EXPECT_LT(pose.knee_r.y(), pose.pelvis_pos.y());
  EXPECT_GT(pose.knee_r.y(), pose.foot_r.y());
  EXPECT_GT(pose.knee_r.z(), pose.foot_r.z());
  EXPECT_GT(right_calf_forward, right_calf_lateral * 1.5F);
  EXPECT_GT(right_calf_out, stirrup_half_spread * 0.95F);
}

TEST_F(MountedPoseControllerTest, ElbowPositionValidForAllActions) {
  MountedPoseController controller(pose, anim_ctx);

  controller.riding_idle(mount);

  float const left_shoulder_elbow = (pose.elbow_l - pose.shoulder_l).length();
  float const left_elbow_hand = (pose.hand_l - pose.elbow_l).length();

  EXPECT_GT(left_shoulder_elbow, 0.05F);
  EXPECT_GT(left_elbow_hand, 0.05F);
  EXPECT_LT(left_shoulder_elbow, 0.50F);
  EXPECT_LT(left_elbow_hand, 0.50F);
}

TEST_F(MountedPoseControllerTest, ComposedWeaponPosesRespectArmLength) {
  for (auto const weapon : {MountedPoseController::MountedWeaponPose::SwordStrike,
                            MountedPoseController::MountedWeaponPose::SpearThrust,
                            MountedPoseController::MountedWeaponPose::BowDraw}) {
    for (int frame = 0; frame <= 100; ++frame) {
      SetUp();
      MountedPoseController controller(pose, anim_ctx);
      MountedPoseController::MountedRiderPoseRequest request{};
      request.weapon_pose = weapon;
      request.action_phase = static_cast<float>(frame) / 100.0F;
      controller.apply_pose(mount, request);

      bool const bow = weapon == MountedPoseController::MountedWeaponPose::BowDraw;
      float const reach =
          (HumanProportions::UPPER_ARM_LEN + HumanProportions::FORE_ARM_LEN) *
          (bow ? 0.985F : 0.75F);
      if (bow) {
        EXPECT_NEAR((pose.elbow_l - pose.shoulder_l).length(),
                    HumanProportions::UPPER_ARM_LEN,
                    0.001F);
        EXPECT_NEAR((pose.hand_l - pose.elbow_l).length(),
                    HumanProportions::FORE_ARM_LEN,
                    0.001F);
        EXPECT_NEAR((pose.elbow_r - pose.shoulder_r).length(),
                    HumanProportions::UPPER_ARM_LEN,
                    0.001F);
        EXPECT_NEAR((pose.hand_r - pose.elbow_r).length(),
                    HumanProportions::FORE_ARM_LEN,
                    0.001F);
        if (frame == 50) {
          EXPECT_GT(pose.hand_r.z() - pose.hand_l.z(), 0.65F);
          EXPECT_LT(pose.elbow_l.z(), pose.hand_l.z() - 0.22F);
        }
      }
      EXPECT_LE((pose.hand_l - pose.shoulder_l).length(), reach + 1.0e-5F)
          << "weapon=" << static_cast<int>(weapon) << " frame=" << frame;
      EXPECT_LE((pose.hand_r - pose.shoulder_r).length(), reach + 1.0e-5F)
          << "weapon=" << static_cast<int>(weapon) << " frame=" << frame;
    }
  }
}

TEST_F(MountedPoseControllerTest, BowDrawKeepsTheSameReachAcrossHorseWidths) {
  for (int frame = 0; frame <= 50; ++frame) {
    SCOPED_TRACE(frame);
    auto draw = [&](float width) {
      auto rider = pose;
      MountedPoseController controller(rider, anim_ctx);
      MountedPoseController::MountedRiderPoseRequest request{};
      request.weapon_pose = MountedPoseController::MountedWeaponPose::BowDraw;
      request.action_phase = static_cast<float>(frame) / 50.0F;
      request.dims.body_width = width;
      controller.apply_pose(mount, request);
      return rider;
    };
    auto const narrow = draw(0.45F);
    auto const wide = draw(1.18F);
    // The saddle clearance can move the whole rider. Compare the joint
    // positions relative to the shooting shoulder.
    EXPECT_NEAR((wide.shoulder_r - wide.shoulder_l).length(),
                HumanProportions::SHOULDER_WIDTH,
                0.001F);
    EXPECT_TRUE(approx_equal(
        narrow.elbow_l - narrow.shoulder_l, wide.elbow_l - wide.shoulder_l, 0.001F));
    EXPECT_TRUE(approx_equal(
        narrow.hand_l - narrow.shoulder_l, wide.hand_l - wide.shoulder_l, 0.001F));
    EXPECT_LT(wide.elbow_l.y(), wide.hand_l.y());
  }
}

TEST_F(MountedPoseControllerTest, AllMethodsHandleEdgeCases) {
  MountedPoseController controller(pose, anim_ctx);

  EXPECT_NO_THROW(controller.mount_on_horse(mount));
  EXPECT_NO_THROW(controller.dismount());
  EXPECT_NO_THROW(controller.riding_idle(mount));
  EXPECT_NO_THROW(controller.riding_leaning(mount, 0.0F, 0.0F));
  EXPECT_NO_THROW(controller.riding_charging(mount, 0.0F));
  EXPECT_NO_THROW(controller.riding_reining(mount, 0.0F, 0.0F));
  EXPECT_NO_THROW(controller.riding_melee_strike(mount, 0.5F));
  EXPECT_NO_THROW(controller.riding_spear_thrust(mount, 0.5F));
  EXPECT_NO_THROW(controller.riding_bow_shot(mount, 0.5F));
  EXPECT_NO_THROW(controller.riding_shield_defense(mount, true));
  EXPECT_NO_THROW(controller.hold_reins(mount, 0.5F, 0.5F, 0.4F, 0.4F));
  EXPECT_NO_THROW(controller.hold_spear_mounted(mount, SpearGrip::OVERHAND));
  EXPECT_NO_THROW(controller.hold_bow_mounted(mount));
}

TEST_F(MountedPoseControllerTest, AttackPhaseClamping) {
  MountedPoseController controller(pose, anim_ctx);

  EXPECT_NO_THROW(controller.riding_melee_strike(mount, 1.5F));
  EXPECT_NO_THROW(controller.riding_spear_thrust(mount, 2.0F));
  EXPECT_NO_THROW(controller.riding_bow_shot(mount, -0.5F));
}

TEST_F(MountedPoseControllerTest, RidingChargingIntensityClamping) {
  MountedPoseController controller(pose, anim_ctx);

  controller.riding_charging(mount, 1.5F);
  QVector3D const max_lean = pose.shoulder_l;

  SetUp();
  MountedPoseController controller2(pose, anim_ctx);
  controller2.riding_charging(mount, 1.0F);

  EXPECT_TRUE(approx_equal(pose.shoulder_l, max_lean));
}

TEST_F(MountedPoseControllerTest, FullRidingSequence) {
  MountedPoseController controller(pose, anim_ctx);

  controller.mount_on_horse(mount);
  EXPECT_TRUE(approx_equal(pose.pelvis_pos, mount.seat_position));

  controller.riding_idle(mount);
  controller.hold_reins(mount, 0.5F, 0.5F, 0.3F, 0.3F);
  controller.riding_charging(mount, 1.0F);

  controller.riding_spear_thrust(mount, 0.35F);

  EXPECT_GT(pose.hand_r.z(), mount.seat_position.z());

  controller.riding_idle(mount);
  controller.dismount();

  EXPECT_NEAR(pose.pelvis_pos.y(), HumanProportions::WAIST_Y, 0.01F);
}
