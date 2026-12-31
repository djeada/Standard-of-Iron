#include <cstddef>
#include <gtest/gtest.h>
#include <string_view>
#include <vector>

#include "game/systems/ai_system/ai_reasoner.h"
#include "game/systems/ai_system/ai_strategy.h"
#include "game/systems/ai_system/ai_utils.h"
#include "game/systems/ai_system/behaviors/defend_behavior.h"
#include "game/systems/ai_system/behaviors/local_engagement_behavior.h"
#include "tests/systems/ai_system/ai_system_fixture.h"

namespace {

using TestSupport::AISystemTest;

TEST_F(AISystemTest, DefendBehaviorPrefersReserveUnitsForSmallThreats) {
  Game::Systems::AI::DefendBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 40.5F, 40.0F),
      make_unit(2, 41.0F, 40.0F),
      make_unit(3, 65.0F, 40.0F),
      make_unit(4, 67.0F, 40.0F),
  };
  snapshot.visible_enemies = {make_enemy(101, 52.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Defending;
  context.primary_barracks = 50;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 40.0F;
  context.reserve_unit_ids = {1U, 2U};
  context.effective_reserve_units = 2;
  context.buildings_under_attack[50] = 9.5F;
  context.idle_units = 4;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.6F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type, Game::Systems::AI::AICommandType::AttackTarget);
  EXPECT_EQ(commands.front().units, (std::vector<Engine::Core::EntityID>{1U, 2U}));
}

TEST_F(AISystemTest, LocalEngagementRespondsWithNearbyUnitsOnly) {
  Game::Systems::AI::LocalEngagementBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 110.0F, 40.0F),
      make_unit(2, 111.0F, 41.0F),
      make_unit(3, 112.0F, 42.0F),
      make_unit(4, 40.0F, 45.0F),
      make_unit(5, 41.0F, 46.0F),
      make_unit(6, 42.0F, 47.0F),
      make_unit(7, 43.0F, 48.0F),
      make_unit(8, 44.0F, 49.0F),
      make_unit(9, 45.0F, 50.0F),
  };
  snapshot.visible_enemies = {make_enemy(200, 118.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Gathering;

  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  ASSERT_EQ(commands.size(), 1U);
  const auto& command = commands.front();
  EXPECT_EQ(command.type, Game::Systems::AI::AICommandType::AttackTarget);
  EXPECT_EQ(command.target_id, 200U);
  EXPECT_TRUE(command.should_chase);
  EXPECT_LE(static_cast<int>(command.units.size()),
            context.strategy_config.max_local_responders);
  EXPECT_LT(static_cast<int>(command.units.size()), context.total_units);

  for (const auto unit_id : command.units) {
    EXPECT_TRUE(unit_id == 1U || unit_id == 2U || unit_id == 3U);
    EXPECT_EQ(std::string_view(context.assigned_units.at(unit_id).assigned_task),
              Game::Systems::AI::LocalEngagementBehavior::k_task_name);
  }
}

TEST_F(AISystemTest, LocalEngagementKeepsRespondingWhileAnotherBaseIsUnderAttack) {
  Game::Systems::AI::LocalEngagementBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 110.0F, 40.0F),
      make_unit(2, 111.0F, 41.0F),
      make_unit(3, 112.0F, 42.0F),
  };
  snapshot.visible_enemies = {
      make_enemy(200, 118.0F, 40.0F),
      make_enemy(201, 44.0F, 42.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_TRUE(context.any_base_under_threat);
  context.state = Game::Systems::AI::AIState::Defending;

  ASSERT_TRUE(behavior.should_execute(snapshot, context));
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().target_id, 200U);
}

TEST_F(AISystemTest, LocalEngagementLeavesUnitsClaimedByHigherPriorityWork) {
  Game::Systems::AI::LocalEngagementBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_unit(1, 70.0F, 40.0F),
      make_unit(2, 71.0F, 41.0F),
  };
  snapshot.visible_enemies = {make_enemy(200, 78.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.total_units = 2;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);
  Game::Systems::AI::claim_units(
      {1U}, Game::Systems::AI::BehaviorPriority::Critical, "defending", context, 7.0F);
  Game::Systems::AI::claim_units(
      {2U}, Game::Systems::AI::BehaviorPriority::Low, "gathering", context, 7.0F);

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  ASSERT_EQ(commands.size(), 1U);
  ASSERT_EQ(commands.front().units.size(), 1U);
  EXPECT_EQ(commands.front().units.front(), 2U);
}

TEST_F(AISystemTest, LocalEngagementDoesNotChargeAnOverwhelmingForce) {
  Game::Systems::AI::LocalEngagementBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_unit(1, 70.0F, 40.0F), make_unit(2, 71.0F, 41.0F)};
  for (Engine::Core::EntityID id = 200; id < 212; ++id) {
    snapshot.visible_enemies.push_back(
        make_enemy(id, 84.0F + static_cast<float>(id - 200), 40.0F));
  }

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.total_units = 2;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);
  EXPECT_TRUE(commands.empty());
}

