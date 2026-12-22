#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <vector>

#include "animation/locomotion_manifest.h"
#include "app/commander/commander_camera_rig.h"
#include "app/commander/commander_control_controller.h"
#include "app/commander/rts_camera_bookmark.h"
#include "core/component_commander.h"
#include "game/accessibility/commander_input_settings.h"
#include "game/accessibility/motion_settings.h"
#include "game/commander/commander_heading.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/building_line_of_sight.h"
#include "game/systems/camera_obstruction.h"
#include "game/systems/navigation/gate_service.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"
#include "scene/camera.h"

using App::Core::CommanderCameraInputs;
using App::Core::CommanderCameraRig;
using Engine::Core::FightContext;
using Game::Commander::CommanderFramingState;

namespace {

auto default_inputs() -> CommanderCameraInputs {
  CommanderCameraInputs inputs;
  inputs.dt = 1.0F / 60.0F;
  inputs.fight_context = FightContext::None;
  return inputs;
}

void settle(CommanderCameraRig& rig,
            Render::GL::Camera& camera,
            const CommanderCameraInputs& inputs,
            int steps = 240) {
  for (int i = 0; i < steps; ++i) {
    rig.update(camera, inputs);
  }
}

} // namespace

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

TEST(CommanderCameraRig, AimingTightensTheFieldOfView) {
  CommanderCameraRig rig;
  Render::GL::Camera camera;

  auto inputs = default_inputs();
  settle(rig, camera, inputs);
  float const hip_fov = rig.fov();

  inputs.aiming_bow = true;
  settle(rig, camera, inputs);
  float const aim_fov = rig.fov();

  EXPECT_GT(hip_fov, 60.0F);
  EXPECT_LT(aim_fov, 55.0F);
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

TEST(CommanderCameraRig, ImpactKickDecaysBackToRest) {
  CommanderCameraRig rig;
  Render::GL::Camera camera;

  auto inputs = default_inputs();
  settle(rig, camera, inputs);
  float const rest_fov = rig.fov();

  rig.add_impact_kick(1.0F);
  rig.update(camera, inputs);
  float const kicked_fov = rig.fov();
  EXPECT_GT(kicked_fov, rest_fov);

  settle(rig, camera, inputs);
  EXPECT_NEAR(rig.fov(), rest_fov, 0.1F);
}

TEST(CommanderCameraRig, ImpactKickRespectsItsAmplitudeAndVelocityBudget) {
  CommanderCameraRig rig;
  Render::GL::Camera camera;

  auto inputs = default_inputs();
  settle(rig, camera, inputs);
  float const rest_fov = rig.fov();

  rig.add_impact_kick(20.0F);
  float previous = rest_fov;
  float peak = rest_fov;
  for (int frame = 0; frame < 60; ++frame) {
    rig.update(camera, inputs);
    float const now = rig.fov();
    EXPECT_LE(std::abs(now - previous), (45.0F * inputs.dt) + 1.0e-3F)
        << "the impulse may not move the FOV faster than its velocity budget";
    peak = std::max(peak, now);
    previous = now;
  }

  EXPECT_LE(peak - rest_fov, 3.0F + 1.0e-3F)
      << "an oversized impact must still clamp to the authored amplitude budget";
}

TEST(CommanderCameraRig, ImpactKickIsOffWhenTheCameraImpulseIsDisabled) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  Game::Accessibility::CommanderInput::set_camera_impulse_enabled(false);

  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = default_inputs();
  settle(rig, camera, inputs);
  float const rest_fov = rig.fov();

  rig.add_impact_kick(1.0F);
  inputs.dodge_fov_kick = 4.5F;
  rig.update(camera, inputs);
  EXPECT_NEAR(rig.fov(), rest_fov, 0.05F);

  Game::Accessibility::CommanderInput::reset_to_defaults();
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

namespace {

[[nodiscard]] auto screen_fraction_y(const Game::Commander::CommanderCameraTrace& trace,
                                     const QVector3D& world,
                                     float aspect) -> float {
  QVector3D const forward = (trace.target_resolved - trace.eye_resolved).normalized();
  QVector3D const right =
      QVector3D::crossProduct(forward, QVector3D(0.0F, 1.0F, 0.0F)).normalized();
  QVector3D const up = QVector3D::crossProduct(right, forward);
  QVector3D const offset = world - trace.eye_resolved;
  float const depth = QVector3D::dotProduct(offset, forward);
  if (depth <= 1.0e-4F) {
    return std::numeric_limits<float>::quiet_NaN();
  }
  float const half = std::tan(trace.fov * 0.5F * 0.017453292519943295F);
  static_cast<void>(aspect);
  float const ndc_y = (QVector3D::dotProduct(offset, up) / depth) / half;
  return 0.5F - (ndc_y * 0.5F);
}

inline constexpr float k_commander_render_height = 1.36F;

struct BodyFraming {
  float feet{0.0F};
  float head{0.0F};
};

[[nodiscard]] auto body_framing(CommanderCameraRig& rig,
                                Render::GL::Camera& camera,
                                CommanderCameraInputs inputs,
                                float aspect) -> BodyFraming {
  settle(rig, camera, inputs);
  auto const& trace = rig.trace();
  QVector3D const feet = inputs.commander_position;
  QVector3D const head = feet + QVector3D(0.0F, k_commander_render_height, 0.0F);
  return {.feet = screen_fraction_y(trace, feet, aspect),
          .head = screen_fraction_y(trace, head, aspect)};
}

} // namespace

TEST(CommanderCameraRig, TheOrdinaryViewKeepsTheWholeCommanderInFrame) {
  Game::Accessibility::CommanderInput::reset_to_defaults();

  struct Case {
    const char* name;
    FightContext context;
    bool close_mode;
  };
  std::array<Case, 6> const cases{{
      {"explore", FightContext::None, false},
      {"explore close", FightContext::None, true},
      {"melee", FightContext::Skirmish, false},
      {"melee close", FightContext::Skirmish, true},
      {"duel lock", FightContext::Duel, false},
      {"duel lock close", FightContext::Duel, true},
  }};

  for (float const aspect : {16.0F / 9.0F, 21.0F / 9.0F, 4.0F / 3.0F}) {
    for (auto const& one : cases) {
      CommanderCameraRig rig;
      Render::GL::Camera camera;
      auto inputs = default_inputs();
      inputs.view_pitch_degrees = k_commander_rest_view_pitch_degrees;
      inputs.close_camera_mode = one.close_mode;
      inputs.fight_context = one.context;
      inputs.lock_target_active = one.context == FightContext::Duel;
      if (inputs.lock_target_active) {
        inputs.lock_target_position = QVector3D(0.0F, 0.0F, 4.0F);
      }
      auto const framing = body_framing(rig, camera, inputs, aspect);

      EXPECT_LT(framing.feet, 0.94F)
          << one.name << " at aspect " << aspect << ": the feet sit at screen y "
          << framing.feet << ", against the bottom edge";
      EXPECT_GT(framing.feet, 0.55F)
          << one.name << " at aspect " << aspect
          << ": the commander is stranded in the middle of the frame at "
          << framing.feet;
      EXPECT_GT(framing.head, 0.15F)
          << one.name << " at aspect " << aspect
          << ": the head is crowding the top edge at " << framing.head;
      EXPECT_GT(framing.feet - framing.head, 0.20F)
          << one.name << " at aspect " << aspect << ": the commander only fills "
          << (framing.feet - framing.head) << " of the frame height";
    }
  }
}

TEST(CommanderCameraRig, ACrowdLiftsTheLensOverTheHeadsWithoutLosingTheCommander) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  CommanderCameraRig open_rig;
  Render::GL::Camera open_camera;
  auto inputs = default_inputs();
  inputs.view_pitch_degrees = k_commander_rest_view_pitch_degrees;
  inputs.fight_context = FightContext::Skirmish;
  settle(open_rig, open_camera, inputs);
  float const open_eye_y = open_rig.trace().eye_resolved.y();

  CommanderCameraRig rig;
  Render::GL::Camera camera;
  settle(rig, camera, inputs);
  inputs.crowd_density = 1.0F;
  float previous_y = rig.trace().eye_resolved.y();
  float worst_step = 0.0F;
  for (int frame = 0; frame < 240; ++frame) {
    rig.update(camera, inputs);
    float const eye_y = rig.trace().eye_resolved.y();
    worst_step = std::max(worst_step, std::abs(eye_y - previous_y));
    previous_y = eye_y;
  }
  EXPECT_GT(previous_y, open_eye_y + 0.4F)
      << "a commander buried in a melee was framed from shoulder height, behind a "
         "wall of helmets";
  EXPECT_LT(previous_y, open_eye_y + 1.0F)
      << "a crowd must not turn the chase camera into an aerial view of the melee";
  EXPECT_LT(worst_step, 0.05F) << "the crowd lift must ease in, not jump";

  auto const framing = body_framing(rig, camera, inputs, 16.0F / 9.0F);
  EXPECT_LT(framing.feet, 0.94F);
  EXPECT_GT(framing.head, 0.15F);
}

