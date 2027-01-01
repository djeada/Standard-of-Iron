#include <algorithm>
#include <cmath>
#include <vector>

#include "app/commander/commander_mode_coordinator.h"
#include "game/commander/commander_motor.h"
#include "game/commander/commander_runtime.h"
#include "game/map/map_definition.h"
#include "game/session/session_context.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/combat_actions/combat_action_events.h"
#include "game/systems/combat_actions/commander_combo.h"
#include "game/systems/duel_spacing.h"
#include "game/systems/projectile_system.h"
#include "game/systems/rpg_combat_system/rpg_damage_resolver.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"
#include "scene/camera.h"
#include "tests/core/commander_control_controller/fixture.h"
#include "tests/support/movement_test_access.h"

namespace TestSupport::Commander {

TEST_F(CommanderControlControllerTest, VanguardRushClosesDistanceAndStaggersTarget) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  auto* enemy = create_solo_enemy(world, 0.0F, 4.8F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);

  CommanderControlController controller;
  controller.set_presentation_trace_enabled(true);
  controller.cycle_lock_on_target(world, commander->get_id(), 1);
  controller.request_vanguard_rush();

  Render::GL::Camera camera;
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));

  auto* commander_transform =
      commander->get_component<Engine::Core::TransformComponent>();
  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  auto* enemy_unit = enemy->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(commander_transform, nullptr);
  ASSERT_NE(commander_data, nullptr);
  ASSERT_NE(enemy_unit, nullptr);

  EXPECT_LT(commander_transform->position.z, 0.21F);
  EXPECT_EQ(enemy_unit->health, 100);
  EXPECT_GT(commander_data->vanguard_rush_cooldown_remaining, 0.0F);
  int hits = 0;
  int steps = 0;
  for (int tick = 0; tick < 40; ++tick) {
    float const before = commander_transform->position.z;
    int const health = enemy_unit->health;
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));
    auto const& motor = controller.presentation_trace().motor;
    if (motor.displacement_source ==
        Game::Commander::CommanderDisplacementSource::VanguardRush) {
      ++steps;
      EXPECT_NEAR(motor.actual_velocity.z() * 0.016F,
                  commander_transform->position.z - before,
                  0.001F);
    }
    EXPECT_LE(commander_transform->position.z - before, 0.20F);
    if (enemy_unit->health < health) {
      EXPECT_NEAR(commander_transform->position.z, 4.8F - 1.35F, 0.01F);
      ++hits;
    }
  }
  EXPECT_GT(steps, 15);
  EXPECT_EQ(hits, 1);
  EXPECT_NEAR(commander_transform->position.z, 4.8F - 1.35F, 0.01F);
  EXPECT_TRUE(enemy->has_component<Engine::Core::StaggerComponent>());
}

TEST_F(CommanderControlControllerTest,
       RushRestoresItsRemainingTravelAcrossSimulationRates) {
  for (int const hz : {30, 60, 120}) {
    Engine::Core::World world;
    auto* commander = create_commander(world, 0.0F, 0.0F);
    auto* enemy = create_solo_enemy(world, 0.0F, 5.0F);
    Game::Commander::CommanderRuntime runtime;
    auto const id = commander->get_id();
    Game::Command::CommanderInputFrame frame{.commander = id};
    frame.set(Game::Command::CommanderInputFrame::VanguardRushPressed, true);
    float const dt = 1.0F / static_cast<float>(hz);
    for (int step = 0; step < hz / 5; ++step) {
      ASSERT_TRUE(runtime.advance(world, id, 1, frame, dt));
      frame.buttons = 0;
    }
    auto const* pose = commander->get_component<Engine::Core::TransformComponent>();
    ASSERT_GT(pose->position.z, 1.0F);
    ASSERT_LT(pose->position.z, 3.0F);
    auto const checkpoint = runtime.capture_checkpoint();
    Game::Commander::CommanderRuntime resumed;
    ASSERT_TRUE(resumed.restore_checkpoint(checkpoint));
    for (int step = 0; step < hz; ++step) {
      ASSERT_TRUE(resumed.advance(world, id, 1, frame, dt));
    }
    EXPECT_NEAR(pose->position.z, 5.0F - 1.35F, 0.005F);
    EXPECT_LT(enemy->get_component<Engine::Core::UnitComponent>()->health, 100);
  }
}