TEST_F(AISystemTest, LocalEngagementReleasesRespondersWhenThreatsLeave) {
  Game::Systems::AI::LocalEngagementBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_unit(1, 70.0F, 40.0F)};
  snapshot.visible_enemies = {make_enemy(200, 76.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.total_units = 1;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);
  ASSERT_EQ(commands.size(), 1U);
  ASSERT_TRUE(context.assigned_units.contains(1U));

  snapshot.visible_enemies = {make_enemy(200, 160.0F, 40.0F)};
  snapshot.game_time = 12.0F;
  commands.clear();
  behavior.execute(snapshot, context, 2.0F, commands);
  EXPECT_TRUE(commands.empty());
  EXPECT_FALSE(context.assigned_units.contains(1U));
}

TEST_F(AISystemTest, LocalEngagementIsDisabledWhenAStrategyDoesNotWantIt) {
  Game::Systems::AI::LocalEngagementBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_unit(1, 70.0F, 40.0F)};
  snapshot.visible_enemies = {make_enemy(200, 74.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.total_units = 1;
  context.strategy_config.local_response_radius = 0.0F;
  context.strategy_config.max_local_responders = 0;

  EXPECT_FALSE(behavior.should_execute(snapshot, context));
}

TEST_F(AISystemTest, ExpansionistSkirmishAIRecallsEveryUnitWhenItsBaseIsAttacked) {
  Game::Systems::AI::DefendBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 120.0F, 120.0F),
      make_unit(2, 122.0F, 121.0F),
      make_unit(3, 124.0F, 122.0F),
      make_unit(4, 126.0F, 123.0F),
      make_unit(5, 128.0F, 124.0F),
      make_unit(6, 130.0F, 125.0F),
      make_unit(7, 132.0F, 126.0F),
      make_unit(8, 134.0F, 127.0F),
  };
  snapshot.visible_enemies = {make_enemy(200, 44.0F, 42.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Expansionist);
  ASSERT_TRUE(context.strategy_config.full_recall_on_base_threat);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Defending;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  ASSERT_FALSE(commands.empty());
  std::size_t commanded_units = 0;
  for (const auto& command : commands) {
    commanded_units += command.units.size();
  }
  EXPECT_EQ(commanded_units, 8U);
}

TEST_F(AISystemTest, DefendBehaviorAnswersASingleIntruderWithAProportionalForce) {
  Game::Systems::AI::DefendBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_barracks(50, 40.0F, 40.0F)};
  for (Engine::Core::EntityID id = 1; id <= 8; ++id) {
    snapshot.friendly_units.push_back(
        make_unit(id, 30.0F + static_cast<float>(id), 40.0F));
  }
  snapshot.visible_enemies = {make_enemy(200, 60.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);
  ASSERT_FALSE(context.strategy_config.full_recall_on_base_threat);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_TRUE(context.barracks_under_threat);
  context.state = Game::Systems::AI::AIState::Defending;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type, Game::Systems::AI::AICommandType::AttackTarget);
  EXPECT_EQ(commands.front().units.size(), 2U);
}

TEST_F(AISystemTest, DefendBehaviorDoesNotFeedMoreUnitsIntoAFightAlreadyCovered) {
  Game::Systems::AI::DefendBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_barracks(50, 40.0F, 40.0F),
                             make_unit(1, 58.0F, 40.0F),
                             make_unit(2, 59.0F, 41.0F),
                             make_unit(3, 30.0F, 40.0F),
                             make_unit(4, 31.0F, 40.0F)};
  snapshot.visible_enemies = {make_enemy(200, 60.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Defending;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  for (const auto& command : commands) {
    EXPECT_NE(command.type, Game::Systems::AI::AICommandType::AttackTarget);
  }
}

TEST_F(AISystemTest, AssaultUnitsStayOnTheAttackWhileTheBaseIsRecalled) {
  Game::Systems::AI::DefendBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;

  auto wave_unit = make_unit(20, 130.0F, 130.0F);
  wave_unit.is_assault = true;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 120.0F, 120.0F),
      make_unit(2, 122.0F, 121.0F),
      wave_unit,
  };
  snapshot.visible_enemies = {make_enemy(200, 44.0F, 42.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Defending;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  for (const auto& command : commands) {
    for (const auto unit_id : command.units) {
      EXPECT_NE(unit_id, 20U);
    }
  }
}

TEST_F(AISystemTest, StrategyPresetsGiveDefendersLocalResponseAndSkirmishFullRecall) {
  const auto defensive = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);
  EXPECT_GT(defensive.local_response_radius, 0.0F);
  EXPECT_GT(defensive.max_local_responders, 0);
  EXPECT_FALSE(defensive.full_recall_on_base_threat);

  const auto expansionist = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Expansionist);
  EXPECT_TRUE(expansionist.full_recall_on_base_threat);
  EXPECT_GT(expansionist.expansion_priority, defensive.expansion_priority);
  EXPECT_GT(expansionist.desired_outpost_barracks_count,
            defensive.desired_outpost_barracks_count);
}

} // namespace
