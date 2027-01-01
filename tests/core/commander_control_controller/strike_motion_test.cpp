#include <algorithm>
#include <cmath>
#include <vector>

#include "game/commander/commander_motor.h"
#include "game/commander/commander_runtime.h"
#include "game/map/map_definition.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/combat_actions/combat_action_events.h"
#include "game/systems/combat_actions/commander_combo.h"
#include "game/systems/duel_spacing.h"
#include "game/systems/movement/movement_pipeline.h"
#include "game/systems/rpg_combat_system/rpg_damage_resolver.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "scene/camera.h"
#include "tests/core/commander_control_controller/fixture.h"
#include "tests/support/movement_test_access.h"

namespace TestSupport::Commander {

TEST_F(CommanderControlControllerTest, ACommittedStrikeDoesNotFollowRawCameraYaw) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  auto* enemy = create_enemy(world, 0.0F, 1.6F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);

  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander_data, nullptr);
  commander_data->fpv_controlled = true;
  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);

  CommanderControlController controller;
  controller.set_view_yaw(0.0F);
  constexpr float k_dt = 1.0F / 60.0F;

  ASSERT_TRUE(press_primary(controller, world, commander->get_id()));
  auto* action = commander->get_component<Engine::Core::RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  ASSERT_TRUE(action->action_running);

  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      static_cast<Game::Systems::CombatActions::CombatActionId>(
          action->combat_action_id));
  ASSERT_NE(definition, nullptr);

  action->normalized_action_time =
      Game::Systems::CombatActions::action_event_normalized_time(
          *definition,
          Game::Systems::CombatActions::CombatActionEventType::WeaponTraceStart,
          0.4F) +
      0.05F;
  ASSERT_FLOAT_EQ(Game::Systems::CombatActions::melee_interruption_at(
                      *definition, action->normalized_action_time)
                      .redirect_authority,
                  0.35F);

  float const committed_yaw = transform->rotation.y;
  controller.set_view_yaw(150.0F);
  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, k_dt));

  float const turned = std::abs(controller.view_yaw() - transform->rotation.y);
  EXPECT_GT(turned, 100.0F)
      << "a committed strike must not snap the body 150 degrees onto the camera";
  EXPECT_LT(std::abs(transform->rotation.y - committed_yaw), 10.0F)
      << "the body may steer inside its authored authority, not beyond it";
}

TEST_F(CommanderControlControllerTest, IsolatedSwingsDoNotReplayTheSameClip) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  auto* enemy = create_enemy(world, 0.0F, 1.6F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);

  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander_data, nullptr);
  commander_data->fpv_controlled = true;
  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;

  CommanderControlController controller;
  controller.set_view_yaw(0.0F);
  Render::GL::Camera camera;

  std::vector<std::uint8_t> swing_clips;
  for (int swing = 0; swing < 3; ++swing) {
    controller.primary_action_down();
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));
    controller.primary_action_up();

    auto* action =
        commander->get_component<Engine::Core::RpgCommanderActionComponent>();
    ASSERT_NE(action, nullptr);
    swing_clips.push_back(action->combat_action_id);

    action->action_running = false;
    action->action_completed = true;
    if (auto* combat_state =
            commander->get_component<Engine::Core::CombatStateComponent>()) {
      combat_state->animation_state = Engine::Core::CombatAnimationState::Idle;
      combat_state->state_duration = 0.0F;
      combat_state->state_time = 0.0F;
    }
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 1.5F));
  }

  ASSERT_EQ(swing_clips.size(), 3U);
  EXPECT_NE(swing_clips[0], swing_clips[1]);
  EXPECT_NE(swing_clips[1], swing_clips[2]);
}

