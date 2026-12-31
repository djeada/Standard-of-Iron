#include <algorithm>
#include <cmath>
#include <vector>

#include "app/commander/commander_mode_coordinator.h"
#include "game/commander/commander_motor.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/combat_actions/combat_action_events.h"
#include "game/systems/combat_actions/commander_combo.h"
#include "game/systems/projectile_system.h"
#include "game/systems/rpg_combat_system/rpg_damage_resolver.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "scene/camera.h"
#include "tests/core/commander_control_controller/fixture.h"

namespace TestSupport::Commander {

TEST_F(CommanderControlControllerTest,
       DodgeWaitsForContactThenUsesThePressedDirection) {
  using namespace Game::Systems::CombatActions;
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  commander->add_component<Engine::Core::AttackComponent>();
  auto* action = commander->add_component<Engine::Core::RpgCommanderActionComponent>();
  auto const* slash = find_combat_action_definition(CombatActionId::RpgSwordSlashLeft);
  ASSERT_NE(slash, nullptr);
  float const end =
      action_event_normalized_time(*slash, CombatActionEventType::WeaponTraceEnd, 0.0F);
  action->combat_action_id = static_cast<std::uint8_t>(slash->id);
  action->action_running = true;
  action->action_duration = 1.0F;
  action->normalized_action_time = end - 0.04F;
  ASSERT_FALSE(
      melee_interruption_at(*slash, action->normalized_action_time).accepts_dodge);

  CommanderControlController controller;
  controller.input().right = true;
  controller.request_dodge();
  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, 0.016F));
  EXPECT_TRUE(action->action_running);
  EXPECT_FALSE(controller.is_dodge_rolling());
  EXPECT_EQ(controller.input_edges().dodge_refused_sequence, 0U);
  controller.input().right = false;
  controller.set_view_yaw(90.0F);
  action->normalized_action_time = end;
  for (int i = 0; i < 20; ++i) {
    ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, 0.016F));
  }
  EXPECT_FALSE(action->action_running);
  EXPECT_EQ(controller.input_edges().dodge_consumed_sequence, 1U);
  auto const* transform = commander->get_component<Engine::Core::TransformComponent>();
  EXPECT_LT(transform->position.x, -1.0F);
}

TEST_F(CommanderControlControllerTest, AHeavyTapBeforeLandingFiresExactlyOnce) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  commander->add_component<Engine::Core::AttackComponent>();
  auto* data = commander->get_component<Engine::Core::CommanderComponent>();
  data->fpv_controlled = true;
  CommanderControlController controller;
  controller.request_dodge();
  for (int tick = 0; tick < 22; ++tick) {
    ASSERT_TRUE(
        controller.update_simulation(world, commander->get_id(), 1, 1.0F / 60.0F));
  }
  ASSERT_TRUE(controller.is_dodge_rolling());
  controller.request_heavy_action();
  ASSERT_TRUE(
      controller.update_simulation(world, commander->get_id(), 1, 1.0F / 60.0F));
  auto* queue = commander->get_component<Engine::Core::CombatIntentQueueComponent>();
  ASSERT_NE(queue, nullptr);
  EXPECT_EQ(queue->count, 1U);
  EXPECT_EQ(queue->accepted_intents, 0U);
  for (int tick = 0; tick < 16; ++tick) {
    ASSERT_TRUE(
        controller.update_simulation(world, commander->get_id(), 1, 1.0F / 60.0F));
  }
  EXPECT_TRUE(queue->empty());
  EXPECT_EQ(queue->accepted_intents, 1U);
  EXPECT_TRUE(data->power_strike_active);
}

