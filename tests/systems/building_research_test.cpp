#include <gtest/gtest.h>
#include <memory>

#include "game/command/command_dispatcher.h"
#include "game/command/command_validator.h"
#include "game/core/component_economy.h"
#include "game/core/component_presentation.h"
#include "game/core/world.h"
#include "game/save/serialization.h"
#include "game/session/session_context.h"
#include "game/systems/economy/building_research.h"
#include "game/systems/economy/nation_economy_system.h"
#include "game/systems/economy/production_system_training.h"
#include "game/systems/recruitment_rules.h"

namespace {

using Engine::Core::EntityID;
using Engine::Core::ProductionComponent;
using Engine::Core::UnitComponent;
using Game::Systems::BuildingResearch;
using Game::Systems::NationEconomySystem;
using Game::Systems::ResearchTopic;
using Game::Units::SpawnType;

class ResearchTest : public ::testing::Test {
protected:
  Game::Session::SessionContext session;
  Game::Session::ScopedSession scope{session};
  Engine::Core::World& world = session.world();

  void SetUp() override { world.add_system(std::make_unique<NationEconomySystem>()); }

  auto economy() -> NationEconomySystem& {
    return *world.get_system<NationEconomySystem>();
  }

  auto add(SpawnType type, int owner = 1) -> EntityID {
    const auto id = world.create_entity()->get_id();
    auto* unit = world.emplace<UnitComponent>(id);
    unit->spawn_type = type;
    unit->owner_id = owner;
    if (type == SpawnType::Home) {
      auto* prod = world.emplace<ProductionComponent>(id);
      prod->max_units = Game::Systems::k_home_lifetime_civilians;
      prod->villager_cost = 2;
      prod->manpower_available = prod->max_units * prod->villager_cost;
    }
    return id;
  }