TEST(CommanderCameraRig, LockingOnEasesTheViewInsteadOfJoltingIt) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = default_inputs();
  inputs.view_pitch_degrees = k_commander_rest_view_pitch_degrees;
  settle(rig, camera, inputs);

  inputs.lock_target_active = true;
  inputs.lock_target_position = QVector3D(1.5F, 0.0F, 8.0F);
  QVector3D previous = rig.trace().target_resolved;
  float first_step = -1.0F;
  float worst_step = 0.0F;
  for (int frame = 0; frame < 90; ++frame) {
    rig.update(camera, inputs);
    float const step = (rig.trace().target_resolved - previous).length();
    if (first_step < 0.0F) {
      first_step = step;
    }
    worst_step = std::max(worst_step, step);
    previous = rig.trace().target_resolved;
  }
  EXPECT_LT(first_step, 0.12F)
      << "locking on threw the look target a metre in the first frame";
  EXPECT_GT(worst_step, first_step)
      << "the blend must accelerate, not start at full speed";

  QVector3D const settled = rig.trace().target_resolved;
  rig.update(camera, inputs);
  EXPECT_LT((rig.trace().target_resolved - settled).length(), 0.02F)
      << "the lock framing has to have settled within a second and a half";
}

TEST(CommanderCameraRig, LookingUpAndDownKeepsTheCommanderOnScreen) {
  Game::Accessibility::CommanderInput::reset_to_defaults();

  for (float const pitch :
       {-60.0F, -40.0F, -20.0F, k_commander_rest_view_pitch_degrees, 0.0F, 10.0F}) {
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    auto inputs = default_inputs();
    inputs.view_pitch_degrees = pitch;
    auto const framing = body_framing(rig, camera, inputs, 16.0F / 9.0F);

    EXPECT_TRUE(std::isfinite(framing.feet))
        << "pitch " << pitch << ": the commander fell behind the lens";
    EXPECT_LT(framing.head, 0.98F) << "pitch " << pitch
                                   << ": the whole commander left the bottom of the "
                                      "frame";
    EXPECT_GT(framing.feet, 0.02F)
        << "pitch " << pitch << ": the whole commander left the top of the frame";
  }
}

TEST(CommanderCameraRig, MeleeFramingLooksDownAtTheFightButAimingDoesNot) {
  CommanderCameraRig melee_rig;
  CommanderCameraRig explore_rig;
  Render::GL::Camera camera;

  auto explore = default_inputs();
  settle(explore_rig, camera, explore);

  auto melee = default_inputs();
  melee.fight_context = FightContext::Skirmish;
  settle(melee_rig, camera, melee);

  ASSERT_EQ(melee_rig.framing_state(), CommanderFramingState::Melee);
  EXPECT_LT(melee_rig.forward().y(), explore_rig.forward().y())
      << "melee framing must tilt toward the fight so it fills the frame";

  CommanderCameraRig aim_rig;
  auto aiming = default_inputs();
  aiming.fight_context = FightContext::Skirmish;
  aiming.aiming_bow = true;
  settle(aim_rig, camera, aiming);

  ASSERT_EQ(aim_rig.framing_state(), CommanderFramingState::BowAim);

  EXPECT_NEAR(aim_rig.forward().y(),
              std::sin(aiming.view_pitch_degrees * 0.017453292519943295F),
              0.02F)
      << "the bow reticle is the camera axis; aiming may never be tilted off it";
  EXPECT_LT(explore_rig.forward().y(), aim_rig.forward().y() - 0.05F)
      << "the exploring framing does look down; the aiming one does not";
}

