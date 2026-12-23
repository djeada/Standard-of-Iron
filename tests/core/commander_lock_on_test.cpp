#include <cmath>
#include <gtest/gtest.h>

#include "app/commander/commander_control_controller.h"
#include "game/commander/commander_heading.h"
#include "game/core/component_commander.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/owner_registry.h"
#include "game/util/planar_math.h"

namespace {

class CommanderLockOnTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::NavGrid::initialize(64, 64);
  }

  void TearDown() override {
    Game::Map::TerrainService::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
  }

  static auto make_unit(Engine::Core::World& world,
                        float x,
                        float z,
                        int owner) -> Engine::Core::Entity* {
    auto* entity = world.create_entity();
    if (entity == nullptr) {
      return nullptr;
    }
    entity->add_component<Engine::Core::TransformComponent>(x, 0.0F, z);
    auto* unit = entity->add_component<Engine::Core::UnitComponent>();
    entity->add_component<Engine::Core::MovementComponent>();
    if (unit == nullptr) {
      return nullptr;
    }
    unit->health = 500;
    unit->max_health = 500;
    unit->owner_id = owner;
    unit->speed = 3.0F;
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    unit->render_individuals_per_unit_override = 1;
    return entity;
  }

  static auto make_commander(Engine::Core::World& world) -> Engine::Core::Entity* {
    auto* entity = make_unit(world, 0.0F, 0.0F, 1);
    if (entity == nullptr) {
      return nullptr;
    }
    auto* commander = entity->add_component<Engine::Core::CommanderComponent>();
    if (commander == nullptr) {
      return nullptr;
    }
    commander->fpv_controlled = true;
    return entity;
  }

  static void make_enemies_hostile(Engine::Core::World& world) {
    auto& owners = Game::Session::session_for(world).owners();
    owners.set_owner_team(1, 1);
    owners.set_owner_team(2, 2);
  }
};

TEST_F(CommanderLockOnTest, ALockDropsWhenTheTargetDies) {
  constexpr float k_dt = 1.0F / 60.0F;
  Engine::Core::World world;
  auto* commander = make_commander(world);
  auto* enemy = make_unit(world, 0.0F, 4.0F, 2);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);
  make_enemies_hostile(world);

  CommanderControlController controller;
  controller.set_view_yaw(0.0F);
  controller.cycle_lock_on_target(world, commander->get_id(), 1);
  ASSERT_EQ(controller.locked_target_id(), enemy->get_id());

  auto* enemy_unit = enemy->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(enemy_unit, nullptr);
  enemy_unit->health = 0;

  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, k_dt));
  EXPECT_EQ(controller.locked_target_id(), 0U);
}

TEST_F(CommanderLockOnTest, CyclingWalksTargetsAcrossTheScreen) {
  Engine::Core::World world;
  auto* commander = make_commander(world);
  auto* left = make_unit(world, -3.0F, 5.0F, 2);
  auto* centre = make_unit(world, 0.0F, 5.0F, 2);
  auto* right = make_unit(world, 3.0F, 5.0F, 2);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(left, nullptr);
  ASSERT_NE(centre, nullptr);
  ASSERT_NE(right, nullptr);
  make_enemies_hostile(world);

  CommanderControlController controller;
  controller.set_view_yaw(0.0F);

  controller.cycle_lock_on_target(world, commander->get_id(), 1);
  EXPECT_EQ(controller.locked_target_id(), centre->get_id())
      << "the first lock takes the target nearest the view centre";

  controller.cycle_lock_on_target(world, commander->get_id(), 1);
  EXPECT_EQ(controller.locked_target_id(), right->get_id())
      << "cycling steps to the next target to the right";

  controller.cycle_lock_on_target(world, commander->get_id(), 1);
  EXPECT_EQ(controller.locked_target_id(), left->get_id())
      << "cycling past the rightmost target wraps to the leftmost";
}