  auto order(EntityID id, ResearchTopic topic, int owner = 1) -> bool {
    const auto result = Game::Command::validate(
        world,
        {.owner_id = owner,
         .payload = Game::Command::Research{.philosopher = id, .topic = topic}});
    if (result.accepted()) {
      Game::Command::dispatch(world, result.command);
    }
    return result.accepted();
  }
};

TEST_F(ResearchTest, OnlyLivingOwnedPhilosophersCanStartOneDistinctStudyEach) {
  const auto first = add(SpawnType::Philosopher);
  const auto second = add(SpawnType::Philosopher);
  const auto foreign = add(SpawnType::Philosopher, 2);
  const auto dead = add(SpawnType::Philosopher, 2);
  world.try_get<UnitComponent>(dead)->health = 0;
  EXPECT_FALSE(order(add(SpawnType::Healer), ResearchTopic::Housing));
  EXPECT_FALSE(order(foreign, ResearchTopic::Housing));
  EXPECT_FALSE(order(dead, ResearchTopic::Housing, 2));
  EXPECT_TRUE(order(first, ResearchTopic::Housing));
  EXPECT_FALSE(order(first, ResearchTopic::Masonry));
  EXPECT_FALSE(order(second, ResearchTopic::Housing));
  EXPECT_TRUE(order(second, ResearchTopic::Masonry));
  EXPECT_TRUE(order(foreign, ResearchTopic::Housing, 2));
}

TEST_F(ResearchTest, StartingANewMatchClearsCompletedAndActiveProjects) {
  const auto id = add(SpawnType::Philosopher);
  ASSERT_TRUE(order(id, ResearchTopic::Housing));
  economy().update(&world, BuildingResearch::k_study_seconds);
  ASSERT_TRUE(economy().research().project(1, ResearchTopic::Housing).completed());
  ASSERT_TRUE(order(id, ResearchTopic::Masonry));
  session.reset();
  EXPECT_FALSE(economy().research().project(1, ResearchTopic::Housing).completed());
  EXPECT_FALSE(economy().research().project(1, ResearchTopic::Masonry).active());
}

TEST_F(ResearchTest, HousingExtendsLifetimeWithoutResettingOrRepayingOrders) {
  const auto home = add(SpawnType::Home);
  const auto queued = add(SpawnType::Home);
  const auto foreign = add(SpawnType::Home, 2);
  auto* spent = world.try_get<ProductionComponent>(home);
  spent->produced_count = 6;
  spent->manpower_available = 0;
  auto* busy = world.try_get<ProductionComponent>(queued);
  busy->produced_count = 3;
  busy->in_progress = true;
  busy->production_queue.push_back(Game::Units::TroopType::Civilian);
  busy->manpower_available = 2;
  const auto philosopher = add(SpawnType::Philosopher);
  ASSERT_TRUE(order(philosopher, ResearchTopic::Housing));
  auto& research = economy().research();
  research.update(world, BuildingResearch::k_study_seconds - 1, true);
  EXPECT_EQ(spent->max_units, 6);
  research.update(world, 1, false);
  EXPECT_TRUE(world.try_get<UnitComponent>(home)->building_upgraded);
  EXPECT_EQ(spent->max_units, 9);
  EXPECT_EQ(spent->produced_count, 6);
  EXPECT_EQ(spent->manpower_available, 6);
  EXPECT_EQ(busy->production_queue.size(), 1U);
  EXPECT_TRUE(busy->in_progress);
  EXPECT_EQ(busy->manpower_available, 8);
  EXPECT_EQ(world.try_get<ProductionComponent>(foreign)->max_units, 6);
  EXPECT_FALSE(order(philosopher, ResearchTopic::Housing));
  world.destroy_entity(philosopher);
  const auto next = add(SpawnType::Home);
  research.update(world, 1, true);
  EXPECT_EQ(world.try_get<ProductionComponent>(next)->max_units, 9);
  EXPECT_EQ(spent->manpower_available, 6);
}

TEST_F(ResearchTest, HousingRevealsOnlyNewUpgradesAndNeverReplaysTheEffect) {
  using Engine::Core::ProductionCompletionComponent;
  using Game::Systems::ProductionTasks::tick_completion_effects;
  world.set_presentation_enabled(true);
  auto& research = economy().research();
  const auto home = add(SpawnType::Home);
  const auto other = add(SpawnType::Home, 2);
  const auto philosopher = add(SpawnType::Philosopher);
  ASSERT_TRUE(order(philosopher, ResearchTopic::Housing));
  research.update(world, BuildingResearch::k_study_seconds, false);
  const auto* reveal = world.try_get<ProductionCompletionComponent>(home);
  ASSERT_NE(reveal, nullptr);
  EXPECT_EQ(reveal->style, Engine::Core::SpawnFlareStyle::Upgrade);
  EXPECT_FALSE(world.has<ProductionCompletionComponent>(other));
  EXPECT_FALSE(world.has<ProductionCompletionComponent>(philosopher));
  tick_completion_effects(world, 0.5F);
  research.update(world, 1.0F, true);
  EXPECT_FLOAT_EQ(reveal->remaining, reveal->duration - 0.5F);
  tick_completion_effects(world, reveal->duration);
  research.update(world, 1.0F, true);
  EXPECT_FALSE(world.has<ProductionCompletionComponent>(home));
  EXPECT_TRUE(world.try_get<UnitComponent>(home)->building_upgraded);
}

TEST_F(ResearchTest, InterruptedStudySurvivesSaveAndMasonryAppliesOnlyOnce) {
  const auto philosopher = add(SpawnType::Philosopher);
  const auto tower = add(SpawnType::DefenseTower);
  const auto home = add(SpawnType::Home);
  const auto enemy = add(SpawnType::Temple, 2);
  world.try_get<UnitComponent>(tower)->health = 40;
  ASSERT_TRUE(order(philosopher, ResearchTopic::Masonry));
  auto& research = economy().research();
  research.update(world, 12, false);
  const auto saved = economy().serialize_state();
  economy().restore_state({});
  EXPECT_FALSE(research.busy(philosopher));
  economy().restore_state(saved);
  EXPECT_TRUE(research.busy(philosopher));
  world.destroy_entity(philosopher);
  research.update(world, 60, true);
  EXPECT_FLOAT_EQ(research.project(1, ResearchTopic::Masonry).elapsed, 12);
  EXPECT_FALSE(world.try_get<UnitComponent>(tower)->building_upgraded);
  const auto replacement = add(SpawnType::Philosopher);
  ASSERT_TRUE(order(replacement, ResearchTopic::Masonry));
  research.update(world, BuildingResearch::k_study_seconds - 12, false);
  EXPECT_TRUE(research.project(1, ResearchTopic::Masonry).completed());
  EXPECT_FALSE(research.busy(replacement));
  EXPECT_EQ(world.try_get<UnitComponent>(tower)->max_health, 125);
  EXPECT_EQ(world.try_get<UnitComponent>(tower)->health, 50);
  EXPECT_EQ(world.try_get<UnitComponent>(home)->max_health, 100);
  EXPECT_EQ(world.try_get<UnitComponent>(enemy)->max_health, 100);
  EXPECT_EQ(world.try_get<UnitComponent>(replacement)->max_health, 100);
  const auto encoded =
      Engine::Core::Serialization::serialize_entity(world.get_entity(tower));
  const auto restored = world.create_entity()->get_id();
  Engine::Core::Serialization::deserialize_entity(world.get_entity(restored), encoded);
  economy().restore_state(economy().serialize_state());
  ASSERT_TRUE(world.try_get<UnitComponent>(restored)->building_upgraded);
  research.update(world, 2, true);
  EXPECT_EQ(world.try_get<UnitComponent>(restored)->max_health, 125);
}

} // namespace
