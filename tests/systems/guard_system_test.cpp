#include <gtest/gtest.h>

#include "core/component_gameplay.h"
#include "core/entity.h"
#include "core/world.h"
#include "game/map/terrain_service.h"
#include "systems/building_collision_registry.h"
#include "systems/guard_system.h"
#include "systems/navigation/nav_grid.h"

using namespace Engine::Core;
using namespace Game::Systems;

class GuardSystemTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::NavGrid::initialize(64, 64);
    world = std::make_unique<World>();
  }

  void TearDown() override {
    world.reset();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
  }

  std::unique_ptr<World> world;
  GuardSystem guard_system;
};

TEST_F(GuardSystemTest, GuardFollowsMovingEntity) {

  auto* guard = world->create_entity();
  guard->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* guard_unit = guard->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  guard_unit->owner_id = 1;
  auto* guard_movement = guard->add_component<MovementComponent>();
  auto* guard_mode = guard->add_component<GuardModeComponent>();

  auto* guarded = world->create_entity();
  auto* guarded_transform =
      guarded->add_component<TransformComponent>(5.0F, 0.0F, 5.0F);
  auto* guarded_unit = guarded->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  guarded_unit->owner_id = 1;

  guard_mode->active = true;
  guard_mode->guarded_entity_id = guarded->get_id();
  guard_mode->has_guard_target = true;
  guard_mode->guard_position_x = 5.0F;
  guard_mode->guard_position_z = 5.0F;

  guard_system.update(world.get(), 0.1F);

  EXPECT_TRUE(guard_movement->get_has_target());
  EXPECT_FLOAT_EQ(guard_movement->get_goal_x(), 5.0F);
  EXPECT_FLOAT_EQ(guard_movement->get_goal_y(), 5.0F);

  guarded_transform->position.x = 15.0F;
  guarded_transform->position.z = 15.0F;

  guard_system.update(world.get(), 0.1F);

  EXPECT_FLOAT_EQ(guard_mode->guard_position_x, 15.0F);
  EXPECT_FLOAT_EQ(guard_mode->guard_position_z, 15.0F);

  EXPECT_TRUE(guard_movement->get_has_target());
  EXPECT_FLOAT_EQ(guard_movement->get_goal_x(), 15.0F);
  EXPECT_FLOAT_EQ(guard_movement->get_goal_y(), 15.0F);
  EXPECT_TRUE(guard_mode->returning_to_guard_position);
}

TEST_F(GuardSystemTest, GuardDoesNotFollowSmallMovements) {

  auto* guard = world->create_entity();
  guard->add_component<TransformComponent>(5.0F, 0.0F, 5.0F);
  auto* guard_unit = guard->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  guard_unit->owner_id = 1;
  auto* guard_movement = guard->add_component<MovementComponent>();
  auto* guard_mode = guard->add_component<GuardModeComponent>();

  auto* guarded = world->create_entity();
  guarded->add_component<TransformComponent>(5.5F, 0.0F, 5.5F);
  auto* guarded_unit = guarded->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  guarded_unit->owner_id = 1;

  guard_mode->active = true;
  guard_mode->guarded_entity_id = guarded->get_id();
  guard_mode->has_guard_target = true;
  guard_mode->guard_position_x = 5.5F;
  guard_mode->guard_position_z = 5.5F;

  guard_system.update(world.get(), 0.1F);

  EXPECT_FALSE(guard_movement->get_has_target());
}

TEST_F(GuardSystemTest, WagonEscortKeepsItsSideAndDoesNotReplanForSmallChanges) {
  auto* wagon = world->create_entity();
  auto* wagon_transform = wagon->add_component<TransformComponent>(20.0F, 0.0F, 20.0F);
  auto* wagon_unit = wagon->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  wagon_unit->spawn_type = Game::Units::SpawnType::SupplyWagon;

  auto* guard = world->create_entity();
  auto* guard_transform = guard->add_component<TransformComponent>(15.0F, 0.0F, 16.0F);
  guard->add_component<UnitComponent>(100, 100, 3.5F, 12.0F);
  auto* movement = guard->add_component<MovementComponent>();
  auto* mode = guard->add_component<GuardModeComponent>();
  mode->active = true;
  mode->guarded_entity_id = wagon->get_id();
  mode->has_guard_target = true;
  mode->guard_position_x = 20.0F;
  mode->guard_position_z = 20.0F;

  guard_system.update(world.get(), 0.1F);
  ASSERT_TRUE(movement->get_has_target());
  ASSERT_LT(mode->guard_position_x, wagon_transform->position.x);
  auto const order = movement->get_order_sequence();

  guard_transform->position.x = 20.1F;
  wagon_transform->position.z += 0.8F;
  guard_system.update(world.get(), 0.1F);
  EXPECT_LT(mode->guard_position_x, wagon_transform->position.x);
  EXPECT_EQ(movement->get_order_sequence(), order);

  movement->set_manual_velocity(0.3F, 1.2F);
  wagon_transform->position.z += 1.5F;
  guard_system.update(world.get(), 0.1F);
  EXPECT_GT(movement->get_order_sequence(), order);
  EXPECT_NEAR(movement->get_vz(), 1.2F, 0.01F);
}