TEST_F(CommanderLockOnTest, TheLockKeyReleasesTheTargetItTook) {
  Engine::Core::World world;
  auto* commander = make_commander(world);
  auto* enemy = make_unit(world, 0.0F, 4.0F, 2);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);
  make_enemies_hostile(world);

  CommanderControlController controller;
  controller.set_view_yaw(0.0F);

  controller.toggle_lock_on_target(world, commander->get_id(), 1);
  ASSERT_EQ(controller.locked_target_id(), enemy->get_id());

  controller.toggle_lock_on_target(world, commander->get_id(), 1);
  EXPECT_EQ(controller.locked_target_id(), 0U)
      << "with one enemy in reach, cycling re-locked him for ever; the second "
         "press has to let him go";
  auto const* targets =
      commander->get_component<Engine::Core::RpgCommanderTargetComponent>();
  ASSERT_NE(targets, nullptr);
  EXPECT_EQ(targets->explicit_lock_target_id, 0U)
      << "the simulation must stop steering strikes at a released target";

  controller.toggle_lock_on_target(world, commander->get_id(), 1);
  EXPECT_EQ(controller.locked_target_id(), enemy->get_id());
}

TEST_F(CommanderLockOnTest, LockingWithNobodyInViewIsRefusedOutLoud) {
  Engine::Core::World world;
  auto* commander = make_commander(world);
  auto* behind = make_unit(world, 0.0F, -6.0F, 2);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(behind, nullptr);
  make_enemies_hostile(world);

  CommanderControlController controller;
  controller.set_view_yaw(0.0F);
  auto const refusals_before = controller.last_refusal().sequence;

  controller.toggle_lock_on_target(world, commander->get_id(), 1);
  EXPECT_EQ(controller.locked_target_id(), 0U);
  EXPECT_NE(controller.last_refusal().sequence, refusals_before)
      << "a press that locks nothing must reach the HUD as a refusal";
}

TEST_F(CommanderLockOnTest, SwitchingStepsToTheNeighbourOnThatSide) {
  Engine::Core::World world;
  auto* commander = make_commander(world);
  auto* left = make_unit(world, 3.0F, 5.0F, 2);
  auto* centre = make_unit(world, 0.0F, 5.0F, 2);
  auto* right = make_unit(world, -3.0F, 5.0F, 2);
  auto* far_right = make_unit(world, -6.0F, 5.0F, 2);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(left, nullptr);
  ASSERT_NE(centre, nullptr);
  ASSERT_NE(right, nullptr);
  ASSERT_NE(far_right, nullptr);
  make_enemies_hostile(world);

  CommanderControlController controller;
  controller.set_view_yaw(0.0F);
  controller.toggle_lock_on_target(world, commander->get_id(), 1);
  ASSERT_EQ(controller.locked_target_id(), centre->get_id());

  controller.switch_lock_on_target(world, commander->get_id(), 1, 1);
  EXPECT_EQ(controller.locked_target_id(), right->get_id())
      << "one step right is the neighbour, not the far end of the line";

  controller.switch_lock_on_target(world, commander->get_id(), 1, -1);
  EXPECT_EQ(controller.locked_target_id(), centre->get_id());

  controller.switch_lock_on_target(world, commander->get_id(), 1, -1);
  EXPECT_EQ(controller.locked_target_id(), left->get_id());

  auto const refusals_before = controller.last_refusal().sequence;
  controller.switch_lock_on_target(world, commander->get_id(), 1, -1);
  EXPECT_EQ(controller.locked_target_id(), left->get_id())
      << "with nobody further left the lock stays where it is";
  EXPECT_NE(controller.last_refusal().sequence, refusals_before);
}

TEST_F(CommanderLockOnTest, SwitchingTakesTheFrontRankBeforeTheManBehind) {
  Engine::Core::World world;
  auto* commander = make_commander(world);
  auto* locked = make_unit(world, 0.0F, 5.0F, 2);

  auto* behind = make_unit(world, -0.25F, 7.0F, 2);
  auto* neighbour = make_unit(world, -1.2F, 5.0F, 2);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(locked, nullptr);
  ASSERT_NE(behind, nullptr);
  ASSERT_NE(neighbour, nullptr);
  make_enemies_hostile(world);

  CommanderControlController controller;
  controller.set_view_yaw(0.0F);
  controller.toggle_lock_on_target(world, commander->get_id(), 1);
  ASSERT_EQ(controller.locked_target_id(), locked->get_id());

  controller.switch_lock_on_target(world, commander->get_id(), 1, 1);
  EXPECT_EQ(controller.locked_target_id(), neighbour->get_id())
      << "bearing alone would pick the man two metres behind the locked one";
}

