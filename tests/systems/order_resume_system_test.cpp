#include <gtest/gtest.h>
#include <memory>

#include "core/component_combat.h"
#include "core/component_core.h"
#include "core/component_gameplay.h"
#include "core/entity.h"
#include "core/world.h"
#include "game/map/terrain_service.h"
#include "systems/building_collision_registry.h"
#include "systems/movement/command_service.h"
#include "systems/movement/order_service.h"
#include "systems/movement/route_follow_system_progress.h"
#include "systems/navigation/nav_grid.h"
#include "systems/order_resume_system.h"

using namespace Engine::Core;
using namespace Game::Systems;

class OrderResumeSystemTest : public ::testing::Test {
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

  auto troop_of(int owner) -> Entity* {
    auto* troop = world->create_entity();
    troop->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
    troop->add_component<UnitComponent>(100, 100, 2.0F, 12.0F)->owner_id = owner;
    troop->add_component<MovementComponent>();
    troop->add_component<MovementFactsComponent>();
    return troop;
  }

  void send_east(Entity* troop, MoveOrderKind kind) {
    CommandService::move_unit(
        *world, troop->get_id(), {20.0F, 0.0F, 0.0F}, {.kind = kind});
  }

  auto troop_sent_east(MoveOrderKind kind = MoveOrderKind::PlayerMove) -> Entity* {
    auto* troop = troop_of(1);
    send_east(troop, kind);
    return troop;
  }

  // As the route follower does at the last waypoint.
  static void end_walk(Entity* troop) {
    MovementRoute route;
    RouteProgress::settle_arrival(*troop,
                                  *troop->get_component<MovementComponent>(),
                                  *troop->get_component<MovementFactsComponent>(),
                                  route,
                                  false);
  }

  std::unique_ptr<World> world;
  OrderResumeSystem resume;
};

TEST_F(OrderResumeSystemTest, AWalkCutShortByAFightCarriesOnAfterwards) {
  auto* troop = troop_sent_east();
  auto* movement = troop->get_component<MovementComponent>();
  ASSERT_TRUE(movement->get_has_target());
  auto* intent = troop->get_component<PlayerOrderIntentComponent>();
  ASSERT_NE(intent, nullptr);
  EXPECT_TRUE(intent->destination.has_value());

  // A blow it had to answer: the walk is cancelled and the order intent handed
  // to the fight, as engage_threat_target does.
  troop->get_component<TransformComponent>()->position.x = 6.0F;
  OrderService::reset_movement(troop);
  intent->kind = PlayerOrderIntentKind::None;
  troop->get_component<MovementFactsComponent>()->progress.state =
      MovementOrderState::Cancelled;

  resume.update(world.get(), 0.1F);
  ASSERT_TRUE(movement->get_has_target()) << "the troop picks its walk up again";
  EXPECT_NEAR(movement->get_goal_x(), 20.0F, 1.0F);
  EXPECT_EQ(troop->get_component<PlayerOrderIntentComponent>()->kind,
            PlayerOrderIntentKind::ManualMove);
}

TEST_F(OrderResumeSystemTest, AWalkThatEndedOnItsOwnIsNotRepeated) {
  auto* troop = troop_sent_east();
  resume.update(world.get(), 0.1F);

  end_walk(troop);
  resume.update(world.get(), 0.1F);

  EXPECT_FALSE(troop->get_component<MovementComponent>()->get_has_target());
  EXPECT_FALSE(troop->has_component<PlayerOrderIntentComponent>());
}

TEST_F(OrderResumeSystemTest, AnEnemyRunDownOnTheWayIsNotTheEndOfTheOrder) {
  auto* troop = troop_sent_east(MoveOrderKind::AttackMove);
  auto const id = troop->get_id();
  troop->get_component<TransformComponent>()->position.x = 6.0F;
  troop->add_component<AttackTargetComponent>()->target_id = 99U;
  CommandService::move_unit(
      *world, id, {6.0F, 0.0F, 9.0F}, {.kind = MoveOrderKind::AttackChase});
  end_walk(troop);
  resume.update(world.get(), 0.1F);
  EXPECT_FALSE(troop->get_component<MovementComponent>()->get_has_target())
      << "it still has an enemy to deal with";

  troop->remove_component<AttackTargetComponent>();
  auto* attack = troop->add_component<AttackComponent>();
  attack->time_since_last = 0.2F;
  resume.update(world.get(), 0.1F);
  EXPECT_FALSE(troop->get_component<MovementComponent>()->get_has_target())
      << "it looks around for the next one first";

  attack->time_since_last = 5.0F;
  resume.update(world.get(), 0.1F);
  EXPECT_TRUE(troop->get_component<MovementComponent>()->get_has_target());
  EXPECT_NEAR(troop->get_component<MovementComponent>()->get_goal_x(), 20.0F, 1.0F);
  EXPECT_EQ(troop->get_component<PlayerOrderIntentComponent>()->kind,
            PlayerOrderIntentKind::AttackMove);
}

TEST_F(OrderResumeSystemTest, ATroopHeldInAMeleeGoesOnceTheFightIsOver) {
  auto* troop = troop_of(1);
  auto* enemy = troop_of(2);
  auto* attack = troop->add_component<AttackComponent>();
  attack->in_melee_lock = true;
  attack->melee_lock_target_id = enemy->get_id();

  send_east(troop, MoveOrderKind::PlayerMove);
  resume.update(world.get(), 0.1F);
  auto* movement = troop->get_component<MovementComponent>();
  EXPECT_FALSE(movement->get_has_target()) << "the fight holds it";
  EXPECT_TRUE(attack->in_melee_lock);

  enemy->get_component<UnitComponent>()->health = 0;
  attack->in_melee_lock = false;
  attack->time_since_last = 5.0F;
  resume.update(world.get(), 0.1F);
  EXPECT_TRUE(movement->get_has_target());
  EXPECT_NEAR(movement->get_goal_x(), 20.0F, 1.0F);
}

TEST_F(OrderResumeSystemTest, AnAttackMoveCarriesOnAsOne) {
  auto* troop = troop_sent_east(MoveOrderKind::AttackMove);
  troop->get_component<TransformComponent>()->position.x = 6.0F;
  OrderService::reset_movement(troop);
  troop->get_component<MovementFactsComponent>()->progress.state =
      MovementOrderState::Cancelled;

  resume.update(world.get(), 0.1F);

  EXPECT_TRUE(troop->get_component<MovementComponent>()->get_has_target());
  EXPECT_EQ(troop->get_component<PlayerOrderIntentComponent>()->kind,
            PlayerOrderIntentKind::AttackMove);
}

TEST_F(OrderResumeSystemTest, ANewOrderForgetsTheOldDestination) {
  auto* troop = troop_sent_east();
  resume.update(world.get(), 0.1F);
  OrderService::apply_stop(troop);
  troop->get_component<MovementFactsComponent>()->progress.state =
      MovementOrderState::Cancelled;
  resume.update(world.get(), 0.1F);
  EXPECT_FALSE(troop->get_component<MovementComponent>()->get_has_target());
}
