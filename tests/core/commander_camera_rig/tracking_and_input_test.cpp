#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <numbers>
#include <optional>
#include <vector>

#include "animation/locomotion_manifest.h"
#include "app/commander/commander_control_controller.h"
#include "app/commander/rts_camera_bookmark.h"
#include "game/accessibility/commander_input_settings.h"
#include "game/accessibility/motion_settings.h"
#include "game/commander/commander_heading.h"
#include "game/core/commander_flight.h"
#include "game/core/commander_ride.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"
#include "tests/core/commander_camera_rig/rig_support.h"

namespace TestSupport::CommanderCamera {

TEST(CommanderCameraRig, TravelFramesTheOpenSideAndSettlesAtAWall) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  Game::Accessibility::CommanderInput::set_head_bob_enabled(false);
  Game::Accessibility::MotionSettings::set_camera_motion_scale(1.0F);
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = default_inputs();
  settle(rig, camera, inputs);
  auto const rest = camera.get_position();
  inputs.move_right_axis = 1;
  inputs.move_speed = 4.0F;
  inputs.run_held = true;
  settle(rig, camera, inputs);
  auto const right = camera.get_position();
  EXPECT_LT(right.x(), rest.x() - 0.12F);
  EXPECT_LT(right.z(), rest.z() - 0.12F);
  inputs.move_right_axis = -1;
  rig.update(camera, inputs);
  EXPECT_LT((camera.get_position() - right).length(), 0.03F);
  settle(rig, camera, inputs);
  EXPECT_GT(camera.get_position().x(), rest.x() + 0.12F);
  inputs.move_speed = 0.0F;
  settle(rig, camera, inputs);
  EXPECT_LT((camera.get_position() - rest).length(), 0.001F);
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

TEST(CommanderCameraRig, ChangingGaitWithoutAdvancingTimeKeepsTheEyeStill) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  Game::Accessibility::CommanderInput::set_head_bob_enabled(true);
  Game::Accessibility::MotionSettings::set_camera_motion_scale(1.0F);
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = default_inputs();
  inputs.move_speed = 2.0F;
  settle(rig, camera, inputs, 100);
  auto const before = camera.get_position();
  inputs.dt = 0.0F;
  inputs.move_speed = 5.4F;
  inputs.run_held = true;
  rig.update(camera, inputs);
  EXPECT_LT((camera.get_position() - before).length(), 1.0e-5F);
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

// Out of breath he drops to a walk and later runs again. The player holds the
// run all the while, and the lens keeps its frame.
TEST(CommanderCameraRig, LosingHisBreathForAMomentDoesNotPumpTheLens) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  Game::Accessibility::CommanderInput::set_head_bob_enabled(false);
  Game::Accessibility::MotionSettings::set_camera_motion_scale(1.0F);
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = default_inputs();
  inputs.move_speed = 5.2F;
  inputs.run_held = true;
  settle(rig, camera, inputs);
  float const boom = rig.trace().boom_unconstrained;
  float const fov = rig.trace().fov;
  for (int frame = 0; frame < 240; ++frame) {
    inputs.move_speed = (frame / 40) % 2 == 0 ? 2.7F : 5.2F;
    rig.update(camera, inputs);
    EXPECT_NEAR(rig.trace().boom_unconstrained, boom, 0.01F) << "frame " << frame;
    EXPECT_NEAR(rig.trace().fov, fov, 0.05F) << "frame " << frame;
  }

  inputs.run_held = false;
  inputs.move_speed = 2.7F;
  settle(rig, camera, inputs);
  EXPECT_LT(rig.trace().boom_unconstrained, boom - 0.2F)
      << "letting go of the run must bring the lens back in";
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

TEST(CommanderCameraRig, TheLensRidesAJumpAndADropWithoutASnap) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  Game::Accessibility::CommanderInput::set_head_bob_enabled(false);
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = default_inputs();
  inputs.commander_position = QVector3D(0.0F, 2.0F, 0.0F);
  settle(rig, camera, inputs);
  float previous = camera.get_position().y();
  float const top = previous;