TEST_F(CommanderLockOnTest, SwitchingWithoutALockDoesNothing) {
  Engine::Core::World world;
  auto* commander = make_commander(world);
  auto* enemy = make_unit(world, 2.0F, 5.0F, 2);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);
  make_enemies_hostile(world);

  CommanderControlController controller;
  controller.set_view_yaw(0.0F);
  controller.switch_lock_on_target(world, commander->get_id(), 1, 1);
  EXPECT_EQ(controller.locked_target_id(), 0U)
      << "the switch keys never take a lock by themselves";
}

TEST_F(CommanderLockOnTest, AnOverlappingTargetDoesNotSpinTheView) {
  constexpr float k_dt = 1.0F / 60.0F;
  Engine::Core::World world;
  auto* commander = make_commander(world);
  auto* enemy = make_unit(world, 0.0F, 4.0F, 2);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);
  make_enemies_hostile(world);

  CommanderControlController controller;
  controller.set_view_yaw(0.0F);
  controller.cycle_lock_on_target(world, commander->get_id(), 1);
  ASSERT_EQ(controller.locked_target_id(), enemy->get_id());

  auto* enemy_transform = enemy->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(enemy_transform, nullptr);
  enemy_transform->position.z = -0.2F;
  enemy_transform->position.x = 0.05F;

  auto const* commander_transform =
      commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(commander_transform, nullptr);

  float const before = controller.view_yaw();
  for (int tick = 0; tick < 30; ++tick) {

    enemy_transform->position.x = commander_transform->position.x + 0.05F;
    enemy_transform->position.z = commander_transform->position.z - 0.20F;
    ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, k_dt));
  }
  float const after = controller.view_yaw();

  EXPECT_NEAR(after, before, 1.0F)
      << "a target inside the commander's own footprint must not swing the view";
  EXPECT_EQ(controller.locked_target_id(), enemy->get_id())
      << "the lock itself survives the overlap";
}

TEST_F(CommanderLockOnTest, TrackingKeepsUpAtSwordReachWithoutSteeringTheShield) {
  for (int const hz : {30, 60, 120}) {
    for (float const degrees_per_second : {-185.0F, 185.0F}) {
      SCOPED_TRACE(hz);
      SCOPED_TRACE(degrees_per_second);
      Engine::Core::World world;
      auto* commander = make_commander(world);
      auto* enemy = make_unit(world, 0.0F, 1.0F, 2);
      make_enemies_hostile(world);
      auto const* body = commander->get_component<Engine::Core::TransformComponent>();
      auto* target = enemy->get_component<Engine::Core::TransformComponent>();
      CommanderControlController controller;
      controller.toggle_lock_on_target(world, commander->get_id(), 1);
      controller.secondary_action_down();
      float const dt = 1.0F / static_cast<float>(hz);
      for (int step = 0; step < 2 * hz; ++step) {
        float const bearing = static_cast<float>(step) * dt * degrees_per_second;
        float const angle = bearing * Game::Commander::k_degrees_to_radians;
        target->position.x = body->position.x + std::sin(angle);
        target->position.z = body->position.z + std::cos(angle);
        float const before = controller.view_yaw();
        ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, dt));
        ASSERT_EQ(controller.locked_target_id(), enemy->get_id());
        float const after = controller.view_yaw();
        ASSERT_LT(std::abs(Game::Systems::signed_yaw_delta(after, bearing)), 2.0F);
        ASSERT_LE(std::abs(Game::Systems::signed_yaw_delta(before, after)),
                  240.0F * dt + 0.001F);
      }
      auto const* guard =
          commander->get_component<Engine::Core::CommanderGuardComponent>();
      ASSERT_NE(guard, nullptr);
      EXPECT_NEAR(guard->guard_dir_x, 0.0F, 0.001F);
    }
  }
}

