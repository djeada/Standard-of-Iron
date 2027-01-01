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

TEST(CommanderCameraRig, BowAimOverridesEveryOtherFraming) {
  EXPECT_EQ(CommanderCameraRig::select_framing(true, true, FightContext::Duel),
            CommanderFramingState::BowAim);
  EXPECT_EQ(CommanderCameraRig::select_framing(true, false, FightContext::None),
            CommanderFramingState::BowAim);
}

TEST(CommanderCameraRig, DuelLockNeedsBothALockAndADuelContext) {
  EXPECT_EQ(CommanderCameraRig::select_framing(false, true, FightContext::Duel),
            CommanderFramingState::DuelLock);
  EXPECT_EQ(CommanderCameraRig::select_framing(false, false, FightContext::Duel),
            CommanderFramingState::Melee);
  EXPECT_EQ(CommanderCameraRig::select_framing(false, true, FightContext::Skirmish),
            CommanderFramingState::Melee);
}

TEST(CommanderCameraRig, NoRingMeansExploreFraming) {
  EXPECT_EQ(CommanderCameraRig::select_framing(false, false, FightContext::None),
            CommanderFramingState::Explore);
}

TEST(CommanderCameraRig, FinishingShotMovesInAndAcrossBothFightersThenReleases) {
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = default_inputs();
  inputs.fight_context = FightContext::Skirmish;
  inputs.view_pitch_degrees = Game::Commander::k_commander_rest_view_pitch_degrees;
  settle(rig, camera, inputs);
  auto const eye = rig.eye();
  auto const forward = rig.forward();
  float const fov = rig.fov();
  QVector3D const impact(0.65F, 0.65F, 1.3F);
  auto const alignment = [&] {
    return QVector3D::dotProduct(rig.forward(), (impact - rig.eye()).normalized());
  };
  float const before = alignment();

  inputs.finishing_blow = {.focus = impact, .presence = 1.0F};
  settle(rig, camera, inputs, 24);
  EXPECT_LT(rig.fov(), fov - 6.0F);
  EXPECT_LT(rig.eye().y(), eye.y());
  EXPECT_LT((rig.eye() - impact).length(), (eye - impact).length());
  EXPECT_GT(alignment(), before);
  float const side = rig.eye().x();
  inputs.finishing_blow.sweep = 1.0F;
  settle(rig, camera, inputs, 12);
  EXPECT_GT(std::abs(rig.eye().x() - side), 0.1F);
  EXPECT_TRUE(camera.is_in_frustum(rig.trace().pivot, 0.0F));
  EXPECT_TRUE(camera.is_in_frustum(impact, 0.0F));

  inputs.finishing_blow = {};
  settle(rig, camera, inputs);
  EXPECT_NEAR(rig.fov(), fov, 0.1F);
  EXPECT_LT((rig.eye() - eye).length(), 0.02F);
  EXPECT_GT(QVector3D::dotProduct(rig.forward(), forward), 0.999F);
}

TEST(CommanderCameraRig, DrawingAndRecoveringKeepTheBowReticleOnTheSamePoint) {
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = default_inputs();
  inputs.bow_ready = true;
  inputs.view_pitch_degrees = -8.0F;
  inputs.view_yaw_degrees = 43.0F;
  settle(rig, camera, inputs);
  auto const ready_fov = rig.fov();
  auto const aim_point = rig.eye() + rig.forward() * 6.0F;
  EXPECT_LT(rig.aim_blend(), 0.01F);
  for (bool const drawing : {true, false}) {
    inputs.aiming_bow = drawing;
    for (int i = 0; i < 80; ++i) {
      rig.update(camera, inputs);
      auto const to_point = (aim_point - rig.eye()).normalized();
      EXPECT_GT(QVector3D::dotProduct(to_point, rig.forward()), 0.99999F);
    }
    if (drawing) {
      EXPECT_LT(rig.fov(), ready_fov - 8.0F);
      EXPECT_GT(rig.aim_blend(), 0.99F);
    } else {
      EXPECT_NEAR(rig.fov(), ready_fov, 0.1F);
      EXPECT_LT(rig.aim_blend(), 0.01F);
    }
  }
}