TEST_F(GuardSystemTest, GuardDoesNotFollowWhileAttacking) {

  auto* guard = world->create_entity();
  guard->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* guard_unit = guard->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  guard_unit->owner_id = 1;
  auto* guard_movement = guard->add_component<MovementComponent>();
  auto* guard_mode = guard->add_component<GuardModeComponent>();

  auto* guarded = world->create_entity();
  guarded->add_component<TransformComponent>(20.0F, 0.0F, 20.0F);
  auto* guarded_unit = guarded->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  guarded_unit->owner_id = 1;

  guard_mode->active = true;
  guard_mode->guarded_entity_id = guarded->get_id();
  guard_mode->has_guard_target = true;
  guard_mode->guard_position_x = 5.0F;
  guard_mode->guard_position_z = 5.0F;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(2.0F, 0.0F, 2.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 10.0F);
  enemy_unit->owner_id = 2;

  auto* attack_target = guard->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();

  guard_system.update(world.get(), 0.1F);

  EXPECT_FALSE(guard_movement->get_has_target());

  EXPECT_FLOAT_EQ(guard_mode->guard_position_x, 5.0F);
  EXPECT_FLOAT_EQ(guard_mode->guard_position_z, 5.0F);
}

TEST_F(GuardSystemTest, GuardReturnsToPositionWhenGuardingLocation) {

  auto* guard = world->create_entity();
  guard->add_component<TransformComponent>(5.0F, 0.0F, 5.0F);
  auto* guard_unit = guard->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  guard_unit->owner_id = 1;
  auto* guard_movement = guard->add_component<MovementComponent>();
  auto* guard_mode = guard->add_component<GuardModeComponent>();

  guard_mode->active = true;
  guard_mode->guarded_entity_id = 0;
  guard_mode->has_guard_target = true;
  guard_mode->guard_position_x = 10.0F;
  guard_mode->guard_position_z = 10.0F;
  guard_mode->returning_to_guard_position = false;

  guard_system.update(world.get(), 0.1F);

  EXPECT_TRUE(guard_movement->get_has_target());
  EXPECT_FLOAT_EQ(guard_movement->get_goal_x(), 10.0F);
  EXPECT_FLOAT_EQ(guard_movement->get_goal_y(), 10.0F);
  EXPECT_TRUE(guard_mode->returning_to_guard_position);
}

TEST_F(GuardSystemTest, GuardDoesNotMoveWhenAlreadyAtPosition) {

  auto* guard = world->create_entity();
  guard->add_component<TransformComponent>(10.0F, 0.0F, 10.0F);
  auto* guard_unit = guard->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  guard_unit->owner_id = 1;
  auto* guard_movement = guard->add_component<MovementComponent>();
  auto* guard_mode = guard->add_component<GuardModeComponent>();

  guard_mode->active = true;
  guard_mode->guarded_entity_id = 0;
  guard_mode->has_guard_target = true;
  guard_mode->guard_position_x = 10.0F;
  guard_mode->guard_position_z = 10.0F;
  guard_mode->returning_to_guard_position = false;

  guard_system.update(world.get(), 0.1F);

  EXPECT_FALSE(guard_movement->get_has_target());
  EXPECT_FALSE(guard_mode->returning_to_guard_position);
}

TEST_F(GuardSystemTest, EscortKeepsPaceBesideAMovingWagonWithoutRestarting) {
  // A wagon rolling at convoy pace: the escort beside it should be sent a short
  // way ahead at the wagon's pace and then left alone, instead of being sent to
  // the post, stopping there and being sent again every few ticks.
  auto* wagon = world->create_entity();
  auto* wagon_transform = wagon->add_component<TransformComponent>(20.0F, 0.0F, 10.0F);
  auto* wagon_unit = wagon->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  wagon_unit->spawn_type = Game::Units::SpawnType::SupplyWagon;

  auto* guard = world->create_entity();
  auto* guard_transform = guard->add_component<TransformComponent>(15.4F, 0.0F, 10.0F);
  guard->add_component<UnitComponent>(100, 100, 2.0F, 12.0F);
  auto* movement = guard->add_component<MovementComponent>();
  auto* mode = guard->add_component<GuardModeComponent>();
  mode->active = true;
  mode->guarded_entity_id = wagon->get_id();
  mode->has_guard_target = true;
  mode->guard_position_x = 20.0F;
  mode->guard_position_z = 10.0F;

  constexpr float k_dt = 1.0F / 60.0F;
  constexpr float k_wagon_speed = 1.2F;
  int orders = 0;
  std::uint64_t last_order = movement->get_order_sequence();
  for (int tick = 0; tick < 6 * 60; ++tick) {
    wagon_transform->position.z += k_wagon_speed * k_dt;
    guard_system.update(world.get(), k_dt);
    if (movement->get_order_sequence() != last_order) {
      last_order = movement->get_order_sequence();
      ++orders;
    }
    // Stand in for the motor: the escort keeps level with its post.
    guard_transform->position.x = mode->guard_position_x;
    guard_transform->position.z = mode->guard_position_z;
  }

  ASSERT_TRUE(movement->get_has_target());
  EXPECT_TRUE(mode->returning_to_guard_position);
  EXPECT_GT(movement->get_goal_y(), mode->guard_position_z + 1.0F)
      << "the escort aims ahead of its post, not at it";
  EXPECT_GT(movement->get_declared_group_pace(), 0.0F);
  EXPECT_LT(movement->get_declared_group_pace(), 2.0F)
      << "beside the wagon the escort walks at about its pace";
  // The old follow re-ordered every 0.4 s (15 orders here); a lead point that is
  // refreshed once it falls behind costs about one order a second.
  EXPECT_LE(orders, 8) << "a steady wagon should not keep re-ordering its escort";
}

