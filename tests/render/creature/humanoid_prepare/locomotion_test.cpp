#include <algorithm>
#include <cmath>
#include <cstddef>
#include <gtest/gtest.h>
#include <numeric>
#include <utility>
#include <vector>

#include "animation/hold_pose_manifest.h"
#include "animation/locomotion_manifest.h"
#include "animation/rig/humanoid_proportions.h"

namespace {

TEST(AnimationCoreLocomotionManifest, BasePoseOwnsProportionsAndSeededAsymmetry) {
  Animation::HumanoidBasePoseInputs inputs{};
  inputs.seed = 0U;
  inputs.height_scale = 1.0F;
  inputs.bulk_scale = 1.20F;
  inputs.stance_width = 1.10F;
  inputs.posture_slump = 0.05F;
  inputs.shoulder_tilt = 0.02F;
  inputs.proportions = {
      .chest_y = 1.10F,
      .ground_y = 0.0F,
      .head_center_y = 1.60F,
      .head_radius = 0.10F,
      .neck_base_y = 1.45F,
      .shoulder_y = 1.35F,
      .shoulder_width = 0.50F,
      .waist_y = 0.80F,
      .foot_y_offset_default = 0.02F,
  };

  auto const first = Animation::resolve_humanoid_base_pose(inputs);
  auto const second = Animation::resolve_humanoid_base_pose(inputs);
  inputs.seed = 1U;
  auto const other_seed = Animation::resolve_humanoid_base_pose(inputs);

  EXPECT_FLOAT_EQ(first.head_radius, 0.10F);
  EXPECT_FLOAT_EQ(first.head_pos.y, 1.60F);
  EXPECT_FLOAT_EQ(first.head_pos.z, 0.014775F);
  EXPECT_FLOAT_EQ(first.neck_base.z, 0.012675F);
  EXPECT_FLOAT_EQ(first.shoulder_l.x, -0.255F);
  EXPECT_FLOAT_EQ(first.shoulder_l.y, 1.37F);
  EXPECT_FLOAT_EQ(first.shoulder_l.z, 0.0255F);
  EXPECT_FLOAT_EQ(first.shoulder_r.x, 0.255F);
  EXPECT_FLOAT_EQ(first.shoulder_r.y, 1.33F);
  EXPECT_FLOAT_EQ(first.pelvis.y, 0.782F);
  EXPECT_FLOAT_EQ(first.pelvis.z, -0.010F);
  EXPECT_FLOAT_EQ(first.foot_y_offset, 0.02F);
  EXPECT_NEAR(first.foot_l.x + first.foot_r.x, 0.0F, 0.000001F);
  EXPECT_NEAR(first.foot_l.z + first.foot_r.z, 0.0F, 0.000001F);
  EXPECT_FLOAT_EQ(first.foot_l.x, second.foot_l.x);
  EXPECT_FLOAT_EQ(first.hand_l.x, second.hand_l.x);
  EXPECT_NE(first.foot_l.z, other_seed.foot_l.z);
  EXPECT_NE(first.hand_l.x, other_seed.hand_l.x);
}

TEST(AnimationCoreLocomotionManifest, LocomotionPoseIsInactiveForIdle) {
  auto const sample = Animation::resolve_humanoid_locomotion_pose({
      .state = Animation::HumanoidMotionState::Idle,
      .base_foot_l = {-0.2F, 0.02F, 0.02F},
      .base_foot_r = {0.2F, 0.02F, -0.02F},
  });

  EXPECT_FALSE(sample.active);
  EXPECT_FLOAT_EQ(sample.pelvis_delta.x, 0.0F);
  EXPECT_FLOAT_EQ(sample.hand_l_delta.z, 0.0F);
}

TEST(AnimationCoreLocomotionManifest, LocomotionPoseOwnsWalkCycleDeltas) {
  Animation::HumanoidLocomotionPoseInputs inputs{};
  inputs.state = Animation::HumanoidMotionState::Walk;
  inputs.normalized_speed = 1.0F;
  inputs.cycle_phase = 0.25F;
  inputs.stride_distance = 2.35F * Animation::humanoid_walk_cycle_time_for_speed(2.35F);
  inputs.locomotion_blend = 1.0F;
  inputs.walk_speed_multiplier = 1.0F;
  inputs.stance_width = 1.0F;
  inputs.arm_swing_amplitude = 1.0F;
  inputs.reference_walk_speed = 2.35F;
  inputs.reference_run_speed = 5.10F;
  inputs.ground_y = 0.0F;
  inputs.foot_y_offset = 0.02F;
  inputs.base_foot_l = {-0.20F, 0.02F, 0.02F};
  inputs.base_foot_r = {0.20F, 0.02F, -0.02F};

  auto const first = Animation::resolve_humanoid_locomotion_pose(inputs);
  auto const second = Animation::resolve_humanoid_locomotion_pose(inputs);

  EXPECT_TRUE(first.active);
  EXPECT_FLOAT_EQ(first.foot_l.x, second.foot_l.x);
  EXPECT_FLOAT_EQ(first.foot_l.z, second.foot_l.z);
  EXPECT_NE(first.foot_l.z, inputs.base_foot_l.z);
  EXPECT_NE(first.foot_r.z, inputs.base_foot_r.z);
  EXPECT_GT(first.pelvis_delta.y, 0.0F);
  EXPECT_NE(first.shoulder_l_delta.z, 0.0F);
  EXPECT_NE(first.hand_l_delta.z, 0.0F);

  float const swing_l = first.hand_l_delta.z - first.shoulder_l_delta.z;
  float const swing_r = first.hand_r_delta.z - first.shoulder_r_delta.z;
  EXPECT_LT(swing_l * swing_r, 0.0F);
  EXPECT_GT(std::abs(swing_l), std::abs(swing_r));
}

TEST(AnimationCoreLocomotionManifest, LocomotionPoseRunDrivesBodyFurtherForward) {
  Animation::HumanoidLocomotionPoseInputs walk{};
  walk.state = Animation::HumanoidMotionState::Walk;
  walk.normalized_speed = 1.0F;
  walk.cycle_phase = 0.25F;
  walk.locomotion_blend = 1.0F;
  walk.walk_speed_multiplier = 1.0F;
  walk.stance_width = 1.0F;
  walk.arm_swing_amplitude = 1.0F;
  walk.reference_walk_speed = 2.35F;
  walk.reference_run_speed = 5.10F;
  walk.ground_y = 0.0F;
  walk.foot_y_offset = 0.02F;
  walk.base_foot_l = {-0.20F, 0.02F, 0.02F};
  walk.base_foot_r = {0.20F, 0.02F, -0.02F};

  auto run = walk;
  run.state = Animation::HumanoidMotionState::Run;
  run.run_blend = 1.0F;

  auto const walk_pose = Animation::resolve_humanoid_locomotion_pose(walk);
  auto const run_pose = Animation::resolve_humanoid_locomotion_pose(run);

  EXPECT_TRUE(walk_pose.active);
  EXPECT_TRUE(run_pose.active);
  EXPECT_GT(run_pose.pelvis_delta.z, walk_pose.pelvis_delta.z);
  EXPECT_GT(run_pose.shoulder_l_delta.z, walk_pose.shoulder_l_delta.z);
  EXPECT_GT(std::abs(run_pose.hand_l_delta.z), std::abs(walk_pose.hand_l_delta.z));
}

TEST(AnimationCoreLocomotionManifest, LocomotionVariationKeepsIdleTuningStable) {
  auto const sample = Animation::resolve_humanoid_locomotion_variation({
      .has_locomotion = false,
      .running = false,
      .walk_speed_multiplier = 1.10F,
      .arm_swing_amplitude = 0.90F,
      .stance_width = 1.20F,
      .posture_slump = 0.04F,
  });

  EXPECT_FLOAT_EQ(sample.walk_speed_multiplier, 1.10F);
  EXPECT_FLOAT_EQ(sample.arm_swing_amplitude, 0.90F);
  EXPECT_FLOAT_EQ(sample.stance_width, 1.20F);
  EXPECT_FLOAT_EQ(sample.posture_slump, 0.04F);
}

TEST(AnimationCoreLocomotionManifest, LocomotionVariationOwnsWalkAndRunTuning) {
  auto const walk = Animation::resolve_humanoid_locomotion_variation({
      .has_locomotion = true,
      .running = false,
      .walk_speed_multiplier = 1.10F,
      .arm_swing_amplitude = 0.90F,
      .stance_width = 1.20F,
      .posture_slump = 0.04F,
  });
  EXPECT_NEAR(walk.walk_speed_multiplier, 1.10F * 1.05F, 1.0e-6F);
  EXPECT_FLOAT_EQ(walk.arm_swing_amplitude, 0.90F);
  EXPECT_FLOAT_EQ(walk.stance_width, 1.20F);
  EXPECT_FLOAT_EQ(walk.posture_slump, 0.04F);

  auto const run = Animation::resolve_humanoid_locomotion_variation({
      .has_locomotion = true,
      .running = true,
      .walk_speed_multiplier = 1.10F,
      .arm_swing_amplitude = 0.90F,
      .stance_width = 1.20F,
      .posture_slump = 0.15F,
  });
  EXPECT_NEAR(run.walk_speed_multiplier, 1.10F * 1.25F, 1.0e-6F);
  EXPECT_NEAR(run.arm_swing_amplitude, 0.90F * 1.12F, 1.0e-6F);
  EXPECT_NEAR(run.stance_width, 1.20F * 0.96F, 1.0e-6F);
  EXPECT_FLOAT_EQ(run.posture_slump, 0.16F);
}

auto step_locomotion(Animation::HumanoidLocomotionInputs inputs,
                     float entity_forward_x,
                     float entity_forward_z,
                     float direction_x,
                     float direction_z,
                     int frames,
                     float delta_time) -> Animation::HumanoidLocomotionSample {
  inputs.entity_forward_x = entity_forward_x;
  inputs.entity_forward_z = entity_forward_z;
  inputs.locomotion_direction_x = direction_x;
  inputs.locomotion_direction_z = direction_z;
  inputs.has_persistent_state = true;
  inputs.allow_persistent_update = true;

  Animation::HumanoidLocomotionSample sample{};
  for (int frame = 0; frame < frames; ++frame) {
    inputs.sample_time += delta_time;
    sample = Animation::resolve_humanoid_locomotion_sample(inputs);
    inputs.previous = sample.persistent;
  }
  return sample;
}

auto walking_inputs() -> Animation::HumanoidLocomotionInputs {
  Animation::HumanoidLocomotionInputs inputs{};
  inputs.movement_state = Animation::MovementState::Walk;
  inputs.motion_state = Animation::HumanoidMotionState::Walk;
  inputs.speed = 2.2F;
  inputs.sample_time = 0.0F;
  return inputs;
}

TEST(AnimationCoreLocomotionManifest, WalkingForwardRunsTheStepCycleForward) {
  auto const sample =
      step_locomotion(walking_inputs(), 0.0F, 1.0F, 0.0F, 1.0F, 40, 1.0F / 60.0F);

  EXPECT_FALSE(sample.reverse_gait);
  EXPECT_NEAR(sample.travel_alignment, 1.0F, 0.05F);
}

TEST(AnimationCoreLocomotionManifest, BackingUpReversesTheStepCycle) {
  auto const sample =
      step_locomotion(walking_inputs(), 0.0F, 1.0F, 0.0F, -1.0F, 40, 1.0F / 60.0F);

  EXPECT_TRUE(sample.reverse_gait);
  EXPECT_NEAR(sample.travel_alignment, -1.0F, 0.05F);

  auto inputs = walking_inputs();
  inputs.entity_forward_x = 0.0F;
  inputs.entity_forward_z = 1.0F;
  inputs.locomotion_direction_x = 0.0F;
  inputs.locomotion_direction_z = -1.0F;
  inputs.has_persistent_state = true;
  inputs.allow_persistent_update = true;
  inputs.previous = sample.persistent;
  inputs.sample_time = sample.persistent.last_sample_time + (1.0F / 60.0F);

  auto const next = Animation::resolve_humanoid_locomotion_sample(inputs);
  float delta = next.cycle_phase - sample.cycle_phase;
  if (delta > 0.5F) {
    delta -= 1.0F;
  } else if (delta < -0.5F) {
    delta += 1.0F;
  }
  EXPECT_LT(delta, 0.0F);
}

TEST(AnimationCoreLocomotionManifest, StrafingKeepsTheForwardStepCycle) {
  auto const sample =
      step_locomotion(walking_inputs(), 0.0F, 1.0F, 1.0F, 0.0F, 40, 1.0F / 60.0F);

  EXPECT_FALSE(sample.reverse_gait);
  EXPECT_NEAR(sample.travel_alignment, 0.0F, 0.10F);
  EXPECT_NEAR(sample.turn_amount, 1.0F, 0.10F)
      << "travel straight along the body's own X axis is a full lateral share";
}

TEST(AnimationCoreLocomotionManifest, TheLateralShareIsSignedAgainstTheBodyAxis) {

  auto const one_way =
      step_locomotion(walking_inputs(), 0.0F, 1.0F, 1.0F, 0.0F, 40, 1.0F / 60.0F);
  auto const other_way =
      step_locomotion(walking_inputs(), 0.0F, 1.0F, -1.0F, 0.0F, 40, 1.0F / 60.0F);

  EXPECT_GT(one_way.turn_amount, 0.9F);
  EXPECT_LT(other_way.turn_amount, -0.9F);
  EXPECT_NEAR(one_way.travel_alignment, 0.0F, 0.10F);
  EXPECT_NEAR(other_way.travel_alignment, 0.0F, 0.10F);
}

struct FootTrack {
  float x_span{0.0F};
  float z_span{0.0F};
  float closest_approach{1.0F};
};

auto walk_one_cycle(float travel_alignment, float lateral_share) -> FootTrack {
  Animation::HumanoidLocomotionPoseInputs pose{};
  pose.state = Animation::HumanoidMotionState::Walk;
  pose.normalized_speed = 1.0F;
  pose.stride_distance = 1.4F;
  pose.locomotion_blend = 1.0F;
  pose.travel_alignment = travel_alignment;
  pose.travel_lateral = lateral_share;
  pose.base_foot_l = {-0.09F, 0.0F, 0.018F};
  pose.base_foot_r = {0.09F, 0.0F, -0.018F};

  FootTrack track;
  float min_x = 0.0F;
  float max_x = 0.0F;
  float min_z = 0.0F;
  float max_z = 0.0F;
  bool seeded = false;
  constexpr int k_samples = 64;
  for (int sample = 0; sample < k_samples; ++sample) {
    pose.cycle_phase = static_cast<float>(sample) / static_cast<float>(k_samples);
    auto const result = Animation::resolve_humanoid_locomotion_pose(pose);
    if (!result.active) {
      continue;
    }
    for (auto const& foot : {result.foot_l, result.foot_r}) {
      if (!seeded) {
        min_x = max_x = foot.x;
        min_z = max_z = foot.z;
        seeded = true;
        continue;
      }
      min_x = std::min(min_x, foot.x);
      max_x = std::max(max_x, foot.x);
      min_z = std::min(min_z, foot.z);
      max_z = std::max(max_z, foot.z);
    }
    track.closest_approach = std::min(track.closest_approach,
                                      std::hypot(result.foot_r.x - result.foot_l.x,
                                                 result.foot_r.z - result.foot_l.z));
  }
  track.x_span = max_x - min_x;
  track.z_span = max_z - min_z;
  return track;
}

TEST(AnimationCoreLocomotionManifest, SideTravelStepsSidewaysInsteadOfForwards) {
  auto const forward = walk_one_cycle(1.0F, 0.0F);
  auto const sideways = walk_one_cycle(0.0F, 1.0F);

  ASSERT_GT(forward.z_span, 0.4F) << "the forward reference has to take real steps";
  EXPECT_LT(sideways.z_span, forward.z_span * 0.25F)
      << "side travel still swings the feet fore and aft by " << sideways.z_span
      << " m against " << forward.z_span << " m walking forward";
  EXPECT_GT(sideways.x_span, forward.z_span * 0.5F)
      << "side travel has to put the stride on the sideways axis: " << sideways.x_span
      << " m";
}

TEST(AnimationCoreLocomotionManifest, SideSteppingFeetPassOnTracksOfTheirOwn) {
  auto const sideways = walk_one_cycle(0.0F, 1.0F);
  auto const other_way = walk_one_cycle(0.0F, -1.0F);

  EXPECT_GT(sideways.closest_approach, 0.07F)
      << "the swinging foot passed through the planted one, closest approach "
      << sideways.closest_approach << " m";
  EXPECT_GT(other_way.closest_approach, 0.07F)
      << "the swinging foot passed through the planted one, closest approach "
      << other_way.closest_approach << " m";
}

TEST(AnimationCoreLocomotionManifest, DiagonalTravelStepsOnBothAxes) {
  constexpr float k_diagonal = 0.70710678F;
  auto const diagonal = walk_one_cycle(k_diagonal, k_diagonal);

  EXPECT_GT(diagonal.z_span, 0.2F) << "a diagonal step still travels forward";
  EXPECT_GT(diagonal.x_span, 0.2F) << "a diagonal step also travels sideways";
}

TEST(AnimationCoreLocomotionManifest, ReverseGaitHoldsThroughASidewaysDrift) {
  auto backing =
      step_locomotion(walking_inputs(), 0.0F, 1.0F, 0.0F, -1.0F, 40, 1.0F / 60.0F);
  ASSERT_TRUE(backing.reverse_gait);

  auto inputs = walking_inputs();
  inputs.has_persistent_state = true;
  inputs.allow_persistent_update = true;
  inputs.previous = backing.persistent;
  inputs.sample_time = backing.persistent.last_sample_time;
  inputs.entity_forward_x = 0.0F;
  inputs.entity_forward_z = 1.0F;

  auto const drifting =
      step_locomotion(inputs, 0.0F, 1.0F, 0.7F, -0.7F, 20, 1.0F / 60.0F);
  EXPECT_TRUE(drifting.reverse_gait);
}

TEST(AnimationCoreLocomotionManifest, BackwardStepsAreShorterThanForwardSteps) {
  Animation::HumanoidLocomotionPoseInputs pose{};
  pose.state = Animation::HumanoidMotionState::Walk;
  pose.normalized_speed = 1.0F;
  pose.cycle_phase = 0.25F;
  pose.stride_distance = 1.4F;
  pose.locomotion_blend = 1.0F;
  pose.travel_alignment = 1.0F;

  auto const forward = Animation::resolve_humanoid_locomotion_pose(pose);
  pose.travel_alignment = -1.0F;
  auto const backward = Animation::resolve_humanoid_locomotion_pose(pose);

  ASSERT_TRUE(forward.active);
  ASSERT_TRUE(backward.active);
  EXPECT_LT(std::abs(backward.foot_l.z), std::abs(forward.foot_l.z));
}

TEST(AnimationCoreLocomotionManifest, RunSampleIsDeterministic) {
  Animation::HumanoidLocomotionInputs inputs{};
  inputs.movement_state = Animation::MovementState::Run;
  inputs.motion_state = Animation::HumanoidMotionState::Run;
  inputs.speed = 4.8F;
  inputs.locomotion_direction_z = 1.0F;
  inputs.sample_time = 1.5F;
  inputs.phase_offset = 0.125F;
  inputs.tuning.walk_speed_multiplier = 1.10F;

  auto const first = Animation::resolve_humanoid_locomotion_sample(inputs);
  auto const second = Animation::resolve_humanoid_locomotion_sample(inputs);

  EXPECT_EQ(first.state, Animation::HumanoidMotionState::Run);
  EXPECT_EQ(first.state, second.state);
  EXPECT_FLOAT_EQ(first.cycle_time, second.cycle_time);
  EXPECT_FLOAT_EQ(first.cycle_phase, second.cycle_phase);
  EXPECT_FLOAT_EQ(first.normalized_speed, second.normalized_speed);
  EXPECT_FLOAT_EQ(first.stride_distance, second.stride_distance);
  EXPECT_GT(first.cycle_time, 0.0F);
  EXPECT_GT(first.stride_distance, 0.0F);
}

auto walk_pose_inputs() -> Animation::HumanoidLocomotionPoseInputs {
  using HP = Render::GL::HumanProportions;
  Animation::HumanoidLocomotionPoseInputs inputs{};
  inputs.hip_lateral_offset = HP::HIP_LATERAL_OFFSET;
  inputs.state = Animation::HumanoidMotionState::Walk;
  inputs.normalized_speed = 1.0F;
  inputs.locomotion_blend = 1.0F;
  inputs.stride_distance = 2.35F * Animation::humanoid_walk_cycle_time_for_speed(2.35F);
  inputs.walk_speed_multiplier = 1.0F;
  inputs.stance_width = 1.0F;
  inputs.arm_swing_amplitude = 1.0F;
  inputs.reference_walk_speed = 2.35F;
  inputs.reference_run_speed = 5.10F;
  inputs.ground_y = 0.0F;
  inputs.foot_y_offset = 0.02F;
  inputs.base_foot_l = {-0.20F, 0.02F, 0.02F};
  inputs.base_foot_r = {0.20F, 0.02F, -0.02F};
  return inputs;
}

auto run_pose_inputs() -> Animation::HumanoidLocomotionPoseInputs {
  auto inputs = walk_pose_inputs();
  inputs.state = Animation::HumanoidMotionState::Run;
  inputs.run_blend = 1.0F;
  inputs.stride_distance =
      inputs.reference_run_speed *
      Animation::humanoid_run_cycle_time_for_speed(inputs.reference_run_speed);
  return inputs;
}

// The gaits the game bakes, on legs of their real length.
auto gaits_on_real_legs() -> std::vector<Animation::HumanoidLocomotionPoseInputs> {
  using HP = Render::GL::HumanProportions;
  auto const body = Animation::resolve_humanoid_base_pose({
      .proportions = {.chest_y = HP::CHEST_Y,
                      .ground_y = HP::GROUND_Y,
                      .head_center_y = HP::HEAD_CENTER_Y,
                      .head_radius = HP::HEAD_RADIUS,
                      .neck_base_y = HP::NECK_BASE_Y,
                      .shoulder_y = HP::SHOULDER_Y,
                      .shoulder_width = HP::SHOULDER_WIDTH,
                      .waist_y = HP::WAIST_Y,
                      .foot_y_offset_default = HP::FOOT_Y_OFFSET_DEFAULT},
  });
  std::vector<Animation::HumanoidLocomotionPoseInputs> gaits;
  for (auto inputs : {walk_pose_inputs(), run_pose_inputs()}) {
    inputs.base_foot_l = body.foot_l;
    inputs.base_foot_r = body.foot_r;
    inputs.foot_y_offset = body.foot_y_offset;
    inputs.pelvis_y = body.pelvis.y;
    inputs.hip_vertical_offset = HP::HIP_VERTICAL_OFFSET;
    inputs.leg_length = HP::UPPER_LEG_LEN + HP::LOWER_LEG_LEN;
    for (float const lateral : {0.0F, -1.0F, 1.0F}) {
      inputs.travel_lateral = lateral;
      inputs.travel_alignment = 1.0F - std::abs(lateral);
      gaits.push_back(inputs);
    }
  }
  return gaits;
}

auto foot_z_samples(Animation::HumanoidLocomotionPoseInputs inputs,
                    int steps) -> std::vector<float> {
  std::vector<float> samples;
  samples.reserve(static_cast<std::size_t>(steps) + 1U);
  for (int i = 0; i <= steps; ++i) {
    inputs.cycle_phase = static_cast<float>(i) / static_cast<float>(steps);
    samples.push_back(Animation::resolve_humanoid_locomotion_pose(inputs).foot_l.z);
  }
  return samples;
}

TEST(AnimationCoreLocomotionManifest, PlantedSolesStayInPlaceAsHipsShift) {
  for (auto inputs : {walk_pose_inputs(), run_pose_inputs()}) {
    bool const run = inputs.state == Animation::HumanoidMotionState::Run;
    float const duty = run ? 0.32F : 0.60F;
    float const distance = run ? Animation::k_humanoid_run_cycle_distance
                               : Animation::k_humanoid_walk_cycle_distance;
    auto const first = Animation::resolve_humanoid_locomotion_pose(inputs);
    for (int step = 1; step <= 60; ++step) {
      inputs.cycle_phase = duty * static_cast<float>(step) / 60.0F;
      auto const sample = Animation::resolve_humanoid_locomotion_pose(inputs);
      EXPECT_NEAR(
          sample.foot_l.z + distance * inputs.cycle_phase, first.foot_l.z, 1.e-4F);
      EXPECT_NEAR(sample.foot_l.x, first.foot_l.x, 1.e-5F);
      EXPECT_NEAR(sample.foot_l.y -
                      Animation::humanoid_foot_contact_lift(sample.foot_pitch_l),
                  inputs.foot_y_offset,
                  1.e-4F);
    }
  }
}

TEST(AnimationCoreLocomotionManifest, HipsRideASmoothWaveAndCarryTheTrunkWithThem) {
  constexpr int k_steps = 256;
  for (auto inputs : gaits_on_real_legs()) {
    bool const run = inputs.state == Animation::HumanoidMotionState::Run;
    std::vector<float> hips;
    for (int step = 0; step < k_steps; ++step) {
      SCOPED_TRACE(::testing::Message() << (run ? "run" : "walk") << " sideways "
                                        << inputs.travel_lateral << " step " << step);
      inputs.cycle_phase = static_cast<float>(step) / static_cast<float>(k_steps);
      auto const pose = Animation::resolve_humanoid_locomotion_pose(inputs);
      hips.push_back(pose.pelvis_delta.y);
      EXPECT_FLOAT_EQ(pose.neck_delta.y, pose.pelvis_delta.y) << "his spine stretches";
      EXPECT_FLOAT_EQ(pose.head_delta.y, pose.pelvis_delta.y) << "his neck stretches";
      EXPECT_NEAR(pose.shoulder_l_delta.y, pose.pelvis_delta.y, 0.02F);
      EXPECT_NEAR(pose.shoulder_r_delta.y, pose.pelvis_delta.y, 0.02F);
    }
    auto const [lowest, highest] = std::minmax_element(hips.begin(), hips.end());
    float const bob = *highest - *lowest;
    EXPECT_GT(bob, run ? 0.06F : 0.03F);
    EXPECT_LT(bob, run ? 0.10F : 0.055F);
    for (int step = 0; step < k_steps; ++step) {
      auto const next = static_cast<std::size_t>((step + 1) % k_steps);
      EXPECT_LT(std::abs(hips[next] - hips[static_cast<std::size_t>(step)]),
                bob * 6.6F / static_cast<float>(k_steps))
          << "the hips jolt at step " << step << (run ? " of the run" : " of the walk");
    }
  }
}

TEST(AnimationCoreLocomotionManifest, LegsReachTheirGroundInEveryDirection) {
  for (auto inputs : gaits_on_real_legs()) {
    bool const run = inputs.state == Animation::HumanoidMotionState::Run;
    // Up to the moment the heel has left the ground for good.
    float const loaded = (run ? 0.32F : 0.60F) * 0.75F;
    for (int step = 0; step <= 48; ++step) {
      inputs.cycle_phase = loaded * static_cast<float>(step) / 48.0F;
      auto const pose = Animation::resolve_humanoid_locomotion_pose(inputs);
      EXPECT_NEAR(pose.foot_l.y -
                      Animation::humanoid_foot_contact_lift(pose.foot_pitch_l),
                  inputs.foot_y_offset,
                  0.010F)
          << (run ? "run" : "walk") << " sideways " << inputs.travel_lateral
          << ": the planted foot hangs in the air at phase " << inputs.cycle_phase;
    }
  }
}

TEST(AnimationCoreLocomotionManifest, FootVelocityMatchesAtTakeoffAndTouchdown) {
  for (auto inputs : {walk_pose_inputs(), run_pose_inputs()}) {
    bool const run = inputs.state == Animation::HumanoidMotionState::Run;
    for (float const boundary : {0.0F, run ? 0.32F : 0.60F}) {
      auto foot = [&](float t) {
        inputs.cycle_phase = t < 0.0F ? t + 1.0F : t;
        return Animation::resolve_humanoid_locomotion_pose(inputs).foot_l;
      };
      constexpr float dt = 0.00025F;
      auto const before = foot(boundary - dt);
      auto const at = foot(boundary);
      auto const after = foot(boundary + dt);
      EXPECT_NEAR((at.z - before.z) / dt, (after.z - at.z) / dt, 0.012F);
      EXPECT_NEAR((at.y - before.y) / dt, (after.y - at.y) / dt, 0.028F);
    }
  }
}

TEST(AnimationCoreLocomotionManifest, WalkSwingLeavesTheGroundWithoutAJerk) {
  constexpr int k_steps = 720;
  auto const samples = foot_z_samples(walk_pose_inputs(), k_steps);

  std::vector<float> deltas;
  deltas.reserve(samples.size());
  for (std::size_t i = 1; i < samples.size(); ++i) {
    deltas.push_back(std::abs(samples[i] - samples[i - 1U]));
  }
  auto const mean_delta = std::accumulate(deltas.begin(), deltas.end(), 0.0F) /
                          static_cast<float>(deltas.size());
  auto const worst_delta = *std::max_element(deltas.begin(), deltas.end());

  ASSERT_GT(mean_delta, 0.0F);
  EXPECT_LT(worst_delta, mean_delta * 3.0F);
}

TEST(AnimationCoreLocomotionManifest, WalkCycleClosesOnItself) {
  auto inputs = walk_pose_inputs();
  constexpr float k_step = 1.0F / 720.0F;

  inputs.cycle_phase = 0.0F;
  auto const start = Animation::resolve_humanoid_locomotion_pose(inputs);
  inputs.cycle_phase = 1.0F - k_step;
  auto const wrap = Animation::resolve_humanoid_locomotion_pose(inputs);
  inputs.cycle_phase = k_step;
  auto const next = Animation::resolve_humanoid_locomotion_pose(inputs);

  float const step_into_wrap = std::abs(start.foot_l.z - wrap.foot_l.z);
  float const step_after_wrap = std::abs(next.foot_l.z - start.foot_l.z);
  EXPECT_LT(step_into_wrap, 0.01F);
  EXPECT_NEAR(step_into_wrap, step_after_wrap, 0.004F);
  EXPECT_NEAR(start.foot_l.y, wrap.foot_l.y, 0.004F);
  EXPECT_NEAR(start.foot_pitch_l, wrap.foot_pitch_l, 0.05F);
}

TEST(AnimationCoreLocomotionManifest, WeightTransferIsContinuousAcrossTheStride) {
  // Include a jog just as the two stance intervals stop overlapping. Even
  // a very short flight must not produce a full-height hop in one frame.
  for (float const run : {0.0F, 0.36F, 1.0F}) {
    auto inputs = walk_pose_inputs();
    inputs.run_blend = run;
    inputs.stride_distance =
        std::lerp(inputs.stride_distance, run_pose_inputs().stride_distance, run);
    constexpr int k_samples = 2000;
    auto previous = Animation::resolve_humanoid_locomotion_pose(inputs);
    for (int i = 1; i <= k_samples; ++i) {
      inputs.cycle_phase = static_cast<float>(i) / k_samples;
      auto const pose = Animation::resolve_humanoid_locomotion_pose(inputs);
      ASSERT_NEAR(pose.pelvis_delta.x, previous.pelvis_delta.x, 0.001F);
      ASSERT_NEAR(pose.pelvis_delta.y, previous.pelvis_delta.y, 0.001F);
      ASSERT_NEAR(pose.head_delta.y, previous.head_delta.y, 0.001F);
      previous = pose;
    }
  }
}

TEST(AnimationCoreLocomotionManifest, WalkAndRunUseDistinctSupportRhythms) {
  auto walk = walk_pose_inputs();
  auto run = run_pose_inputs();

  walk.cycle_phase = 0.0F;
  auto const walk_transfer = Animation::resolve_humanoid_locomotion_pose(walk);
  walk.cycle_phase = 0.25F;
  auto const walk_mid_stance = Animation::resolve_humanoid_locomotion_pose(walk);
  EXPECT_GT(walk_mid_stance.pelvis_delta.y, walk_transfer.pelvis_delta.y + 0.01F);

  run.cycle_phase = 0.18F;
  auto const run_mid_stance = Animation::resolve_humanoid_locomotion_pose(run);
  run.cycle_phase = 0.43F;
  auto const run_flight = Animation::resolve_humanoid_locomotion_pose(run);
  EXPECT_GT(run_flight.pelvis_delta.y, run_mid_stance.pelvis_delta.y + 0.04F);
}

TEST(AnimationCoreLocomotionManifest, RunHasACompactAirborneSilhouette) {
  auto walk = walk_pose_inputs();
  auto run = run_pose_inputs();
  walk.cycle_phase = 0.43F;
  run.cycle_phase = walk.cycle_phase;

  auto const walk_pose = Animation::resolve_humanoid_locomotion_pose(walk);
  auto const run_pose = Animation::resolve_humanoid_locomotion_pose(run);
  float const walk_low_sole =
      std::min(walk_pose.foot_l.y -
                   Animation::humanoid_foot_contact_lift(walk_pose.foot_pitch_l),
               walk_pose.foot_r.y -
                   Animation::humanoid_foot_contact_lift(walk_pose.foot_pitch_r));
  float const run_low_sole = std::min(
      run_pose.foot_l.y - Animation::humanoid_foot_contact_lift(run_pose.foot_pitch_l),
      run_pose.foot_r.y - Animation::humanoid_foot_contact_lift(run_pose.foot_pitch_r));
  float const walk_track = std::abs(walk_pose.foot_r.x - walk_pose.foot_l.x);
  float const run_track = std::abs(run_pose.foot_r.x - run_pose.foot_l.x);

  EXPECT_GT(run_low_sole, walk_low_sole + 0.01F);
  EXPECT_LT(run_track, walk_track - 0.02F);
  EXPECT_GT(run_pose.hand_l_delta.y, walk_pose.hand_l_delta.y + 0.08F);
  EXPECT_GT(run_pose.shoulder_l_delta.z, walk_pose.shoulder_l_delta.z + 0.08F);
}

TEST(AnimationCoreLocomotionManifest, RunFoldsTheTrailingLegBeforeBringingItForward) {
  auto run = run_pose_inputs();
  run.cycle_phase = 0.52F;
  auto const recovery = Animation::resolve_humanoid_locomotion_pose(run);
  run.cycle_phase = 0.88F;
  auto const landing = Animation::resolve_humanoid_locomotion_pose(run);

  EXPECT_GT(recovery.foot_l.y, run.foot_y_offset + 0.35F);
  EXPECT_LT(recovery.foot_l.z, 0.0F);
  EXPECT_GT(landing.foot_l.z, recovery.foot_l.z);
  EXPECT_LT(landing.foot_l.y, recovery.foot_l.y - 0.15F);
  EXPECT_LT(recovery.foot_pitch_l, -0.95F);
  EXPECT_LT(std::abs(landing.foot_pitch_l), 0.20F);
}

TEST(AnimationCoreLocomotionManifest, AirborneToeClearsTheFloorThroughoutTheStride) {
  for (auto inputs : {walk_pose_inputs(), run_pose_inputs()}) {
    for (int step = 0; step < 240; ++step) {
      inputs.cycle_phase = static_cast<float>(step) / 240.0F;
      auto const sample = Animation::resolve_humanoid_locomotion_pose(inputs);
      float const rest_height = inputs.ground_y + inputs.foot_y_offset;
      auto check = [rest_height](float height, float pitch) {
        float const contact =
            rest_height + Animation::humanoid_foot_contact_lift(pitch);
        EXPECT_GE(height, contact - 0.002F);
      };
      check(sample.foot_l.y, sample.foot_pitch_l);
      check(sample.foot_r.y, sample.foot_pitch_r);
    }
  }
}

TEST(AnimationCoreHoldPoseManifest, RunningCarriesFollowTheStrideAndLoopCleanly) {
  for (auto kind : {Animation::HumanoidHeldPoseKind::SwordShieldCarry,
                    Animation::HumanoidHeldPoseKind::SpearIdle,
                    Animation::HumanoidHeldPoseKind::CasterChannel,
                    Animation::HumanoidHeldPoseKind::StaveCarry}) {
    Animation::HumanoidHeldPoseInputs inputs{};
    inputs.kind = kind;
    inputs.running = true;
    inputs.cycle_phase = 0.05F;
    auto const first = Animation::resolve_humanoid_held_pose(inputs);
    inputs.cycle_phase = 0.55F;
    auto const opposite = Animation::resolve_humanoid_held_pose(inputs);
    EXPECT_GT(std::abs(first.right_hand.z - opposite.right_hand.z), 0.08F);
    inputs.cycle_phase = 1.05F;
    auto const loop = Animation::resolve_humanoid_held_pose(inputs);
    EXPECT_NEAR(first.right_hand.z, loop.right_hand.z, 1.0e-5F);
    EXPECT_NEAR(first.right_hand.y, loop.right_hand.y, 1.0e-5F);

    inputs.running = false;
    inputs.cycle_phase = 0.05F;
    auto const walk = Animation::resolve_humanoid_held_pose(inputs);
    inputs.cycle_phase = 0.55F;
    auto const walk_opposite = Animation::resolve_humanoid_held_pose(inputs);
    EXPECT_FLOAT_EQ(walk.right_hand.z, walk_opposite.right_hand.z);
  }
}

TEST(AnimationCoreLocomotionManifest, WalkHeelStrikesWhileRunLandsMidfoot) {
  auto walk = walk_pose_inputs();
  auto run = run_pose_inputs();
  walk.cycle_phase = 0.0F;
  run.cycle_phase = 0.0F;

  auto const walk_pose = Animation::resolve_humanoid_locomotion_pose(walk);
  auto const run_pose = Animation::resolve_humanoid_locomotion_pose(run);

  EXPECT_GT(walk_pose.foot_pitch_l, 0.20F);
  EXPECT_LT(std::abs(run_pose.foot_pitch_l), walk_pose.foot_pitch_l * 0.25F)
      << "a run has to land close to flat rather than on the heel";
}

auto stance_retreat_per_cycle(Animation::HumanoidLocomotionPoseInputs inputs,
                              float early_phase,
                              float late_phase) -> float {
  inputs.cycle_phase = early_phase;
  float const early = Animation::resolve_humanoid_locomotion_pose(inputs).foot_l.z;
  inputs.cycle_phase = late_phase;
  float const late = Animation::resolve_humanoid_locomotion_pose(inputs).foot_l.z;
  return (early - late) / (late_phase - early_phase);
}

TEST(AnimationCoreLocomotionManifest, WalkCadenceKeepsThePlantedFootStill) {
  float const retreat = stance_retreat_per_cycle(walk_pose_inputs(), 0.20F, 0.40F);
  ASSERT_GT(retreat, 0.0F);

  for (float const speed : {1.6F, 2.0F, 2.35F, 2.8F}) {
    float const cycle_time = Animation::humanoid_walk_cycle_time_for_speed(speed);
    EXPECT_NEAR(retreat, speed * cycle_time, retreat * 0.05F)
        << "walking at " << speed << " m/s slides the planted foot";
  }
}

TEST(AnimationCoreLocomotionManifest, RunCadenceKeepsThePlantedFootStill) {
  auto inputs = walk_pose_inputs();
  inputs.state = Animation::HumanoidMotionState::Run;
  inputs.run_blend = 1.0F;
  inputs.stride_distance = 0.0F;
  float const retreat = stance_retreat_per_cycle(inputs, 0.10F, 0.25F);
  ASSERT_GT(retreat, 0.0F);

  for (float const speed : {2.8F, 3.3F, 4.0F, 4.8F}) {
    float const cycle_time = Animation::humanoid_run_cycle_time_for_speed(speed);
    EXPECT_NEAR(retreat, speed * cycle_time, retreat * 0.05F)
        << "running at " << speed << " m/s slides the planted foot";
  }
}

TEST(AnimationCoreLocomotionManifest, CadenceFollowsTheBodyScaleNotTheWorldSpeed) {

  Animation::HumanoidLocomotionInputs inputs{};
  inputs.movement_state = Animation::MovementState::Walk;
  inputs.motion_state = Animation::HumanoidMotionState::Walk;
  inputs.speed = 1.5F;
  inputs.sample_time = 1.0F;

  inputs.body_scale = 1.0F;
  auto const full_size = Animation::resolve_humanoid_locomotion_sample(inputs);
  inputs.body_scale = 0.5F;
  auto const half_size = Animation::resolve_humanoid_locomotion_sample(inputs);

  EXPECT_NEAR(full_size.cycle_time,
              Animation::humanoid_walk_cycle_time_for_speed(1.5F),
              1.0e-4F);
  EXPECT_NEAR(half_size.cycle_time, full_size.cycle_time * 0.5F, 1.0e-3F);

  EXPECT_NEAR(half_size.stride_distance, full_size.stride_distance, 1.0e-3F);
}

TEST(AnimationCoreLocomotionManifest, FastMarchUsesLongerStepsOnlyGoingForward) {
  auto inputs = walking_inputs();
  inputs.body_scale = 0.55F;
  inputs.speed = 3.1F;
  auto const forward = step_locomotion(inputs, 0, 1, 0, 1, 60, 1.0F / 60);
  EXPECT_EQ(forward.state, Animation::HumanoidMotionState::Walk);
  EXPECT_GT(forward.run_presence, 0.99F);
  EXPECT_NEAR(forward.cycle_time * inputs.speed,
              inputs.body_scale * Animation::k_humanoid_run_cycle_distance,
              0.01F);
  auto const reverse = step_locomotion(inputs, 0, 1, 0, -1, 60, 1.0F / 60);
  EXPECT_TRUE(reverse.reverse_gait);
  EXPECT_FLOAT_EQ(reverse.run_presence, 0.0F);
  auto const side = step_locomotion(inputs, 0, 1, 1, 0, 60, 1.0F / 60);
  EXPECT_FLOAT_EQ(side.run_presence, 0.0F);
}

TEST(AnimationCoreLocomotionManifest, SprintMatchesGroundSpeedAndKeepsBothContacts) {
  auto inputs = walking_inputs();
  inputs.movement_state = Animation::MovementState::Run;
  inputs.motion_state = Animation::HumanoidMotionState::Run;
  inputs.body_scale = 0.55F;
  inputs.speed = 6.2F;
  inputs.has_persistent_state = inputs.allow_persistent_update = true;
  auto const start = Animation::resolve_humanoid_locomotion_sample(inputs);
  inputs.previous = start.persistent;
  float previous = start.cycle_phase;
  for (int step = 1; step <= 100; ++step) {
    inputs.sample_time = start.cycle_time * step / 100.0F;
    auto const sample = Animation::resolve_humanoid_locomotion_sample(inputs);
    float const delta = Animation::wrap_locomotion_phase(sample.cycle_phase - previous);
    EXPECT_GT(delta, 0.0F);
    EXPECT_LT(delta, 0.015F);
    if (step < 100 && step % 50 <= 15) {
      float const elapsed = start.cycle_time * (step % 50) / 100.0F;
      float const phase = sample.cycle_phase - (step >= 50 ? 0.5F : 0.0F);
      EXPECT_NEAR(inputs.body_scale * Animation::k_humanoid_run_cycle_distance * phase,
                  inputs.speed * elapsed,
                  1.e-4F);
    }
    previous = sample.cycle_phase;
    inputs.previous = sample.persistent;
  }
}

TEST(AnimationCoreLocomotionManifest, ArmSwingStaysWithinTheArmsReach) {
  constexpr float k_arm_length = 0.55F;
  for (auto inputs : {walk_pose_inputs(), run_pose_inputs()}) {
    inputs.arm_pendulum_length = k_arm_length;

    for (int step = 0; step < 64; ++step) {
      inputs.cycle_phase = static_cast<float>(step) / 64.0F;
      auto const pose = Animation::resolve_humanoid_locomotion_pose(inputs);

      constexpr float k_walk_hang_allowance = 0.05F;
      std::pair<Animation::PoseVec3, Animation::PoseVec3> const arms[] = {
          {pose.hand_l_delta, pose.shoulder_l_delta},
          {pose.hand_r_delta, pose.shoulder_r_delta}};
      for (auto const& [hand, shoulder] : arms) {
        float const dx = hand.x - shoulder.x;
        float const dy = -k_arm_length + (hand.y - shoulder.y);
        float const dz = hand.z - shoulder.z;
        float const reach = std::sqrt((dx * dx) + (dy * dy) + (dz * dz));
        EXPECT_LE(reach, k_arm_length + k_walk_hang_allowance)
            << "the swing straightens the elbow at phase " << inputs.cycle_phase;
      }
    }
  }
}

TEST(AnimationCoreLocomotionManifest, PelvisLeansOverTheSupportingLeg) {
  auto inputs = walk_pose_inputs();

  inputs.cycle_phase = 0.25F;
  auto const left_stance = Animation::resolve_humanoid_locomotion_pose(inputs);
  inputs.cycle_phase = 0.75F;
  auto const right_stance = Animation::resolve_humanoid_locomotion_pose(inputs);

  EXPECT_LT(left_stance.pelvis_delta.x, -0.01F);
  EXPECT_GT(right_stance.pelvis_delta.x, 0.01F);

  EXPECT_LT(left_stance.shoulder_l_delta.x, 0.0F);
  EXPECT_GT(std::abs(left_stance.pelvis_delta.x),
            std::abs(left_stance.shoulder_l_delta.x));
}

TEST(AnimationCoreLocomotionManifest, PelvisCounterRotatesAgainstTheShoulders) {
  auto inputs = walk_pose_inputs();

  for (float const phase : {0.05F, 0.20F, 0.55F, 0.70F}) {
    inputs.cycle_phase = phase;
    auto const pose = Animation::resolve_humanoid_locomotion_pose(inputs);
    float const hip_lead = pose.hip_l_delta.z - pose.hip_r_delta.z;
    float const shoulder_lead = pose.shoulder_l_delta.z - pose.shoulder_r_delta.z;
    EXPECT_LT(hip_lead * shoulder_lead, 0.0F)
        << "hips and shoulders rotate together at phase " << phase;
  }
}

TEST(AnimationCoreLocomotionManifest, GaitKeepsCyclingWhileTheStrideBlendsOut) {
  auto const walking =
      step_locomotion(walking_inputs(), 0.0F, 1.0F, 0.0F, 1.0F, 60, 1.0F / 60.0F);
  ASSERT_GT(walking.locomotion_blend, 0.5F);

  auto inputs = walking_inputs();
  inputs.movement_state = Animation::MovementState::Idle;
  inputs.motion_state = Animation::HumanoidMotionState::Idle;
  inputs.speed = 0.0F;
  inputs.has_persistent_state = true;
  inputs.allow_persistent_update = true;
  inputs.previous = walking.persistent;
  inputs.sample_time = walking.persistent.last_sample_time;

  auto previous = walking;
  float advanced = 0.0F;
  for (int frame = 0; frame < 6; ++frame) {
    inputs.sample_time += 1.0F / 60.0F;
    auto const sample = Animation::resolve_humanoid_locomotion_sample(inputs);
    float delta = sample.cycle_phase - previous.cycle_phase;
    if (delta < -0.5F) {
      delta += 1.0F;
    }
    EXPECT_GT(delta, 0.0F);
    advanced += delta;
    EXPECT_NEAR(sample.cycle_time, walking.cycle_time, 1.0e-4F);
    inputs.previous = sample.persistent;
    previous = sample;
  }

  EXPECT_NEAR(advanced, (6.0F / 60.0F) / walking.cycle_time, 0.02F);
  EXPECT_LT(previous.locomotion_blend, walking.locomotion_blend);
}

TEST(AnimationCoreLocomotionManifest, StridePresenceIsFullEvenForASlowWalk) {
  auto slow = walking_inputs();
  slow.speed = 0.9F;
  auto const sample = step_locomotion(slow, 0.0F, 1.0F, 0.0F, 1.0F, 120, 1.0F / 60.0F);

  EXPECT_LT(sample.locomotion_blend, 0.75F);
  EXPECT_GT(sample.locomotion_presence, 0.99F);
  EXPECT_LT(sample.run_presence, 0.01F);

  auto fast = walking_inputs();
  fast.speed = 2.4F;
  auto const brisk = step_locomotion(fast, 0.0F, 1.0F, 0.0F, 1.0F, 120, 1.0F / 60.0F);
  EXPECT_NEAR(brisk.locomotion_presence, sample.locomotion_presence, 0.01F);

  auto running = walking_inputs();
  running.movement_state = Animation::MovementState::Run;
  running.motion_state = Animation::HumanoidMotionState::Run;
  running.speed = 4.6F;
  auto const sprint =
      step_locomotion(running, 0.0F, 1.0F, 0.0F, 1.0F, 120, 1.0F / 60.0F);
  EXPECT_GT(sprint.run_presence, 0.99F);
}

TEST(AnimationCoreLocomotionManifest, MotionStateOwnsWalkRunSelection) {
  Animation::HumanoidLocomotionInputs inputs{};
  inputs.movement_state = Animation::MovementState::Walk;
  inputs.motion_state = Animation::HumanoidMotionState::Walk;
  inputs.speed = 3.30F;
  inputs.sample_time = 1.0F;

  auto const walking = Animation::resolve_humanoid_locomotion_sample(inputs);
  EXPECT_EQ(walking.state, Animation::HumanoidMotionState::Walk);

  inputs.movement_state = Animation::MovementState::Run;
  inputs.motion_state = Animation::HumanoidMotionState::Run;
  inputs.speed = 1.20F;
  auto const running = Animation::resolve_humanoid_locomotion_sample(inputs);
  EXPECT_EQ(running.state, Animation::HumanoidMotionState::Run);
}

TEST(AnimationCoreLocomotionManifest, WalkCadenceTightensAsSpeedRises) {
  Animation::HumanoidLocomotionInputs inputs{};
  inputs.movement_state = Animation::MovementState::Walk;
  inputs.motion_state = Animation::HumanoidMotionState::Walk;
  inputs.sample_time = 1.0F;

  inputs.speed = 1.25F;
  auto const slow_walk = Animation::resolve_humanoid_locomotion_sample(inputs);

  inputs.speed = 2.35F;
  auto const brisk_walk = Animation::resolve_humanoid_locomotion_sample(inputs);

  EXPECT_GT(slow_walk.cycle_time, brisk_walk.cycle_time);
  EXPECT_LT(slow_walk.stride_distance, brisk_walk.stride_distance);
}

TEST(AnimationCoreLocomotionManifest, IdlePhaseAdvancesOverTime) {
  Animation::HumanoidLocomotionInputs inputs{};
  inputs.movement_state = Animation::MovementState::Idle;
  inputs.motion_state = Animation::HumanoidMotionState::Idle;
  inputs.sample_time = 0.10F;
  inputs.phase_offset = 0.125F;

  auto const first = Animation::resolve_humanoid_locomotion_sample(inputs);

  inputs.sample_time = 0.90F;
  auto const second = Animation::resolve_humanoid_locomotion_sample(inputs);

  EXPECT_FLOAT_EQ(first.cycle_time, 1.6F);
  EXPECT_LT(first.cycle_phase, second.cycle_phase);
  EXPECT_NEAR(first.cycle_phase, 0.140625F, 1.0e-6F);
  EXPECT_NEAR(second.cycle_phase, 0.640625F, 1.0e-6F);
  EXPECT_FLOAT_EQ(first.stride_distance, 0.0F);
  EXPECT_FLOAT_EQ(second.stride_distance, 0.0F);
}

TEST(AnimationCoreLocomotionManifest,
     PersistentStateKeepsPhaseAdvancingDuringCadenceChanges) {
  auto wrapped_forward_delta = [](float start, float end) {
    float delta = end - start;
    if (delta < 0.0F) {
      delta += 1.0F;
    }
    return delta;
  };

  Animation::HumanoidLocomotionInputs inputs{};
  inputs.movement_state = Animation::MovementState::Walk;
  inputs.motion_state = Animation::HumanoidMotionState::Walk;
  inputs.phase_offset = 0.125F;
  inputs.has_persistent_state = true;
  inputs.allow_persistent_update = true;
  inputs.sample_time = 1.00F;
  inputs.speed = 1.25F;

  auto const first = Animation::resolve_humanoid_locomotion_sample(inputs);
  ASSERT_TRUE(first.write_persistent_state);

  inputs.previous = first.persistent;
  inputs.sample_time += 1.0F / 60.0F;
  inputs.speed = 2.35F;
  auto const second = Animation::resolve_humanoid_locomotion_sample(inputs);

  EXPECT_GT(wrapped_forward_delta(first.cycle_phase, second.cycle_phase), 0.01F);
  EXPECT_LT(second.cycle_time, first.cycle_time);
}

TEST(AnimationCoreLocomotionManifest, PersistentStatePreservesPhaseAcrossWalkRun) {
  auto wrapped_phase_delta = [](float a, float b) {
    float const direct = std::abs(a - b);
    return std::min(direct, 1.0F - direct);
  };

  Animation::HumanoidLocomotionInputs inputs{};
  inputs.movement_state = Animation::MovementState::Walk;
  inputs.motion_state = Animation::HumanoidMotionState::Walk;
  inputs.phase_offset = 0.125F;
  inputs.has_persistent_state = true;
  inputs.allow_persistent_update = true;
  inputs.sample_time = 1.50F;
  inputs.speed = 2.30F;

  auto const walking = Animation::resolve_humanoid_locomotion_sample(inputs);

  inputs.previous = walking.persistent;
  inputs.movement_state = Animation::MovementState::Run;
  inputs.motion_state = Animation::HumanoidMotionState::Run;
  inputs.sample_time += 1.0F / 60.0F;
  inputs.speed = 5.10F;
  auto const running = Animation::resolve_humanoid_locomotion_sample(inputs);

  EXPECT_EQ(walking.state, Animation::HumanoidMotionState::Walk);
  EXPECT_EQ(running.state, Animation::HumanoidMotionState::Run);
  EXPECT_LT(wrapped_phase_delta(walking.cycle_phase, running.cycle_phase), 0.08F);
  EXPECT_GT(running.run_blend, 0.0F);
}

TEST(AnimationCoreLocomotionManifest, DisabledPersistentWritesReturnPreviewOnly) {
  Animation::HumanoidLocomotionInputs inputs{};
  inputs.movement_state = Animation::MovementState::Walk;
  inputs.motion_state = Animation::HumanoidMotionState::Walk;
  inputs.phase_offset = 0.125F;
  inputs.has_persistent_state = true;
  inputs.allow_persistent_update = true;
  inputs.sample_time = 0.75F;
  inputs.speed = 2.30F;
  auto const seeded = Animation::resolve_humanoid_locomotion_sample(inputs);
  ASSERT_TRUE(seeded.write_persistent_state);

  inputs.previous = seeded.persistent;
  inputs.allow_persistent_update = false;
  inputs.movement_state = Animation::MovementState::Run;
  inputs.motion_state = Animation::HumanoidMotionState::Run;
  inputs.sample_time += 1.0F / 60.0F;
  inputs.speed = 5.10F;
  auto const preview = Animation::resolve_humanoid_locomotion_sample(inputs);

  EXPECT_FALSE(preview.write_persistent_state);
  EXPECT_FLOAT_EQ(preview.persistent.phase, seeded.persistent.phase);
  EXPECT_FLOAT_EQ(preview.persistent.filtered_speed, seeded.persistent.filtered_speed);
  EXPECT_FLOAT_EQ(preview.persistent.run_blend, seeded.persistent.run_blend);
  EXPECT_EQ(preview.persistent.state, seeded.persistent.state);
  EXPECT_GT(preview.run_blend, seeded.persistent.run_blend);
}

} // namespace