TEST(CommanderCameraRig, ALockedBowConvergesFromTheShoulderAndAllowsManualAim) {
  for (float const hz : {30.0F, 60.0F, 120.0F}) {
    for (float const distance : {1.8F, 7.0F, 15.0F}) {
      CommanderCameraRig rig;
      Render::GL::Camera camera;
      auto inputs = default_inputs();
      inputs.dt = 1.0F / hz;
      inputs.view_pitch_degrees = k_commander_rest_view_pitch_degrees;
      inputs.lock_target_active = true;
      inputs.lock_target_position = QVector3D(0.0F, 0.3F, distance);
      inputs.lock_target_scale = 0.62F;
      settle(rig, camera, inputs, static_cast<int>(hz));
      inputs.aiming_bow = true;
      settle(rig, camera, inputs, static_cast<int>(0.7F * hz));
      auto at_range = [&]() {
        return rig.eye() +
               rig.forward() * ((distance - rig.eye().z()) / rig.forward().z());
      };
      auto const chest = *inputs.lock_target_position +
                         QVector3D(0.0F,
                                   Game::Systems::RpgCombat::k_hurt_body_chest_height *
                                       inputs.lock_target_scale,
                                   0.0F);
      EXPECT_LT((at_range() - chest).length(), 0.04F) << hz << " Hz at " << distance;
      inputs.view_pitch_degrees += 3.0F;
      settle(rig, camera, inputs, static_cast<int>(0.1F * hz));
      EXPECT_GT(at_range().y(), chest.y() + 0.12F);
      inputs.view_yaw_degrees = 7.0F;
      settle(rig, camera, inputs, static_cast<int>(0.1F * hz));
      EXPECT_GT(at_range().x(), 0.10F);
    }
  }
}

TEST(CommanderCameraRig, AnEnemyAtArmsLengthDoesNotTipTheLensIntoTheGround) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  auto forward_y_with_lock_at = [](float distance) {
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    auto inputs = default_inputs();
    inputs.view_pitch_degrees = k_commander_rest_view_pitch_degrees;
    inputs.fight_context = FightContext::Skirmish;
    inputs.crowd_density = 1.0F;
    inputs.lock_target_active = true;
    inputs.lock_target_position = QVector3D(0.0F, 0.0F, distance);
    settle(rig, camera, inputs);
    return rig.forward().y();
  };
  float const point_blank = forward_y_with_lock_at(1.2F);
  float const at_reach = forward_y_with_lock_at(4.5F);
  EXPECT_NEAR(point_blank, at_reach, 0.02F)
      << "a skeleton a pace away pulled the look point down to the commander's feet";
  EXPECT_GT(point_blank, std::sin(-26.0F * 0.017453292519943295F))
      << "a melee lock framed the fight from above, looking at the ground";
}

TEST(CommanderCameraRig, CirclingKeepsBothFightersOnEitherSideOfTheCentre) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  for (float const turn : {-3.0F, 3.0F}) {
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    auto inputs = default_inputs();
    inputs.view_pitch_degrees = k_commander_rest_view_pitch_degrees;
    inputs.fight_context = FightContext::Duel;
    inputs.lock_target_active = true;
    inputs.lock_target_position = QVector3D(0.0F, 0.0F, 1.25F);
    settle(rig, camera, inputs);
    for (int step = 0; step <= 120; ++step) {
      inputs.view_yaw_degrees = turn * static_cast<float>(step);
      float const bearing =
          inputs.view_yaw_degrees * Game::Commander::k_degrees_to_radians;
      inputs.commander_position =
          *inputs.lock_target_position -
          QVector3D(std::sin(bearing), 0.0F, std::cos(bearing)) * 1.25F;
      rig.update(camera, inputs);
      auto const& trace = rig.trace();
      auto const forward = rig.forward();
      auto const right =
          QVector3D::crossProduct(forward, {0.0F, 1.0F, 0.0F}).normalized();
      auto const screen_x = [&](const QVector3D& feet) {
        auto const chest = feet + QVector3D(0.0F, 0.9F, 0.0F) - trace.eye_resolved;
        float const half_width =
            QVector3D::dotProduct(chest, forward) *
            std::tan(trace.fov * 0.5F * Game::Commander::k_degrees_to_radians) *
            (16.0F / 9.0F);
        return 0.5F + 0.5F * QVector3D::dotProduct(chest, right) / half_width;
      };
      float const player = screen_x(inputs.commander_position);
      float const enemy = screen_x(*inputs.lock_target_position);
      ASSERT_LT(player, 0.50F);
      ASSERT_GT(enemy, 0.50F);
      ASSERT_GT(enemy - player, 0.055F);
      ASSERT_NEAR((player + enemy) * 0.5F, 0.50F, 0.035F);
    }
  }
}

TEST(CommanderCameraRig, LookingAwayFromALockedTargetKeepsTheHorizon) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  auto forward_y_with_lock_at = [](const QVector3D& target) {
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    auto inputs = default_inputs();
    inputs.view_pitch_degrees = k_commander_rest_view_pitch_degrees;
    inputs.fight_context = FightContext::Skirmish;
    inputs.lock_target_active = true;
    inputs.lock_target_position = target;
    settle(rig, camera, inputs);
    return rig.forward().y();
  };

  float const ahead = forward_y_with_lock_at(QVector3D(0.0F, 0.0F, 6.0F));
  float const abeam = forward_y_with_lock_at(QVector3D(6.0F, 0.0F, 0.0F));
  float const behind = forward_y_with_lock_at(QVector3D(0.0F, 0.0F, -6.0F));
  float const floor = std::sin(-30.0F * 0.017453292519943295F);
  EXPECT_GT(ahead, floor);
  EXPECT_GT(abeam, floor)
      << "a locked enemy off the shoulder pitched the lens at the ground";
  EXPECT_GT(behind, floor)
      << "with the locked enemy behind him the player was shown his own feet "
         "from above";
  EXPECT_NEAR(behind, abeam, 0.03F)
      << "once the player has looked away, the lock no longer shapes the view";
}