TEST(CommanderCameraRig, AimingTightensTheFieldOfView) {
  CommanderCameraRig rig;
  Render::GL::Camera camera;

  auto inputs = default_inputs();
  settle(rig, camera, inputs);
  float const hip_fov = rig.fov();

  inputs.aiming_bow = true;
  settle(rig, camera, inputs);
  float const aim_fov = rig.fov();

  EXPECT_LT(aim_fov, hip_fov - 8.0F);
  EXPECT_GT(rig.aim_blend(), 0.9F);
  EXPECT_EQ(rig.framing_state(), CommanderFramingState::BowAim);
}

namespace {

struct LensExcursion {
  float boom_span{0.0F};
  float vertical_span{0.0F};
  float lateral_span{0.0F};
  float fov_span{0.0F};
  float roll_span{0.0F};
};

auto measure(CommanderCameraRig& rig,
             Render::GL::Camera& camera,
             CommanderCameraInputs inputs,
             int frames) -> LensExcursion {
  float min_x = 0.0F;
  float max_x = 0.0F;
  float min_y = 0.0F;
  float max_y = 0.0F;
  float min_boom = 0.0F;
  float max_boom = 0.0F;
  float min_fov = 0.0F;
  float max_fov = 0.0F;
  float min_up = 0.0F;
  float max_up = 0.0F;
  for (int frame = 0; frame < frames; ++frame) {
    rig.update(camera, inputs);
    auto const& trace = rig.trace();
    QVector3D const boom = trace.eye_resolved - trace.pivot;
    float const up_x = camera.get_up_vector().x();
    if (frame == 0) {
      min_x = max_x = boom.x();
      min_y = max_y = boom.y();
      min_boom = max_boom = boom.length();
      min_fov = max_fov = trace.fov;
      min_up = max_up = up_x;
      continue;
    }
    min_x = std::min(min_x, boom.x());
    max_x = std::max(max_x, boom.x());
    min_y = std::min(min_y, boom.y());
    max_y = std::max(max_y, boom.y());
    min_boom = std::min(min_boom, boom.length());
    max_boom = std::max(max_boom, boom.length());
    min_fov = std::min(min_fov, trace.fov);
    max_fov = std::max(max_fov, trace.fov);
    min_up = std::min(min_up, up_x);
    max_up = std::max(max_up, up_x);
  }
  return {.boom_span = max_boom - min_boom,
          .vertical_span = max_y - min_y,
          .lateral_span = max_x - min_x,
          .fov_span = max_fov - min_fov,
          .roll_span = max_up - min_up};
}

} // namespace

TEST(CommanderCameraRig, EnteringCommanderModeIsNotAZoom) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto const inputs = default_inputs();

  rig.update(camera, inputs);
  float const first_fov = rig.fov();
  settle(rig, camera, inputs);

  EXPECT_NEAR(first_fov, rig.fov(), 0.01F)
      << "entering commander mode moved the field of view from " << first_fov << " to "
      << rig.fov() << " with no input asking for it";
}

