#include <algorithm>
#include <cmath>
#include <vector>

#include "game/audio/audio_cues.h"
#include "game/commander/commander_motor.h"
#include "game/commander/commander_runtime.h"
#include "game/map/map_definition.h"
#include "game/systems/movement/movement_pipeline.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/navigation/terrain_alignment_system.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "render/entity/registry.h"
#include "scene/camera.h"
#include "tests/core/commander_control_controller/fixture.h"
#include "tests/support/movement_test_access.h"

namespace TestSupport::Commander {

TEST_F(CommanderControlControllerTest,
       CommanderWalksUpToTheDrawnFacadeNotTheNavFootprint) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, -5.0F);
  ASSERT_NE(commander, nullptr);
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);

  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  registry.register_building(9001U, "home", 0.0F, 0.0F, 2, 0.0F);

  auto const nav = Game::Systems::BuildingCollisionRegistry::get_building_size("home");
  auto const body = Game::Systems::BuildingCollisionRegistry::get_building_body("home");
  ASSERT_LT(body.depth, nav.depth)
      << "this test only means something while the nav footprint is the larger one";

  CommanderControlController controller;
  Render::GL::Camera camera;
  constexpr float k_dt = 1.0F / 60.0F;
  for (int frame = 0; frame < 240; ++frame) {
    controller.input().forward = true;
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  }

  float const reached = std::abs(transform->position.z);
  float const facade = (body.depth * 0.5F) - body.offset_z;
  EXPECT_LT(reached, facade + 0.45F)
      << "the commander stopped " << reached << " m out; the drawn facade is at "
      << facade << " m";
  EXPECT_GT(reached, facade) << "the commander walked inside the drawn building";
}

TEST_F(CommanderControlControllerTest, JumpForwardStopsAtBlockedGroundCells) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  auto const blocked = Game::Systems::NavGrid::world_to_grid(0.0F, 1.0F);
  pathfinder->set_obstacle(blocked.x, blocked.y, true);

  CommanderControlController controller;
  controller.input().forward = true;
  controller.request_jump();

  Render::GL::Camera camera;
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.4F));

  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander_data, nullptr);
  EXPECT_TRUE(commander_data->jump_active);
  EXPECT_NEAR(transform->position.x, 0.0F, 1.0e-4F)
      << "a jump must not steer itself around the obstruction";
  EXPECT_GT(transform->position.z, 0.5F) << "the clear part of the jump was lost";
  EXPECT_LT(transform->position.z, 1.0F)
      << "an airborne commander passed into a blocked cell";
  EXPECT_TRUE(Game::Commander::CommanderMotor::is_walkable_at(
      *commander, transform->position.x, transform->position.z));
}

TEST_F(CommanderControlControllerTest, WalkingAsksForAFootstepOnEveryStride) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  auto& registry = Game::Audio::CueRegistry::instance();
  registry.clear();

  CommanderControlController controller;
  controller.input().forward = true;

  Render::GL::Camera camera;
  for (int frame = 0; frame < 90; ++frame) {
    controller.input().forward = true;
    static_cast<void>(
        controller.update(world, commander->get_id(), 1, camera, 1.0F / 30.0F));
  }

  const std::vector<std::string> asked = registry.silent_cues();
  EXPECT_NE(std::find(asked.begin(), asked.end(), Game::Audio::Cue::k_move_footstep),
            asked.end())
      << "three seconds of walking never asked for a footstep";

  registry.clear();
}

TEST_F(CommanderControlControllerTest, ScriptedDodgeUsesRequestedWorldDirection) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);
  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander_data, nullptr);
  auto* rpg = commander->add_component<Engine::Core::RpgHealthComponent>();
  ASSERT_NE(rpg, nullptr);
  rpg->active = true;

  CommanderControlController controller;
  controller.set_view_yaw(0.0F);
  controller.request_dodge(QVector3D(0.0F, 0.0F, -1.0F));

  Render::GL::Camera camera;
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.10F));

  EXPECT_NEAR(transform->position.x, 0.0F, 0.0001F);
  EXPECT_LT(transform->position.z, -0.50F);
  EXPECT_TRUE(controller.is_dodge_rolling());
  EXPECT_TRUE(commander_data->dodge_active);
  EXPECT_GT(commander_data->dodge_phase, 0.0F);
  EXPECT_LT(commander_data->dodge_phase, 1.0F);

  EXPECT_GT(rpg->dodge_grace_remaining, 0.0F);
  EXPECT_LT(rpg->dodge_dir_z, -0.5F);
}