TEST(CommanderCameraRig, TheWheelStandsTheCameraOffWithoutLosingTheCommander) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  auto boom_at = [](float scale) {
    Game::Accessibility::CommanderInput::set_camera_distance_scale(scale);
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    auto inputs = default_inputs();
    inputs.view_pitch_degrees = k_commander_rest_view_pitch_degrees;
    settle(rig, camera, inputs);
    return rig.trace();
  };
  auto const near = boom_at(0.7F);
  auto const rest = boom_at(1.0F);
  auto const far = boom_at(2.4F);
  Game::Accessibility::CommanderInput::reset_to_defaults();

  EXPECT_LT(near.boom_unconstrained, rest.boom_unconstrained);
  EXPECT_GT(far.boom_unconstrained, rest.boom_unconstrained * 1.8F)
      << "the far end of the wheel has to show the fight, not a metre more";
  EXPECT_GT(far.eye_unconstrained.y(), rest.eye_unconstrained.y())
      << "pulling back also climbs, or the heads in front fill the frame";

  for (auto const* trace : {&near, &rest, &far}) {
    QVector3D const forward =
        (trace->target_unconstrained - trace->eye_unconstrained).normalized();
    QVector3D const to_chest = (trace->commander_position +
                                QVector3D(0.0F, 1.1F, 0.0F) - trace->eye_unconstrained)
                                   .normalized();
    float const off_axis_degrees =
        std::acos(std::clamp(QVector3D::dotProduct(forward, to_chest), -1.0F, 1.0F)) *
        57.29577951308232F;
    EXPECT_LT(off_axis_degrees, 30.0F);
  }
}

TEST(CommanderCameraRig, TheBowKeepsItsAimingViewWhateverTheWheelSays) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  auto boom_at = [](float scale) {
    Game::Accessibility::CommanderInput::set_camera_distance_scale(scale);
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    auto inputs = default_inputs();
    inputs.aiming_bow = true;
    settle(rig, camera, inputs);
    return rig.trace().boom_unconstrained;
  };
  float const rest = boom_at(1.0F);
  float const far = boom_at(2.4F);
  Game::Accessibility::CommanderInput::reset_to_defaults();
  EXPECT_NEAR(rest, far, 1.0e-3F);
}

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
  EXPECT_TRUE(rig.eye_valid());

  rig.reset();
  EXPECT_FALSE(rig.eye_valid());
  EXPECT_EQ(rig.aim_blend(), 0.0F);
  EXPECT_EQ(rig.bob_amplitude(), 0.0F);
  EXPECT_EQ(rig.framing_state(), CommanderFramingState::Explore);
}

namespace {

auto rig_inputs_at(float yaw,
                   const QVector3D& position,
                   float dt) -> App::Core::CommanderCameraInputs {
  App::Core::CommanderCameraInputs inputs;
  inputs.dt = dt;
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
  EXPECT_TRUE(rig.state().anchor_valid);
  EXPECT_FLOAT_EQ(rig.state().visual_anchor.x(), 0.0F);

  static_cast<void>(rig.update(
      camera, rig_inputs_at(0.0F, QVector3D(4.0F, 0.0F, 0.0F), 1.0F / 60.0F)));
  const float lagged_x = rig.state().visual_anchor.x();
  EXPECT_GT(lagged_x, 0.0F) << "the anchor never followed the commander";
  EXPECT_LT(lagged_x, 4.0F) << "the anchor snapped instead of easing";
  EXPECT_GE(lagged_x, 4.0F - 0.31F) << "the anchor lagged further than the cap allows";

  for (int frame = 0; frame < 120; ++frame) {
    static_cast<void>(rig.update(
        camera, rig_inputs_at(0.0F, QVector3D(4.0F, 0.0F, 0.0F), 1.0F / 60.0F)));
  }
  EXPECT_NEAR(rig.state().visual_anchor.x(), 4.0F, 0.01F);
}

TEST(CommanderCameraRigFeelTest, LookVelocityIsReportedForTheFrame) {
  App::Core::CommanderCameraRig rig;
  Render::GL::Camera camera;
  const QVector3D anchor(0.0F, 0.0F, 0.0F);

  static_cast<void>(rig.update(camera, rig_inputs_at(0.0F, anchor, 1.0F / 60.0F)));
  static_cast<void>(rig.update(camera, rig_inputs_at(6.0F, anchor, 1.0F / 60.0F)));
  EXPECT_NEAR(rig.state().yaw_velocity, 360.0F, 1.0F);
  EXPECT_FLOAT_EQ(rig.state().yaw, 6.0F);

  static_cast<void>(rig.update(camera, rig_inputs_at(6.0F, anchor, 1.0F / 60.0F)));
  EXPECT_FLOAT_EQ(rig.state().yaw_velocity, 0.0F);
}

TEST(CommanderCameraRigFeelTest, YawVelocityCrossesTheSeamWithoutASpike) {
  App::Core::CommanderCameraRig rig;
  Render::GL::Camera camera;
  const QVector3D anchor(0.0F, 0.0F, 0.0F);

  static_cast<void>(rig.update(camera, rig_inputs_at(358.0F, anchor, 1.0F / 60.0F)));
  static_cast<void>(rig.update(camera, rig_inputs_at(2.0F, anchor, 1.0F / 60.0F)));
  EXPECT_NEAR(rig.state().yaw_velocity, 240.0F, 1.0F);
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

namespace {

class CommanderCameraCollisionTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
  }

  void TearDown() override {
    Game::Map::TerrainService::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
  }

  static void
  load_flat_ground_with_props(const std::vector<Game::Map::WorldProp>& props) {
    Game::Map::MapDefinition map_def;
    map_def.grid.width = 64;
    map_def.grid.height = 64;
    map_def.grid.tile_size = 1.0F;
    map_def.coordSystem = Game::Map::CoordSystem::World;
    map_def.biome.procedural_trees_enabled = false;
    map_def.biome.procedural_boulders_enabled = false;
    map_def.biome.procedural_iron_ore_enabled = false;
    map_def.world_props = props;
    Game::Map::TerrainService::instance().initialize(map_def);
  }

  static auto
  prop_at(Game::Map::WorldProp::Type type, float x, float z) -> Game::Map::WorldProp {
    Game::Map::WorldProp prop;
    prop.type = type;
    prop.x = x;
    prop.z = z;
    prop.scale = 1.0F;
    return prop;
  }

  static auto looking_south(const QVector3D& position,
                            bool with_terrain) -> CommanderCameraInputs {
    CommanderCameraInputs inputs;
    inputs.dt = 1.0F / 60.0F;
    inputs.view_yaw_degrees = 180.0F;
    inputs.commander_position = position;
    inputs.fight_context = FightContext::None;
    inputs.buildings = &Game::Systems::BuildingCollisionRegistry::instance();
    inputs.terrain = with_terrain ? &Game::Map::TerrainService::instance() : nullptr;
    return inputs;
  }

  static auto settled_trace(const CommanderCameraInputs& inputs)
      -> Game::Commander::CommanderCameraTrace {
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    for (int frame = 0; frame < 120; ++frame) {
      static_cast<void>(rig.update(camera, inputs));
    }
    return rig.trace();
  }
};

} // namespace