TEST_F(CommanderLockOnTest, BacksteppingKeepsTheDuelAndTurningFriendlyEndsIt) {
  Engine::Core::World world;
  auto* commander = make_commander(world);
  auto* enemy = make_unit(world, 0.0F, 1.5F, 2);
  make_enemies_hostile(world);
  CommanderControlController controller;
  controller.toggle_lock_on_target(world, commander->get_id(), 1);
  controller.input().backward = true;
  controller.request_dodge();
  for (int step = 0; step < 34; ++step) {
    ASSERT_TRUE(
        controller.update_simulation(world, commander->get_id(), 1, 1.0F / 60.0F));
    ASSERT_EQ(controller.locked_target_id(), enemy->get_id());
  }
  EXPECT_LT(commander->get_component<Engine::Core::TransformComponent>()->position.z,
            -2.0F);
  enemy->get_component<Engine::Core::UnitComponent>()->owner_id = 1;
  ASSERT_TRUE(
      controller.update_simulation(world, commander->get_id(), 1, 1.0F / 60.0F));
  EXPECT_EQ(controller.locked_target_id(), 0U);
  auto const* targets =
      commander->get_component<Engine::Core::RpgCommanderTargetComponent>();
  ASSERT_NE(targets, nullptr);
  EXPECT_EQ(targets->explicit_lock_target_id, 0U);
  EXPECT_EQ(targets->aim_candidate_id, 0U);
}

TEST_F(CommanderLockOnTest, ManualLookOverridesTheLockSpringWithoutDroppingIt) {
  constexpr float k_dt = 1.0F / 60.0F;
  Engine::Core::World world;
  auto* commander = make_commander(world);
  auto* enemy = make_unit(world, 4.0F, 4.0F, 2);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);
  make_enemies_hostile(world);

  CommanderControlController controller;
  controller.set_view_yaw(45.0F);
  controller.cycle_lock_on_target(world, commander->get_id(), 1);
  ASSERT_EQ(controller.locked_target_id(), enemy->get_id());

  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, k_dt));

  controller.mouse_move(120.0, 0.0);
  float const after_look = controller.view_yaw();
  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, k_dt));

  EXPECT_NEAR(controller.view_yaw(), after_look, 0.5F)
      << "the lock spring must yield to manual look for its override window";
  EXPECT_EQ(controller.locked_target_id(), enemy->get_id())
      << "manual look steers, it does not unlock";
}

TEST_F(CommanderLockOnTest, LookingRightAwayFromTheTargetLetsItGo) {
  constexpr float k_dt = 1.0F / 60.0F;
  Engine::Core::World world;
  auto* commander = make_commander(world);
  auto* enemy = make_unit(world, 4.0F, 4.0F, 2);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);
  make_enemies_hostile(world);

  CommanderControlController controller;
  controller.set_view_yaw(45.0F);
  controller.cycle_lock_on_target(world, commander->get_id(), 1);
  ASSERT_EQ(controller.locked_target_id(), enemy->get_id());
  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, k_dt));

  controller.mouse_move(600.0, 0.0);
  float const looked_away = controller.view_yaw();
  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, k_dt));
  EXPECT_EQ(controller.locked_target_id(), 0U)
      << "a view turned more than 75 degrees off the target has let go of it";

  for (int tick = 0; tick < 90; ++tick) {
    ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, k_dt));
  }
  EXPECT_NEAR(controller.view_yaw(), looked_away, 0.01F)
      << "nothing may turn the view back once the player has looked away";
}

TEST_F(CommanderLockOnTest, TheViewStaysFreeWhileTheCommanderWalksToARally) {
  constexpr float k_dt = 1.0F / 60.0F;
  Engine::Core::World world;
  auto* commander = make_commander(world);
  ASSERT_NE(commander, nullptr);
  auto* data = commander->get_component<Engine::Core::CommanderComponent>();
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(data, nullptr);
  ASSERT_NE(transform, nullptr);
  data->fpv_controlled = false;
  data->begin_flag_rally(12.0F, 12.0F, false);
  transform->rotation.y = 10.0F;

  CommanderControlController controller;
  controller.set_view_yaw(10.0F);
  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, k_dt));

  for (int tick = 0; tick < 30; ++tick) {
    controller.mouse_move(-20.0, 0.0);
    ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, k_dt));
  }
  float const looked = controller.view_yaw();
  EXPECT_GT(Game::Systems::signed_yaw_delta(10.0F, looked), 90.0F)
      << "the mouse still turns the view during a rally";

  for (int tick = 0; tick < 30; ++tick) {
    ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, k_dt));
  }
  EXPECT_NEAR(controller.view_yaw(), looked, 0.01F)
      << "the view holds where the player left it for a moment";

  for (int tick = 0; tick < 240; ++tick) {
    ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, k_dt));
  }
  EXPECT_LT(std::abs(Game::Systems::signed_yaw_delta(10.0F, controller.view_yaw())),
            5.0F)
      << "left alone, the view eases round behind the walking commander";
}

} // namespace