TEST_F(CommanderControlControllerTest,
       HoldingPrimaryChainsAtRecoveryAndReleaseStopsTheCombo) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(create_enemy(world, 0.0F, 1.6F), nullptr);

  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander_data, nullptr);
  commander_data->fpv_controlled = true;
  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;

  CommanderControlController controller;
  controller.set_view_yaw(0.0F);
  Render::GL::Camera camera;
  controller.primary_action_down();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));

  auto* action = commander->get_component<Engine::Core::RpgCommanderActionComponent>();
  auto* intents = commander->get_component<Engine::Core::CombatIntentQueueComponent>();
  ASSERT_NE(action, nullptr);
  ASSERT_NE(intents, nullptr);
  auto const first_id = static_cast<Game::Systems::CombatActions::CombatActionId>(
      action->combat_action_id);
  auto const* first =
      Game::Systems::CombatActions::find_combat_action_definition(first_id);
  ASSERT_NE(first, nullptr);
  ASSERT_EQ(intents->accepted_intents, 1U);

  float const recovery = Game::Systems::CombatActions::action_event_normalized_time(
      *first,
      Game::Systems::CombatActions::CombatActionEventType::RecoveryStart,
      0.75F);
  (void)Game::Systems::CombatActions::advance_combat_action_events(
      *action, action->action_duration * (recovery + 0.01F), *first);
  commander_data->combo_window_remaining = 0.60F;
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));

  EXPECT_EQ(intents->accepted_intents, 2U);
  auto const second_id = static_cast<Game::Systems::CombatActions::CombatActionId>(
      action->combat_action_id);
  EXPECT_EQ(second_id,
            Game::Systems::CombatActions::resolve_commander_action(
                first_id,
                Engine::Core::CommanderCombatIntentType::Light,
                Game::Systems::CombatActions::WeaponFamily::Sword,
                false,
                false));

  controller.primary_action_up();
  auto const* second =
      Game::Systems::CombatActions::find_combat_action_definition(second_id);
  ASSERT_NE(second, nullptr);
  float const second_recovery =
      Game::Systems::CombatActions::action_event_normalized_time(
          *second,
          Game::Systems::CombatActions::CombatActionEventType::RecoveryStart,
          0.75F);
  (void)Game::Systems::CombatActions::advance_combat_action_events(
      *action, action->action_duration * (second_recovery + 0.01F), *second);
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));
  EXPECT_EQ(intents->accepted_intents, 2U);
}

TEST_F(CommanderControlControllerTest,
       HoldingPrimaryStartsSwingingAgainAfterTheChainBreaks) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(create_enemy(world, 0.0F, 1.6F), nullptr);

  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander_data, nullptr);
  commander_data->fpv_controlled = true;
  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;

  CommanderControlController controller;
  controller.set_view_yaw(0.0F);
  Render::GL::Camera camera;
  controller.primary_action_down();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));

  auto* action = commander->get_component<Engine::Core::RpgCommanderActionComponent>();
  auto* intents = commander->get_component<Engine::Core::CombatIntentQueueComponent>();
  ASSERT_NE(action, nullptr);
  ASSERT_NE(intents, nullptr);
  ASSERT_EQ(intents->accepted_intents, 1U);

  const auto drop_to_idle = [&]() {
    action->action_running = false;
    action->action_completed = true;
    if (auto* combat_state =
            commander->get_component<Engine::Core::CombatStateComponent>()) {
      combat_state->animation_state = Engine::Core::CombatAnimationState::Idle;
      combat_state->state_duration = 0.0F;
      combat_state->state_time = 0.0F;
    }
  };
  drop_to_idle();

  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.2F));
  EXPECT_EQ(intents->accepted_intents, 2U)
      << "holding the attack stopped swinging once the combo chain broke";

  controller.primary_action_up();
  drop_to_idle();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.2F));
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.2F));
  EXPECT_EQ(intents->accepted_intents, 2U);
}

TEST_F(CommanderControlControllerTest, MiddleMouseHeavyIsLongerAndHitsHarderThanLight) {
  using Game::Systems::CombatActions::CombatActionId;
  auto const* light = Game::Systems::CombatActions::find_combat_action_definition(
      CombatActionId::RpgSwordSlashLeft);
  auto const* heavy = Game::Systems::CombatActions::find_combat_action_definition(
      CombatActionId::RpgSwordOverhead);
  ASSERT_NE(light, nullptr);
  ASSERT_NE(heavy, nullptr);
  EXPECT_GT(heavy->duration_seconds, light->duration_seconds);
  EXPECT_GT(heavy->damage.base_multiplier, light->damage.base_multiplier);
  EXPECT_GT(heavy->damage.posture_damage, light->damage.posture_damage);
}

