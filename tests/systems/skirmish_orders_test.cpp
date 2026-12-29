#include <cmath>
#include <gtest/gtest.h>
#include <vector>

#include "game/systems/ai_system/ai_attack_wave.h"
#include "game/systems/ai_system/ai_executor.h"
#include "game/systems/ai_system/behaviors/attack_behavior.h"

namespace {
using namespace Game::Systems::AI;
using Game::Units::SpawnType;

auto company(Engine::Core::EntityID id,
             SpawnType type,
             float x = 0.0F) -> EntitySnapshot {
  EntitySnapshot unit;
  unit.id = id;
  unit.spawn_type = type;
  unit.owner_id = 1;
  unit.health = 100;
  unit.max_health = 100;
  unit.pos_x = x;
  return unit;
}

TEST(SkirmishOrdersTest, AColumnRetakesAnEnemyCampAndLeavesOneUnitHome) {
  AISnapshot snapshot;
  snapshot.skirmish = true;
  snapshot.friendly_units = {company(1, SpawnType::Spearman),
                             company(2, SpawnType::Swordsman),
                             company(3, SpawnType::Archer),
                             company(4, SpawnType::Swordsman)};
  snapshot.checkpoints.push_back({.id = 10, .owner_id = 2, .pos_x = 60.0F});
  AIContext context;
  context.has_base_anchor = true;
  AIBehaviorRegistry registry;
  std::vector<AICommand> commands;
  AIExecutor::run(snapshot, context, 1.0F, registry, commands);
  ASSERT_EQ(commands.size(), 1U);
  const auto& move = commands.front();
  EXPECT_EQ(move.type, AICommandType::MoveUnits);
  ASSERT_EQ(move.units.size(), 3U);
  for (std::size_t i = 0; i < move.units.size(); ++i) {
    EXPECT_LT(std::hypot(move.move_target_x[i] - 60.0F, move.move_target_z[i]), 8.0F);
  }
  commands.clear();
  context.barracks_under_threat = true;
  AIExecutor::run(snapshot, context, 1.0F, registry, commands);
  EXPECT_TRUE(commands.empty());
}

TEST(SkirmishOrdersTest, SurvivorsOfASpentWaveReturnToRegroup) {
  AISnapshot snapshot;
  snapshot.skirmish = true;
  snapshot.game_time = 40.0F;
  snapshot.friendly_units = {company(1, SpawnType::Spearman, 75.0F),
                             company(2, SpawnType::Archer, 73.0F)};
  AIContext context;
  context.has_base_anchor = true;
  context.wave.committed = true;
  context.wave.initial_size = 6;
  context.wave.members = {1, 2, 3, 4, 5, 6};
  update_attack_wave(snapshot, context);
  EXPECT_FALSE(context.wave.committed);
  EXPECT_EQ(context.wave.withdrawing.size(), 2U);
  EXPECT_GT(context.wave.withdraw_until, snapshot.game_time);
}

TEST(SkirmishOrdersTest, ReplacementsJoinAtTheFrontWithoutCountingAsArrived) {
  AISnapshot snapshot;
  snapshot.skirmish = true;
  snapshot.game_time = 40.0F;
  for (int i = 1; i <= 5; ++i) {
    snapshot.friendly_units.push_back(
        company(i, SpawnType::Spearman, i < 4 ? 64.0F : 0.0F));
  }
  AIContext context;
  context.has_base_anchor = true;
  context.wave.committed = true;
  context.wave.initial_size = 5;
  context.wave.members = {1, 2, 3};
  context.garrison_unit_ids = {5};
  AIBehaviorRegistry registry;
  std::vector<AICommand> commands;
  AIExecutor::run(snapshot, context, 1.0F, registry, commands);
  ASSERT_EQ(commands.size(), 1U);
  ASSERT_EQ(commands.front().units.size(), 1U);
  EXPECT_EQ(commands.front().units.front(), 4U);
  EXPECT_FLOAT_EQ(commands.front().move_target_x.front(), 54.0F);
  EXPECT_EQ(context.wave.members.size(), 3U);
}

TEST(SkirmishOrdersTest, InfantryAndMissilesScreenTheCatapult) {
  AISnapshot snapshot;
  snapshot.skirmish = true;
  snapshot.friendly_units = {company(1, SpawnType::Spearman),
                             company(2, SpawnType::Archer),
                             company(3, SpawnType::Catapult)};
  snapshot.visible_enemies = {{.id = 9,
                               .is_building = true,
                               .owner_id = 2,
                               .pos_x = 9.0F,
                               .health = 100,
                               .max_health = 100,
                               .spawn_type = SpawnType::DefenseTower},
                              {.id = 10,
                               .owner_id = 2,
                               .pos_x = 5.0F,
                               .health = 60,
                               .max_health = 100,
                               .spawn_type = SpawnType::Swordsman}};
  AIContext context;
  context.state = AIState::Attacking;
  context.damaged_units_count = 1;
  context.wave.committed = true;
  context.wave.members = {1, 2, 3};
  context.wave.target_id = 9;
  std::vector<AICommand> commands;
  AttackBehavior behavior;
  behavior.execute(snapshot, context, 2.0F, commands);
  ASSERT_EQ(commands.size(), 3U);
  for (const auto& order : commands) {
    EXPECT_EQ(order.type, AICommandType::AttackTarget);
    ASSERT_EQ(order.units.size(), 1U);
    EXPECT_EQ(order.target_id, order.units.front() == 3 ? 9U : 10U);
    EXPECT_EQ(order.should_chase, order.units.front() == 1);
  }
}
} // namespace
