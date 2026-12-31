#include <QVector3D>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>

#include "animation/ambient_pose_manifest.h"
#include "animation/attack_pose_manifest.h"
#include "animation/clip_manifest.h"
#include "animation/guard_manifest.h"
#include "animation/hold_pose_manifest.h"
#include "animation/mounted_pose_manifest.h"
#include "animation/posture_pose_manifest.h"
#include "animation/rig/humanoid_proportions.h"

namespace {

TEST(AnimationCoreHoldPoseManifest, SpearIdleExposesOffhandGripContract) {
  auto const sample = Animation::resolve_humanoid_held_pose({
      .kind = Animation::HumanoidHeldPoseKind::SpearIdle,
      .shoulder_y = 1.20F,
  });

  EXPECT_TRUE(sample.spear_grip.active());

  EXPECT_FLOAT_EQ(sample.right_hand.x, 0.26F);
  EXPECT_FLOAT_EQ(sample.right_hand.y, 0.84F);
  EXPECT_FLOAT_EQ(sample.right_hand.z, 0.10F);
  EXPECT_FLOAT_EQ(sample.spear_grip.spacing, 0.44F);
  EXPECT_NEAR(sample.spear_grip.direction.x, 0.040F, 0.0001F);
  EXPECT_NEAR(sample.spear_grip.direction.y, 0.616F, 0.0001F);
  EXPECT_NEAR(sample.spear_grip.direction.z, 0.787F, 0.0001F);
  EXPECT_GT(sample.right_hand.x +
                sample.spear_grip.spacing * sample.spear_grip.direction.x,
            0.10F);
  EXPECT_LT(sample.right_hand.y +
                sample.spear_grip.spacing * sample.spear_grip.direction.y,
            1.32F);
  EXPECT_FLOAT_EQ(sample.shoulder_r_x_delta, 0.025F);
  EXPECT_FLOAT_EQ(sample.shoulder_l_z_delta, 0.020F);
}

TEST(AnimationCoreHoldPoseManifest, SpearBraceOwnsBodyReadinessDeltas) {
  auto const sample = Animation::resolve_humanoid_held_pose({
      .kind = Animation::HumanoidHeldPoseKind::SpearBrace,
      .shoulder_y = 1.20F,
  });

  EXPECT_TRUE(sample.spear_grip.active());
  EXPECT_FLOAT_EQ(sample.right_hand.x, 0.30F);
  EXPECT_FLOAT_EQ(sample.right_hand.y, 0.90F);
  EXPECT_FLOAT_EQ(sample.right_hand.z, 0.46F);
  EXPECT_FLOAT_EQ(sample.spear_grip.spacing, -0.24F);
  EXPECT_NEAR(sample.spear_grip.direction.x, 0.0453777F, 0.0001F);
  EXPECT_NEAR(sample.spear_grip.direction.y, 0.4174751F, 0.0001F);
  EXPECT_NEAR(sample.spear_grip.direction.z, 0.9075546F, 0.0001F);
  EXPECT_GT(sample.spear_grip.direction.y, 0.30F);
  EXPECT_LT(sample.spear_grip.direction.y, 0.55F);
  EXPECT_LT(sample.spear_grip.spacing, 0.0F);
  EXPECT_FLOAT_EQ(sample.shoulder_r_y_delta, -0.05F);
  EXPECT_FLOAT_EQ(sample.shoulder_r_z_delta, 0.08F);
  EXPECT_FLOAT_EQ(sample.neck_z_delta, 0.07F);
  EXPECT_FLOAT_EQ(sample.head_y_delta, -0.01F);
}

TEST(AnimationCoreHoldPoseManifest, BowRestAndSwordShieldCarryExposeStableTargets) {
  auto const bow = Animation::resolve_humanoid_held_pose({
      .kind = Animation::HumanoidHeldPoseKind::BowRest,
      .shoulder_y = 1.20F,
  });
  auto const shield_moving = Animation::resolve_humanoid_held_pose({
      .kind = Animation::HumanoidHeldPoseKind::SwordShieldCarry,
      .shoulder_y = 1.20F,
      .moving = true,
  });
  auto const shield_running = Animation::resolve_humanoid_held_pose({
      .kind = Animation::HumanoidHeldPoseKind::SwordShieldCarry,
      .shoulder_y = 1.20F,
      .moving = true,
      .running = true,
  });

  EXPECT_FALSE(bow.spear_grip.active());
  EXPECT_GT(bow.right_hand.x, 0.30F);
  EXPECT_GT(bow.right_hand.z, 0.20F);
  EXPECT_LT(bow.right_hand.y, 0.90F);
  EXPECT_LT(bow.left_hand.y, bow.right_hand.y);
  EXPECT_GT(bow.right_hand.x, bow.left_hand.x);
  EXPECT_LT(bow.right_hand.y, 1.20F);
  EXPECT_LT(bow.left_hand.y, 1.20F);

  auto const shield_idle = Animation::resolve_humanoid_held_pose({
      .kind = Animation::HumanoidHeldPoseKind::SwordShieldCarry,
      .shoulder_y = 1.20F,
  });

  EXPECT_NEAR(shield_moving.right_hand.x, 0.30F, 0.06F);
  EXPECT_NEAR(shield_moving.right_hand.y, 0.82F, 0.03F);
  EXPECT_NEAR(shield_moving.right_hand.z, 0.28F, 0.06F);
  EXPECT_NEAR(shield_moving.left_hand.x, -0.33F, 0.01F);
  EXPECT_NEAR(shield_moving.left_hand.y, 0.62F, 0.02F);
  EXPECT_LT(shield_moving.left_hand.y + 0.55F, 1.20F + 0.16F)
      << "The marching shield leaves a clear sightline over the rim";
  EXPECT_NEAR(shield_moving.left_hand.z, 0.20F, 0.03F);

  EXPECT_LT(shield_moving.right_hand.y, shield_idle.right_hand.y - 0.15F);
  EXPECT_LT(shield_moving.right_hand.z, shield_idle.right_hand.z - 0.15F);
  EXPECT_LT(shield_moving.left_hand.y, shield_idle.left_hand.y - 0.10F);
  EXPECT_LT(shield_moving.right_hand.y, shield_running.right_hand.y);
  EXPECT_LT(shield_moving.right_hand.z, shield_running.right_hand.z);
  EXPECT_LT(shield_running.right_hand.x, shield_idle.right_hand.x);
  EXPECT_LT(shield_running.right_hand.y, shield_idle.right_hand.y);
  EXPECT_GT(shield_running.right_hand.z, shield_idle.right_hand.z);
  EXPECT_GT(shield_running.left_hand.x, shield_idle.left_hand.x);
  EXPECT_GT(shield_running.left_hand.z, shield_idle.left_hand.z);
  EXPECT_GT(shield_running.shoulder_l_z_delta, 0.05F);

  ASSERT_TRUE(shield_moving.has_blade_direction);
  QVector3D const blade(shield_moving.blade_direction.x,
                        shield_moving.blade_direction.y,
                        shield_moving.blade_direction.z);
  ASSERT_GT(blade.length(), 0.5F);
  EXPECT_GT(blade.normalized().y(), 0.95F)
      << "the carried blade is upright and parallel to the body, not lowered "
         "or swung out to the side";

  ASSERT_TRUE(shield_moving.has_offhand_axis);
  QVector3D const offhand(shield_moving.offhand_axis.x,
                          shield_moving.offhand_axis.y,
                          shield_moving.offhand_axis.z);
  ASSERT_GT(offhand.length(), 0.5F);
  EXPECT_GT(offhand.normalized().y(), 0.95F)
      << "the shield hangs upright off the forearm";
}

TEST(AnimationCoreHoldPoseManifest, RunningCompactsEveryWeaponCarrySilhouette) {
  for (auto const kind : {Animation::HumanoidHeldPoseKind::SpearIdle,
                          Animation::HumanoidHeldPoseKind::CasterChannel,
                          Animation::HumanoidHeldPoseKind::StaveCarry}) {
    auto const walking = Animation::resolve_humanoid_held_pose({
        .kind = kind,
        .shoulder_y = 1.20F,
        .moving = true,
    });
    auto const running = Animation::resolve_humanoid_held_pose({
        .kind = kind,
        .shoulder_y = 1.20F,
        .moving = true,
        .running = true,
    });

    EXPECT_LT(running.right_hand.y, walking.right_hand.y) << static_cast<int>(kind);
    EXPECT_NE(running.right_hand.z, walking.right_hand.z) << static_cast<int>(kind);
    EXPECT_GT(running.head_z_delta, walking.head_z_delta) << static_cast<int>(kind);
  }
}

TEST(AnimationCoreHoldPoseManifest, ResourceCarryPlacesBothHandsAroundChestLoad) {
  auto const carry = Animation::resolve_humanoid_held_pose({
      .kind = Animation::HumanoidHeldPoseKind::ResourceCarry,
      .shoulder_y = Render::GL::HumanProportions::SHOULDER_Y,
  });

  EXPECT_FLOAT_EQ(carry.right_hand.x, Animation::k_resource_carry_hand_half_span);
  EXPECT_FLOAT_EQ(carry.left_hand.x, -Animation::k_resource_carry_hand_half_span);
  EXPECT_FLOAT_EQ(carry.right_hand.z, Animation::k_resource_carry_hand_z);
  EXPECT_GT(carry.right_hand.y, Render::GL::HumanProportions::WAIST_Y);
  EXPECT_LT(carry.right_hand.y, Render::GL::HumanProportions::CHEST_Y);
}

TEST(AnimationCoreHoldPoseManifest, GuardStanceOwnsFormationTargetsAndDeltas) {
  auto const top = Animation::resolve_humanoid_guard_stance_pose({
      .pose = Animation::ShieldFormationPose::RomanTop,
      .amount = 0.50F,
      .shoulder_y = 1.20F,
  });
  auto const inactive = Animation::resolve_humanoid_guard_stance_pose({
      .pose = Animation::ShieldFormationPose::RomanFront,
      .amount = 0.0F,
      .shoulder_y = 1.20F,
  });

  auto const front = Animation::resolve_humanoid_guard_stance_pose({
      .pose = Animation::ShieldFormationPose::RomanFront,
      .amount = 0.50F,
      .shoulder_y = 1.20F,
  });

  EXPECT_TRUE(top.active);
  EXPECT_FLOAT_EQ(top.blend_amount, 0.50F);
  EXPECT_GT(top.left_hand.y, 1.20F + 0.30F);
  EXPECT_GT(top.left_hand.y, front.left_hand.y);
  EXPECT_GT(top.shoulder_l_delta.y, 0.0F);
  EXPECT_GT(front.left_hand.z, top.left_hand.z);
  EXPECT_FALSE(inactive.active);
}

TEST(AnimationCorePosturePoseManifest, MicroIdleIsDeterministicAndMovesBreathingParts) {
  auto const first = Animation::resolve_humanoid_micro_idle_pose({
      .sample_time = 1.25F,
      .seed = 42U,
  });
  auto const second = Animation::resolve_humanoid_micro_idle_pose({
      .sample_time = 1.25F,
      .seed = 42U,
  });

  EXPECT_FLOAT_EQ(first.shoulder_l_y_delta, second.shoulder_l_y_delta);
  EXPECT_FLOAT_EQ(first.hand_r_y_delta, second.hand_r_y_delta);
  EXPECT_GT(std::abs(first.shoulder_l_y_delta) + std::abs(first.pelvis_x_delta) +
                std::abs(first.head_z_delta),
            0.0F);
}

TEST(AnimationCorePosturePoseManifest, KneelPoseOwnsAbsoluteLegPlacement) {
  auto const sample = Animation::resolve_humanoid_kneel_pose({
      .depth = 0.50F,
      .waist_y = 0.75F,
      .ground_y = 0.0F,
      .lower_leg_len = 0.52F,
      .foot_y_offset = 0.02F,
  });

  EXPECT_TRUE(sample.active);
  EXPECT_FLOAT_EQ(sample.pelvis.y, 0.55F);
  EXPECT_FLOAT_EQ(sample.knee_l.x, -0.11F);
  EXPECT_FLOAT_EQ(sample.knee_l.y, 0.035F);
  EXPECT_FLOAT_EQ(sample.knee_l.z, -0.03F);
  EXPECT_FLOAT_EQ(sample.foot_l.x, -0.135F);
  EXPECT_FLOAT_EQ(sample.foot_l.y, 0.02F);
  EXPECT_NEAR(sample.foot_l.z, -0.2718F, 0.0001F);
  EXPECT_FLOAT_EQ(sample.knee_r.y, 0.43F);
  EXPECT_FLOAT_EQ(sample.foot_r.y, 0.02F);
  EXPECT_FLOAT_EQ(sample.foot_r.z, 0.14F);
  EXPECT_FLOAT_EQ(sample.upper_body.shoulder_l_y_delta, -0.20F);
  EXPECT_FLOAT_EQ(sample.upper_body.neck_z_delta, 0.012F);
}

TEST(AnimationCorePosturePoseManifest, KneelPoseRestsTheDownKneeOnItsOwnRadius) {
  auto const sample = Animation::resolve_humanoid_kneel_pose({
      .depth = 0.50F,
      .waist_y = 0.75F,
      .ground_y = 0.0F,
      .lower_leg_len = 0.52F,
      .foot_y_offset = 0.02F,
      .knee_radius = 0.06F,
  });

  EXPECT_TRUE(sample.active);
  EXPECT_FLOAT_EQ(sample.knee_l.y, 0.06F);
}

TEST(AnimationCorePosturePoseManifest,
     KneelTransitionStandingUpPushesRightFootAndHands) {
  auto const sample = Animation::resolve_humanoid_kneel_transition_pose({
      .progress = 0.175F,
      .standing_up = true,
  });

  EXPECT_FLOAT_EQ(sample.foot_r_z_delta, -0.04F);
  EXPECT_FLOAT_EQ(sample.knee_r_z_delta, -0.025F);
  EXPECT_FLOAT_EQ(sample.shoulder_l_z_delta, 0.03F);
  EXPECT_FLOAT_EQ(sample.neck_z_delta, 0.027F);
  EXPECT_FLOAT_EQ(sample.hand_l_z_delta, 0.02F);
  EXPECT_FLOAT_EQ(sample.hand_r_z_delta, 0.02F);
}

TEST(AnimationCorePosturePoseManifest, HitFlinchOwnsBodyReactionDeltas) {
  auto const sample = Animation::resolve_humanoid_hit_flinch_pose({
      .intensity = 0.50F,
  });

  EXPECT_FLOAT_EQ(sample.head_z_delta, -0.03F);
  EXPECT_FLOAT_EQ(sample.head_y_delta, -0.01F);
  EXPECT_FLOAT_EQ(sample.neck_z_delta, -0.024F);
  EXPECT_FLOAT_EQ(sample.shoulder_l_y_delta, -0.015F);
  EXPECT_FLOAT_EQ(sample.shoulder_l_z_delta, -0.018F);
  EXPECT_FLOAT_EQ(sample.pelvis_y_delta, -0.006F);
}

TEST(AnimationCorePosturePoseManifest, LeanPoseNormalizesDirectionAndScalesBody) {
  auto const sample = Animation::resolve_humanoid_lean_pose({
      .direction = {0.0F, 0.0F, 2.0F},
      .amount = 0.50F,
  });

  EXPECT_FLOAT_EQ(sample.shoulder_l_z_delta, 0.06F);
  EXPECT_FLOAT_EQ(sample.shoulder_r_z_delta, 0.06F);
  EXPECT_FLOAT_EQ(sample.neck_z_delta, 0.051F);
  EXPECT_FLOAT_EQ(sample.head_z_delta, 0.045F);
}

TEST(AnimationCorePosturePoseManifest, LookAtPoseMovesHeadAndNeckHorizontally) {
  auto const sample = Animation::resolve_humanoid_look_at_pose({
      .head_position = {0.0F, 0.0F, 0.0F},
      .target = {3.0F, 0.0F, 4.0F},
  });

  EXPECT_NEAR(sample.head_x_delta, 0.018F, 0.0001F);
  EXPECT_FLOAT_EQ(sample.head_y_delta, 0.0F);
  EXPECT_NEAR(sample.head_z_delta, 0.024F, 0.0001F);
  EXPECT_NEAR(sample.neck_x_delta, 0.009F, 0.0001F);
  EXPECT_NEAR(sample.neck_z_delta, 0.012F, 0.0001F);
}

TEST(AnimationCorePosturePoseManifest, TorsoTiltOwnsBodyAndFrameDeltas) {
  auto const sample = Animation::resolve_humanoid_torso_tilt_pose({
      .heading_right = {1.0F, 0.0F, 0.0F},
      .heading_forward = {0.0F, 0.0F, 1.0F},
      .side_tilt = 0.02F,
      .forward_tilt = -0.04F,
  });

  EXPECT_FLOAT_EQ(sample.shoulder_l_x_delta, 0.02F);
  EXPECT_FLOAT_EQ(sample.shoulder_l_z_delta, -0.04F);
  EXPECT_FLOAT_EQ(sample.neck_x_delta, 0.024F);
  EXPECT_FLOAT_EQ(sample.neck_z_delta, -0.048F);
  EXPECT_FLOAT_EQ(sample.head_x_delta, 0.03F);
  EXPECT_FLOAT_EQ(sample.head_z_delta, -0.06F);
  EXPECT_FLOAT_EQ(sample.torso_frame_origin_delta.x, 0.02F);
  EXPECT_FLOAT_EQ(sample.torso_frame_origin_delta.z, -0.04F);
  EXPECT_FLOAT_EQ(sample.head_frame_origin_delta.x, 0.03F);
  EXPECT_FLOAT_EQ(sample.head_frame_origin_delta.z, -0.06F);
}

TEST(AnimationCorePosturePoseManifest, MountedLeanOwnsSeatAxisBodyOffsets) {
  auto const sample = Animation::resolve_mounted_rider_lean_pose({
      .forward_lean = 0.50F,
      .side_lean = -0.50F,
  });

  EXPECT_FLOAT_EQ(sample.shoulder_l_delta.forward, 0.075F);
  EXPECT_FLOAT_EQ(sample.shoulder_l_delta.right, -0.05F);
  EXPECT_FLOAT_EQ(sample.shoulder_r_delta.forward, 0.075F);
  EXPECT_FLOAT_EQ(sample.neck_delta.forward, 0.0675F);
  EXPECT_FLOAT_EQ(sample.neck_delta.right, -0.045F);
  EXPECT_FLOAT_EQ(sample.head_forward_tilt, 0.20F);
  EXPECT_FLOAT_EQ(sample.head_side_tilt, -0.20F);
}

TEST(AnimationCorePosturePoseManifest, MountedChargeOwnsLeanAndCrouch) {
  auto const sample = Animation::resolve_mounted_rider_charge_pose({
      .intensity = 0.40F,
  });

  EXPECT_FLOAT_EQ(sample.shoulder_l_delta.forward, 0.10F);
  EXPECT_FLOAT_EQ(sample.shoulder_l_delta.world_y, -0.032F);
  EXPECT_FLOAT_EQ(sample.neck_delta.forward, 0.085F);
  EXPECT_FLOAT_EQ(sample.neck_delta.world_y, -0.0256F);
}

TEST(AnimationCorePosturePoseManifest, MountedReiningClampsTensionAndLeansBack) {
  auto const sample = Animation::resolve_mounted_rider_reining_pose({
      .left_tension = 0.50F,
      .right_tension = 1.50F,
  });

  EXPECT_FLOAT_EQ(sample.shoulder_l_delta.forward, -0.06F);
  EXPECT_FLOAT_EQ(sample.shoulder_r_delta.forward, -0.06F);
  EXPECT_FLOAT_EQ(sample.neck_delta.forward, -0.054F);
}

TEST(AnimationCorePosturePoseManifest, MountedTorsoSculptOwnsCompressionAndTwist) {
  auto const sample = Animation::resolve_mounted_rider_torso_sculpt_pose({
      .compression = 0.50F,
      .twist = 0.50F,
      .shoulder_dip = -0.50F,
  });

  EXPECT_TRUE(sample.active);
  EXPECT_FLOAT_EQ(sample.shoulder_l_delta.forward, -0.0375F);
  EXPECT_NEAR(sample.shoulder_l_delta.right, -0.01085F, 0.00001F);
  EXPECT_FLOAT_EQ(sample.shoulder_l_delta.up, -0.015F);
  EXPECT_FLOAT_EQ(sample.shoulder_r_delta.forward, -0.0375F);
  EXPECT_NEAR(sample.shoulder_r_delta.right, 0.01085F, 0.00001F);
  EXPECT_FLOAT_EQ(sample.shoulder_r_delta.up, 0.015F);
  EXPECT_FLOAT_EQ(sample.neck_delta.forward, -0.020625F);
  EXPECT_FLOAT_EQ(sample.neck_delta.up, 0.0048F);
  EXPECT_FLOAT_EQ(sample.head_delta.forward, -0.020625F);
  EXPECT_FLOAT_EQ(sample.head_delta.up, 0.0048F);
}

TEST(AnimationCoreAmbientPoseManifest, BlinksAreStaggeredAndIndependentOfPlaybackRate) {
  for (std::uint32_t seed : {0U, 17U, 48U, 12345U}) {
    std::array<float, 1200> sampled{};
    int closed_frames = 0;
    for (std::size_t i = 0; i < sampled.size(); ++i) {
      float const t = static_cast<float>(i) / 60.0F;
      float const lid = Animation::humanoid_blink(t, seed);
      EXPECT_GE(lid, 0.0F);
      EXPECT_LE(lid, 1.0F);
      if (lid > 0.95F) {
        ++closed_frames;
      }
      sampled[i] = lid;
    }
    EXPECT_GT(closed_frames, 3);
    EXPECT_LT(closed_frames, 30);
    for (int i = 299; i >= 0; --i) {
      EXPECT_FLOAT_EQ(Animation::humanoid_blink(static_cast<float>(i) / 15.0F, seed),
                      sampled[i * 4]);
    }
  }
}

TEST(AnimationCoreAmbientPoseManifest, PlantingTheFlagComesBeforeAnyIdle) {
  auto const rally = Animation::resolve_humanoid_ambient_selection({
      .flag_rally_active = true,
      .flag_rally_phase = -0.25F,
      .attacking = true,
      .seed = 0U,
      .idle_duration = 5.40F,
  });
  EXPECT_TRUE(rally.sample.active);
  EXPECT_EQ(rally.sample.type, Animation::HumanoidAmbientIdle::PlantFlag);
  EXPECT_FLOAT_EQ(rally.sample.phase, 0.0F);
  EXPECT_FLOAT_EQ(rally.sample.blend, 1.0F);
}

TEST(AnimationCoreAmbientPoseManifest, SelectionSuppressesAmbientWhileBusy) {
  using Inputs = Animation::HumanoidAmbientSelectionInputs;
  struct Case {
    const char* name;
    void (*apply)(Inputs&);
  };
  constexpr std::array<Case, 11> cases{{
      {"gathering or ordered",
       [](Inputs& in) {
         in.has_orders = true;
       }},
      {"in formation",
       [](Inputs& in) {
         in.in_formation = true;
       }},
      {"scripted",
       [](Inputs& in) {
         in.scripted = true;
       }},
      {"moving",
       [](Inputs& in) {
         in.has_locomotion = true;
       }},
      {"attacking",
       [](Inputs& in) {
         in.attacking = true;
       }},
      {"hold mode",
       [](Inputs& in) {
         in.in_hold_mode = true;
       }},
      {"guarding",
       [](Inputs& in) {
         in.guarding = true;
       }},
      {"constructing",
       [](Inputs& in) {
         in.constructing = true;
       }},
      {"healing",
       [](Inputs& in) {
         in.healing = true;
       }},
      {"dying",
       [](Inputs& in) {
         in.dying = true;
       }},
      {"routing",
       [](Inputs& in) {
         in.routing = true;
       }},
  }};

  for (auto const& c : cases) {
    Inputs inputs{};
    inputs.seed = 0U;
    inputs.idle_duration = 60.0F;
    inputs.sample_time = 60.0F;
    c.apply(inputs);
    for (bool mounted : {false, true}) {
      inputs.mounted = mounted;
      inputs.ambient_state.initialized = true;
      EXPECT_FALSE(Animation::humanoid_ambient_eligible(inputs)) << c.name;
      EXPECT_FALSE(Animation::resolve_humanoid_ambient_selection(inputs).sample.active)
          << c.name;
    }
  }

  Inputs resting{};
  resting.seed = 0U;
  resting.idle_duration = 60.0F;
  resting.sample_time = 60.0F;
  EXPECT_TRUE(Animation::humanoid_ambient_eligible(resting));
}

TEST(AnimationCoreAmbientPoseManifest, GestureTimingSurvivesTicksAcrossFadeBoundaries) {
  using Stage = Animation::HumanoidAmbientStage;
  // What rounding adds up to over three seconds of ticks.
  constexpr float k_rounding = 1.0e-4F;
  auto const play = [](int fps) {
    Animation::HumanoidAmbientTickInputs inputs{
        .previous = {.cooldown = 0.125F, .initialized = true},
        .eligible = true,
        .seed = 42U,
    };
    // The first quarter second spans settling, cooldown and the first 1/16 s
    // of the gesture. Each later sample should land on the same clip clock.
    for (int frame = 1; frame <= 3 * fps + fps / 4; ++frame) {
      inputs.sample_time = static_cast<float>(frame) / static_cast<float>(fps);
      inputs.idle_duration =
          Animation::k_ambient_min_idle_duration + inputs.sample_time - 0.0625F;
      auto const tick = Animation::resolve_humanoid_ambient_tick(inputs);
      inputs.previous = tick.state;
      if (frame == fps / 4) {
        EXPECT_EQ(tick.state.stage, Stage::BlendIn);
        EXPECT_NEAR(tick.sample.blend,
                    0.0625F / Animation::k_ambient_blend_in_duration,
                    k_rounding);
      }
      if (frame == 3 * fps) {
        EXPECT_EQ(tick.state.stage, Stage::BlendOut);
        EXPECT_NEAR(tick.sample.blend,
                    0.1875F / Animation::k_ambient_blend_out_duration,
                    k_rounding);
      }
    }
    EXPECT_EQ(inputs.previous.stage, Stage::Dormant);
    EXPECT_EQ(inputs.previous.play_count, 1U);
    return inputs.previous.cooldown;
  };
  EXPECT_NEAR(play(4), play(60), k_rounding);
}

TEST(AnimationCoreAmbientPoseManifest, TickSurvivesTimeJumpsWithoutTeleporting) {

  auto const first = Animation::resolve_humanoid_ambient_tick({
      .sample_time = 10.0F,
      .eligible = true,
      .seed = 5U,
      .idle_duration = 10.0F,
  });
  auto const jumped = Animation::resolve_humanoid_ambient_tick({
      .previous = first.state,
      .sample_time = 510.0F,
      .eligible = true,
      .seed = 5U,
      .idle_duration = 510.0F,
  });

  EXPECT_LE(jumped.state.blend,
            Animation::k_ambient_max_step / Animation::k_ambient_blend_in_duration +
                1.0e-4F);
  EXPECT_LE(jumped.state.clip_phase,
            Animation::k_ambient_max_step / Animation::k_ambient_clip_duration +
                1.0e-4F);
}

TEST(AnimationCoreAmbientPoseManifest, SitDownOwnsCrouchAndFootSpread) {
  auto const sample = Animation::resolve_humanoid_ambient_pose({
      .type = Animation::HumanoidAmbientIdle::SitDown,
      .phase = 0.50F,
  });

  EXPECT_FLOAT_EQ(sample.pelvis_y_delta, -0.18F);
  EXPECT_FLOAT_EQ(sample.shoulder_l_y_delta, -0.126F);
  EXPECT_FLOAT_EQ(sample.neck_y_delta, -0.1116F);
  EXPECT_FLOAT_EQ(sample.head_z_delta, 0.025F);
  EXPECT_FLOAT_EQ(sample.knee_l_z_delta, 0.09F);
  EXPECT_FLOAT_EQ(sample.foot_l_x_delta, -0.025F);
  EXPECT_FLOAT_EQ(sample.foot_r_x_delta, 0.025F);
}

TEST(AnimationCoreAmbientPoseManifest, RaiseWeaponOwnsHandAndHeadDeltas) {
  auto const sample = Animation::resolve_humanoid_ambient_pose({
      .type = Animation::HumanoidAmbientIdle::RaiseWeapon,
      .phase = 0.50F,
  });

  EXPECT_FLOAT_EQ(sample.hand_r_y_delta, 0.28F);
  EXPECT_FLOAT_EQ(sample.elbow_r_y_delta, 0.154F);
  EXPECT_NEAR(sample.hand_r_x_delta, 0.0F, 0.0001F);
  EXPECT_FLOAT_EQ(sample.hand_r_z_delta, -0.06F);
  EXPECT_FLOAT_EQ(sample.hand_l_y_delta, 0.07F);
  EXPECT_FLOAT_EQ(sample.head_y_delta, 0.018F);
  EXPECT_FLOAT_EQ(sample.head_z_delta, -0.035F);
}

TEST(AnimationCoreAmbientPoseManifest, JumpScalesWithAirborneState) {
  auto const grounded = Animation::resolve_humanoid_ambient_pose({
      .type = Animation::HumanoidAmbientIdle::Jump,
      .phase = 0.46F,
      .airborne = false,
  });
  auto const airborne = Animation::resolve_humanoid_ambient_pose({
      .type = Animation::HumanoidAmbientIdle::Jump,
      .phase = 0.46F,
      .airborne = true,
  });

  EXPECT_NEAR(grounded.pelvis_y_delta, 0.083F, 0.0001F);
  EXPECT_NEAR(grounded.foot_l_y_delta, 0.0595F, 0.0001F);
  EXPECT_NEAR(grounded.hand_r_y_delta, 0.0225F, 0.0001F);
  EXPECT_GT(airborne.pelvis_y_delta, grounded.pelvis_y_delta);
  EXPECT_GT(airborne.foot_l_y_delta, grounded.foot_l_y_delta);
  EXPECT_GT(airborne.hand_r_y_delta, grounded.hand_r_y_delta);
}

TEST(AnimationCoreAmbientPoseManifest, PlantFlagRaisesAndPointsTheSword) {

  auto const raised = Animation::resolve_humanoid_ambient_pose({
      .type = Animation::HumanoidAmbientIdle::PlantFlag,
      .phase = 0.48F,
  });
  EXPECT_GT(raised.hand_r_y_delta, 0.45F) << "sword arm should be driven high";
  EXPECT_GT(raised.elbow_r_y_delta, 0.20F);
  EXPECT_GT(raised.shoulder_r_y_delta, 0.0F);

  auto const pointing = Animation::resolve_humanoid_ambient_pose({
      .type = Animation::HumanoidAmbientIdle::PlantFlag,
      .phase = 0.82F,
  });
  EXPECT_GT(pointing.hand_r_z_delta, 0.30F) << "the point should reach forward";
  EXPECT_GT(pointing.hand_r_z_delta, raised.hand_r_z_delta);
  EXPECT_GT(pointing.head_z_delta, raised.head_z_delta)
      << "head follows the sword so the point reads as an order";
  EXPECT_GT(pointing.foot_r_z_delta, 0.0F) << "weight steps into the point";

  EXPECT_LT(pointing.hand_l_z_delta, 0.0F);
  EXPECT_LT(pointing.hand_l_x_delta, 0.0F);

  auto const planted = Animation::resolve_humanoid_ambient_pose({
      .type = Animation::HumanoidAmbientIdle::PlantFlag,
      .phase = 0.91F,
  });
  EXPECT_LT(planted.hand_r_y_delta, pointing.hand_r_y_delta);
  EXPECT_LT(planted.pelvis_y_delta, 0.0F);
}

TEST(AnimationCoreMountedPoseManifest, IdleRestOwnsMountedHandTargets) {
  auto const sample = Animation::resolve_mounted_rider_hand_pose({
      .kind = Animation::MountedRiderHandPoseKind::IdleRest,
  });

  EXPECT_TRUE(sample.left.active);
  EXPECT_TRUE(sample.right.active);
  EXPECT_FALSE(sample.left.uses_rein);
  EXPECT_EQ(sample.left.anchor, Animation::MountedHandAnchor::Seat);
  EXPECT_FLOAT_EQ(sample.left.offset.forward, 0.12F);
  EXPECT_FLOAT_EQ(sample.left.offset.right, -0.14F);
  EXPECT_FLOAT_EQ(sample.right.offset.right, 0.14F);
  EXPECT_FLOAT_EQ(sample.left.elbow.y_bias, -0.05F);
  EXPECT_STREQ(sample.debug_label, "riding_idle");
}

TEST(AnimationCoreMountedPoseManifest, ReinHoldClampsControlsAndOwnsElbowProfile) {
  auto const sample = Animation::resolve_mounted_rider_hand_pose({
      .kind = Animation::MountedRiderHandPoseKind::ReinHold,
      .left_rein_slack = -0.50F,
      .right_rein_slack = 1.50F,
      .left_rein_tension = 1.25F,
      .right_rein_tension = -0.25F,
  });

  EXPECT_TRUE(sample.left.uses_rein);
  EXPECT_TRUE(sample.right.uses_rein);
  EXPECT_FLOAT_EQ(sample.left.rein_slack, 0.0F);
  EXPECT_FLOAT_EQ(sample.right.rein_slack, 1.0F);
  EXPECT_FLOAT_EQ(sample.left.rein_tension, 1.0F);
  EXPECT_FLOAT_EQ(sample.right.rein_tension, 0.0F);
  EXPECT_FLOAT_EQ(sample.left.elbow.along_frac, 0.45F);
  EXPECT_FLOAT_EQ(sample.left.elbow.lateral_offset, 0.12F);
  EXPECT_FLOAT_EQ(sample.left.elbow.y_bias, -0.08F);
}

TEST(AnimationCoreMountedPoseManifest, StowedShieldAndSwordIdleScaleFromMountDims) {
  auto const shield = Animation::resolve_mounted_rider_hand_pose({
      .kind = Animation::MountedRiderHandPoseKind::ShieldStowed,
      .body_length = 2.0F,
      .body_width = 0.60F,
      .saddle_thickness = 0.20F,
  });
  EXPECT_TRUE(shield.left.active);
  EXPECT_FALSE(shield.right.active);
  EXPECT_EQ(shield.left.anchor, Animation::MountedHandAnchor::Seat);
  EXPECT_FLOAT_EQ(shield.left.offset.forward, -0.10F);
  EXPECT_FLOAT_EQ(shield.left.offset.right, -0.33F);
  EXPECT_FLOAT_EQ(shield.left.offset.up, 0.10F);
  EXPECT_FLOAT_EQ(shield.left.elbow.along_frac, 0.42F);

  auto const sword = Animation::resolve_mounted_rider_hand_pose({
      .kind = Animation::MountedRiderHandPoseKind::SwordIdle,
      .body_length = 2.0F,
      .body_width = 0.60F,
      .body_height = 1.20F,
      .saddle_thickness = 0.20F,
  });
  EXPECT_FALSE(sword.left.active);
  EXPECT_TRUE(sword.right.active);
  EXPECT_EQ(sword.right.anchor, Animation::MountedHandAnchor::RightShoulder);
  EXPECT_FLOAT_EQ(sword.right.offset.forward, 0.44F);
  EXPECT_FLOAT_EQ(sword.right.offset.right, 0.54F);
  EXPECT_FLOAT_EQ(sword.right.offset.up, 0.092F);
  EXPECT_FLOAT_EQ(sword.right.elbow.lateral_offset, 0.24F);
}

TEST(AnimationCoreMountedPoseManifest, PosePlanOwnsSeatBiasAndReinClaims) {
  auto const forward = Animation::resolve_mounted_rider_pose_plan({
      .seat_pose = Animation::MountedSeatPoseKind::Forward,
      .forward_bias = 0.10F,
  });
  EXPECT_FLOAT_EQ(forward.forward_bias, 0.45F);
  EXPECT_TRUE(forward.apply_left_rein);
  EXPECT_TRUE(forward.apply_right_rein);

  auto const defensive = Animation::resolve_mounted_rider_pose_plan({
      .seat_pose = Animation::MountedSeatPoseKind::Defensive,
      .forward_bias = 0.10F,
  });
  EXPECT_FLOAT_EQ(defensive.forward_bias, -0.10F);

  auto const spear = Animation::resolve_mounted_rider_pose_plan({
      .weapon_pose = Animation::MountedWeaponPoseKind::SpearThrust,
  });
  EXPECT_TRUE(spear.weapon_claims_left_hand);
  EXPECT_TRUE(spear.weapon_claims_right_hand);
  EXPECT_FALSE(spear.apply_left_rein);
  EXPECT_FALSE(spear.apply_right_rein);
}

TEST(AnimationCoreMountedPoseManifest, PosePlanKeepsShieldHandForSwordStrike) {
  auto const sword_and_shield = Animation::resolve_mounted_rider_pose_plan({
      .weapon_pose = Animation::MountedWeaponPoseKind::SwordStrike,
      .shield_pose = Animation::MountedShieldPoseKind::Guard,
  });

  EXPECT_TRUE(sword_and_shield.shield_claims_left_hand);
  EXPECT_TRUE(sword_and_shield.weapon_claims_right_hand);
  EXPECT_FALSE(sword_and_shield.weapon_claims_left_hand);
  EXPECT_FALSE(sword_and_shield.apply_left_rein);
  EXPECT_FALSE(sword_and_shield.apply_right_rein);
  EXPECT_TRUE(sword_and_shield.sword_strike_keeps_left_hand);

  auto const sword_only = Animation::resolve_mounted_rider_pose_plan({
      .weapon_pose = Animation::MountedWeaponPoseKind::SwordStrike,
  });
  EXPECT_TRUE(sword_only.apply_left_rein);
  EXPECT_FALSE(sword_only.apply_right_rein);
  EXPECT_FALSE(sword_only.sword_strike_keeps_left_hand);
}

TEST(AnimationCoreAttackPoseManifest, MountedSpearThrustCouchesBeforeStrike) {
  auto const sample = Animation::resolve_mounted_spear_thrust_pose({
      .attack_phase = 0.10F,
  });

  EXPECT_LT(sample.right_hand.forward, 0.12F);
  EXPECT_GT(sample.right_hand.right, 0.20F)
      << "the spear hand rides on the horse's right side, clear of its neck";
  EXPECT_LT(sample.left_hand.right, 0.0F) << "the left hand stays on the reins";
  EXPECT_GT(sample.spear_direction.forward, 0.9F);
  EXPECT_GT(sample.torso_compression, 0.0F);
  EXPECT_GT(sample.forward_lean, 0.0F);
  EXPECT_STREQ(sample.debug_label, "spear_couch");
}

TEST(AnimationCoreAttackPoseManifest, MountedSpearThrustDrivesForwardAtImpact) {
  auto const sample = Animation::resolve_mounted_spear_thrust_pose({
      .attack_phase = 0.55F,
  });

  EXPECT_GT(sample.right_hand.forward, 0.46F);
  EXPECT_LT(sample.right_hand.forward, 0.53F);
  EXPECT_GT(sample.right_hand.right, 0.15F);
  EXPECT_LT(sample.right_hand.up, 0.05F);
  EXPECT_LT(sample.spear_direction.up, -0.25F) << "the point drives down at infantry";
  EXPECT_GT(sample.spear_direction.right, 0.0F) << "the shaft must clear the horse";
  EXPECT_FLOAT_EQ(sample.forward_lean, 0.14F);
  EXPECT_FLOAT_EQ(sample.torso_twist, 0.05F);
  EXPECT_FLOAT_EQ(sample.shoulder_drop, 0.04F);
  EXPECT_FLOAT_EQ(sample.head_forward_tilt, 0.30F);
  EXPECT_STREQ(sample.debug_label, "spear_extend");
}

TEST(AnimationCoreAttackPoseManifest, MountedSpearPiercesForwardAndDownWithoutSweep) {
  auto const couch = Animation::resolve_mounted_spear_thrust_pose({
      .attack_phase = 0.25F,
  });
  auto const pierce = Animation::resolve_mounted_spear_thrust_pose({
      .attack_phase = 0.60F,
  });

  EXPECT_GT(pierce.right_hand.forward, couch.right_hand.forward + 0.38F);
  EXPECT_LT(pierce.right_hand.up, couch.right_hand.up - 0.08F);
  EXPECT_LT(std::abs(pierce.right_hand.right - couch.right_hand.right), 0.10F);
  EXPECT_LT(pierce.spear_direction.up, couch.spear_direction.up - 0.2F);
  EXPECT_LT(std::abs(pierce.spear_direction.right - couch.spear_direction.right),
            0.10F);
}

TEST(AnimationCoreAttackPoseManifest, MountedSpearThrustRecoversToGuard) {
  auto const recovered = Animation::resolve_mounted_spear_thrust_pose({
      .attack_phase = 1.0F,
  });
  auto const start = Animation::resolve_mounted_spear_thrust_pose({
      .attack_phase = 0.0F,
  });

  EXPECT_FLOAT_EQ(recovered.right_hand.forward, start.right_hand.forward);
  EXPECT_FLOAT_EQ(recovered.right_hand.right, start.right_hand.right);
  EXPECT_FLOAT_EQ(recovered.right_hand.up, start.right_hand.up);
  EXPECT_FLOAT_EQ(recovered.spear_direction.up, start.spear_direction.up);
  EXPECT_NEAR(recovered.forward_lean, 0.0F, 0.0001F);
  EXPECT_NEAR(recovered.torso_twist, 0.0F, 0.0001F);
  EXPECT_NEAR(recovered.shoulder_drop, 0.0F, 0.0001F);
  EXPECT_FLOAT_EQ(recovered.head_forward_tilt, 0.0F);
  EXPECT_STREQ(recovered.debug_label, "spear_recover");
}

TEST(AnimationCoreAttackPoseManifest, MountedSwordStrikeChambers) {
  auto const sample = Animation::resolve_mounted_sword_strike_pose({
      .attack_phase = 0.11F,
  });

  EXPECT_NEAR(sample.right_hand.forward, 0.095F, 0.0001F);
  EXPECT_NEAR(sample.right_hand.right, 0.29F, 0.0001F);
  EXPECT_NEAR(sample.right_hand.up, 0.28F, 0.0001F);
  EXPECT_NEAR(sample.torso_twist, -0.025F, 0.0001F);
  EXPECT_NEAR(sample.torso_commit, -0.01F, 0.0001F);
  EXPECT_NEAR(sample.shoulder_dip, 0.02F, 0.0001F);
  EXPECT_FLOAT_EQ(sample.left_hand_up_offset, -0.02F);
  EXPECT_STREQ(sample.debug_label, "sword_chamber");
}

TEST(AnimationCoreAttackPoseManifest, MountedSwordStrikeCommitsBodyAtImpact) {
  auto const sample = Animation::resolve_mounted_sword_strike_pose({
      .attack_phase = 0.55F,
  });

  EXPECT_NEAR(sample.right_hand.forward, 0.27F, 0.0001F);
  EXPECT_NEAR(sample.right_hand.right, 0.48F, 0.0001F);
  EXPECT_NEAR(sample.right_hand.up, 0.35F, 0.0001F);
  EXPECT_NEAR(sample.torso_twist, 0.035F, 0.0001F);
  EXPECT_NEAR(sample.side_lean, 0.055F, 0.0001F);
  EXPECT_NEAR(sample.forward_lean, 0.06F, 0.0001F);
  EXPECT_NEAR(sample.torso_commit, 0.10F, 0.0001F);
  EXPECT_NEAR(sample.counter_lift, 0.05F, 0.0001F);
  EXPECT_NEAR(sample.left_hand_up_offset, -0.045F, 0.0001F);
  // The head is already tracking the cut while the arm is halfway through.
  EXPECT_NEAR(sample.head_forward_tilt, 0.33831F, 0.0001F);
  EXPECT_NEAR(sample.head_side_tilt, 0.12464F, 0.0001F);
  EXPECT_STREQ(sample.debug_label, "sword_strike");
}

TEST(AnimationCoreAttackPoseManifest, MountedSwordStrikeRecoversToRest) {
  auto const sample = Animation::resolve_mounted_sword_strike_pose({
      .attack_phase = 1.0F,
  });

  EXPECT_FLOAT_EQ(sample.right_hand.forward, 0.08F);
  EXPECT_FLOAT_EQ(sample.right_hand.right, 0.24F);
  EXPECT_FLOAT_EQ(sample.right_hand.up, 0.12F);
  EXPECT_NEAR(sample.torso_twist, 0.0F, 0.0001F);
  EXPECT_NEAR(sample.side_lean, 0.0F, 0.0001F);
  EXPECT_NEAR(sample.forward_lean, 0.0F, 0.0001F);
  EXPECT_NEAR(sample.torso_commit, 0.0F, 0.0001F);
  EXPECT_NEAR(sample.counter_lift, 0.0F, 0.0001F);
  EXPECT_NEAR(sample.shoulder_dip, 0.0F, 0.0001F);
  EXPECT_FLOAT_EQ(sample.left_hand_up_offset, -0.02F);
  EXPECT_STREQ(sample.debug_label, "sword_recover");
}

TEST(AnimationCoreAttackPoseManifest, MountedSpearGuardExposesGripTargets) {
  auto const overhand = Animation::resolve_mounted_spear_guard_pose({
      .grip = Animation::MountedSpearGuardGrip::Overhand,
  });
  auto const couched = Animation::resolve_mounted_spear_guard_pose({
      .grip = Animation::MountedSpearGuardGrip::Couched,
  });
  auto const two_handed = Animation::resolve_mounted_spear_guard_pose({
      .grip = Animation::MountedSpearGuardGrip::TwoHanded,
  });

  EXPECT_TRUE(overhand.left_hand_uses_rein);
  EXPECT_FLOAT_EQ(overhand.right_hand.up, 0.55F);
  EXPECT_FLOAT_EQ(overhand.left_rein_slack, 0.30F);
  EXPECT_FLOAT_EQ(couched.right_hand.forward, -0.10F);
  EXPECT_FLOAT_EQ(couched.left_rein_tension, 0.20F);
  EXPECT_FALSE(two_handed.left_hand_uses_rein);
  EXPECT_GT(two_handed.left_hand.forward, two_handed.right_hand.forward)
      << "the leading hand sits ahead on the shaft, not beside the rear hand";
  EXPECT_STREQ(two_handed.debug_label, "spear_guard_pose");

  auto const upright = Animation::resolve_mounted_spear_guard_pose({
      .grip = Animation::MountedSpearGuardGrip::Upright,
  });
  EXPECT_TRUE(upright.left_hand_uses_rein);
  EXPECT_GT(upright.spear_direction.up, 0.9F) << "a resting rider shoulders the spear";
  EXPECT_GT(upright.right_hand.right, 0.20F);
  for (auto const& grip : {overhand, couched, two_handed, upright}) {
    EXPECT_GT(grip.spear_direction.forward, 0.0F) << "the point never trails";
  }
}

TEST(AnimationCoreAttackPoseManifest, MountedBowDrawOwnsDrawHandCurve) {
  auto const prepare = Animation::resolve_mounted_bow_draw_pose({
      .draw_phase = 0.15F,
  });
  auto const hold = Animation::resolve_mounted_bow_draw_pose({
      .draw_phase = 0.50F,
  });
  auto const recover = Animation::resolve_mounted_bow_draw_pose({
      .draw_phase = 1.0F,
  });

  auto const ready = Animation::resolve_mounted_bow_draw_pose({0.0F});
  EXPECT_LT(hold.bow_up.x, -0.4F);
  EXPECT_GT(hold.bow_up.y, 0.8F);
  EXPECT_GT(hold.right_hand.z, 0.60F);
  EXPECT_LT(hold.string_fingers.z, 0.05F);
  EXPECT_LT(hold.string_fingers.x, 0.0F);
  EXPECT_GT(prepare.string_fingers.z, hold.string_fingers.z + 0.30F);
  EXPECT_FLOAT_EQ(recover.string_fingers.z, ready.string_fingers.z);
  EXPECT_FLOAT_EQ(recover.right_hand.y, ready.right_hand.y);
  EXPECT_FLOAT_EQ(recover.shoulder_turn, ready.shoulder_turn);
}

TEST(AnimationCoreAttackPoseManifest, MountedWeaponCurvesStayContinuousAndSeated) {
  auto distance = [](Animation::MountedSeatOffset const& a,
                     Animation::MountedSeatOffset const& b) {
    float const forward = a.forward - b.forward;
    float const right = a.right - b.right;
    float const up = a.up - b.up;
    return std::sqrt(forward * forward + right * right + up * up);
  };

  auto hand_distance = [](Animation::PoseVec3 a, Animation::PoseVec3 b) {
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
  };
  auto previous_sword = Animation::resolve_mounted_sword_strike_pose({0.0F});
  auto previous_spear = Animation::resolve_mounted_spear_thrust_pose({0.0F});
  auto previous_bow = Animation::resolve_mounted_bow_draw_pose({0.0F});
  for (int frame = 1; frame <= 100; ++frame) {
    float const phase = static_cast<float>(frame) / 100.0F;
    auto const sword = Animation::resolve_mounted_sword_strike_pose({phase});
    auto const spear = Animation::resolve_mounted_spear_thrust_pose({phase});
    auto const bow = Animation::resolve_mounted_bow_draw_pose({phase});

    EXPECT_LT(distance(previous_sword.right_hand, sword.right_hand), 0.08F)
        << "sword phase=" << phase;
    EXPECT_LT(distance(previous_spear.right_hand, spear.right_hand), 0.08F)
        << "spear phase=" << phase;
    EXPECT_LT(hand_distance(previous_bow.string_fingers, bow.string_fingers), 0.055F)
        << "string phase=" << phase;
    EXPECT_LT(hand_distance(previous_bow.right_hand, bow.right_hand), 0.035F)
        << "bow phase=" << phase;
    EXPECT_GT(sword.right_hand.up, 0.05F) << "sword phase=" << phase;
    EXPECT_LT(spear.right_hand.forward, 0.80F) << "spear phase=" << phase;
    EXPECT_GT(bow.string_fingers.y, -0.15F) << "bow phase=" << phase;
    EXPECT_GT(bow.right_hand.y, -0.15F) << "bow phase=" << phase;

    previous_sword = sword;
    previous_spear = spear;
    previous_bow = bow;
  }
}

TEST(AnimationCoreAttackPoseManifest, MountedShieldDefenseOwnsRaisedAndRestPose) {
  auto const rest = Animation::resolve_mounted_shield_defense_pose({
      .raised = false,
  });
  auto const raised = Animation::resolve_mounted_shield_defense_pose({
      .raised = true,
  });

  EXPECT_FLOAT_EQ(rest.left_hand.forward, 0.16F);
  EXPECT_FLOAT_EQ(rest.left_hand.right, -0.27F);
  EXPECT_FLOAT_EQ(rest.right_rein_slack, 0.30F);
  EXPECT_FLOAT_EQ(rest.right_rein_tension, 0.25F);
  EXPECT_GT(raised.left_hand.up, rest.left_hand.up + 0.10F);
  EXPECT_GT(raised.left_hand.forward, rest.left_hand.forward);
  EXPECT_LT(raised.left_hand.right, rest.left_hand.right);
  EXPECT_FLOAT_EQ(raised.right_rein_slack, 0.15F);
  EXPECT_FLOAT_EQ(raised.right_rein_tension, 0.45F);
  EXPECT_STREQ(raised.debug_label, "shield_defense");
}

} // namespace
