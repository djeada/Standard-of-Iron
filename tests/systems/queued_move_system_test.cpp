#include <QJsonObject>

#include <gtest/gtest.h>
#include <memory>

#include "command/command.h"
#include "command/command_dispatcher.h"
#include "core/component_combat.h"
#include "core/component_core.h"
#include "core/entity.h"
#include "core/world.h"
#include "game/map/terrain_service.h"
#include "save/entity_codec.h"
#include "systems/building_collision_registry.h"
#include "systems/movement/command_service.h"
#include "systems/movement/order_service.h"
#include "systems/movement/queued_move_system.h"
#include "systems/navigation/nav_grid.h"

using namespace Engine::Core;
using namespace Game::Systems;

class QueuedMoveSystemTest : public ::testing::Test {
protected:
  void SetUp() override {
    BuildingCollisionRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    NavGrid::initialize(64, 64);
    world = std::make_unique<World>();
  }

  void TearDown() override {
    world.reset();
    Game::Map::TerrainService::instance().clear();
    BuildingCollisionRegistry::instance().clear();
  }

  auto troop() -> Entity* {
    auto* troop = world->create_entity();
    troop->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
    troop->add_component<UnitComponent>(100, 100, 2.0F, 12.0F)->owner_id = 1;
    troop->add_component<MovementComponent>();
    troop->add_component<MovementFactsComponent>();
    return troop;
  }

  void order(Entity* troop, const QVector3D& target, bool queue) {
    Game::Command::Move move{.units = {troop->get_id()},
                             .targets = {target},
                             .kind = MoveOrderKind::PlayerMove,
                             .queue = queue};
    Game::Command::dispatch(*world,
                            Game::Command::Command{.owner_id = 1, .payload = move});
  }

  void arrive(Entity* troop, float x, float z) {
    auto* transform = troop->get_component<TransformComponent>();
    transform->position.x = x;
    transform->position.z = z;
    OrderService::reset_movement(troop);
    if (auto* intent = troop->get_component<PlayerOrderIntentComponent>()) {
      intent->destination.reset();
    }
    troop->get_component<MovementFactsComponent>()->progress.state =
        MovementOrderState::Arrived;
  }

  std::unique_ptr<World> world;
  QueuedMoveSystem queued;
};

TEST_F(QueuedMoveSystemTest, ShiftOrdersAreWalkedOneAfterAnother) {
  auto* unit = troop();
  order(unit, QVector3D(10.0F, 0.0F, 0.0F), false);
  order(unit, QVector3D(10.0F, 0.0F, 10.0F), true);
  order(unit, QVector3D(0.0F, 0.0F, 10.0F), true);

  auto* movement = unit->get_component<MovementComponent>();
  ASSERT_TRUE(movement->get_has_target());
  EXPECT_NEAR(movement->get_goal_x(), 10.0F, 1.0F);
  EXPECT_NEAR(movement->get_goal_y(), 0.0F, 1.0F);
  ASSERT_NE(unit->get_component<QueuedMovesComponent>(), nullptr);
  EXPECT_EQ(unit->get_component<QueuedMovesComponent>()->legs.size(), 2U);

  queued.update(world.get(), 0.1F);
  EXPECT_EQ(unit->get_component<QueuedMovesComponent>()->legs.size(), 2U)
      << "a troop still walking keeps its queue";

  arrive(unit, 10.0F, 0.0F);
  queued.update(world.get(), 0.1F);
  ASSERT_TRUE(movement->get_has_target());
  EXPECT_NEAR(movement->get_goal_x(), 10.0F, 1.0F);
  EXPECT_NEAR(movement->get_goal_y(), 10.0F, 1.0F);
  EXPECT_EQ(unit->get_component<QueuedMovesComponent>()->legs.size(), 1U);

  arrive(unit, 10.0F, 10.0F);
  queued.update(world.get(), 0.1F);
  ASSERT_TRUE(movement->get_has_target());
  EXPECT_NEAR(movement->get_goal_x(), 0.0F, 1.0F);
  EXPECT_NEAR(movement->get_goal_y(), 10.0F, 1.0F);
  EXPECT_TRUE(unit->get_component<QueuedMovesComponent>()->legs.empty());
}