  // He walks off a two metre ledge and lands on the ground below.
  float velocity = 0.0F;
  float largest_step = 0.0F;
  for (int frame = 0; frame < 180; ++frame) {
    velocity -= 6.25F * inputs.dt;
    inputs.commander_position.setY(
        std::max(0.0F, inputs.commander_position.y() + velocity * inputs.dt));
    inputs.airborne = inputs.commander_position.y() > 0.0F;
    rig.update(camera, inputs);
    float const now = camera.get_position().y();
    largest_step = std::max(largest_step, std::abs(now - previous));
    EXPECT_LE(now, previous + 0.002F) << "the lens bounced at frame " << frame;
    previous = now;
  }
  EXPECT_LT(largest_step, 0.10F);
  EXPECT_NEAR(top - previous, 2.0F, 0.05F);
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

TEST(CommanderCameraRig, ResetClearsSmoothedState) {
  CommanderCameraRig rig;
  Render::GL::Camera camera;

  auto inputs = default_inputs();
  inputs.move_speed = 2.0F;
  settle(rig, camera, inputs, 30);
  EXPECT_TRUE(rig.trace().valid);

  rig.reset();
  EXPECT_FALSE(rig.trace().valid);
  EXPECT_EQ(rig.aim_blend(), 0.0F);
  EXPECT_EQ(rig.framing_state(), CommanderFramingState::Explore);

  CommanderCameraRig fresh;
  rig.update(camera, inputs);
  fresh.update(camera, inputs);
  EXPECT_EQ(rig.eye(), fresh.eye()) << "something survived the reset";
  EXPECT_EQ(rig.fov(), fresh.fov());
}

namespace {

auto rig_inputs_at(float yaw,
                   const QVector3D& position,
                   float dt) -> App::Core::CommanderCameraInputs {
  App::Core::CommanderCameraInputs inputs;
  inputs.dt = dt;
  inputs.commander_scale = k_commander_scale;
  inputs.view_yaw_degrees = yaw;
  inputs.view_pitch_degrees = 0.0F;
  inputs.commander_position = position;
  return inputs;
}

} // namespace

TEST(CommanderCameraRigFeelTest, AMousePushedRightTurnsTheLensToItsOwnRight) {

  Game::Accessibility::CommanderInput::reset_to_defaults();
  App::Core::CommanderCameraRig rig;
  Render::GL::Camera camera;
  const QVector3D anchor(0.0F, 0.0F, 0.0F);

  for (float const start_yaw : {0.0F, 90.0F, 215.0F}) {
    CommanderControlController controller;
    controller.set_view_yaw(start_yaw);
    controller.set_view_pitch(0.0F);
    rig.reset();
    for (int settle = 0; settle < 60; ++settle) {
      static_cast<void>(rig.update(
          camera, rig_inputs_at(controller.view_yaw(), anchor, 1.0F / 60.0F)));
    }
    const QVector3D right_before = camera.get_right_vector();
    const QVector3D forward_before = camera.get_forward_vector();

    controller.mouse_move(60.0, 0.0);
    static_cast<void>(
        rig.update(camera, rig_inputs_at(controller.view_yaw(), anchor, 1.0F / 60.0F)));
    const QVector3D forward_after = camera.get_forward_vector();

    EXPECT_GT(QVector3D::dotProduct(forward_after - forward_before, right_before),
              0.05F)
        << "from yaw " << start_yaw
        << " a mouse moved right swung the view to the left";
  }
}

TEST(CommanderCameraRigFeelTest, MouseRotationIsAppliedWithoutSmoothingLag) {
  App::Core::CommanderCameraRig rig;
  Render::GL::Camera camera;
  const QVector3D anchor(0.0F, 0.0F, 0.0F);

  for (int settle = 0; settle < 240; ++settle) {
    static_cast<void>(rig.update(camera, rig_inputs_at(0.0F, anchor, 1.0F / 60.0F)));
  }
  const QVector3D settled_eye = camera.get_position();

  static_cast<void>(rig.update(camera, rig_inputs_at(90.0F, anchor, 1.0F / 60.0F)));
  const QVector3D turned_eye = camera.get_position();

  EXPECT_GT((turned_eye - settled_eye).length(), 2.0F)
      << "a 90 degree turn barely moved the eye, so rotation is still being smoothed";

  static_cast<void>(rig.update(camera, rig_inputs_at(90.0F, anchor, 1.0F / 60.0F)));
  EXPECT_LT((camera.get_position() - turned_eye).length(), 0.05F)
      << "the eye kept drifting after the turn finished";
}

TEST(CommanderCameraRigFeelTest, TheVisualAnchorLagsTheSimulationPositionButIsBounded) {
  App::Core::CommanderCameraRig rig;
  Render::GL::Camera camera;

  static_cast<void>(rig.update(
      camera, rig_inputs_at(0.0F, QVector3D(0.0F, 0.0F, 0.0F), 1.0F / 60.0F)));
  EXPECT_FLOAT_EQ(rig.trace().visual_anchor.x(), 0.0F);

  static_cast<void>(rig.update(
      camera, rig_inputs_at(0.0F, QVector3D(4.0F, 0.0F, 0.0F), 1.0F / 60.0F)));
  const float lagged_x = rig.trace().visual_anchor.x();
  EXPECT_GT(lagged_x, 0.0F) << "the anchor never followed the commander";
  EXPECT_LT(lagged_x, 4.0F) << "the anchor snapped instead of easing";
  EXPECT_GE(lagged_x, 4.0F - 0.31F) << "the anchor lagged further than the cap allows";

  for (int frame = 0; frame < 120; ++frame) {
    static_cast<void>(rig.update(
        camera, rig_inputs_at(0.0F, QVector3D(4.0F, 0.0F, 0.0F), 1.0F / 60.0F)));
  }
  EXPECT_NEAR(rig.trace().visual_anchor.x(), 4.0F, 0.01F);
}

TEST(CommanderCameraRigFeelTest, LookVelocityIsReportedForTheFrame) {
  App::Core::CommanderCameraRig rig;
  Render::GL::Camera camera;
  const QVector3D anchor(0.0F, 0.0F, 0.0F);

  static_cast<void>(rig.update(camera, rig_inputs_at(0.0F, anchor, 1.0F / 60.0F)));
  static_cast<void>(rig.update(camera, rig_inputs_at(6.0F, anchor, 1.0F / 60.0F)));
  EXPECT_NEAR(rig.trace().yaw_velocity, 360.0F, 1.0F);
  EXPECT_FLOAT_EQ(rig.trace().yaw, 6.0F);

  static_cast<void>(rig.update(camera, rig_inputs_at(6.0F, anchor, 1.0F / 60.0F)));
  EXPECT_FLOAT_EQ(rig.trace().yaw_velocity, 0.0F);
}

TEST(CommanderCameraRigFeelTest, YawVelocityCrossesTheSeamWithoutASpike) {
  App::Core::CommanderCameraRig rig;
  Render::GL::Camera camera;
  const QVector3D anchor(0.0F, 0.0F, 0.0F);

  static_cast<void>(rig.update(camera, rig_inputs_at(358.0F, anchor, 1.0F / 60.0F)));
  static_cast<void>(rig.update(camera, rig_inputs_at(2.0F, anchor, 1.0F / 60.0F)));
  EXPECT_NEAR(rig.trace().yaw_velocity, 240.0F, 1.0F);
}

TEST(RtsCameraBookmarkTest, EnteringAndLeavingCommanderModeKeepsTheStrategicView) {
  Render::GL::Camera rts;
  rts.set_perspective(52.0F, 16.0F / 9.0F, 0.2F, 240.0F);
  rts.look_at(QVector3D(12.0F, 20.0F, -8.0F),
              QVector3D(12.0F, 0.0F, 4.0F),
              QVector3D(0.0F, 1.0F, 0.0F));

  const auto bookmark = App::Core::RtsCameraBookmark::capture(rts);
  ASSERT_TRUE(bookmark.valid);

  rts.look_at(QVector3D(0.0F, 2.0F, 0.0F),
              QVector3D(0.0F, 2.0F, 1.0F),
              QVector3D(0.0F, 1.0F, 0.0F));
  rts.set_perspective(68.0F, 16.0F / 9.0F, 0.05F, 200.0F);

  bookmark.restore(rts);
  EXPECT_NEAR(rts.get_position().x(), 12.0F, 1.0e-4F);
  EXPECT_NEAR(rts.get_position().y(), 20.0F, 1.0e-4F);
  EXPECT_NEAR(rts.get_position().z(), -8.0F, 1.0e-4F);
  EXPECT_NEAR(rts.get_target().z(), 4.0F, 1.0e-4F);
  EXPECT_NEAR(rts.get_fov(), 52.0F, 1.0e-4F);
  EXPECT_NEAR(rts.get_far(), 240.0F, 1.0e-4F);
}

TEST(RtsCameraBookmarkTest, AnEmptyBookmarkLeavesTheCameraAlone) {
  Render::GL::Camera camera;
  camera.look_at(QVector3D(3.0F, 4.0F, 5.0F),
                 QVector3D(0.0F, 0.0F, 0.0F),
                 QVector3D(0.0F, 1.0F, 0.0F));

  const App::Core::RtsCameraBookmark empty;
  empty.restore(camera);

  EXPECT_NEAR(camera.get_position().x(), 3.0F, 1.0e-4F);
  EXPECT_NEAR(camera.get_position().z(), 5.0F, 1.0e-4F);
}

} // namespace TestSupport::CommanderCamera