TEST_F(GuardSystemTest, EscortStandsWhenTheWagonHalts) {
  auto* wagon = world->create_entity();
  auto* wagon_transform = wagon->add_component<TransformComponent>(20.0F, 0.0F, 10.0F);
  auto* wagon_unit = wagon->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  wagon_unit->spawn_type = Game::Units::SpawnType::SupplyWagon;

  auto* guard = world->create_entity();
  auto* guard_transform = guard->add_component<TransformComponent>(15.4F, 0.0F, 10.0F);
  guard->add_component<UnitComponent>(100, 100, 2.0F, 12.0F);
  auto* movement = guard->add_component<MovementComponent>();
  auto* mode = guard->add_component<GuardModeComponent>();
  mode->active = true;
  mode->guarded_entity_id = wagon->get_id();
  mode->has_guard_target = true;
  mode->guard_position_x = 20.0F;
  mode->guard_position_z = 10.0F;

  constexpr float k_dt = 1.0F / 60.0F;
  for (int tick = 0; tick < 3 * 60; ++tick) {
    wagon_transform->position.z += 1.2F * k_dt;
    guard_system.update(world.get(), k_dt);
    guard_transform->position.x = mode->guard_position_x;
    guard_transform->position.z = mode->guard_position_z;
  }
  ASSERT_TRUE(movement->get_has_target());

  for (int tick = 0; tick < 2 * 60; ++tick) {
    guard_system.update(world.get(), k_dt);
  }
  EXPECT_FALSE(movement->get_has_target())
      << "beside a halted wagon the escort stops instead of walking on past it";
}

namespace {

auto add_troop(World& world,
               Game::Units::SpawnType type,
               int owner_id,
               float x,
               float z) -> Entity* {
  auto* entity = world.create_entity();
  entity->add_component<TransformComponent>(x, 0.0F, z);
  auto* unit = entity->add_component<UnitComponent>(100, 100, 2.0F, 12.0F);
  unit->owner_id = owner_id;
  unit->spawn_type = type;
  entity->add_component<MovementComponent>();
  return entity;
}

void follow(Entity& follower, const Entity& leader) {
  auto const* where = leader.get_component<TransformComponent>();
  auto* guard = follower.add_component<GuardModeComponent>();
  guard->active = true;
  guard->has_guard_target = true;
  guard->guarded_entity_id = leader.get_id();
  guard->guard_position_x = where->position.x;
  guard->guard_position_z = where->position.z;
}

} // namespace

TEST_F(GuardSystemTest, APeacefulFollowerStopsShortOfTheFighting) {
  for (auto const type : {Game::Units::SpawnType::Healer,
                          Game::Units::SpawnType::Builder,
                          Game::Units::SpawnType::Civilian}) {
    world = std::make_unique<World>();
    auto* leader =
        add_troop(*world, Game::Units::SpawnType::Swordsman, 1, 20.0F, 20.0F);
    add_troop(*world, Game::Units::SpawnType::SkeletonSwordsman, 2, 22.0F, 20.0F);
    auto* follower = add_troop(*world, type, 1, 4.0F, 20.0F);
    follow(*follower, *leader);

    guard_system.update(world.get(), 0.1F);

    auto const* movement = follower->get_component<MovementComponent>();
    ASSERT_TRUE(movement->get_has_target());
    EXPECT_LE(movement->get_goal_x(), 22.0F - 3.5F)
        << "sent into the enemy beside its leader";
  }
}

TEST_F(GuardSystemTest, ASoldierStillFollowsItsLeaderIntoTheFighting) {
  auto* leader = add_troop(*world, Game::Units::SpawnType::Swordsman, 1, 20.0F, 20.0F);
  add_troop(*world, Game::Units::SpawnType::SkeletonSwordsman, 2, 22.0F, 20.0F);
  auto* follower = add_troop(*world, Game::Units::SpawnType::Spearman, 1, 4.0F, 20.0F);
  follow(*follower, *leader);

  guard_system.update(world.get(), 0.1F);

  auto const* movement = follower->get_component<MovementComponent>();
  ASSERT_TRUE(movement->get_has_target());
  EXPECT_GT(movement->get_goal_x(), 16.0F);
}
