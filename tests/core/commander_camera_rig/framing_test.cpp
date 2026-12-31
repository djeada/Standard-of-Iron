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

namespace {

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
  QVector3D const head = feet + QVector3D(0.0F, k_commander_height, 0.0F);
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
      if (one.context == FightContext::Duel) {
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
      EXPECT_GT(framing.feet - framing.head, 0.29F)
          << one.name << " at aspect " << aspect << ": the commander only fills "
          << (framing.feet - framing.head) << " of the frame height";
    }
  }
}

TEST(CommanderCameraRig, UnderARiderTheWholeAnimalIsInThePicture) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  struct Case {
    Engine::Core::MountKind kind;
    float scale;
    CommanderFramingState framing;
  };
  for (auto const& one :
       {Case{Engine::Core::MountKind::Horse,
             Engine::Core::SaddleHorseComponent::k_scale,
             CommanderFramingState::Saddle},
        Case{Engine::Core::MountKind::Elephant, 2.0F, CommanderFramingState::Howdah}}) {
    Engine::Core::Mount const mount{.kind = one.kind, .scale = one.scale};
    float const seat = mount.lift(k_commander_scale);
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    auto inputs = default_inputs();
    inputs.mount = one.kind;
    inputs.commander_position = {0.0F, seat, 0.0F};
    inputs.view_pitch_degrees = k_commander_rest_view_pitch_degrees;
    settle(rig, camera, inputs, 600);
    EXPECT_EQ(rig.framing_state(), one.framing);
    auto const row = [&](float height) {
      return screen_fraction_y(rig.trace(), {0.0F, height, 0.0F}, 16.0F / 9.0F);
    };
    float const hooves = row(0.0F);
    float const head = row(seat + k_commander_height);
    EXPECT_LT(hooves, 0.96F) << "its feet are below the edge";
    EXPECT_GT(head, 0.12F) << "his head is against the top";
    EXPECT_GT(hooves - head, 0.25F) << "they are lost in the landscape";

    inputs.aiming_bow = true;
    settle(rig, camera, inputs);
    EXPECT_EQ(rig.framing_state(), CommanderFramingState::BowAim);
  }
}

TEST(CommanderCameraRig, GettingOnAHorseEasesTheViewOut) {
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = default_inputs();
  settle(rig, camera, inputs);
  QVector3D eye = camera.get_position();
  inputs.mount = Engine::Core::MountKind::Horse;
  float furthest = 0.0F;
  for (int frame = 0; frame < 180; ++frame) {
    rig.update(camera, inputs);
    furthest = std::max(furthest, (camera.get_position() - eye).length());
    eye = camera.get_position();
  }
  EXPECT_LT(furthest, 0.10F) << "the lens jumped";
}

TEST(CommanderCameraRig, AManOfAnySizeGetsTheSamePicture) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  for (auto const context : {FightContext::None, FightContext::Skirmish}) {
    auto framing_at = [&](float scale) {
      CommanderCameraRig rig;
      Render::GL::Camera camera;
      auto inputs = default_inputs();
      inputs.commander_scale = scale;
      inputs.view_pitch_degrees = k_commander_rest_view_pitch_degrees;
      inputs.fight_context = context;
      settle(rig, camera, inputs);
      float const height = Render::GL::HumanProportions::TOTAL_HEIGHT * scale;
      return BodyFraming{
          .feet = screen_fraction_y(rig.trace(), {}, 16.0F / 9.0F),
          .head = screen_fraction_y(rig.trace(), {0.0F, height, 0.0F}, 16.0F / 9.0F)};
    };
    auto const small = framing_at(k_commander_scale);
    auto const large = framing_at(1.3F);
    EXPECT_NEAR(small.feet, large.feet, 0.002F);
    EXPECT_NEAR(small.head, large.head, 0.002F);
  }
}

TEST(CommanderCameraRig, TheCloseViewIsATurnOfTheWheel) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  auto lens_at = [](bool close, float wheel) {
    Game::Accessibility::CommanderInput::set_camera_distance_scale(wheel);
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    auto inputs = default_inputs();
    inputs.close_camera_mode = close;
    settle(rig, camera, inputs);
    return rig.trace();
  };
  auto const close = lens_at(true, 1.0F);
  auto const wheel = lens_at(false, 0.7F);
  auto const rest = lens_at(false, 1.0F);
  Game::Accessibility::CommanderInput::reset_to_defaults();
  EXPECT_LT((close.eye_resolved - wheel.eye_resolved).length(), 1.0e-3F);
  EXPECT_LT(close.boom_resolved, rest.boom_resolved * 0.8F);
}