TEST_F(CommanderControlControllerTest,
       RefusedTapPreservesChainAndDoesNotFireOnRegeneration) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  commander->add_component<Engine::Core::AttackComponent>();
  auto* data = commander->get_component<Engine::Core::CommanderComponent>();
  data->fpv_controlled = true;
  data->combo_step = 2;
  auto* previous =
      commander->add_component<Engine::Core::RpgCommanderActionComponent>();
  previous->combat_action_id = static_cast<std::uint8_t>(
      Game::Systems::CombatActions::CombatActionId::CommanderSwordSpin);
  data->combo_window_remaining = 0.30F;
  auto* stamina = commander->add_component<Engine::Core::StaminaComponent>();
  stamina->stamina = 0.0F;
  CommanderControlController controller;
  ASSERT_TRUE(press_primary(controller, world, commander->get_id()));
  auto const* queue =
      commander->get_component<Engine::Core::CombatIntentQueueComponent>();
  ASSERT_NE(queue, nullptr);
  EXPECT_EQ(queue->last_outcome,
            Engine::Core::CombatIntentOutcome::InsufficientStamina);
  EXPECT_TRUE(queue->empty());
  EXPECT_TRUE(data->has_combo_contact());
  EXPECT_EQ(data->combo_step, 2);
  EXPECT_FLOAT_EQ(data->combo_window_remaining, 0.30F);
  stamina->stamina = 100.0F;
  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, 0.016F));
  EXPECT_EQ(queue->accepted_intents, 0U);
  ASSERT_TRUE(press_primary(controller, world, commander->get_id()));
  EXPECT_EQ(queue->accepted_intents, 1U);
  float const paid = stamina->stamina;
  ASSERT_TRUE(press_primary(controller, world, commander->get_id()));
  EXPECT_EQ(queue->accepted_intents, 1U);
  EXPECT_FLOAT_EQ(stamina->stamina, paid);
}

TEST_F(CommanderControlControllerTest, CounterLowersGuardAndResumesWithoutAFreeParry) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  commander->add_component<Engine::Core::AttackComponent>();
  commander->get_component<Engine::Core::CommanderComponent>()->fpv_controlled = true;
  CommanderControlController controller;
  controller.secondary_action_down();
  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, 0.016F));
  auto* guard = commander->get_component<Engine::Core::CommanderGuardComponent>();
  ASSERT_NE(guard, nullptr);
  ASSERT_TRUE(guard->active);
  ASSERT_TRUE(press_primary(controller, world, commander->get_id()));
  auto* action = commander->get_component<Engine::Core::RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  EXPECT_FALSE(guard->active);
  action->normalized_action_time = 0.15F;
  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, 0.016F));
  EXPECT_FALSE(guard->active);
  EXPECT_TRUE(action->action_running);
  action->normalized_action_time = 0.9F;
  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, 0.016F));
  EXPECT_TRUE(guard->active);
  EXPECT_FLOAT_EQ(guard->perfect_guard_remaining, 0.0F);
}

TEST_F(CommanderControlControllerTest, PrimaryActionUsesDedicatedFinisherSwordSway) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander_data, nullptr);
  commander_data->fpv_controlled = true;
  commander_data->combo_step = 2;
  commander_data->combo_window_remaining = 0.3F;
  auto* previous =
      commander->add_component<Engine::Core::RpgCommanderActionComponent>();
  previous->combat_action_id = static_cast<std::uint8_t>(
      Game::Systems::CombatActions::CombatActionId::CommanderSwordSpin);

  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;

  CommanderControlController controller;
  ASSERT_TRUE(press_primary(controller, world, commander->get_id()));

  auto* combat_state = commander->get_component<Engine::Core::CombatStateComponent>();
  ASSERT_NE(combat_state, nullptr);
  EXPECT_EQ(combat_state->attack_variant, 0U);
  EXPECT_TRUE(combat_state->finisher_attack);

  auto* action = commander->get_component<Engine::Core::RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  EXPECT_EQ(action->combat_action_id,
            static_cast<std::uint8_t>(
                Game::Systems::CombatActions::CombatActionId::RpgSwordFinisher));
}

TEST_F(CommanderControlControllerTest,
       ComboStepDoesNotResetWhileAttackAnimationIsActive) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander_data, nullptr);
  commander_data->fpv_controlled = true;
  commander_data->combo_step = 1;
  commander_data->combo_window_remaining = 0.6F;
  auto* action = commander->add_component<Engine::Core::RpgCommanderActionComponent>();
  action->melee_attack_sequence = 1U;
  action->action_running = true;
  Game::Systems::CombatActions::advance_combo(*commander_data, action, 1.2F);
  EXPECT_EQ(commander_data->combo_step, 1);
  EXPECT_FLOAT_EQ(commander_data->combo_window_remaining, 0.6F);

  action->action_running = false;
  action->action_completed = true;
  Game::Systems::CombatActions::advance_combo(*commander_data, action, 0.4F);
  EXPECT_EQ(commander_data->combo_step, 1);
  Game::Systems::CombatActions::advance_combo(*commander_data, action, 0.21F);
  EXPECT_EQ(commander_data->combo_step, 0);
  EXPECT_EQ(action->melee_attack_sequence, 1U);
}