TEST(CommanderCameraRig, TheNeutralCameraIsCompletelyStill) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  Game::Accessibility::MotionSettings::set_camera_motion_scale(0.0F);

  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = default_inputs();
  settle(rig, camera, inputs);

  auto const idle = measure(rig, camera, inputs, 240);
  EXPECT_LT(idle.vertical_span, 1.0e-4F) << "a neutral lens must not breathe";
  EXPECT_LT(idle.fov_span, 1.0e-4F);
  EXPECT_LT(idle.roll_span, 1.0e-4F);

  inputs.move_speed = 5.375F;
  inputs.run_held = true;
  inputs.move_right_axis = 1;
  settle(rig, camera, inputs, 120);
  auto const running = measure(rig, camera, inputs, 240);
  EXPECT_LT(running.vertical_span, 1.0e-4F)
      << "a neutral lens must not bob while the commander runs";
  EXPECT_LT(running.lateral_span, 1.0e-4F);
  EXPECT_LT(running.fov_span, 1.0e-4F)
      << "a neutral lens must not take the sprint field-of-view boost";
  EXPECT_LT(running.roll_span, 1.0e-4F)
      << "a neutral lens must not roll the horizon into a strafe";

  Game::Accessibility::MotionSettings::set_camera_motion_scale(1.0F);
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

TEST(CommanderCameraRig, TurningOffHeadBobAlsoStopsTheIdleBreathing) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  Game::Accessibility::CommanderInput::set_head_bob_enabled(false);

  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = default_inputs();
  settle(rig, camera, inputs);

  auto const idle = measure(rig, camera, inputs, 400);
  EXPECT_LT(idle.vertical_span, 1.0e-4F)
      << "head bob off still breathed the lens by " << idle.vertical_span << " m";

  // The lens draws back for the run slowly; measure once it has.
  inputs.move_speed = 5.375F;
  inputs.run_held = true;
  settle(rig, camera, inputs, 360);
  auto const running = measure(rig, camera, inputs, 400);
  EXPECT_LT(running.vertical_span, 1.0e-4F)
      << "head bob off still breathed the lens while running by "
      << running.vertical_span << " m";

  Game::Accessibility::CommanderInput::reset_to_defaults();
}

TEST(CommanderCameraRig, TheAnchorTrailsTheSameDistanceInEveryDirection) {
  Game::Accessibility::CommanderInput::reset_to_defaults();

  auto lag_along = [](float dir_x, float dir_z) {
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    auto inputs = default_inputs();
    inputs.move_speed = 5.375F;
    inputs.run_held = true;
    QVector3D position;
    QVector3D const step =
        QVector3D(dir_x, 0.0F, dir_z).normalized() * (5.375F / 60.0F);
    for (int frame = 0; frame < 400; ++frame) {
      inputs.commander_position = position;
      rig.update(camera, inputs);
      position += step;
    }
    return rig.trace().anchor_lag;
  };

  float const axis_lag = lag_along(0.0F, 1.0F);
  float const diagonal_lag = lag_along(1.0F, 1.0F);

  EXPECT_GT(axis_lag, 0.0F);
  EXPECT_NEAR(diagonal_lag, axis_lag, 0.005F)
      << "diagonal travel lags " << diagonal_lag << " m against " << axis_lag
      << " m along an axis";
  EXPECT_LT(axis_lag, 0.30F)
      << "an ordinary sprint must be governed by the follow filter, not by the "
         "teleport clamp";
}

namespace {

// What a blow does to the lens in the second after it lands, against a twin
// that takes none, in the commander's own metres.
struct Pushed {
  QVector3D furthest{};
  QVector3D last{};
  float longest_step{0.0F};
  float turned{0.0F};
  float zoomed{0.0F};
};

auto push_lens(const QVector3D& blow, const CommanderCameraInputs& inputs) -> Pushed {
  CommanderCameraRig struck;
  CommanderCameraRig calm;
  Render::GL::Camera camera;
  settle(struck, camera, inputs);
  settle(calm, camera, inputs);
  struck.push(blow);
  Pushed out;
  for (int frame = 0; frame < 60; ++frame) {
    struck.update(camera, inputs);
    calm.update(camera, inputs);
    QVector3D const moved = (struck.eye() - calm.eye()) / inputs.commander_scale;
    out.longest_step = std::max(out.longest_step, (moved - out.last).length());
    out.furthest =
        moved.lengthSquared() > out.furthest.lengthSquared() ? moved : out.furthest;
    out.turned = std::max(out.turned, (struck.forward() - calm.forward()).length());
    out.zoomed = std::max(out.zoomed, std::abs(struck.fov() - calm.fov()));
    out.last = moved;
  }
  return out;
}

} // namespace

