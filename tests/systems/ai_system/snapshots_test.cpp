#include <gtest/gtest.h>
#include <utility>
#include <vector>

#include "game/core/component_combat.h"
#include "game/systems/ai_system/ai_reasoner.h"
#include "game/systems/ai_system/ai_snapshot_builder.h"
#include "game/systems/ai_system/ai_strategy.h"
#include "game/systems/ai_system/ai_utils.h"
#include "game/systems/ai_system/behaviors/assault_behavior.h"
#include "tests/systems/ai_system/ai_system_fixture.h"

namespace {

using TestSupport::AISystemTest;

TEST_F(AISystemTest, SnapshotExcludesLocalGuardAndPatrolAssignments) {
  Engine::Core::World world;

  auto* strategic = add_world_unit(world, 3, 0.0F, 0.0F, 20.0F, true);
  auto* guard = add_world_unit(world, 3, 10.0F, 0.0F, 20.0F, true);
  auto* patrol = add_world_unit(world, 3, 20.0F, 0.0F, 20.0F, true);
  ASSERT_NE(strategic, nullptr);
  ASSERT_NE(guard, nullptr);
  ASSERT_NE(patrol, nullptr);

  auto* guard_mode = guard->add_component<Engine::Core::GuardModeComponent>();
  guard_mode->active = true;
  guard_mode->has_guard_target = true;
  guard_mode->guard_position_x = 10.0F;
  guard_mode->guard_position_z = 0.0F;

  auto* patrol_mode = patrol->add_component<Engine::Core::PatrolComponent>();
  patrol_mode->patrolling = true;
  patrol_mode->waypoints = {{20.0F, 0.0F}, {25.0F, 0.0F}};

  const auto snapshot = Game::Systems::AI::AISnapshotBuilder::build(world, 3);

  ASSERT_EQ(snapshot.friendly_units.size(), 1U);
  EXPECT_EQ(snapshot.friendly_units.front().id, strategic->get_id());
}

TEST_F(AISystemTest, SnapshotBuilderFiltersEnemiesByOwnedVision) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");
  owners.register_owner_with_id(7, Game::Systems::OwnerType::Player, "Enemy");

  auto* visible_enemy = add_world_unit(world, 7, 8.0F, 0.0F, 12.0F, false, false);
  (void)add_world_unit(world, 7, 30.0F, 0.0F, 12.0F, false, false);
  (void)add_world_unit(world, 3, 0.0F, 0.0F, 12.0F, true, false);

  const auto snapshot = Game::Systems::AI::AISnapshotBuilder::build(world, 3);

  ASSERT_EQ(snapshot.visible_enemies.size(), 1U);
  EXPECT_EQ(snapshot.visible_enemies.front().id, visible_enemy->get_id());
}

TEST_F(AISystemTest, SnapshotBuilderUsesBuildingVisionForBaseDefense) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");
  owners.register_owner_with_id(7, Game::Systems::OwnerType::Player, "Enemy");

  auto* visible_enemy = add_world_unit(world, 7, 15.0F, 0.0F, 12.0F, false, false);
  (void)add_world_unit(
      world, 3, 0.0F, 0.0F, 5.0F, true, true, Game::Units::SpawnType::Barracks);

  const auto snapshot = Game::Systems::AI::AISnapshotBuilder::build(world, 3);

  ASSERT_EQ(snapshot.visible_enemies.size(), 1U);
  EXPECT_EQ(snapshot.visible_enemies.front().id, visible_enemy->get_id());
}

TEST_F(AISystemTest, SnapshotBuilderOnlyOffersScoutedStrategicObjectives) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");
  owners.register_owner_with_id(7, Game::Systems::OwnerType::Player, "Enemy");

  auto* hidden_enemy_base = add_world_unit(
      world, 7, 60.0F, 0.0F, 12.0F, false, true, Game::Units::SpawnType::Barracks);
  auto* scout = add_world_unit(world, 3, 0.0F, 0.0F, 12.0F, true, false);

  Game::Systems::AI::KnownObjectives known;
  const auto unscouted = Game::Systems::AI::AISnapshotBuilder::build(world, 3, &known);
  EXPECT_TRUE(unscouted.visible_enemies.empty());
  EXPECT_TRUE(unscouted.strategic_objectives.empty())
      << "a base nothing has seen was handed to the planner";

  auto* transform = world.try_get<Engine::Core::TransformComponent>(scout->get_id());
  ASSERT_NE(transform, nullptr);
  transform->position.x = 58.0F;

  const auto scouted = Game::Systems::AI::AISnapshotBuilder::build(world, 3, &known);
  ASSERT_EQ(scouted.strategic_objectives.size(), 1U);
  EXPECT_EQ(scouted.strategic_objectives.front().id, hidden_enemy_base->get_id());

  transform->position.x = 0.0F;
  const auto remembered = Game::Systems::AI::AISnapshotBuilder::build(world, 3, &known);
  ASSERT_EQ(remembered.strategic_objectives.size(), 1U);
  EXPECT_EQ(remembered.strategic_objectives.front().id, hidden_enemy_base->get_id());
  EXPECT_TRUE(remembered.visible_enemies.empty());
}