TEST_F(CommanderCameraCollisionTest, TheLensCanFollowARoofButCannotCutAcrossItsRidge) {
  using namespace Game::Systems;
  load_flat_ground_with_props({});
  auto& buildings = BuildingCollisionRegistry::instance();
  auto const& terrain = Game::Map::TerrainService::instance();
  // This home has a gabled roof with its ridge along the local Z axis.
  buildings.register_building(1U, "home", 0.0F, 2.0F, 1, 0.0F);
  float const ground = terrain.resolve_surface_world_y(0.0F, 2.0F, 0.0F, 0.0F);
  CameraObstructionField const field{.buildings = &buildings, .terrain = &terrain};
  QVector3D const left(-3.0F, ground + 2.93F, 2.0F);
  QVector3D const right(3.0F, ground + 2.93F, 2.0F);
  float const hit = camera_boom_clear_fraction(field, left, right);
  EXPECT_GT(hit, 0.2F);
  EXPECT_LT(hit, 0.5F);
  QVector3D const above(0.0F, ground + 4.0F, 2.0F);
  EXPECT_FLOAT_EQ(
      camera_boom_clear_fraction(field, above, above + QVector3D(4.0F, 0.0F, 0.0F)),
      1.0F);
  EXPECT_GT(camera_body_clearance(field, above), 0.0F);
  EXPECT_EQ(camera_depenetrated_point(field, above), above);
  EXPECT_FALSE(
      has_clear_building_los(buildings, above, above + QVector3D(4.0F, 0.0F, 0.0F)));
  auto const trace = settled_trace(looking_south(above, true));
  EXPECT_NEAR(trace.boom_resolved, trace.boom_unconstrained, 0.05F);
  EXPECT_TRUE(trace.sight_line_clear);
}

TEST_F(CommanderCameraCollisionTest, TheLensStaysUnderAnArcadeWithHim) {
  using namespace Game::Systems;
  load_flat_ground_with_props({});
  auto& buildings = BuildingCollisionRegistry::instance();
  auto const& terrain = Game::Map::TerrainService::instance();
  Engine::Core::BuildingComponent lot;
  lot.original_nation_id = NationID::Carthage;
  lot.visual_style = "portico";
  buildings.register_building(1U, "marketplace", 0.0F, 0.0F, 1, 0.0F, &lot);
  float const ground = terrain.resolve_surface_world_y(0.0F, 0.0F, 0.0F, 0.0F);
  CameraObstructionField const field{.buildings = &buildings, .terrain = &terrain};

  QVector3D const in_the_walk(0.0F, ground + 0.16F, 1.6F);
  auto const ceiling =
      camera_ceiling_over(field, in_the_walk + QVector3D(0.0F, 1.45F, 0.0F));
  ASSERT_TRUE(ceiling);
  EXPECT_GT(*ceiling, ground + 1.8F);
  EXPECT_FALSE(camera_ceiling_over(field, QVector3D(0.0F, ground + 1.45F, 4.5F)))
      << "the street in front of a portico has no ceiling";
  EXPECT_FALSE(camera_ceiling_over(field, QVector3D(0.0F, *ceiling + 1.5F, 1.6F)))
      << "a man on the roof is not under it";

  // Looking along the walk, the lens is behind him under the same ceiling.
  auto inputs = looking_south(in_the_walk, true);
  inputs.view_yaw_degrees = 90.0F;
  auto const trace = settled_trace(inputs);
  EXPECT_LT(trace.eye_resolved.y(), *ceiling)
      << "the lens rose through the roof he is standing under";
  EXPECT_GT(trace.boom_resolved, 2.5F) << "an open walk crushed the lens into his head";
}

TEST_F(CommanderCameraCollisionTest, TheLensDoesNotGoUnderAnArcadeWithoutHim) {
  using namespace Game::Systems;
  load_flat_ground_with_props({});
  auto& buildings = BuildingCollisionRegistry::instance();
  auto const& terrain = Game::Map::TerrainService::instance();
  float const ground = terrain.resolve_surface_world_y(0.0F, 0.0F, 0.0F, 0.0F);
  QVector3D const in_the_square(0.0F, ground, 4.6F);

  // With his back to the colonnade the free boom reaches in under its roof.
  auto inputs = looking_south(in_the_square, true);
  if (settled_trace(inputs).eye_resolved.z() > in_the_square.z()) {
    inputs.view_yaw_degrees = 0.0F;
  }
  auto const open = settled_trace(inputs);
  ASSERT_LT(open.eye_resolved.z(), 2.2F);

  Engine::Core::BuildingComponent lot;
  lot.original_nation_id = NationID::Carthage;
  lot.visual_style = "portico";
  buildings.register_building(1U, "marketplace", 0.0F, 0.0F, 1, 0.0F, &lot);
  CameraObstructionField const field{.buildings = &buildings, .terrain = &terrain};
  ASSERT_TRUE(camera_ceiling_over(field, QVector3D(0.0F, ground + 1.6F, 1.6F)));

  auto const trace = settled_trace(inputs);
  EXPECT_FALSE(camera_ceiling_over(field, trace.eye_resolved))
      << "the lens went in between the columns and one of them hid him";
  EXPECT_GT(trace.eye_resolved.z(), open.eye_resolved.z() + 0.5F);
  EXPECT_TRUE(trace.sight_line_clear);
}