// Men come and go at the edge of a fight. The view may not go in and out with them.
TEST(CommanderCameraRig, AManAtTheEdgeOfAFightDoesNotPumpTheView) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  Game::Accessibility::CommanderInput::set_head_bob_enabled(false);
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = default_inputs();
  settle(rig, camera, inputs);
  float const outside = rig.eye().y();
  inputs.fight_context = FightContext::Skirmish;
  settle(rig, camera, inputs);
  float const apart = rig.eye().y() - outside;
  float lowest = rig.eye().y();
  float highest = lowest;
  float worst_step = 0.0F;
  QVector3D previous = rig.eye();
  for (int frame = 0; frame < 480; ++frame) {
    inputs.fight_context =
        (frame / 24) % 2 == 0 ? FightContext::None : FightContext::Skirmish;
    rig.update(camera, inputs);
    if (frame >= 120) {
      lowest = std::min(lowest, rig.eye().y());
      highest = std::max(highest, rig.eye().y());
    }
    worst_step = std::max(worst_step, (rig.eye() - previous).length());
    previous = rig.eye();
  }
  EXPECT_LT(highest - lowest, 0.5F * apart);
  EXPECT_LT(worst_step, 0.012F);
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

TEST(CommanderCameraRig, ALockedElephantIsSeenWhole) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  auto lens_on = [](float foe_scale) {
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    auto inputs = default_inputs();
    inputs.view_pitch_degrees = k_commander_rest_view_pitch_degrees;
    inputs.fight_context = FightContext::Duel;
    inputs.lock_target_position = QVector3D(0.0F, 0.0F, 3.5F);
    inputs.lock_target_scale = foe_scale;
    settle(rig, camera, inputs);
    return rig.trace();
  };
  auto const man = lens_on(k_commander_scale);
  auto const elephant = lens_on(2.0F);
  EXPECT_GT(elephant.boom_resolved, man.boom_resolved * 1.4F);
  float const back = screen_fraction_y(elephant, {0.0F, 3.0F, 3.5F}, 16.0F / 9.0F);
  EXPECT_GT(back, 0.0F) << "its back is out of the top of the picture";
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
  EXPECT_GT(previous_y, open_eye_y + (0.4F * k_commander_scale))
      << "a commander buried in a melee was framed from shoulder height, behind a "
         "wall of helmets";
  EXPECT_LT(previous_y, open_eye_y + (1.0F * k_commander_scale))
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
    inputs.lock_target_position = QVector3D(0.0F, 0.0F, distance);
    settle(rig, camera, inputs);
    return rig.forward().y();
  };
  float const point_blank = forward_y_with_lock_at(1.2F * k_commander_scale);
  float const at_reach = forward_y_with_lock_at(4.5F * k_commander_scale);
  EXPECT_NEAR(point_blank, at_reach, 0.02F)
      << "a skeleton a pace away pulled the look point down to the commander's feet";
  EXPECT_GT(point_blank, std::sin(-30.0F * 0.017453292519943295F))
      << "a melee lock framed the fight from above, looking at the ground";
}

TEST(CommanderCameraRig, ACloseDuelLiftsTheViewAndOpensTheNearShoulder) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  for (float const scale : {0.62F, 1.0F}) {
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    auto inputs = default_inputs();
    inputs.commander_scale = scale;
    inputs.lock_target_scale = scale;
    inputs.view_pitch_degrees = k_commander_rest_view_pitch_degrees;
    inputs.fight_context = FightContext::Duel;
    inputs.lock_target_position = QVector3D(0.0F, 0.0F, 4.0F * scale);
    settle(rig, camera, inputs);
    auto const far_eye = rig.trace().eye_resolved;

    inputs.lock_target_position = QVector3D(0.0F, 0.0F, 1.4F * scale);
    rig.update(camera, inputs);
    EXPECT_LT((rig.trace().eye_resolved - far_eye).length(), 0.04F * scale);
    settle(rig, camera, inputs);
    auto const near_eye = rig.trace().eye_resolved;
    EXPECT_GT(near_eye.y(), far_eye.y() + 0.30F * scale);
    EXPECT_GT(std::abs(near_eye.x()), std::abs(far_eye.x()) + 0.45F * scale);
    EXPECT_GT(rig.forward().y(), -0.5F);
  }
}

// He looks along z, so what lies to the left of the picture has a positive x.
TEST(CommanderCameraRig, TheLensStandsOverTheShoulderOfTheWeaponInHisHand) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = default_inputs();
  inputs.fight_context = FightContext::Duel;
  inputs.lock_target_position = QVector3D(0.0F, 0.0F, 1.25F);
  inputs.weapon_side = -1.0F;
  rig.update(camera, inputs);
  EXPECT_GT(rig.eye().x(), 0.5F) << "it opens there and does not cross his back first";
  settle(rig, camera, inputs);
  EXPECT_GT(rig.eye().x(), 1.0F);

  // He puts the sword away and takes up his bow.
  inputs.weapon_side = 1.0F;
  float worst_step = 0.0F;
  for (int frame = 0; frame < 120; ++frame) {
    auto const before = rig.eye();
    rig.update(camera, inputs);
    worst_step = std::max(worst_step, (rig.eye() - before).length());
  }
  EXPECT_LT(rig.eye().x(), -1.0F);
  EXPECT_LT(worst_step, 0.2F) << "it glides round";
}

