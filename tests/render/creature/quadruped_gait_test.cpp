#include <cmath>
#include <gtest/gtest.h>

#include "animation/quadruped_gait_manifest.h"
#include "animation/rig/quadruped_gait.h"
#include "render/creature/quadruped/turn_watch.h"

namespace {

using namespace Render::Creature::Quadruped;

auto to_core_dims(const Dimensions& dims) -> Animation::QuadrupedDimensions {
  return {
      .body_width = dims.body_width,
      .body_height = dims.body_height,
      .body_length = dims.body_length,
      .barrel_center_y = dims.barrel_center_y,
      .idle_bob_amplitude = dims.idle_bob_amplitude,
      .move_bob_amplitude = dims.move_bob_amplitude,
  };
}

auto to_core_gait(const Gait& gait) -> Animation::QuadrupedGait {
  return {
      .cycle_time = gait.cycle_time,
      .stride_swing = gait.stride_swing,
      .stride_lift = gait.stride_lift,
      .front_leg_phase = gait.front_leg_phase,
      .rear_leg_phase = gait.rear_leg_phase,
      .phase_offset = gait.phase_offset,
  };
}

TEST(QuadrupedGaitTest, PivotStepsSurviveRepeatedFramesButResetAfterASeek) {
  TurnWatch once;
  EXPECT_FLOAT_EQ(once.advance(175.0F, 0.0F), 0.0F);
  EXPECT_FLOAT_EQ(once.advance(-175.0F, 0.0F), 0.0F);
  float const rate = once.advance(-175.0F, 0.125F);
  EXPECT_GT(rate, 0.0F);
  EXPECT_LT(rate, 80.0F);

  TurnWatch split;
  (void)split.advance(175.0F, 0.0F);
  (void)split.advance(180.0F, 0.0625F);
  EXPECT_NEAR(split.advance(-175.0F, 0.125F), rate, 1.0e-5F);
  EXPECT_FLOAT_EQ(split.advance(15.0F, 0.0F), 0.0F);
  EXPECT_FLOAT_EQ(once.advance(15.0F, 2.0F), 0.0F);
}

TEST(QuadrupedGaitTest, WrapPhaseNormalizesNegativeAndOverflowInput) {
  EXPECT_NEAR(wrap_phase(-0.25F), 0.75F, 1.0e-6F);
  EXPECT_NEAR(wrap_phase(1.25F), 0.25F, 1.0e-6F);
}

TEST(AnimationCoreQuadrupedGaitManifest, WrapPhaseNormalizesNegativeAndOverflowInput) {
  EXPECT_NEAR(Animation::wrap_quadruped_phase(-0.25F), 0.75F, 1.0e-6F);
  EXPECT_NEAR(Animation::wrap_quadruped_phase(1.25F), 0.25F, 1.0e-6F);
}

TEST(QuadrupedGaitTest, DefaultFootPositionsAreMirroredAcrossBodyCenterline) {
  Dimensions dims;
  dims.body_width = 2.0F;
  dims.body_height = 1.0F;
  dims.body_length = 3.0F;
  QVector3D const barrel_center(0.1F, 0.8F, -0.2F);

  QVector3D const fl = default_foot_position(dims, LegId::FrontLeft, barrel_center);
  QVector3D const fr = default_foot_position(dims, LegId::FrontRight, barrel_center);
  QVector3D const bl = default_foot_position(dims, LegId::BackLeft, barrel_center);
  QVector3D const br = default_foot_position(dims, LegId::BackRight, barrel_center);

  EXPECT_NEAR(fl.x() - barrel_center.x(), -(fr.x() - barrel_center.x()), 1.0e-6F);
  EXPECT_NEAR(bl.x() - barrel_center.x(), -(br.x() - barrel_center.x()), 1.0e-6F);
  EXPECT_GT(fl.z(), bl.z());
  EXPECT_GT(fr.z(), br.z());
}

TEST(QuadrupedGaitTest, EvaluateCycleMotionRaisesLocomotionAndSwayWhenMoving) {
  Dimensions dims;
  dims.barrel_center_y = 0.9F;
  dims.idle_bob_amplitude = 0.01F;
  dims.move_bob_amplitude = 0.04F;

  Gait gait;
  gait.cycle_time = 0.8F;
  gait.stride_swing = 0.6F;
  gait.stride_lift = 0.22F;

  MotionSample const idle =
      evaluate_cycle_motion(dims, gait, 1.7F, false, false, false);
  MotionSample const moving =
      evaluate_cycle_motion(dims, gait, 1.7F, true, true, false);

  EXPECT_FALSE(idle.is_moving);
  EXPECT_TRUE(moving.is_moving);
  EXPECT_GT(moving.locomotion_intensity, idle.locomotion_intensity);
  EXPECT_GT(std::abs(moving.body_sway), std::abs(idle.body_sway));
  EXPECT_NEAR(idle.barrel_center.y(), dims.barrel_center_y + idle.bob, 1.0e-6F);
  EXPECT_NEAR(moving.barrel_center.y(), dims.barrel_center_y + moving.bob, 1.0e-6F);
}

TEST(AnimationCoreQuadrupedGaitManifest,
     EvaluateCycleMotionRaisesLocomotionAndSwayWhenMoving) {
  Animation::QuadrupedDimensions dims;
  dims.barrel_center_y = 0.9F;
  dims.idle_bob_amplitude = 0.01F;
  dims.move_bob_amplitude = 0.04F;

  Animation::QuadrupedGait gait;
  gait.cycle_time = 0.8F;
  gait.stride_swing = 0.6F;
  gait.stride_lift = 0.22F;

  auto const idle =
      Animation::resolve_quadruped_cycle_motion(dims, gait, 1.7F, false, false, false);
  auto const moving =
      Animation::resolve_quadruped_cycle_motion(dims, gait, 1.7F, true, true, false);

  EXPECT_FALSE(idle.is_moving);
  EXPECT_TRUE(moving.is_moving);
  EXPECT_GT(moving.locomotion_intensity, idle.locomotion_intensity);
  EXPECT_GT(std::abs(moving.body_sway), std::abs(idle.body_sway));
  EXPECT_NEAR(idle.barrel_center.y, dims.barrel_center_y + idle.bob, 1.0e-6F);
  EXPECT_NEAR(moving.barrel_center.y, dims.barrel_center_y + moving.bob, 1.0e-6F);
}

TEST(QuadrupedGaitTest, RenderAdapterMatchesAnimationCoreCycleMotion) {
  Dimensions dims;
  dims.body_width = 1.8F;
  dims.body_height = 1.1F;
  dims.body_length = 3.6F;
  dims.barrel_center_y = 0.9F;
  dims.idle_bob_amplitude = 0.01F;
  dims.move_bob_amplitude = 0.04F;

  Gait gait;
  gait.cycle_time = 0.8F;
  gait.stride_swing = 0.6F;
  gait.stride_lift = 0.22F;
  gait.phase_offset = 0.17F;

  auto const render = evaluate_cycle_motion(dims, gait, 1.7F, true, true, false);
  auto const core = Animation::resolve_quadruped_cycle_motion(
      to_core_dims(dims), to_core_gait(gait), 1.7F, true, true, false);

  EXPECT_FLOAT_EQ(render.phase, core.phase);
  EXPECT_FLOAT_EQ(render.bob, core.bob);
  EXPECT_FLOAT_EQ(render.locomotion_intensity, core.locomotion_intensity);
  EXPECT_FLOAT_EQ(render.body_sway, core.body_sway);
  EXPECT_EQ(render.is_moving, core.is_moving);
  EXPECT_EQ(render.is_fighting, core.is_fighting);
  EXPECT_FLOAT_EQ(render.barrel_center.x(), core.barrel_center.x);
  EXPECT_FLOAT_EQ(render.barrel_center.y(), core.barrel_center.y);
  EXPECT_FLOAT_EQ(render.barrel_center.z(), core.barrel_center.z);
}

TEST(QuadrupedGaitTest, SwingTargetMovesFeetForwardAlongLegSide) {
  Dimensions dims;
  dims.body_width = 1.8F;
  dims.body_height = 1.2F;
  dims.body_length = 4.0F;
  QVector3D const barrel_center(0.0F, 1.0F, 0.0F);

  QVector3D const front = swing_target(dims, LegId::FrontLeft, barrel_center, 0.5F);
  QVector3D const back = swing_target(dims, LegId::BackRight, barrel_center, 0.5F);

  EXPECT_GT(front.z(),
            default_foot_position(dims, LegId::FrontLeft, barrel_center).z());
  EXPECT_LT(back.z(), default_foot_position(dims, LegId::BackRight, barrel_center).z());
}

} // namespace