TEST_F(CommanderCameraCollisionTest, ATallPropRetractsTheBoomAndAShortOneIsFlownOver) {
  load_flat_ground_with_props({prop_at(Game::Map::WorldProp::Type::Ruins, 0.9F, 3.1F)});
  auto const behind_ruins =
      settled_trace(looking_south(QVector3D(0.0F, 0.0F, 0.0F), true));
  EXPECT_LT(behind_ruins.boom_resolved, behind_ruins.boom_unconstrained - 0.5F)
      << "ruins stand nearly six metres tall and the boom went straight through "
         "them";
  EXPECT_TRUE(behind_ruins.sight_line_clear);

  load_flat_ground_with_props(
      {prop_at(Game::Map::WorldProp::Type::Boulder, 0.9F, 3.1F)});
  auto const behind_boulder =
      settled_trace(looking_south(QVector3D(0.0F, 0.0F, 0.0F), true));
  EXPECT_NEAR(behind_boulder.boom_resolved, behind_boulder.boom_unconstrained, 1.0e-3F)
      << "the eye rides 2.6 m up and a boulder tops out below one, so nothing "
         "about it may move the camera";
}

TEST_F(CommanderCameraCollisionTest, AStatueAtHisBackIsSeenOverNotRetractedInto) {
  // The Salt Road's arch statue (scale 0.8) tops out about 2.2 m up, under the
  // eye but above the pivot: a boom that retracted from it put the lens in the
  // commander's head and he vanished while fighting beside it.
  auto statue = prop_at(Game::Map::WorldProp::Type::Statue, 0.0F, 1.1F);
  statue.scale = 0.8F;
  load_flat_ground_with_props({statue});
  // Standing on the ground, as in play: the pivot height decides what is low.
  float const ground = Game::Map::TerrainService::instance().resolve_surface_world_y(
      0.0F, 0.0F, 0.0F, 0.0F);
  auto const trace = settled_trace(looking_south(QVector3D(0.0F, ground, 0.0F), true));
  EXPECT_GE(trace.boom_resolved, trace.boom_unconstrained - 0.05F)
      << "the boom retracted into the commander instead of rising over the statue";
  EXPECT_GT(
      trace.eye_resolved.y(),
      Game::Map::world_prop_occluder_height(Game::Map::WorldProp::Type::Statue, 0.8F));
}

TEST_F(CommanderCameraCollisionTest, AFallenLogIsNotAnObstructionToAChaseLens) {
  load_flat_ground_with_props(
      {prop_at(Game::Map::WorldProp::Type::DeadTree, 0.9F, 3.1F)});
  auto const trace = settled_trace(looking_south(QVector3D(0.0F, 0.0F, 0.0F), true));
  EXPECT_NEAR(trace.boom_resolved, trace.boom_unconstrained, 1.0e-3F);
  EXPECT_TRUE(trace.sight_line_clear);
}

TEST_F(CommanderCameraCollisionTest, ATreeTrunkBesideTheBoomDoesNotPullTheLensIn) {
  load_flat_ground_with_props(
      {prop_at(Game::Map::WorldProp::Type::PineTree, 0.9F, 2.0F)});
  auto const trace = settled_trace(looking_south(QVector3D(0.0F, 0.0F, 0.0F), true));
  EXPECT_NEAR(trace.boom_resolved, trace.boom_unconstrained, 1.0e-3F)
      << "walking past a pine snapped the chase camera a metre forward in one "
         "frame; a slender trunk may cross the sight line";
}

TEST_F(CommanderCameraCollisionTest, TheLensNeverStandsInsideATreeTrunk) {
  auto const free = settled_trace(looking_south(QVector3D(0.0F, 0.0F, 0.0F), false));
  QVector3D const eye = free.eye_resolved;
  load_flat_ground_with_props(
      {prop_at(Game::Map::WorldProp::Type::PineTree, eye.x(), eye.z())});
  auto const trace = settled_trace(looking_south(QVector3D(0.0F, 0.0F, 0.0F), true));
  EXPECT_GT(trace.eye_clearance, 0.0F);
}

TEST_F(CommanderCameraCollisionTest, AHouseAtTheShoulderSwapsTheLensToTheOtherSide) {
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      1U, "home", 2.55F, 3.0F, 1, 0.0F);
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto const inputs = looking_south(QVector3D(0.0F, 0.0F, 0.0F), false);
  float worst_step = 0.0F;
  QVector3D previous{};
  for (int frame = 0; frame < 120; ++frame) {
    static_cast<void>(rig.update(camera, inputs));
    QVector3D const eye = rig.trace().eye_resolved;
    if (frame > 0) {
      worst_step = std::max(worst_step, (eye - previous).length());
    }
    previous = eye;
  }
  auto const& trace = rig.trace();
  EXPECT_LT(trace.eye_resolved.x(), 0.0F)
      << "a house beside the right shoulder crushed the chase camera into the "
         "commander's head instead of taking the open left shoulder";
  EXPECT_NEAR(trace.boom_resolved, trace.boom_unconstrained, 0.05F);
  EXPECT_LT(worst_step, 0.2F) << "the shoulder swap must glide, not cut";
}

TEST_F(CommanderCameraCollisionTest, TheBoomRetractsAtOnceButIsReleasedInMetres) {
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      1U, "temple", 0.0F, 0.0F, 1, 0.0F);

  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto const blocked = looking_south(QVector3D(0.0F, 0.0F, -4.0F), false);
  for (int frame = 0; frame < 120; ++frame) {
    static_cast<void>(rig.update(camera, blocked));
  }
  float const retracted = rig.trace().boom_resolved;
  ASSERT_LT(retracted, 2.0F) << "the temple never retracted the boom at all";

  Game::Systems::BuildingCollisionRegistry::instance().clear();
  auto const clear = looking_south(QVector3D(0.0F, 0.0F, -4.0F), false);
  float previous = retracted;
  float worst_step = 0.0F;
  for (int frame = 0; frame < 120; ++frame) {
    static_cast<void>(rig.update(camera, clear));
    float const boom = rig.trace().boom_resolved;
    worst_step = std::max(worst_step, boom - previous);
    previous = boom;
  }
  EXPECT_GT(previous, retracted + 1.0F) << "the boom never came back out";
  EXPECT_LT(worst_step, 0.12F)
      << "the boom extended " << worst_step
      << " m in one frame; release is damped in metres so an obstruction "
         "leaving the frame does not pop the camera";
}