TEST_F(CommanderControlControllerTest, SecondaryActionActivatesCommanderGuard) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  CommanderControlController controller;
  controller.secondary_action_down();

  Render::GL::Camera camera;
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));

  auto* guard = commander->get_component<Engine::Core::CommanderGuardComponent>();
  ASSERT_NE(guard, nullptr);
  EXPECT_TRUE(guard->active);
}

TEST_F(CommanderControlControllerTest,
       DirectControlScalesTroopHealthToAnIndividualCombatPool) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  auto* unit = commander->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(unit, nullptr);
  unit->max_health = 4200;
  unit->health = 4200;

  App::Core::CommanderModeCoordinator coordinator;
  CommanderControlController controller;
  Render::GL::Camera camera;
  auto const effects =
      coordinator.enter_commander_control_mode({.world = &world,
                                                .commander = commander,
                                                .commander_camera = &camera,
                                                .commander_control = &controller,
                                                .local_owner_id = 1});
  ASSERT_TRUE(effects.entered);

  auto* rpg = commander->get_component<Engine::Core::RpgHealthComponent>();
  ASSERT_NE(rpg, nullptr);
  EXPECT_TRUE(rpg->active);
  EXPECT_GT(rpg->incoming_damage_scale, 0.0F);
  EXPECT_LE(rpg->incoming_damage_scale, 1.0F);

  rpg->armor = 0.0F;
  constexpr int k_raw_damage = 40;
  auto const result =
      Game::Systems::RpgCombat::resolve_rpg_damage(&world, commander, k_raw_damage, 0);
  EXPECT_EQ(result.effective_damage, 280);
  EXPECT_EQ(unit->health, 4200 - result.effective_damage);

  rpg->incoming_damage_scale = 22.0F;
  unit->health = 4200;
  auto const legacy =
      Game::Systems::RpgCombat::resolve_rpg_damage(&world, commander, k_raw_damage, 0);
  EXPECT_EQ(legacy.effective_damage, result.effective_damage)
      << "a scale saved before the cap must not multiply incoming hits";
}

TEST_F(CommanderControlControllerTest,
       EnteringDirectControlAdoptsAnAirborneAuthoredAction) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander_data, nullptr);
  commander_data->jump_active = true;
  commander_data->air_clearance = 0.62F;

  commander_data->jump_height_offset = 0.62F;
  commander_data->airborne_velocity = 1.1F;

  auto* action = commander->add_component<Engine::Core::RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  action->combat_action_id = static_cast<std::uint8_t>(
      Game::Systems::CombatActions::CombatActionId::CommanderSpearAirThrust);
  action->action_running = true;
  action->action_duration = 0.68F;
  action->normalized_action_time = 0.32F;

  CommanderControlController controller;
  Render::GL::Camera camera;
  App::Core::CommanderModeCoordinator coordinator;
  auto const effects =
      coordinator.enter_commander_control_mode({.world = &world,
                                                .commander = commander,
                                                .commander_camera = &camera,
                                                .commander_control = &controller,
                                                .local_owner_id = 1});
  ASSERT_TRUE(effects.entered);
  controller.reset();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.0F));

  EXPECT_TRUE(action->action_running);
  EXPECT_EQ(action->combat_action_id,
            static_cast<std::uint8_t>(
                Game::Systems::CombatActions::CombatActionId::CommanderSpearAirThrust));
  EXPECT_TRUE(commander_data->fpv_controlled);
  EXPECT_TRUE(commander_data->jump_active);
  EXPECT_GT(commander_data->jump_height_offset, 0.0F);
  EXPECT_GT(commander_data->airborne_velocity, 0.0F);

  coordinator.clear_controlled_commander_state(
      {.world = &world, .controlled_commander_id = commander->get_id()});
  EXPECT_FALSE(commander_data->fpv_controlled);
  EXPECT_TRUE(action->action_running);
  EXPECT_TRUE(commander_data->jump_active);
  EXPECT_GT(commander_data->airborne_velocity, 0.0F);
}

