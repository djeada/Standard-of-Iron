#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>

#include "animation/attack_pose_manifest.h"
#include "animation/locomotion_manifest.h"
#include "animation/pose_curve.h"
#include "animation/selection_manifest.h"
#include "animation/traversal_manifest.h"

namespace {

using namespace Animation;

TEST(AnimationMotion, CurveRespectsUnevenTimingClampedEndsAndHolds) {
  struct Key {
    float phase;
    float value;
  };
  constexpr std::array keys{Key{0.0F, 0.0F},
                            Key{0.2F, 2.0F},
                            Key{0.7F, 7.0F},
                            Key{0.8F, 7.0F},
                            Key{1.0F, -2.0F}};
  auto const at = [&](float phase) {
    return sample_pose_channel(keys, phase, [](const Key& k) { return k.value; });
  };
  EXPECT_FLOAT_EQ(at(-0.2F), 0.0F);
  EXPECT_FLOAT_EQ(at(0.1F), 0.75F);
  EXPECT_NEAR(at(0.45F), 5.125F, 1.0e-5F);
  EXPECT_FLOAT_EQ(at(0.75F), 7.0F);
  EXPECT_FLOAT_EQ(at(1.2F), -2.0F);
}

TEST(AnimationMotion, MountMirrorsTheTurnTheRootAndTheSupportingLimbs) {
  constexpr auto left = TraversalMove::MountLeft;
  constexpr auto right = TraversalMove::MountRight;
  auto const l = traversal_holds(left);
  auto const r = traversal_holds(right);
  ASSERT_FALSE(l.empty());
  ASSERT_EQ(l.size(), r.size());
  for (std::size_t i = 0; i < l.size(); ++i) {
    EXPECT_NE(l[i].limb, r[i].limb);
    EXPECT_FLOAT_EQ(l[i].from, r[i].from);
    EXPECT_FLOAT_EQ(l[i].to, r[i].to);
    EXPECT_FLOAT_EQ(l[i].at.x, -r[i].at.x);
  }
  for (float phase : {0.0F, 0.24F, 0.51F, 0.77F, 1.0F}) {
    EXPECT_FLOAT_EQ(traversal_turn(left, phase), -traversal_turn(right, phase));
    EXPECT_FLOAT_EQ(traversal_path(left, phase).x, -traversal_path(right, phase).x);
    auto const a = resolve_traversal_pose(left, phase);
    auto const b = resolve_traversal_pose(right, phase);
    EXPECT_NEAR(a.hand_l.x, -b.hand_r.x, 1.0e-5F);
    EXPECT_NEAR(a.foot_r.y, b.foot_l.y, 1.0e-5F);
    EXPECT_NEAR(a.foot_pitch_l, b.foot_pitch_r, 1.0e-5F);
  }
}

TEST(AnimationMotion, WallRunTransitionsIntoClimbAtTheSameHold) {
  auto const run = traversal_path(TraversalMove::WallRun, 1.0F);
  auto const climb = traversal_path(TraversalMove::Climb, 0.0F);
  EXPECT_FLOAT_EQ(run.y, climb.y);
  EXPECT_FLOAT_EQ(run.z, climb.z);
  EXPECT_NEAR(traversal_rise(TraversalMove::Climb), 1.46F, 1.0e-5F);
  EXPECT_TRUE(traversal_holds(TraversalMove::None).empty());
  EXPECT_TRUE(traversal_holds(TraversalMove::Count).empty());
}

TEST(AnimationMotion, BowStrikeUsesTheAxisToPlaceTheSupportingHand) {
  for (std::uint8_t variant = 0; variant < 3; ++variant) {
    for (float phase : {0.0F, 0.12F, 0.30F, 0.41F, 0.50F, 0.66F, 0.93F, 1.0F}) {
      auto const sample = resolve_humanoid_weapon_attack_pose(
          {HumanoidWeaponAttackKind::BowMeleeStrike, phase, variant});
      ASSERT_TRUE(sample.has_blade_direction);
      auto const axis = sample.blade_direction;
      EXPECT_NEAR(std::hypot(axis.x, axis.y, axis.z), 1.0F, 1.0e-5F);
      EXPECT_NEAR(sample.right_hand.x - sample.left_hand.x, 0.30F * axis.x, 1.0e-5F);
      EXPECT_NEAR(sample.right_hand.y - sample.left_hand.y, 0.30F * axis.y, 1.0e-5F);
      EXPECT_NEAR(sample.right_hand.z - sample.left_hand.z, 0.30F * axis.z, 1.0e-5F);
    }
  }
}

TEST(AnimationMotion, PunchAndBowCommitDifferentFeetAtContact) {
  auto const jab = resolve_humanoid_weapon_attack_pose(
      {HumanoidWeaponAttackKind::BasicMeleeStrike, 0.50F});
  EXPECT_FLOAT_EQ(jab.left_hand.z, 0.735F);
  EXPECT_FLOAT_EQ(jab.foot_l_z_delta, 0.130F);
  EXPECT_FLOAT_EQ(jab.foot_r_z_delta, -0.045F);
  auto const bow = resolve_humanoid_weapon_attack_pose(
      {HumanoidWeaponAttackKind::BowMeleeStrike, 0.50F});
  EXPECT_FLOAT_EQ(bow.foot_l_z_delta, 0.0F);
  EXPECT_FLOAT_EQ(bow.foot_r_z_delta, 0.10F);
}

TEST(AnimationMotion, MountedWeaponsSwitchAtTheAuthoredBoundaries) {
  EXPECT_STREQ(resolve_mounted_sword_strike_pose({0.42F}).debug_label, "sword_strike");
  EXPECT_STREQ(resolve_mounted_sword_strike_pose({0.84F}).debug_label, "sword_recover");
  EXPECT_STREQ(resolve_mounted_spear_thrust_pose({0.20F}).debug_label, "spear_tension");
  auto const contact = resolve_mounted_spear_thrust_pose({0.44F});
  EXPECT_STREQ(contact.debug_label, "spear_extend");
  EXPECT_FLOAT_EQ(contact.spear_direction.up, -0.30F);
  EXPECT_FLOAT_EQ(contact.right_hand.forward, 0.49F);
  auto const guard =
      resolve_mounted_spear_guard_pose({MountedSpearGuardGrip::TwoHanded});
  EXPECT_FALSE(guard.left_hand_uses_rein);
  EXPECT_FLOAT_EQ(guard.left_hand.forward, 0.30F);
}

TEST(AnimationMotion, ToolImpactsAndCrewLiftsRetainTheirOwnGrip) {
  using Kind = HumanoidConstructionPoseKind;
  auto const hammer = resolve_humanoid_construction_pose({Kind::Hammer, 0.56F});
  EXPECT_FLOAT_EQ(hammer.right_hand.z, 0.50F);
  EXPECT_FLOAT_EQ(hammer.left_hand.z, 0.465F);
  auto const kneel = resolve_humanoid_construction_pose({Kind::KneelingChisel, 0.58F});
  EXPECT_FLOAT_EQ(kneel.right_hand.z, 0.58F);
  EXPECT_FLOAT_EQ(kneel.foot_r_z_delta, 0.0F);
  auto const heave = resolve_humanoid_construction_pose({Kind::CrewHeave, 0.52F});
  EXPECT_TRUE(heave.use_two_handed_grip);
  EXPECT_FLOAT_EQ(heave.grip_center.z, 0.24F);
  EXPECT_FLOAT_EQ(heave.hand_separation, 0.24F);
}

auto running() -> HumanoidLocomotionInputs {
  HumanoidLocomotionInputs inputs{};
  inputs.movement_state = MovementState::Run;
  inputs.motion_state = HumanoidMotionState::Run;
  inputs.speed = 12.0F;
  inputs.sample_time = 0.038F;
  inputs.has_persistent_state = true;
  inputs.allow_persistent_update = true;
  return inputs;
}

TEST(AnimationMotion, SprintRetimingDoesNotAccumulateInTheClock) {
  auto inputs = running();
  for (int i = 1; i < 13; ++i) {
    auto const sample = resolve_humanoid_locomotion_sample(inputs);
    ASSERT_TRUE(sample.write_persistent_state);
    float const phase_error =
        std::remainder(sample.persistent.phase - 0.1F * static_cast<float>(i), 1.0F);
    EXPECT_NEAR(phase_error, 0.0F, 1.0e-5F);
    if (i == 1) {
      EXPECT_GT(sample.cycle_phase, sample.persistent.phase);
    }
    inputs.previous = sample.persistent;
    inputs.sample_time += 0.038F;
  }
}

TEST(AnimationMotion, SameFrameAndReadOnlyRewindLeaveHistoryUntouched) {
  auto inputs = running();
  inputs.previous = resolve_humanoid_locomotion_sample(inputs).persistent;
  auto const repeat = resolve_humanoid_locomotion_sample(inputs);
  EXPECT_FALSE(repeat.write_persistent_state);
  EXPECT_FLOAT_EQ(repeat.persistent.phase, inputs.previous.phase);
  inputs.sample_time = 0.0F;
  inputs.allow_persistent_update = false;
  auto const preview = resolve_humanoid_locomotion_sample(inputs);
  EXPECT_FALSE(preview.write_persistent_state);
  EXPECT_TRUE(preview.previous_seen_initialized);
  EXPECT_FLOAT_EQ(preview.persistent.last_sample_time,
                  inputs.previous.last_sample_time);
  inputs.allow_persistent_update = true;
  auto const rewind = resolve_humanoid_locomotion_sample(inputs);
  EXPECT_TRUE(rewind.write_persistent_state);
  EXPECT_FALSE(rewind.previous_seen_initialized);
  EXPECT_FLOAT_EQ(rewind.persistent.phase, 0.0F);
}

TEST(AnimationMotion, RepeatedDrawsPreserveTheFilteredStride) {
  auto inputs = running();
  inputs.movement_state = MovementState::Walk;
  inputs.motion_state = HumanoidMotionState::Walk;
  inputs.speed = 2.2F;
  inputs.previous = resolve_humanoid_locomotion_sample(inputs).persistent;
  inputs.movement_state = MovementState::Run;
  inputs.motion_state = HumanoidMotionState::Run;
  inputs.speed = 12.0F;
  inputs.locomotion_direction_x = 1.0F;
  inputs.sample_time += 1.0F / 60.0F;
  auto const turning = resolve_humanoid_locomotion_sample(inputs);
  ASSERT_GT(turning.run_presence, 0.0F);
  ASSERT_LT(turning.run_presence, 1.0F);

  inputs.previous = turning.persistent;
  for (bool persist : {false, true}) {
    inputs.allow_persistent_update = persist;
    auto const repeat = resolve_humanoid_locomotion_sample(inputs);
    EXPECT_FALSE(repeat.write_persistent_state);
    EXPECT_FLOAT_EQ(repeat.run_presence, turning.run_presence);
    EXPECT_FLOAT_EQ(repeat.turn_amount, turning.turn_amount);
    EXPECT_FLOAT_EQ(repeat.cycle_time, turning.cycle_time);
    EXPECT_FLOAT_EQ(repeat.cycle_phase, turning.cycle_phase);
    EXPECT_FLOAT_EQ(repeat.acceleration, turning.acceleration);
  }

  inputs.sample_time += 0.00005F;
  auto const next = resolve_humanoid_locomotion_sample(inputs);
  EXPECT_GT(next.run_presence, turning.run_presence);
  EXPECT_NEAR(next.run_presence, turning.run_presence, 0.001F);
}

TEST(AnimationMotion, FirstStepOutOfIdleBuildsCadenceOverTheFrame) {
  HumanoidLocomotionInputs inputs{.has_persistent_state = true,
                                  .allow_persistent_update = true};
  inputs.previous = resolve_humanoid_locomotion_sample(inputs).persistent;
  inputs.movement_state = MovementState::Walk;
  inputs.motion_state = HumanoidMotionState::Walk;
  inputs.speed = 1.6F;
  inputs.sample_time = 1.0F / 120.0F;
  auto const step = resolve_humanoid_locomotion_sample(inputs);
  float const target = humanoid_walk_cycle_time_for_speed(inputs.speed);
  float const prior = inputs.previous.cycle_time;
  EXPECT_LT(step.cycle_time, prior);
  EXPECT_GT(step.cycle_time, target);
  EXPECT_GT(step.cycle_phase, inputs.sample_time / prior);
  EXPECT_LT(step.cycle_phase, inputs.sample_time / step.cycle_time);
}

TEST(AnimationMotion, TheSameAccelerationCoversTheSameStrideAcrossFrameRates) {
  auto const advance = [](int frames) {
    auto inputs = running();
    inputs.previous = resolve_humanoid_locomotion_sample(
                          {
                              .movement_state = MovementState::Walk,
                              .motion_state = HumanoidMotionState::Walk,
                              .speed = 1.4F,
                              .has_persistent_state = true,
                              .allow_persistent_update = true,
                          })
                          .persistent;
    HumanoidLocomotionSample sample{};
    for (int i = 1; i <= frames; ++i) {
      inputs.sample_time = 0.2F * static_cast<float>(i) / static_cast<float>(frames);
      sample = resolve_humanoid_locomotion_sample(inputs);
      inputs.previous = sample.persistent;
    }
    return sample;
  };
  auto const reference = advance(24);
  for (int frames : {1, 6, 12}) {
    auto const sample = advance(frames);
    EXPECT_NEAR(sample.cycle_time, reference.cycle_time, 1.0e-5F);
    EXPECT_NEAR(sample.cycle_phase, reference.cycle_phase, 1.0e-5F);
    EXPECT_NEAR(sample.run_presence, reference.run_presence, 1.0e-5F);
  }
}

TEST(AnimationMotion, StartsAndStopsFadeTheSameStrideAgainstIdle) {
  for (auto const side : {-1.0F, 0.0F, 1.0F}) {
    auto inputs = running();
    inputs.previous =
        resolve_humanoid_locomotion_sample(
            {.has_persistent_state = true, .allow_persistent_update = true})
            .persistent;
    inputs.speed = 4.7F;
    inputs.locomotion_direction_x = side;
    inputs.locomotion_direction_z = side == 0.0F ? 1.0F : 0.0F;
    auto const stride = side < 0.0F   ? StateId::RunStrafeLeft
                        : side > 0.0F ? StateId::RunStrafeRight
                                      : StateId::Run;
    for (bool stopping : {false, true}) {
      if (stopping) {
        inputs.movement_state = MovementState::Idle;
        inputs.motion_state = HumanoidMotionState::Idle;
        inputs.speed = 0.0F;
      }
      for (int frame = 0; frame < 36; ++frame) {
        SCOPED_TRACE(frame);
        inputs.sample_time += 1.0F / 60.0F;
        auto const sample = resolve_humanoid_locomotion_sample(inputs);
        inputs.previous = sample.persistent;
        auto const mix = resolve_locomotion_crossfade({
            .resolved = state_for_movement(inputs.movement_state),
            .locomotion_presence = sample.locomotion_presence,
            .run_presence = sample.run_presence,
            .lateral_share = sample.turn_amount,
        });
        if (sample.locomotion_presence > 0.02F && sample.locomotion_presence < 0.98F) {
          ASSERT_TRUE(mix.active);
          EXPECT_EQ(mix.primary, stopping ? StateId::Idle : stride);
          EXPECT_EQ(mix.secondary, stopping ? stride : StateId::Idle);
          EXPECT_NEAR(mix.secondary_weight,
                      stopping ? sample.locomotion_presence
                               : 1.0F - sample.locomotion_presence,
                      1.0e-5F);
        }
      }
    }
    EXPECT_FLOAT_EQ(inputs.previous.run_presence, 0.0F);
    EXPECT_FLOAT_EQ(inputs.previous.filtered_turn, 0.0F);
  }
}

TEST(AnimationMotion, RunningPostureFadesWithTheStride) {
  auto const sample = resolve_humanoid_locomotion_variation({
      .blend_from_presence = true,
      .locomotion_presence = 0.25F,
      .run_presence = 1.0F,
  });
  EXPECT_NEAR(sample.walk_speed_multiplier, 1.0625F, 1.0e-5F);
  EXPECT_NEAR(sample.arm_swing_amplitude, 1.03F, 1.0e-5F);
  EXPECT_NEAR(sample.stance_width, 0.99F, 1.0e-5F);
}

TEST(AnimationMotion, BackpedalKeepsItsDirectionThroughTheDeadBandAndFade) {
  auto inputs = running();
  inputs.locomotion_direction_z = -1.0F;
  auto const backward = resolve_humanoid_locomotion_sample(inputs);
  ASSERT_TRUE(backward.reverse_gait);
  inputs.previous = backward.persistent;
  inputs.sample_time += 0.02F;
  inputs.tuning.turn_blend_tau = 0.0001F;
  inputs.locomotion_direction_x = 1.0F;
  inputs.locomotion_direction_z = -0.14F;
  auto const sideways = resolve_humanoid_locomotion_sample(inputs);
  EXPECT_TRUE(sideways.reverse_gait);
  EXPECT_LT(sideways.persistent.phase, backward.persistent.phase);
  inputs.previous = sideways.persistent;
  inputs.sample_time += 0.02F;
  inputs.motion_state = HumanoidMotionState::Idle;
  inputs.movement_state = MovementState::Idle;
  auto const fading = resolve_humanoid_locomotion_sample(inputs);
  EXPECT_TRUE(fading.reverse_gait);
  EXPECT_EQ(fading.state, HumanoidMotionState::Run);
  EXPECT_FLOAT_EQ(fading.cycle_time, sideways.cycle_time);
  inputs.previous = fading.persistent;
  inputs.sample_time += 1.0F;
  auto const idle = resolve_humanoid_locomotion_sample(inputs);
  EXPECT_FALSE(idle.reverse_gait);
  EXPECT_EQ(idle.state, HumanoidMotionState::Idle);
}

TEST(AnimationMotion, OppositeFootRepeatsTheStrideHalfACycleLater) {
  HumanoidLocomotionPoseInputs inputs{};
  inputs.state = HumanoidMotionState::Run;
  inputs.normalized_speed = 1.0F;
  inputs.base_foot_l.x = -0.1F;
  inputs.base_foot_r.x = 0.1F;
  for (float phase : {0.0F, 0.2F, 0.4F, 0.7F}) {
    inputs.cycle_phase = phase;
    auto const a = resolve_humanoid_locomotion_pose(inputs);
    inputs.cycle_phase = phase + 0.5F;
    auto const b = resolve_humanoid_locomotion_pose(inputs);
    ASSERT_TRUE(a.active);
    EXPECT_NEAR(a.foot_l.x, -b.foot_r.x, 1.0e-5F);
    EXPECT_NEAR(a.foot_l.y, b.foot_r.y, 1.0e-5F);
    EXPECT_NEAR(a.foot_l.z, b.foot_r.z, 1.0e-5F);
    EXPECT_NEAR(a.foot_pitch_l, b.foot_pitch_r, 1.0e-5F);
  }
}

} // namespace