TEST_F(CommanderControlControllerTest, ATargetCanSidestepARushAndADodgeCanCancelIt) {
  for (bool const dodge : {false, true}) {
    Engine::Core::World world;
    auto* commander = create_commander(world, 0.0F, 0.0F);
    auto* enemy = create_solo_enemy(world, 0.0F, 4.8F);
    CommanderControlController controller;
    controller.cycle_lock_on_target(world, commander->get_id(), 1);
    controller.request_vanguard_rush();
    for (int i = 0; i < 50; ++i) {
      if (i == 6) {
        if (dodge) {
          controller.request_dodge(QVector3D(1.0F, 0.0F, 0.0F));
        } else {
          enemy->get_component<Engine::Core::TransformComponent>()->position.x = 4.0F;
        }
      }
      ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, 0.016F));
    }
    EXPECT_EQ(enemy->get_component<Engine::Core::UnitComponent>()->health, 100);
    auto const* pose = commander->get_component<Engine::Core::TransformComponent>();
    if (dodge) {
      EXPECT_LT(pose->position.z, 1.5F);
      EXPECT_GT(pose->position.x, 2.0F);
    } else {
      EXPECT_NEAR(pose->position.x, 0.0F, 0.01F);
      EXPECT_NEAR(pose->position.z, 3.45F, 0.01F);
    }
  }
}

TEST_F(CommanderControlControllerTest, RushAndBashCannotReachThroughAWall) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  auto* enemy = create_solo_enemy(world, 0.0F, 4.0F);
  CommanderControlController controller;
  controller.cycle_lock_on_target(world, commander->get_id(), 1);
  controller.request_vanguard_rush();
  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, 0.016F));
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      9001U, "home", 0.0F, 2.6F, 2, 0.0F);
  for (int i = 0; i < 30; ++i) {
    ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, 0.016F));
  }
  auto const* pose = commander->get_component<Engine::Core::TransformComponent>();
  EXPECT_LT(pose->position.z, 2.0F);
  EXPECT_EQ(enemy->get_component<Engine::Core::UnitComponent>()->health, 100);
  enemy->get_component<Engine::Core::TransformComponent>()->position.z =
      pose->position.z + 2.4F;
  auto* behind = create_solo_enemy(world, 0.0F, pose->position.z - 1.25F);
  controller.secondary_action_down();
  controller.special_action();
  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, 0.016F));
  EXPECT_FALSE(enemy->has_component<Engine::Core::StaggerComponent>());
  EXPECT_FALSE(behind->has_component<Engine::Core::StaggerComponent>());
}

TEST_F(CommanderControlControllerTest, VanguardRushHitsTheLockedSoldierOnTheFlank) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  auto* enemy = create_enemy(world, 8.0F, 4.8F);
  enemy->get_component<Engine::Core::UnitComponent>()
      ->render_individuals_per_unit_override = 2;
  auto* formation =
      enemy->add_component<Engine::Core::FormationPresentationComponent>();
  formation->soldiers.push_back({.slot_index = 1, .local_x = -8.0F, .alive = true});

  CommanderControlController controller;
  controller.cycle_lock_on_target(world, commander->get_id(), 1);
  const auto* targets =
      commander->get_component<Engine::Core::RpgCommanderTargetComponent>();
  ASSERT_NE(targets, nullptr);
  ASSERT_EQ(targets->explicit_lock_soldier_slot, 1);
  controller.request_vanguard_rush();

  Render::GL::Camera camera;
  for (int i = 0; i < 28; ++i) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));
  }
  EXPECT_EQ(targets->recent_hit_target_id, enemy->get_id());
  EXPECT_EQ(targets->recent_hit_soldier_slot, 1);
  EXPECT_LT(enemy->get_component<Engine::Core::UnitComponent>()->health, 100);
}

TEST_F(CommanderControlControllerTest, MountedVanguardInputRequestsAuthoredCharge) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto* unit = commander->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::MountedSwordsman;
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);

  CommanderControlController controller;
  controller.request_vanguard_rush();
  Render::GL::Camera camera;
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));

  auto* charge = commander->get_component<Engine::Core::MountedChargeComponent>();
  ASSERT_NE(charge, nullptr);
  EXPECT_TRUE(charge->intent_requested);
  EXPECT_EQ(charge->intent_source, Engine::Core::MountedChargeIntentSource::Player);
  EXPECT_EQ(charge->state, Engine::Core::MountedChargeState::Ready);
  EXPECT_FLOAT_EQ(transform->position.z, 0.0F);
  EXPECT_GT(commander->get_component<Engine::Core::MovementComponent>()->get_vz(),
            7.0F);
}

TEST_F(CommanderControlControllerTest, SecondWindRestoresPostureAndStamina) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander_data, nullptr);
  commander_data->posture = 72.0F;

  auto* stamina = commander->add_component<Engine::Core::StaminaComponent>();
  ASSERT_NE(stamina, nullptr);
  stamina->stamina = 18.0F;
  stamina->max_stamina = 100.0F;

  CommanderControlController controller;
  controller.request_second_wind();

  Render::GL::Camera camera;
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));

  EXPECT_LT(commander_data->posture, 72.0F);
  EXPECT_GT(stamina->stamina, 18.0F);
  EXPECT_GT(commander_data->second_wind_cooldown_remaining, 0.0F);
}