TEST(CommanderCameraRig, AManInADuelFillsHalfTheHeightOfThePicture) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  constexpr float k_tall = 1.8F;
  for (float const apart : {1.0F, 2.0F, 3.0F}) {
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    auto inputs = default_inputs();
    inputs.view_pitch_degrees = k_commander_rest_view_pitch_degrees;
    inputs.fight_context = FightContext::Duel;
    inputs.lock_target_position = QVector3D(0.0F, 0.0F, apart);
    settle(rig, camera, inputs);
    auto const& trace = rig.trace();
    float const picture =
        2.0F * (trace.pivot - trace.eye_resolved).length() *
        std::tan(trace.fov * 0.5F * Game::Commander::k_degrees_to_radians);
    float const share = k_tall * k_commander_scale / picture;
    EXPECT_GT(share, 0.40F) << apart << " m apart nobody sees what a blow does";
    EXPECT_LT(share, 0.60F) << apart << " m apart he hides the ground he fights on";
  }
}

TEST(CommanderCameraRig, CirclingKeepsBothFightersOnEitherSideOfTheCentre) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  for (float const turn : {-3.0F, 3.0F}) {
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    auto inputs = default_inputs();
    inputs.view_pitch_degrees = k_commander_rest_view_pitch_degrees;
    inputs.fight_context = FightContext::Duel;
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
        auto const chest =
            feet +
            QVector3D(
                0.0F, Render::GL::HumanProportions::CHEST_Y * k_commander_scale, 0.0F) -
            trace.eye_resolved;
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

// A leap past the other man turns the player's look right round in a few frames.
TEST(CommanderCameraRig, ALeapPastTheOtherManDoesNotWhipTheLensRound) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = default_inputs();
  inputs.fight_context = FightContext::Duel;
  inputs.lock_target_position = QVector3D(0.0F, 0.0F, 1.25F);
  settle(rig, camera, inputs);

  constexpr float k_view_turn = 4.0F;
  auto last = rig.eye();
  QVector3D step;
  float worst_jolt = 0.0F;
  for (int frame = 0; frame < 120; ++frame) {
    inputs.view_yaw_degrees = std::min(180.0F, inputs.view_yaw_degrees + k_view_turn);
    rig.update(camera, inputs);
    auto const taken = rig.eye() - last;
    worst_jolt = std::max(worst_jolt, (taken - step).length());
    step = taken;
    last = rig.eye();
  }
  // Tied to his look, the lens would be at full speed in its first frame.
  float const whipped = (rig.eye() - inputs.commander_position).length() * k_view_turn *
                        Game::Commander::k_degrees_to_radians;
  EXPECT_LT(worst_jolt, whipped * 0.65F);
  EXPECT_LT(rig.forward().z(), -0.9F) << "it still has to get there";
}

TEST(CommanderCameraRig, LookingAwayFromALockedTargetKeepsTheHorizon) {
  Game::Accessibility::CommanderInput::reset_to_defaults();
  auto forward_y_with_lock_at = [](const QVector3D& target) {
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    auto inputs = default_inputs();
    inputs.view_pitch_degrees = k_commander_rest_view_pitch_degrees;
    inputs.fight_context = FightContext::Skirmish;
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
    QVector3D const to_shoulders =
        (trace->pivot - trace->eye_unconstrained).normalized();
    float const off_axis_degrees =
        std::acos(
            std::clamp(QVector3D::dotProduct(forward, to_shoulders), -1.0F, 1.0F)) *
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
  for (int frame = 0; frame < 60; ++frame) {
    rig.update(camera, inputs);
    EXPECT_NEAR(camera.get_up_vector().x(), 0.0F, 1.0e-6F);
  }
}

TEST(CommanderCameraRigFeelTest, NearbyEnemiesDoNotSteerFreeLook) {
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = default_inputs();
  settle(rig, camera, inputs);
  QVector3D const heading = QVector3D(rig.forward().x(), 0.0F, rig.forward().z());
  inputs.fight_context = Engine::Core::FightContext::Skirmish;
  inputs.crowd_density = 1.0F;
  inputs.threat_side_bias = 1.0F;
  settle(rig, camera, inputs);
  QVector3D const pressed = QVector3D(rig.forward().x(), 0.0F, rig.forward().z());
  EXPECT_LT((pressed.normalized() - heading.normalized()).length(), 1.0e-5F);
}

} // namespace TestSupport::CommanderCamera