TEST_F(AISystemTest, SnapshotBuilderResolvesEngagementOncePerTick) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");
  owners.register_owner_with_id(7, Game::Systems::OwnerType::Player, "Enemy");

  add_world_unit(world, 3, 40.0F, 40.0F, 30.0F, true);
  add_world_unit(world, 3, 90.0F, 90.0F, 30.0F, true);
  add_world_unit(world, 7, 42.0F, 41.0F, 30.0F, false);

  const auto snapshot = Game::Systems::AI::AISnapshotBuilder::build(world, 3);

  ASSERT_EQ(snapshot.friendly_units.size(), 2U);
  for (const auto& friendly : snapshot.friendly_units) {
    EXPECT_TRUE(friendly.engagement_resolved);
  }

  const auto* near_enemy = &snapshot.friendly_units.front();
  const auto* far_from_enemy = &snapshot.friendly_units.back();
  if (near_enemy->pos_x > 50.0F) {
    std::swap(near_enemy, far_from_enemy);
  }

  EXPECT_TRUE(near_enemy->engaged);
  EXPECT_FALSE(far_from_enemy->engaged);
  EXPECT_TRUE(
      Game::Systems::AI::is_entity_engaged(*near_enemy, snapshot.visible_enemies));
  EXPECT_FALSE(
      Game::Systems::AI::is_entity_engaged(*far_from_enemy, snapshot.visible_enemies));
}

TEST_F(AISystemTest, EngagementHelperStillScansForHandBuiltSnapshots) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.friendly_units = {make_unit(1, 40.0F, 40.0F)};
  snapshot.visible_enemies = {make_enemy(200, 42.0F, 41.0F)};

  ASSERT_FALSE(snapshot.friendly_units.front().engagement_resolved);
  EXPECT_TRUE(Game::Systems::AI::is_entity_engaged(snapshot.friendly_units.front(),
                                                   snapshot.visible_enemies));
}

TEST_F(AISystemTest, SnapshotBuilderMarksAssaultWaveUnitsFromTheirComponent) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");

  auto* garrison = add_world_unit(world, 3, 40.0F, 40.0F, 20.0F, true);
  auto* wave_unit = add_world_unit(world, 3, 90.0F, 90.0F, 20.0F, true);
  (void)wave_unit->add_component<Engine::Core::AssaultWaveComponent>();
  auto* attack = wave_unit->add_component<Engine::Core::AttackComponent>();
  attack->can_ranged = true;
  attack->range = 7.5F;

  auto snapshot = Game::Systems::AI::AISnapshotBuilder::build(world, 3);
  ASSERT_EQ(snapshot.friendly_units.size(), 2U);

  for (const auto& entity : snapshot.friendly_units) {
    if (entity.id == wave_unit->get_id()) {
      EXPECT_TRUE(entity.is_assault);
      EXPECT_FLOAT_EQ(entity.ranged_reach, attack->range);
    } else {
      EXPECT_EQ(entity.id, garrison->get_id());
      EXPECT_FALSE(entity.is_assault);
    }
  }

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  snapshot.visible_enemies = {make_enemy(100, 95.0F, 90.0F)};
  Game::Systems::AI::AssaultBehavior behavior;
  ASSERT_TRUE(behavior.should_execute(snapshot, context));
  std::vector<Game::Systems::AI::AICommand> orders;
  behavior.execute(snapshot, context, 1.1F, orders);
  ASSERT_EQ(orders.size(), 1U);
  ASSERT_EQ(orders.front().units.size(), 1U);
  EXPECT_EQ(orders.front().units.front(), wave_unit->get_id());
}

TEST_F(AISystemTest, DeactivatedAssaultComponentReturnsAUnitToTheStandingArmy) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");

  auto* wave_unit = add_world_unit(world, 3, 90.0F, 90.0F, 20.0F, true);
  auto* assault = wave_unit->add_component<Engine::Core::AssaultWaveComponent>();
  assault->active = false;

  const auto snapshot = Game::Systems::AI::AISnapshotBuilder::build(world, 3);
  ASSERT_EQ(snapshot.friendly_units.size(), 1U);
  EXPECT_FALSE(snapshot.friendly_units.front().is_assault);
}

} // namespace