TEST_F(CommanderControlControllerTest, TheFollowUpCanTurnAsSoonAsTheRollLands) {
  for (int const hz : {30, 60, 120}) {
    SCOPED_TRACE(hz);
    Engine::Core::World world;
    auto* fighter = create_commander(world, 0.0F, 0.0F);
    ASSERT_NE(fighter, nullptr);
    fighter->get_component<Engine::Core::CommanderComponent>()->fpv_controlled = true;
    fighter->add_component<Engine::Core::RpgHealthComponent>()->active = true;
    auto* attack = fighter->add_component<Engine::Core::AttackComponent>();
    attack->can_melee = true;
    attack->can_ranged = false;
    attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
    auto const* pose = fighter->get_component<Engine::Core::TransformComponent>();
    CommanderControlController controller;
    auto const tick = [&]() {
      return controller.update_simulation(world, fighter->get_id(), 1, 1.0F / hz);
    };
    controller.set_view_yaw(0.0F);
    controller.request_dodge({-1.0F, 0.0F, 0.0F});
    ASSERT_TRUE(tick());
    ASSERT_TRUE(controller.is_dodge_rolling());
    controller.set_view_yaw(35.0F);
    for (int i = 0; i < hz && controller.is_dodge_rolling(); ++i) {
      ASSERT_TRUE(tick());
    }
    ASSERT_FALSE(controller.is_dodge_rolling());
    controller.primary_action_down();
    ASSERT_TRUE(tick());
    controller.primary_action_up();
    auto const* action =
        fighter->get_component<Engine::Core::RpgCommanderActionComponent>();
    ASSERT_NE(action, nullptr);
    ASSERT_TRUE(action->action_running);
    for (int i = 0; i < hz / 15; ++i) {
      ASSERT_TRUE(tick());
    }
    EXPECT_NEAR(pose->rotation.y, controller.view_yaw(), 0.1F);
  }
}

TEST_F(CommanderControlControllerTest, JumpTowardAnObstacleLandsOnWalkableGround) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  for (float const z : {1.0F, 2.0F, 3.0F}) {
    auto const blocked = Game::Systems::NavGrid::world_to_grid(0.0F, z);
    pathfinder->set_obstacle(blocked.x, blocked.y, true);
  }

  CommanderControlController controller;
  controller.input().forward = true;
  controller.request_jump();

  Render::GL::Camera camera;
  for (int frame = 0; frame < 8; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.2F));
  }

  EXPECT_TRUE(Game::Commander::CommanderMotor::is_walkable_at(
      *commander, transform->position.x, transform->position.z))
      << "landed at " << transform->position.x << ", " << transform->position.z;

  float const settled_x = transform->position.x;
  float const settled_z = transform->position.z;
  controller.input().forward = false;
  controller.input().backward = true;
  for (int frame = 0; frame < 4; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.1F));
  }
  EXPECT_GT(
      std::hypot(transform->position.x - settled_x, transform->position.z - settled_z),
      0.05F)
      << "commander froze after landing";
}

TEST_F(CommanderControlControllerTest,
       AirborneCommanderSkipsMovementRollbackAndRecovery) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  auto* movement = commander->get_component<Engine::Core::MovementComponent>();
  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(commander_data, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  auto const blocked = Game::Systems::NavGrid::world_to_grid(transform->position.x,
                                                             transform->position.z);
  pathfinder->set_obstacle(blocked.x, blocked.y, true);

  MovementTestAccess::walk_to(*commander, 0.0F, 3.0F);
  MovementTestAccess::set_vx(*movement, 1.5F);
  MovementTestAccess::set_vz(*movement, 1.5F);
  commander_data->jump_active = true;

  Game::Systems::MovementPipeline movement_system;
  movement_system.update(&world, 0.25F);

  EXPECT_FLOAT_EQ(transform->position.x, 0.0F);
  EXPECT_FLOAT_EQ(transform->position.z, 0.0F);
  EXPECT_TRUE(movement->get_has_target());
  EXPECT_FLOAT_EQ(movement->get_vx(), 1.5F);
  EXPECT_FLOAT_EQ(movement->get_vz(), 1.5F);
}

TEST_F(CommanderControlControllerTest,
       FpvCommanderMovementAnimationSurvivesMovementSystemUpdate) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  auto* movement = commander->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(commander_data, nullptr);
  ASSERT_NE(movement, nullptr);
  commander_data->fpv_controlled = true;

  CommanderControlController controller;
  controller.input().forward = true;

  Render::GL::Camera camera;
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.2F));

  world.add_system(std::make_unique<Game::Systems::MovementPipeline>());
  world.update(0.2F);

  Render::GL::DrawContext ctx{};
  ctx.entity = commander;
  ctx.animation_time = 0.2F;

  auto anim = Render::GL::sample_anim_state(ctx);

  EXPECT_FALSE(movement->get_has_target());
  EXPECT_FLOAT_EQ(movement->get_vx(), 0.0F);
  EXPECT_FLOAT_EQ(movement->get_vz(), 0.0F);
  EXPECT_GT(std::abs(commander_data->fpv_motion_vx) +
                std::abs(commander_data->fpv_motion_vz),
            0.05F);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
}