namespace {

struct StrikeRun {
  float body_yaw{0.0F};
  float max_body_yaw{0.0F};
  QVector3D travelled;
};

auto run_strike_at(Engine::Core::World& world,
                   Engine::Core::Entity& commander,
                   Engine::Core::Entity& enemy,
                   CommanderControlController& controller) -> StrikeRun {
  Render::GL::Camera camera;
  auto* transform = commander.get_component<Engine::Core::TransformComponent>();
  controller.primary_action_down();
  EXPECT_TRUE(controller.update(world, commander.get_id(), 1, camera, 0.016F));
  controller.primary_action_up();
  auto* action = commander.get_component<Engine::Core::RpgCommanderActionComponent>();
  EXPECT_NE(action, nullptr);
  if (action == nullptr) {
    return {};
  }
  EXPECT_TRUE(action->action_running);
  action->active_target_id = enemy.get_id();
  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      static_cast<Game::Systems::CombatActions::CombatActionId>(
          action->combat_action_id));
  EXPECT_NE(definition, nullptr);
  if (definition == nullptr) {
    return {};
  }
  QVector3D const start(transform->position.x, 0.0F, transform->position.z);
  StrikeRun run;
  constexpr float k_dt = 0.016F;
  for (int frame = 0; frame < 40 && action->action_running; ++frame) {
    (void)Game::Systems::CombatActions::advance_combat_action_events(
        *action, k_dt, *definition);
    EXPECT_TRUE(controller.update(world, commander.get_id(), 1, camera, k_dt));
    run.max_body_yaw = std::max(run.max_body_yaw, std::abs(transform->rotation.y));
  }
  run.body_yaw = transform->rotation.y;
  run.travelled = QVector3D(transform->position.x, 0.0F, transform->position.z) - start;
  return run;
}

} // namespace

TEST_F(CommanderControlControllerTest,
       ASwingBendsTowardAnOffAxisTargetAndFacesItsTravel) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  constexpr float k_off_axis_degrees = 20.0F;
  float const radians = k_off_axis_degrees / 57.29578F;
  auto* enemy = create_enemy(world, 2.4F * std::sin(radians), 2.4F * std::cos(radians));
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);
  commander->get_component<Engine::Core::CommanderComponent>()->fpv_controlled = true;
  enemy->get_component<Engine::Core::UnitComponent>()
      ->render_individuals_per_unit_override = 1;
  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;

  CommanderControlController controller;
  controller.set_view_yaw(0.0F);
  auto const run = run_strike_at(world, *commander, *enemy, controller);

  EXPECT_GT(run.body_yaw, 0.6F * k_off_axis_degrees)
      << "the authored target assist must turn the body, not only the lunge";
  EXPECT_LE(run.max_body_yaw, k_off_axis_degrees + 1.0F);
  ASSERT_GT(run.travelled.length(), 0.1F);
  float const travel_yaw = std::atan2(run.travelled.x(), run.travelled.z()) * 57.29578F;
  EXPECT_LT(std::abs(travel_yaw - run.body_yaw), 8.0F)
      << "the body slid " << travel_yaw << " degrees while facing " << run.body_yaw;
}

TEST_F(CommanderControlControllerTest,
       ATargetOutsideTheSwingConeNeitherTurnsNorDragsIt) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  auto* enemy = create_enemy(world, 2.0F, 0.6F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);
  commander->get_component<Engine::Core::CommanderComponent>()->fpv_controlled = true;
  enemy->get_component<Engine::Core::UnitComponent>()
      ->render_individuals_per_unit_override = 1;
  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;

  CommanderControlController controller;
  controller.set_view_yaw(0.0F);
  auto const run = run_strike_at(world, *commander, *enemy, controller);

  EXPECT_LT(run.max_body_yaw, 1.0F)
      << "a target 73 degrees off the view bent the swing";
  EXPECT_LT(std::abs(run.travelled.x()), 0.05F)
      << "the swing slid sideways onto a target outside its cone";
}