TEST_F(QueuedMoveSystemTest, AnIdleTroopSetsOffAtOnceOnAShiftOrder) {
  auto* unit = troop();
  order(unit, QVector3D(8.0F, 0.0F, 0.0F), true);
  auto* movement = unit->get_component<MovementComponent>();
  ASSERT_TRUE(movement->get_has_target());
  EXPECT_NEAR(movement->get_goal_x(), 8.0F, 1.0F);
  const auto* legs = unit->get_component<QueuedMovesComponent>();
  EXPECT_TRUE(legs == nullptr || legs->legs.empty());
}

TEST_F(QueuedMoveSystemTest, AnOrderWithoutShiftOrAStopDropsTheQueue) {
  auto* unit = troop();
  order(unit, QVector3D(10.0F, 0.0F, 0.0F), false);
  order(unit, QVector3D(10.0F, 0.0F, 10.0F), true);
  order(unit, QVector3D(-5.0F, 0.0F, 0.0F), false);
  EXPECT_TRUE(unit->get_component<QueuedMovesComponent>()->legs.empty());
  EXPECT_NEAR(unit->get_component<MovementComponent>()->get_goal_x(), -5.0F, 1.0F);

  order(unit, QVector3D(10.0F, 0.0F, 10.0F), true);
  ASSERT_EQ(unit->get_component<QueuedMovesComponent>()->legs.size(), 1U);
  Game::Command::dispatch(
      *world,
      Game::Command::Command{
          .owner_id = 1, .payload = Game::Command::Stop{.units = {unit->get_id()}}});
  EXPECT_TRUE(unit->get_component<QueuedMovesComponent>()->legs.empty());
}

TEST_F(QueuedMoveSystemTest, AFightPausesTheMarchUntilItIsOver) {
  auto* unit = troop();
  order(unit, QVector3D(10.0F, 0.0F, 0.0F), false);
  order(unit, QVector3D(10.0F, 0.0F, 10.0F), true);
  arrive(unit, 10.0F, 0.0F);
  unit->add_component<AttackTargetComponent>()->target_id = 999;

  queued.update(world.get(), 0.1F);
  EXPECT_FALSE(unit->get_component<MovementComponent>()->get_has_target());
  EXPECT_EQ(unit->get_component<QueuedMovesComponent>()->legs.size(), 1U);

  unit->get_component<AttackTargetComponent>()->target_id = 0;
  queued.update(world.get(), 0.1F);
  EXPECT_TRUE(unit->get_component<MovementComponent>()->get_has_target());
}

TEST_F(QueuedMoveSystemTest, QueuedLegsSurviveASave) {
  auto* unit = troop();
  QueuedMoveSystem::enqueue(*world, unit->get_id(), {.x = 3.0F, .y = 0.5F, .z = 4.0F});
  QueuedMoveSystem::enqueue(
      *world,
      unit->get_id(),
      {.x = 6.0F, .z = 7.0F, .attack_move = true, .shared = true});

  QJsonObject saved;
  EntityCodec::write_core(unit, saved, false);
  auto* copy = world->create_entity();
  EntityCodec::read_core(copy, saved);

  const auto* legs = copy->get_component<QueuedMovesComponent>();
  ASSERT_NE(legs, nullptr);
  ASSERT_EQ(legs->legs.size(), 2U);
  EXPECT_FLOAT_EQ(legs->legs[0].x, 3.0F);
  EXPECT_FLOAT_EQ(legs->legs[0].y, 0.5F);
  EXPECT_FLOAT_EQ(legs->legs[0].z, 4.0F);
  EXPECT_FALSE(legs->legs[0].attack_move);
  EXPECT_FALSE(legs->legs[0].shared);
  EXPECT_TRUE(legs->legs[1].attack_move);
  EXPECT_TRUE(legs->legs[1].shared);
}