TEST_F(CommanderControlControllerTest, AnAbilityAskedForAMomentTooEarlyIsNotLost) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  auto* data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(data, nullptr);
  data->posture = 72.0F;
  data->second_wind_cooldown_remaining = 0.12F;

  CommanderControlController controller;
  auto const refused = controller.last_refusal().sequence;
  controller.request_second_wind();
  for (int tick = 0; tick < 5; ++tick) {
    ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, 0.016F));
    EXPECT_FLOAT_EQ(data->posture, 72.0F) << "he has not rested yet";
  }
  EXPECT_EQ(controller.last_refusal().sequence, refused);

  data->second_wind_cooldown_remaining = 0.0F;
  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, 0.016F));
  EXPECT_LT(data->posture, 72.0F) << "the press was lost";

  // Long before its time it is refused on the spot, and forgotten.
  data->posture = 72.0F;
  controller.request_second_wind();
  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, 0.016F));
  EXPECT_EQ(controller.last_refusal().sequence, refused + 1U);
  data->second_wind_cooldown_remaining = 0.0F;
  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, 0.016F));
  EXPECT_FLOAT_EQ(data->posture, 72.0F);
}

TEST_F(CommanderControlControllerTest, AShieldBashGoesInAndThrowsTheManBack) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  auto* enemy = create_solo_enemy(world, 0.7F, 2.0F);
  CommanderControlController controller;
  controller.secondary_action_down();
  for (int tick = 0; tick < 20; ++tick) {
    ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, 0.016F));
  }
  controller.special_action();
  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, 0.016F));
  auto const* data = commander->get_component<Engine::Core::CommanderComponent>();
  EXPECT_GT(data->shield_bash_cooldown_remaining, 2.9F);

  auto const* stagger = enemy->get_component<Engine::Core::StaggerComponent>();
  auto const* struck = enemy->get_component<Engine::Core::HitFeedbackComponent>();
  ASSERT_NE(stagger, nullptr);
  ASSERT_NE(struck, nullptr);
  EXPECT_EQ(stagger->tier, Engine::Core::StaggerTier::Knockback);
  EXPECT_GT(struck->knockback_x, 0.0F) << "he is thrown the way he was struck";
  EXPECT_GT(struck->knockback_z, 2.0F * struck->knockback_x);

  auto const& stands =
      commander->get_component<Engine::Core::TransformComponent>()->position;
  float before = stands.z;
  for (int tick = 0; tick < 12; ++tick) {
    ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, 0.016F));
    EXPECT_LT(stands.z - before, 0.08F) << "he is moved, he does not jump";
    before = stands.z;
  }
  EXPECT_GT(stands.z, 0.20F) << "there is no weight behind the shield";
  EXPECT_LT(stands.z, 0.40F);
}

TEST_F(CommanderControlControllerTest, LeavingAndReenteringKeepsAbilityCooldowns) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander_data, nullptr);

  App::Core::CommanderModeCoordinator coordinator;
  CommanderControlController controller;
  Render::GL::Camera camera;
  App::Core::CommanderModeContext const context{.world = &world,
                                                .commander = commander,
                                                .commander_camera = &camera,
                                                .commander_control = &controller,
                                                .controlled_commander_id =
                                                    commander->get_id(),
                                                .local_owner_id = 1};
  ASSERT_TRUE(coordinator.enter_commander_control_mode(context).entered);
  controller.reset();
  controller.request_second_wind();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));
  float const spent = commander_data->second_wind_cooldown_remaining;
  ASSERT_GT(spent, 1.0F);

  auto* stamina = commander->get_component<Engine::Core::StaminaComponent>();
  ASSERT_NE(stamina, nullptr);
  stamina->stamina = 20.0F;
  commander_data->posture = 90.0F;

  static_cast<void>(coordinator.exit_commander_control_mode(context));
  controller.reset();
  ASSERT_TRUE(coordinator.enter_commander_control_mode(context).entered);
  controller.reset();
  EXPECT_FLOAT_EQ(stamina->stamina, 20.0F)
      << "toggling direct control refilled stamina";
  EXPECT_FLOAT_EQ(commander_data->posture, 90.0F)
      << "toggling direct control wiped a nearly broken guard";
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));
  EXPECT_GT(commander_data->second_wind_cooldown_remaining, spent - 0.1F)
      << "toggling direct control refreshed second wind";

  float const before = commander_data->posture = 40.0F;
  controller.request_second_wind();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));
  EXPECT_GT(commander_data->posture, before - 2.0F) << "second wind fired on cooldown";
  EXPECT_STREQ(controller.last_refusal().action, "commander.ability_second_wind")
      << "a refused ability must say which one, or its tile cannot react";
}

} // namespace TestSupport::Commander