TEST_F(CommanderControlControllerTest, UntargetedStrikeSharesTheForwardStride) {
  struct Case {
    int hz;
    bool running;
  };
  for (auto const [hz, running] : {Case{60, false}, Case{120, false}, Case{60, true}}) {
    SCOPED_TRACE(hz);
    SCOPED_TRACE(running);
    Engine::Core::World world;
    auto* commander = create_commander(world, 0.0F, 0.0F);
    ASSERT_NE(commander, nullptr);
    commander->get_component<Engine::Core::CommanderComponent>()->fpv_controlled = true;
    auto* attack = commander->add_component<Engine::Core::AttackComponent>();
    attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
    auto const* pose = commander->get_component<Engine::Core::TransformComponent>();
    CommanderControlController controller;
    controller.set_view_yaw(0.0F);
    Render::GL::Camera camera;
    float const dt = 1.0F / hz;
    float stride = 0.0F;
    if (running) {
      controller.key_down(Qt::Key_W);
      controller.key_down(Qt::Key_Shift);
      for (int frame = 0; frame < hz; ++frame) {
        float const before = pose->position.z;
        ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, dt));
        stride = pose->position.z - before;
      }
      ASSERT_GT(stride, 0.0F);
    }
    controller.primary_action_down();
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, dt));
    controller.primary_action_up();
    auto* action =
        commander->get_component<Engine::Core::RpgCommanderActionComponent>();
    ASSERT_NE(action, nullptr);
    ASSERT_TRUE(action->action_running);
    ASSERT_EQ(action->active_target_id, 0U);
    namespace Actions = Game::Systems::CombatActions;
    auto const* definition = Actions::find_combat_action_definition(
        static_cast<Actions::CombatActionId>(action->combat_action_id));
    ASSERT_NE(definition, nullptr);
    ASSERT_GT(definition->step, 0.0F);

    float const start = pose->position.z;
    std::vector<float> steps;
    for (int frame = 0; frame < hz && action->action_running; ++frame) {
      float const before = pose->position.z;
      (void)Actions::advance_combat_action_events(*action, dt, *definition);
      ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, dt));
      if (pose->position.z > before) {
        steps.push_back(pose->position.z - before);
      }
    }
    ASSERT_GT(steps.size(), 3U);
    float const peak = *std::max_element(steps.begin(), steps.end());
    if (running) {
      // The sprint is already faster than this strike's forward drive.
      EXPECT_NEAR(peak, stride, 0.001F);
      EXPECT_NEAR(steps.back(), stride, 0.001F);
      continue;
    }
    EXPECT_LT(steps.front(), peak * 0.75F);
    EXPECT_LT(steps.back(), peak * 0.75F);
    EXPECT_NEAR(pose->position.z - start, definition->step, 0.001F);
  }
}

TEST_F(CommanderControlControllerTest, StrikeCarriesTheCommanderIntoATargetOutOfReach) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);

  auto* enemy = create_enemy(world, 0.0F, 2.6F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);

  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  auto* enemy_unit = enemy->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(commander_data, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(enemy_unit, nullptr);
  commander_data->fpv_controlled = true;
  enemy_unit->render_individuals_per_unit_override = 1;
  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;

  CommanderControlController controller;
  controller.set_view_yaw(0.0F);
  Render::GL::Camera camera;

  controller.primary_action_down();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));
  controller.primary_action_up();

  auto* action = commander->get_component<Engine::Core::RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  ASSERT_TRUE(action->action_running);

  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      static_cast<Game::Systems::CombatActions::CombatActionId>(
          action->combat_action_id));
  ASSERT_NE(definition, nullptr);

  const float start_z = transform->position.z;
  constexpr float k_dt = 0.016F;
  for (int frame = 0; frame < 40; ++frame) {

    (void)Game::Systems::CombatActions::advance_combat_action_events(
        *action, k_dt, *definition);
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  }
  const float travelled = transform->position.z - start_z;

  EXPECT_GT(travelled, 0.25F);

  EXPECT_LT(transform->position.z, 2.2F);
}