TEST_F(CommanderControlControllerTest,
       FpvCommanderMovementAnimationSurvivesSustainedWalking) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander_data, nullptr);
  commander_data->fpv_controlled = true;

  CommanderControlController controller;
  controller.input().forward = true;

  Render::GL::Camera camera;
  world.add_system(std::make_unique<Game::Systems::MovementPipeline>());

  constexpr float k_step = 0.05F;
  float elapsed = 0.0F;
  for (int frame = 0; frame < 40; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_step));
    world.update(k_step);
    elapsed += k_step;

    Render::GL::DrawContext ctx{};
    ctx.entity = commander;
    ctx.animation_time = elapsed;
    auto anim = Render::GL::sample_anim_state(ctx);
    ASSERT_TRUE(Render::Creature::is_moving_animation(anim.movement_state))
        << "locomotion went stale after " << elapsed << "s of held input";
  }

  controller.input().forward = false;
  for (int frame = 0; frame < 20; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_step));
    world.update(k_step);
    elapsed += k_step;
  }

  Render::GL::DrawContext idle_ctx{};
  idle_ctx.entity = commander;
  idle_ctx.animation_time = elapsed;
  auto const idle_anim = Render::GL::sample_anim_state(idle_ctx);
  EXPECT_FALSE(Render::Creature::is_moving_animation(idle_anim.movement_state));
}

TEST_F(CommanderControlControllerTest,
       FpvCommanderAttackAnimationPrefersCombatActionIdOverLegacyStyle) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander_data, nullptr);
  commander_data->fpv_controlled = true;

  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;

  auto* combat_state = commander->add_component<Engine::Core::CombatStateComponent>();
  ASSERT_NE(combat_state, nullptr);
  combat_state->animation_state = Engine::Core::CombatAnimationState::Strike;
  combat_state->state_time = 0.1F;
  combat_state->state_duration = 0.4F;
  combat_state->attack_family = Engine::Core::CombatAttackFamily::Sword;

  auto* action = commander->add_component<Engine::Core::RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  action->phase = Engine::Core::RpgCommanderActionPhase::Strike;
  action->combat_action_id = static_cast<std::uint8_t>(
      Game::Systems::CombatActions::CombatActionId::RpgSwordThrust);

  Render::GL::DrawContext ctx{};
  ctx.entity = commander;
  ctx.animation_time = 0.25F;

  auto const anim = Render::GL::sample_anim_state(ctx);

  EXPECT_TRUE(anim.has_sword_attack_animation);
  EXPECT_EQ(anim.sword_attack_animation, Animation::SwordAttackAnimation::RpgThrust);
}

TEST_F(CommanderControlControllerTest, TheTurnKeysTurnTheWayTheyAreNamed) {
  constexpr float k_dt = 1.0F / 60.0F;

  auto turn_to_the_right = [](float yaw_before, float yaw_after) {
    float diff = yaw_before - yaw_after;
    while (diff > 180.0F) {
      diff -= 360.0F;
    }
    while (diff < -180.0F) {
      diff += 360.0F;
    }
    return diff;
  };
  for (int const key : {Qt::Key_E, Qt::Key_Q}) {
    Engine::Core::World world;
    auto* commander = create_commander(world, 0.0F, 0.0F);
    ASSERT_NE(commander, nullptr);
    CommanderControlController controller;
    controller.set_view_yaw(120.0F);
    controller.key_down(key);
    for (int tick = 0; tick < 30; ++tick) {
      ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, k_dt));
    }
    float const turned = turn_to_the_right(120.0F, controller.view_yaw());
    if (key == Qt::Key_E) {
      EXPECT_GT(turned, 30.0F) << "the turn-right key swung the view left";
    } else {
      EXPECT_LT(turned, -30.0F) << "the turn-left key swung the view right";
    }

    CommanderControlController mouse;
    mouse.set_view_yaw(120.0F);
    mouse.mouse_move(key == Qt::Key_E ? 40.0 : -40.0, 0.0);
    EXPECT_GT(turned * turn_to_the_right(120.0F, mouse.view_yaw()), 0.0F);
  }
}

} // namespace TestSupport::Commander