TEST_F(CommanderControlControllerTest,
       JumpBranchesDuringThePresentationTailOfACompletedComboLink) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto* unit = commander->get_component<Engine::Core::UnitComponent>();
  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(commander_data, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  commander_data->fpv_controlled = true;
  commander_data->combo_window_remaining = 0.5F;

  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  auto* action = commander->add_component<Engine::Core::RpgCommanderActionComponent>();
  auto* combat_state = commander->add_component<Engine::Core::CombatStateComponent>();
  ASSERT_NE(attack, nullptr);
  ASSERT_NE(action, nullptr);
  ASSERT_NE(combat_state, nullptr);
  attack->can_melee = true;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  action->combat_action_id = static_cast<std::uint8_t>(
      Game::Systems::CombatActions::CombatActionId::RpgSpearSweep);
  action->action_running = false;
  action->action_completed = true;
  action->normalized_action_time = 1.0F;
  combat_state->animation_state = Engine::Core::CombatAnimationState::Recover;

  CommanderControlController controller;
  controller.request_jump();
  Render::GL::Camera camera;
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));

  EXPECT_TRUE(commander_data->jump_active);
  EXPECT_TRUE(action->action_running);
  EXPECT_EQ(static_cast<Game::Systems::CombatActions::CombatActionId>(
                action->combat_action_id),
            Game::Systems::CombatActions::CombatActionId::CommanderSpearAirThrust);
}

TEST_F(CommanderControlControllerTest, FrameIntentMirrorsHeldCommanderInput) {
  CommanderControlController controller;
  controller.set_view_yaw(40.0F);
  controller.set_view_pitch(-5.0F);

  const auto idle = controller.sample_frame_intent(nullptr);
  EXPECT_FALSE(idle.has_move());
  EXPECT_FALSE(idle.guard);
  EXPECT_FALSE(idle.attack_held);
  EXPECT_FLOAT_EQ(idle.view_yaw, 40.0F);
  EXPECT_FLOAT_EQ(idle.view_pitch, -5.0F);

  controller.key_down(Qt::Key_W);
  controller.key_down(Qt::Key_D);
  controller.key_down(Qt::Key_Shift);
  controller.primary_action_down();
  controller.secondary_action_down();
  controller.request_dodge();
  controller.request_jump();

  const auto held = controller.sample_frame_intent(nullptr);
  EXPECT_FLOAT_EQ(held.move.x(), 1.0F);
  EXPECT_FLOAT_EQ(held.move.y(), 1.0F);
  EXPECT_TRUE(held.run);
  EXPECT_TRUE(held.attack_held);
  EXPECT_TRUE(held.guard);
  EXPECT_TRUE(held.dodge_pressed);
  EXPECT_TRUE(held.jump_pressed);
  EXPECT_EQ(held.frame_index, idle.frame_index + 1);
}

TEST_F(CommanderControlControllerTest, FrameIntentReportsMouseLookDeltaForTheFrame) {
  CommanderControlController controller;
  controller.set_view_yaw(0.0F);
  controller.set_view_pitch(0.0F);

  static_cast<void>(controller.sample_frame_intent(nullptr));
  controller.mouse_move(20.0, -10.0);
  const auto moved = controller.sample_frame_intent(nullptr);

  EXPECT_TRUE(moved.has_look_delta());
  EXPECT_GT(moved.look_delta.x(), 0.0F);
  EXPECT_GT(moved.look_delta.y(), 0.0F);
  EXPECT_FLOAT_EQ(moved.view_yaw, controller.view_yaw());
  EXPECT_FLOAT_EQ(moved.view_pitch, controller.view_pitch());

  const auto settled = controller.sample_frame_intent(nullptr);
  EXPECT_FALSE(settled.has_look_delta());
}

TEST_F(CommanderControlControllerTest, FrameIntentWrapsAroundTheYawSeam) {
  CommanderControlController controller;

  controller.set_view_yaw(1.0F);
  static_cast<void>(controller.sample_frame_intent(nullptr));

  controller.mouse_move(20.0, 0.0);
  EXPECT_GT(controller.view_yaw(), 300.0F) << "the look must have crossed the seam";
  const auto wrapped = controller.sample_frame_intent(nullptr);
  EXPECT_GT(wrapped.look_delta.x(), 0.0F);
  EXPECT_LT(wrapped.look_delta.x(), 90.0F);
}

} // namespace TestSupport::Commander