TEST_F(CommanderCameraCollisionTest, AWallOnlyEverShortensTheBoomAlongItsOwnAxis) {
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      1U, "home", 0.0F, 0.0F, 1, 0.0F);

  auto const trace = settled_trace(looking_south(QVector3D(0.0F, 0.0F, -3.0F), false));
  ASSERT_TRUE(trace.valid);
  EXPECT_LT(trace.boom_resolved, trace.boom_unconstrained - 0.5F);

  QVector3D const wanted = trace.eye_unconstrained - trace.pivot;
  QVector3D const resolved = trace.eye_resolved - trace.pivot;
  float const off_axis = (wanted.x() * resolved.z()) - (wanted.z() * resolved.x());
  EXPECT_NEAR(off_axis, 0.0F, 1.0e-3F)
      << "the eye left the boom axis, so something pushed it sideways instead of "
         "pulling it in toward the commander";
}

TEST_F(CommanderCameraCollisionTest, TurningIntoAWallResolvesCollisionOnTheFirstFrame) {
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      1U, "home", 0.0F, 0.0F, 1, 0.0F);

  for (float const dt : {1.0F / 30.0F, 1.0F / 60.0F, 1.0F / 144.0F}) {
    SCOPED_TRACE(dt);
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    auto inputs = looking_south(QVector3D(0.0F, 0.0F, -3.0F), false);
    inputs.dt = dt;
    inputs.view_yaw_degrees = 0.0F;
    settle(rig, camera, inputs);
    ASSERT_GT(rig.trace().eye_clearance, 0.0F);

    inputs.view_yaw_degrees = 180.0F;
    for (int frame = 0; frame < 12; ++frame) {
      SCOPED_TRACE(frame);
      rig.update(camera, inputs);
      EXPECT_GE(rig.trace().eye_clearance, 0.0F);
      EXPECT_TRUE(rig.trace().sight_line_clear);
      QVector3D const wanted = rig.trace().eye_unconstrained - rig.trace().pivot;
      QVector3D const resolved = rig.trace().eye_resolved - rig.trace().pivot;
      EXPECT_NEAR(wanted.x() * resolved.z() - wanted.z() * resolved.x(), 0.0F, 1.0e-3F);
    }
  }
}

TEST_F(CommanderCameraCollisionTest, AFacadeCloserThanTheMinimumBoomKeepsTheLensClear) {
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      1U, "home", 0.0F, 0.0F, 1, 0.0F);

  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = looking_south(QVector3D(-0.075F, 0.0F, -2.48F), false);
  inputs.dt = 1.0F / 30.0F;
  inputs.view_yaw_degrees = 0.0F;
  settle(rig, camera, inputs);

  inputs.view_yaw_degrees = 180.0F;
  for (int frame = 0; frame < 30; ++frame) {
    SCOPED_TRACE(frame);
    rig.update(camera, inputs);
    EXPECT_GE(rig.trace().eye_clearance, 0.0F);
    EXPECT_TRUE(rig.trace().sight_line_clear);
    EXPECT_LT(rig.trace().boom_resolved, 1.5F);
  }
}

TEST_F(CommanderCameraCollisionTest, WithAWallAtHisBackHeStaysInThePicture) {
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      1U, "home", 0.0F, 0.0F, 1, 0.0F);

  // From one hand's breadth off the wall at z = -2.5 to a pace and a half.
  for (float const z : {-2.75F, -3.0F, -3.5F, -4.0F}) {
    SCOPED_TRACE(z);
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    settle(rig, camera, looking_south(QVector3D(-0.075F, 0.0F, z), false));
    ASSERT_LT(rig.trace().occlusion_fraction, 0.5F) << "the wall no longer squeezes";

    QVector3D const head = rig.trace().visual_anchor + QVector3D(0.0F, 1.7F, 0.0F);
    QVector3D const to_head = (head - rig.trace().eye_resolved).normalized();
    float const off_centre = std::acos(
        std::clamp(QVector3D::dotProduct(rig.forward(), to_head), -1.0F, 1.0F));
    EXPECT_LT(off_centre * 57.2958F, rig.trace().fov * 0.5F)
        << "the lens looks straight over the commander's head";
  }
}

TEST_F(CommanderCameraCollisionTest, AGatePassageIsOpenAndOnlyItsTowersBlock) {
  load_flat_ground_with_props({});
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      1U, "wall_gate", 0.0F, 0.0F, 1, 0.0F);

  auto const through = settled_trace(looking_south(QVector3D(0.0F, 0.0F, 0.0F), true));
  ASSERT_TRUE(through.valid);
  EXPECT_GT(through.boom_clear_fraction, 0.95F)
      << "a commander walking through his own gate was treated as standing inside "
         "it, and the lens collapsed into the gate tower";

  // The towers stand where they are drawn, outside the opening. A lens
  // trailing him along the wall line reaches the one at his back.
  float shortest = std::numeric_limits<float>::infinity();
  float unconstrained = 0.0F;
  for (float const side : {-1.0F, 1.0F}) {
    auto along = looking_south(QVector3D(side * 1.8F, 0.0F, 0.0F), true);
    along.view_yaw_degrees = 90.0F;
    auto const toward_tower = settled_trace(along);
    ASSERT_TRUE(toward_tower.valid);
    shortest = std::min(shortest, toward_tower.boom_resolved);
    unconstrained = toward_tower.boom_unconstrained;
  }
  EXPECT_LT(shortest, unconstrained - 0.3F) << "the gate towers still stop the boom";
}

TEST_F(CommanderCameraCollisionTest, AShutGateStopsTheBoomAtItsDoors) {
  load_flat_ground_with_props({});
  Engine::Core::World world;
  auto* gate = world.create_entity();
  gate->add_component<Engine::Core::TransformComponent>(0.0F, 0.0F, 0.0F);
  gate->add_component<Engine::Core::UnitComponent>(700, 700, 0.0F, 0.0F);
  gate->add_component<Engine::Core::GateComponent>()->open_amount = 0.0F;
  Game::Systems::GateService::refresh_blockers(world);
  ASSERT_FALSE(Game::Systems::GateService::blockers().empty());
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      gate->get_id(), "wall_gate", 0.0F, 0.0F, 1, 0.0F);

  auto inputs = looking_south(QVector3D(0.0F, 0.0F, -1.6F), true);
  inputs.shut_gates = Game::Systems::GateService::blockers();
  auto const trace = settled_trace(inputs);
  Game::Systems::GateService::clear_blockers();
  ASSERT_TRUE(trace.valid);
  EXPECT_LT(trace.boom_resolved, trace.boom_unconstrained - 0.5F)
      << "with the passage left open to the camera, a commander standing at his "
         "shut gate was framed from the far side of the doors";
}