TEST(CommanderCameraRig, ABlowCarriesTheLensAlongWithItAndLetsItBack) {
  auto const inputs = default_inputs();
  for (QVector3D const& way : {QVector3D(1.0F, 0.0F, 0.0F),
                               QVector3D(0.0F, 0.0F, 1.0F),
                               QVector3D(-0.6F, -0.8F, 0.0F)}) {
    auto const pushed = push_lens(way, inputs);
    EXPECT_GT(QVector3D::dotProduct(pushed.furthest, way), 0.03F)
        << "an ordinary blow must be felt, the way it was struck";
    EXPECT_LT(pushed.furthest.length(), 0.04F);
    EXPECT_LT(pushed.last.length(), 0.001F) << "the lens never came back";
    EXPECT_LT(pushed.turned, 1.0e-4F) << "a blow must not turn the player's view";
    EXPECT_LT(pushed.zoomed, 1.0e-3F) << "a blow must not pump the lens";
  }
}

TEST(CommanderCameraRig, EvenTheHeaviestBlowOnlyNudgesTheLens) {
  auto const pushed = push_lens(QVector3D(20.0F, 0.0F, 0.0F), default_inputs());
  EXPECT_LT(pushed.furthest.length(), 0.105F);
  EXPECT_LT(pushed.longest_step, 0.06F) << "the lens jumped instead of being carried";
}

TEST(CommanderCameraRig, ABlowLeavesTheLensAloneWhenTheCameraImpulseIsDisabled) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  Game::Accessibility::CommanderInput::set_camera_impulse_enabled(false);
  auto inputs = default_inputs();
  auto const pushed = push_lens(QVector3D(1.0F, 0.0F, 0.0F), inputs);
  EXPECT_FLOAT_EQ(pushed.furthest.length(), 0.0F);

  CommanderCameraRig rig;
  Render::GL::Camera camera;
  settle(rig, camera, inputs);
  float const rest_fov = rig.fov();
  inputs.dodge_rolling = true;
  settle(rig, camera, inputs, 30);
  EXPECT_NEAR(rig.fov(), rest_fov, 0.05F) << "a leap opened the lens all the same";
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

TEST(CommanderCameraRig, ALeapOpensTheLensALittleAndClosesItAgain) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = default_inputs();
  settle(rig, camera, inputs);
  float const rest_fov = rig.fov();
  inputs.dodge_rolling = true;
  settle(rig, camera, inputs, 24);
  EXPECT_GT(rig.fov(), rest_fov + 1.0F);
  EXPECT_LT(rig.fov(), rest_fov + 2.1F);
  inputs.dodge_rolling = false;
  settle(rig, camera, inputs);
  EXPECT_NEAR(rig.fov(), rest_fov, 0.05F);
}

TEST(CommanderCameraRig, BothFootfallsSurviveDisablingBobButStopOffTheGround) {
  for (bool const bob : {true, false}) {
    Game::Accessibility::CommanderInput::set_head_bob_enabled(bob);
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    auto inputs = default_inputs();
    inputs.move_speed = Animation::k_humanoid_walk_cycle_distance;
    int contacts = 0;
    for (int step = 0; step < 3 * 60; ++step) {
      contacts += rig.update(camera, inputs) ? 1 : 0;
    }
    EXPECT_EQ(contacts, 6);
    inputs.airborne = true;
    for (int step = 0; step < 60; ++step) {
      EXPECT_FALSE(rig.update(camera, inputs));
    }
    inputs.airborne = false;
    inputs.dodge_rolling = true;
    for (int step = 0; step < 60; ++step) {
      EXPECT_FALSE(rig.update(camera, inputs));
    }
  }
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

} // namespace TestSupport::CommanderCamera