TEST(QuadrupedCadenceTest, CadenceStretchesWhenTheBodyMovesSlowerThanAuthored) {
  const Animation::QuadrupedCadenceInputs inputs{
      .ground_speed = 2.1F,
      .reference_speed = 4.2F,
      .authored_cycle_time = 0.55F,
      .authored_stride_swing = 0.62F,
      .stance_fraction = 0.44F,
      .stride_to_local = 0.56F,
  };

  const auto cadence = Animation::resolve_quadruped_cadence(inputs);

  EXPECT_NEAR(cadence.cycle_time, 1.10F, 1.0e-3F);
}

TEST(QuadrupedCadenceTest, CadenceCompressesWhenTheBodyOutrunsTheAuthoredGait) {
  const Animation::QuadrupedCadenceInputs inputs{
      .ground_speed = 8.4F,
      .reference_speed = 4.2F,
      .authored_cycle_time = 0.55F,
      .authored_stride_swing = 0.62F,
      .stance_fraction = 0.44F,
      .stride_to_local = 0.56F,
  };

  const auto cadence = Animation::resolve_quadruped_cadence(inputs);

  EXPECT_NEAR(cadence.cycle_time, 0.55F * inputs.min_cycle_scale, 1.0e-3F);
}

TEST(QuadrupedCadenceTest, StanceSweepTracksTheGroundDistanceItCovers) {
  const Animation::QuadrupedCadenceInputs inputs{
      .ground_speed = 4.2F,
      .reference_speed = 4.2F,
      .authored_cycle_time = 0.55F,
      .authored_stride_swing = 0.62F,
      .stance_fraction = 0.44F,
      .stride_to_local = 0.56F,
      .max_stride_scale = 6.0F,
  };

  const auto cadence = Animation::resolve_quadruped_cadence(inputs);

  EXPECT_NEAR(cadence.ground_tracking, 1.0F, 1.0e-3F);
  EXPECT_GT(cadence.stride_swing, inputs.authored_stride_swing);
}

TEST(QuadrupedCadenceTest, StrideNeverShrinksBelowTheAuthoredSweep) {
  const Animation::QuadrupedCadenceInputs inputs{
      .ground_speed = 0.4F,
      .reference_speed = 4.2F,
      .authored_cycle_time = 0.55F,
      .authored_stride_swing = 0.62F,
      .stance_fraction = 0.44F,
      .stride_to_local = 0.56F,
  };

  const auto cadence = Animation::resolve_quadruped_cadence(inputs);

  EXPECT_GE(cadence.stride_swing, inputs.authored_stride_swing);
}

TEST(QuadrupedCadenceTest, StandingStillKeepsTheAuthoredGait) {
  const Animation::QuadrupedCadenceInputs inputs{
      .ground_speed = 0.0F,
      .reference_speed = 4.2F,
      .authored_cycle_time = 0.55F,
      .authored_stride_swing = 0.62F,
  };

  const auto cadence = Animation::resolve_quadruped_cadence(inputs);

  EXPECT_FLOAT_EQ(cadence.cycle_time, inputs.authored_cycle_time);
  EXPECT_FLOAT_EQ(cadence.stride_swing, inputs.authored_stride_swing);
}