TEST_F(CommanderCameraCollisionTest, AShutGateBlocksItsWholeDoorwayNotOnlyItsLane) {
  load_flat_ground_with_props({});
  Engine::Core::World world;
  auto* gate = world.create_entity();
  gate->add_component<Engine::Core::TransformComponent>(0.0F, 0.0F, 0.0F);
  gate->add_component<Engine::Core::UnitComponent>(700, 700, 0.0F, 0.0F);
  gate->add_component<Engine::Core::GateComponent>()->open_amount = 0.0F;
  Game::Systems::GateService::refresh_blockers(world);
  ASSERT_FALSE(Game::Systems::GateService::blockers().empty());
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      gate->get_id(), "wall_gate", 0.0F, 0.0F, 1, 0.0F);

  auto inputs = looking_south(QVector3D(1.9F, 0.0F, -1.6F), true);
  inputs.shut_gates = Game::Systems::GateService::blockers();
  auto const trace = settled_trace(inputs);
  Game::Systems::GateService::clear_blockers();
  ASSERT_TRUE(trace.valid);
  EXPECT_LT(trace.boom_resolved, trace.boom_unconstrained - 0.5F)
      << "the shut doors only blocked the one-cell nav lane in the middle of the "
         "doorway, so a commander standing beside it was framed from behind the "
         "gate leaves";
}

TEST_F(CommanderCameraCollisionTest, HoldingTheWaystationKeepsTheCommanderInView) {
  auto& buildings = Game::Systems::BuildingCollisionRegistry::instance();
  buildings.register_building(1U, "barracks", 0.0F, 0.0F, 0, 0.0F);
  ASSERT_FALSE(buildings.get_all_buildings().empty());
  const auto& post = buildings.get_all_buildings().front();
  // At the door the commander can stand slightly closer to the facade than
  // the radius of the camera. The unobstructed view extends out into the yard.
  const float doorstep = post.body_center_z + post.body_depth * 0.5F + 0.24F;
  auto inputs = looking_south(QVector3D(post.body_center_x, 0.0F, doorstep), false);
  const auto outside = settled_trace(inputs);
  ASSERT_TRUE(outside.valid);
  EXPECT_FLOAT_EQ(outside.boom_clear_fraction, 1.0F);
  EXPECT_TRUE(outside.sight_line_clear);
  EXPECT_GT(outside.boom_resolved, 3.0F);
  inputs.view_yaw_degrees = 0.0F;
  const auto inside = settled_trace(inputs);
  EXPECT_LT(inside.boom_clear_fraction, 0.1F)
      << "facing back into the yard must not put the camera behind the wall";
}

TEST_F(CommanderCameraCollisionTest, ABuriedPivotNeverPushesTheLensAwayFromTheBody) {
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      1U, "temple", 0.0F, 0.0F, 1, 0.0F);

  auto const trace = settled_trace(looking_south(QVector3D(0.0F, 0.0F, 0.0F), false));
  ASSERT_TRUE(trace.valid);
  EXPECT_NEAR(trace.boom_clear_fraction, 0.0F, 1.0e-4F)
      << "the commander was placed inside the temple body, so no part of the "
         "boom is clear and this test is not measuring what it means to";

  float const planar = std::hypot(trace.eye_resolved.x() - trace.pivot.x(),
                                  trace.eye_resolved.z() - trace.pivot.z());
  EXPECT_LT(planar, 0.75F)
      << "depenetration carried the lens out to the nearest temple wall, which "
         "is where it used to lose the commander entirely";
}

TEST(CommanderCameraRigFeelTest, PitchOrbitsTheBodyInsteadOfLookingAwayFromIt) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  Game::Accessibility::CommanderInput::set_head_bob_enabled(false);
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = default_inputs();
  inputs.view_pitch_degrees = k_commander_rest_view_pitch_degrees;
  rig.update(camera, inputs);
  auto const rest = rig.trace();
  float const rest_screen_y = screen_fraction_y(rest, rest.pivot, 16.0F / 9.0F);
  for (float pitch : {-65.0F, -40.0F, 0.0F, 30.0F, 65.0F}) {
    inputs.view_pitch_degrees = pitch;
    rig.update(camera, inputs);
    auto const& trace = rig.trace();
    EXPECT_NEAR(trace.boom_unconstrained, rest.boom_unconstrained, 0.001F);
    EXPECT_NEAR(
        screen_fraction_y(trace, trace.pivot, 16.0F / 9.0F), rest_screen_y, 0.001F);
  }
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

TEST(CommanderCameraRigFeelTest, StrafingAndDodgingKeepTheHorizonLevel) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = default_inputs();
  inputs.move_right_axis = 1;
  inputs.move_speed = 5.0F;
  inputs.dodge_rolling = true;
  inputs.dodge_direction = QVector3D(-1.0F, 0.0F, 0.0F);
  for (int frame = 0; frame < 60; ++frame) {
    inputs.dodge_tilt_progress = static_cast<float>(frame) / 60.0F;
    rig.update(camera, inputs);
    EXPECT_NEAR(camera.get_up_vector().x(), 0.0F, 1.0e-6F);
  }
}

TEST(CommanderCameraRigFeelTest, NearbyEnemiesDoNotSteerFreeLook) {
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = default_inputs();
  settle(rig, camera, inputs);
  QVector3D const direction = rig.forward();
  inputs.soft_focus_position = QVector3D(4.0F, 0.0F, 1.0F);
  settle(rig, camera, inputs);
  EXPECT_LT((rig.forward() - direction).length(), 1.0e-5F);
}

TEST_F(CommanderCameraCollisionTest, RetractionDoesNotSteerTheViewingDirection) {
  load_flat_ground_with_props({prop_at(Game::Map::WorldProp::Type::Ruins, 0.9F, 3.1F)});
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = looking_south(QVector3D(0.0F, 0.0F, 0.0F), true);
  for (int frame = 0; frame < 120; ++frame) {
    rig.update(camera, inputs);
    auto const& trace = rig.trace();
    QVector3D const intended =
        (trace.target_unconstrained - trace.eye_unconstrained).normalized();
    EXPECT_LT((rig.forward() - intended).length(), 1.0e-5F);
  }
  EXPECT_LT(rig.trace().occlusion_fraction, 0.95F);
}
