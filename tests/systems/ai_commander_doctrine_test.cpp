

#include <gtest/gtest.h>
#include <set>
#include <utility>
#include <vector>

#include "game/systems/ai_system/ai_behavior_registry.h"
#include "game/systems/ai_system/ai_command_filter.h"
#include "game/systems/ai_system/ai_commander_doctrine.h"
#include "game/systems/ai_system/ai_context_census.h"
#include "game/systems/ai_system/ai_doctrine_catalog.h"
#include "game/systems/ai_system/ai_executor.h"
#include "game/systems/ai_system/ai_strategy.h"
#include "game/systems/ai_system/ai_utils.h"
#include "game/systems/ai_system/behaviors/defend_behavior.h"
#include "game/systems/ai_system/behaviors/retreat_behavior.h"
#include "game/units/commander_catalog.h"

namespace {

using Game::Systems::AI::AIPosture;
using Game::Systems::AI::AIStrategy;
using Game::Systems::AI::doctrine_profile_for_troop;

TEST(AICommanderDoctrine, EveryCommanderAuthorsADoctrine) {
  const auto& definitions = Game::Units::all_commander_definitions();
  ASSERT_FALSE(definitions.empty());

  for (const auto& definition : definitions) {
    EXPECT_TRUE(definition.doctrine.is_authored())
        << definition.id << " has no AI doctrine";
    const auto profile = doctrine_profile_for_troop(definition.troop_type);
    ASSERT_TRUE(profile.has_value()) << definition.id;
    EXPECT_GE(profile->personality.aggression, 0.0F) << definition.id;
    EXPECT_LE(profile->personality.aggression, 1.0F) << definition.id;
    EXPECT_GE(profile->personality.defense, 0.0F) << definition.id;
    EXPECT_LE(profile->personality.defense, 1.0F) << definition.id;
    EXPECT_GE(profile->personality.harassment, 0.0F) << definition.id;
    EXPECT_LE(profile->personality.harassment, 1.0F) << definition.id;
  }
}

TEST(AICommanderDoctrine, DoctrineStringsParseToRealStrategies) {
  for (const auto& definition : Game::Units::all_commander_definitions()) {
    const auto profile = doctrine_profile_for_troop(definition.troop_type);
    ASSERT_TRUE(profile.has_value()) << definition.id;

    const auto round_tripped = Game::Systems::AI::AIStrategyFactory::parse_strategy(
        Game::Systems::AI::AIStrategyFactory::strategy_to_string(profile->strategy));
    EXPECT_EQ(round_tripped, profile->strategy) << definition.id;
    EXPECT_EQ(
        Game::Systems::AI::AIStrategyFactory::strategy_to_string(profile->strategy)
            .toStdString(),
        definition.doctrine.ai_strategy)
        << definition.id << " names a strategy the AI does not know";
  }
}

TEST(AICommanderDoctrine, CommandersDoNotAllPlayTheSameWay) {
  std::set<std::pair<int, int>> shapes;
  for (const auto& definition : Game::Units::all_commander_definitions()) {
    const auto profile = doctrine_profile_for_troop(definition.troop_type);
    ASSERT_TRUE(profile.has_value());
    shapes.emplace(static_cast<int>(profile->strategy),
                   static_cast<int>(profile->posture));
  }
  EXPECT_GE(shapes.size(), 4U)
      << "the roster collapsed onto too few doctrines to tell commanders apart";
}

TEST(AICommanderDoctrine, DelayerAndAggressorResolveToOpposedConfigs) {
  const auto delayer =
      doctrine_profile_for_troop(Game::Units::TroopType::RomanLegionOrganizer);
  const auto aggressor =
      doctrine_profile_for_troop(Game::Units::TroopType::RomanVeteranConsul);
  ASSERT_TRUE(delayer.has_value());
  ASSERT_TRUE(aggressor.has_value());

  EXPECT_EQ(delayer->strategy, AIStrategy::Defensive);
  EXPECT_EQ(delayer->posture, AIPosture::Garrison);
  EXPECT_EQ(aggressor->strategy, AIStrategy::Aggressive);
  EXPECT_EQ(aggressor->posture, AIPosture::Field);

  const auto delayer_config =
      Game::Systems::AI::AIStrategyFactory::create_config(*delayer);
  const auto aggressor_config =
      Game::Systems::AI::AIStrategyFactory::create_config(*aggressor);

  EXPECT_GT(aggressor_config.aggression_modifier, delayer_config.aggression_modifier);
  EXPECT_GT(delayer_config.defense_modifier, aggressor_config.defense_modifier);
  EXPECT_LT(aggressor_config.proactive_attack_size,
            delayer_config.proactive_attack_size)
      << "the aggressor should commit on a smaller assembled force";
}

TEST(AICommanderDoctrine, HarasserRaidsAndGarrisonDoesNot) {
  const auto harasser =
      doctrine_profile_for_troop(Game::Units::TroopType::CarthageBowCommander);
  const auto garrison =
      doctrine_profile_for_troop(Game::Units::TroopType::CarthageSpearCommander);
  ASSERT_TRUE(harasser.has_value());
  ASSERT_TRUE(garrison.has_value());

  const auto harasser_config =
      Game::Systems::AI::AIStrategyFactory::create_config(*harasser);
  const auto garrison_config =
      Game::Systems::AI::AIStrategyFactory::create_config(*garrison);

  EXPECT_GT(harasser_config.harass_units, 0);
  EXPECT_GT(harasser_config.harassment_range, 0.0F);
  EXPECT_EQ(garrison_config.posture, AIPosture::Garrison);
}

TEST(AICommanderDoctrine, NonCommanderTroopsCarryNoDoctrine) {
  EXPECT_FALSE(
      doctrine_profile_for_troop(Game::Units::TroopType::Swordsman).has_value());
  EXPECT_FALSE(doctrine_profile_for_troop(Game::Units::TroopType::Archer).has_value());
}

TEST(AICommanderDoctrine, HistoricalCommandersResolveTheirOwnDoctrines) {
  Game::Systems::AI::ensure_ai_doctrine_catalog_loaded();
  const auto flaminius =
      Game::Systems::AI::doctrine_profile_for_commander_id("roman_gaius_flaminius");
  const auto maharbal =
      Game::Systems::AI::doctrine_profile_for_commander_id("carthage_maharbal");
  const auto masinissa =
      Game::Systems::AI::doctrine_profile_for_commander_id("numidian_masinissa");
  ASSERT_TRUE(flaminius.has_value());
  ASSERT_TRUE(maharbal.has_value());
  ASSERT_TRUE(masinissa.has_value());

  EXPECT_EQ(flaminius->strategy, AIStrategy::Rusher);
  EXPECT_EQ(flaminius->posture, AIPosture::Field);
  EXPECT_EQ(maharbal->strategy, AIStrategy::Harasser);
  EXPECT_EQ(maharbal->posture, AIPosture::Field);
  EXPECT_EQ(masinissa->strategy, AIStrategy::Harasser);
  EXPECT_GT(masinissa->personality.harassment, 0.9F);
}

TEST(AICommanderDoctrine, PlayableCommandersHaveDistinctCastleStylesAndCourage) {
  Game::Systems::AI::ensure_ai_doctrine_catalog_loaded();
  const auto* fabius = Game::Systems::AI::authored_doctrine("roman_legion_organizer");
  const auto* scipio = Game::Systems::AI::authored_doctrine("roman_veteran_consul");
  const auto* marcellus = Game::Systems::AI::authored_doctrine("roman_field_commander");
  const auto* hanno = Game::Systems::AI::authored_doctrine("carthage_spear_commander");
  const auto* hasdrubal =
      Game::Systems::AI::authored_doctrine("carthage_bow_commander");
  const auto* hannibal =
      Game::Systems::AI::authored_doctrine("carthage_sword_commander");
  ASSERT_NE(fabius, nullptr);
  ASSERT_NE(scipio, nullptr);
  ASSERT_NE(marcellus, nullptr);
  ASSERT_NE(hanno, nullptr);
  ASSERT_NE(hasdrubal, nullptr);
  ASSERT_NE(hannibal, nullptr);

  std::set<int> pacings{static_cast<int>(fabius->settlement.pacing),
                        static_cast<int>(scipio->settlement.pacing),
                        static_cast<int>(marcellus->settlement.pacing),
                        static_cast<int>(hanno->settlement.pacing),
                        static_cast<int>(hasdrubal->settlement.pacing),
                        static_cast<int>(hannibal->settlement.pacing)};
  EXPECT_EQ(pacings.size(), 6U)
      << "each of the 6 playable commanders should have its own castle-raising style";

  EXPECT_GT(fabius->wave.commit_ratio, scipio->wave.commit_ratio);
  EXPECT_GT(scipio->wave.commit_ratio, marcellus->wave.commit_ratio);
  EXPECT_GT(hanno->wave.commit_ratio, hannibal->wave.commit_ratio);
  EXPECT_GT(fabius->settlement.parallel_wall_crews,
            hasdrubal->settlement.parallel_wall_crews);
}

TEST(AICommanderDoctrine, RetreatBehaviorDoesNotStarveDefendBehavior) {
  Game::Systems::AI::RetreatBehavior retreat;
  EXPECT_TRUE(retreat.can_run_concurrently());
}

TEST(AICommanderDoctrine, CommandFilterArbitratesMoveVsAttackAndSingleTarget) {
  using Game::Systems::AI::AICommand;
  using Game::Systems::AI::AICommandFilter;
  using Game::Systems::AI::AICommandType;
  using Game::Systems::AI::BehaviorPriority;

  AICommand low_attack;
  low_attack.type = AICommandType::AttackTarget;
  low_attack.owner = BehaviorPriority::Low;
  low_attack.units = {10U, 11U};
  low_attack.target_id = 99U;

  AICommand high_retreat;
  high_retreat.type = AICommandType::MoveUnits;
  high_retreat.owner = BehaviorPriority::Critical;
  high_retreat.units = {10U};
  high_retreat.move_target_x = {5.0F};
  high_retreat.move_target_y = {0.0F};
  high_retreat.move_target_z = {5.0F};
  high_retreat.disengage = true;

  const auto arbitrated =
      AICommandFilter::arbitrate_move_ownership({low_attack, high_retreat});
  ASSERT_EQ(arbitrated.size(), 2U);
  EXPECT_EQ(arbitrated[0].units, (std::vector<Engine::Core::EntityID>{11U}));
  EXPECT_EQ(arbitrated[1].units, (std::vector<Engine::Core::EntityID>{10U}));

  // Single-target MoveUnits retains its target when unit 0 is stripped.
  AICommand shared_move;
  shared_move.type = AICommandType::MoveUnits;
  shared_move.owner = BehaviorPriority::Normal;
  shared_move.units = {10U, 12U};
  shared_move.move_target_x = {20.0F};
  shared_move.move_target_y = {0.0F};
  shared_move.move_target_z = {30.0F};

  const auto single_arbitrated =
      AICommandFilter::arbitrate_move_ownership({shared_move, high_retreat});
  ASSERT_EQ(single_arbitrated.size(), 2U);
  EXPECT_EQ(single_arbitrated[0].units, (std::vector<Engine::Core::EntityID>{12U}));
  ASSERT_EQ(single_arbitrated[0].move_target_x.size(), 1U);
  EXPECT_FLOAT_EQ(single_arbitrated[0].move_target_x[0], 20.0F);
  EXPECT_FLOAT_EQ(single_arbitrated[0].move_target_z[0], 30.0F);
}

TEST(AICommanderDoctrine, HealerIsNotFootLineAndCensusCountsRealCombatants) {
  EXPECT_FALSE(Game::Systems::AI::is_foot_line_recruit(Game::Units::TroopType::Healer));

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 2;
  Game::Systems::AI::EntitySnapshot moving_builder;
  moving_builder.id = 1;
  moving_builder.spawn_type = Game::Units::SpawnType::Builder;
  moving_builder.health = 100;
  moving_builder.max_health = 100;
  moving_builder.movement.has_component = true;
  moving_builder.movement.has_target = true;

  Game::Systems::AI::EntitySnapshot standing_soldier;
  standing_soldier.id = 2;
  standing_soldier.spawn_type = Game::Units::SpawnType::Swordsman;
  standing_soldier.health = 100;
  standing_soldier.max_health = 100;

  snapshot.friendly_units = {moving_builder, standing_soldier};
  Game::Systems::AI::AIContext context;
  Game::Systems::AI::reset_context_counters(snapshot, context);
  (void)Game::Systems::AI::tally_friendly_units(snapshot, context, 0);

  EXPECT_EQ(context.builder_count, 1);
  EXPECT_EQ(context.combat_units, 1)
      << "combat_units should count the standing soldier, not the moving builder";
}

} // namespace