TEST_F(CommanderControlControllerTest, ABlowBringsHimToItsManAndLeavesHimThere) {
  // He used to be thrown back from the man he had just reached, and to spend what
  // was left of a cut sliding round him, with his feet still both times.
  for (float const distance : {2.4F, 1.0F, 0.6F}) {
    SCOPED_TRACE(distance);
    Engine::Core::World world;
    auto* commander = create_commander(world, 0.0F, 0.0F);
    auto* enemy = create_enemy(world, 0.0F, distance);
    ASSERT_NE(commander, nullptr);
    ASSERT_NE(enemy, nullptr);
    auto* data = commander->get_component<Engine::Core::CommanderComponent>();
    data->fpv_controlled = true;
    enemy->get_component<Engine::Core::UnitComponent>()
        ->render_individuals_per_unit_override = 1;
    auto* attack = commander->add_component<Engine::Core::AttackComponent>();
    attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
    auto const& stands =
        commander->get_component<Engine::Core::TransformComponent>()->position;

    CommanderControlController controller;
    controller.set_view_yaw(0.0F);
    Render::GL::Camera camera;
    constexpr float k_dt = 1.0F / 60.0F;
    controller.primary_action_down();
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
    controller.primary_action_up();
    auto* action =
        commander->get_component<Engine::Core::RpgCommanderActionComponent>();
    ASSERT_NE(action, nullptr);
    ASSERT_TRUE(action->action_running);
    ASSERT_EQ(action->active_target_id, enemy->get_id());
    auto const* blow = Game::Systems::CombatActions::running_blow(action);
    ASSERT_NE(blow, nullptr);

    float const reach =
        Game::Systems::DuelSpacing::standoff_between(*commander, *enemy).striking;
    float fastest_legs = 0.0F;
    while (action->action_running) {
      float const x = stands.x;
      float const z = stands.z;
      (void)Game::Systems::CombatActions::advance_combat_action_events(
          *action, k_dt, *blow);
      ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
      EXPECT_GE(stands.z, z - 1.0e-4F) << "he slid back from him";
      EXPECT_NEAR(stands.x, x, 1.0e-3F) << "he slid round him";
      EXPECT_NEAR(data->fpv_motion_vz, (stands.z - z) / k_dt, 0.05F)
          << "his legs must know how far he is carried";
      fastest_legs = std::max(fastest_legs, data->fpv_motion_vz);
    }
    float const to_go = std::max(0.0F, distance - reach);
    EXPECT_NEAR(stands.z, to_go, 0.02F);
    EXPECT_EQ(fastest_legs > 1.0F, to_go > 0.5F);
  }
}

TEST_F(CommanderControlControllerTest,
       AStrikeAtAFarLockDoesNotSlideTheCommanderAcrossTheField) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  auto* enemy = create_enemy(world, 0.0F, 9.0F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);

  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  auto* enemy_unit = enemy->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(commander_data, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(enemy_unit, nullptr);
  commander_data->fpv_controlled = true;
  enemy_unit->render_individuals_per_unit_override = 1;
  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;

  CommanderControlController controller;
  controller.set_view_yaw(0.0F);
  controller.cycle_lock_on_target(world, commander->get_id(), 1);
  ASSERT_EQ(controller.locked_target_id(), enemy->get_id());
  Render::GL::Camera camera;

  controller.primary_action_down();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));
  controller.primary_action_up();
  auto* action = commander->get_component<Engine::Core::RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  ASSERT_TRUE(action->action_running);
  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      static_cast<Game::Systems::CombatActions::CombatActionId>(
          action->combat_action_id));
  ASSERT_NE(definition, nullptr);

  const float start_z = transform->position.z;
  float fastest = 0.0F;
  constexpr float k_dt = 0.016F;
  for (int frame = 0; frame < 60; ++frame) {
    const float before = transform->position.z;
    (void)Game::Systems::CombatActions::advance_combat_action_events(
        *action, k_dt, *definition);
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
    fastest = std::max(fastest, (transform->position.z - before) / k_dt);
  }

  EXPECT_LT(transform->position.z - start_z, 2.5F)
      << "a swing at a lock nine metres away slid the commander most of the way to it";
  EXPECT_LT(fastest, 20.0F) << "the strike lunge moved the commander at " << fastest
                            << " m/s, which reads as a teleport";
}

} // namespace TestSupport::Commander
