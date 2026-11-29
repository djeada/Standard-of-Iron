#include <gtest/gtest.h>
#include <memory>

#include "core/component_core.h"
#include "core/component_gameplay.h"
#include "core/entity.h"
#include "core/world.h"
#include "game/map/terrain_service.h"
#include "systems/building_collision_registry.h"
#include "systems/movement/command_service.h"
#include "systems/movement/order_service.h"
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

  auto troop_sent_east() -> Entity* {
    auto* troop = world->create_entity();
    troop->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
    troop->add_component<UnitComponent>(100, 100, 2.0F, 12.0F)->owner_id = 1;
    troop->add_component<MovementComponent>();
    troop->add_component<MovementFactsComponent>();
    CommandService::MoveOptions options;
    options.kind = MoveOrderKind::PlayerMove;
    CommandService::move_unit(
        *world, troop->get_id(), QVector3D(20.0F, 0.0F, 0.0F), options);
    return troop;
  }

  std::unique_ptr<World> world;
  OrderResumeSystem resume;
};

TEST_F(OrderResumeSystemTest, AWalkCutShortByAFightCarriesOnAfterwards) {
  auto* troop = troop_sent_east();
  auto* movement = troop->get_component<MovementComponent>();
  ASSERT_TRUE(movement->get_has_target());
  resume.update(world.get(), 0.1F);
  auto* intent = troop->get_component<PlayerOrderIntentComponent>();
  ASSERT_NE(intent, nullptr);
  EXPECT_TRUE(intent->has_resume_goal);

  // A blow it had to answer: the walk is cancelled and the order intent handed
  // to the fight, as engage_threat_target does.
  troop->get_component<TransformComponent>()->position.x = 6.0F;
  OrderService::reset_movement(troop);
  intent->kind = PlayerOrderIntentKind::None;
  intent->suppress_opportunistic_combat = false;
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

  troop->get_component<TransformComponent>()->position.x = 12.0F;
  OrderService::reset_movement(troop);
  troop->get_component<MovementFactsComponent>()->progress.state =
      MovementOrderState::Arrived;
  resume.update(world.get(), 0.1F);

  EXPECT_FALSE(troop->get_component<MovementComponent>()->get_has_target());
  EXPECT_FALSE(troop->get_component<PlayerOrderIntentComponent>()->has_resume_goal);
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
