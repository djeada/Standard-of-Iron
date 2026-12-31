#include <algorithm>
#include <gtest/gtest.h>
#include <vector>

#include "game/core/ownership_constants.h"
#include "game/session/session_context.h"
#include "game/systems/ai_system.h"
#include "game/systems/ai_system/ai_reasoner.h"
#include "game/systems/ai_system/ai_snapshot_builder.h"
#include "game/systems/ai_system/ai_strategy.h"
#include "game/systems/ai_system/behaviors/attack_behavior.h"
#include "game/systems/ai_system/behaviors/builder_behavior.h"
#include "game/systems/ai_system/behaviors/expand_behavior.h"
#include "game/systems/ai_system/behaviors/gather_behavior.h"
#include "game/systems/ai_system/behaviors/production_behavior.h"
#include "game/systems/default_content.h"
#include "tests/systems/ai_system/ai_system_fixture.h"

namespace {

using TestSupport::AISystemTest;

TEST_F(AISystemTest, ReinitializePicksUpOwnersRegisteredAfterConstruction) {
  Game::Systems::AISystem ai_system(Game::Systems::AISystem::Services{
      .owners = Game::Systems::OwnerRegistry::instance(),
      .nations = Game::Systems::NationRegistry::instance()});

  EXPECT_EQ(ai_system.ai_player_count(), 0U);

  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(1, Game::Systems::OwnerType::Player, "Player");
  owners.register_owner_with_id(2, Game::Systems::OwnerType::AI, "Opponent");

  EXPECT_EQ(ai_system.ai_player_count(), 0U);

  ai_system.reinitialize();

  EXPECT_EQ(ai_system.ai_player_count(), 1U);
}

TEST_F(AISystemTest, ReinitializeStartsANewMatchClockSoAllyPleasWaitAgain) {
  Game::Session::SessionContext session;
  Game::Systems::AISystem ai_system(Game::Systems::AISystem::Services{
      .owners = session.owners(), .nations = session.nations()});
  ai_system.update(&session.world(), 300.0F);
  ASSERT_DOUBLE_EQ(ai_system.serialize_state().value("total_game_time").toDouble(),
                   300.0);

  ai_system.reinitialize();

  EXPECT_DOUBLE_EQ(ai_system.serialize_state().value("total_game_time").toDouble(), 0.0)
      << "the previous match's clock made allies plead the moment the next began";
}

TEST_F(AISystemTest, ReinitializeStaggersInitialUpdateTimersAcrossAIPlayers) {
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(1, Game::Systems::OwnerType::Player, "Player");
  owners.register_owner_with_id(2, Game::Systems::OwnerType::AI, "AI-1");
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI-2");
  owners.register_owner_with_id(4, Game::Systems::OwnerType::AI, "AI-3");

  Game::Systems::AISystem ai_system(Game::Systems::AISystem::Services{
      .owners = Game::Systems::OwnerRegistry::instance(),
      .nations = Game::Systems::NationRegistry::instance()});
  ai_system.set_update_interval(0.6F);
  ai_system.reinitialize();

  ASSERT_EQ(ai_system.ai_player_count(), 3U);
  EXPECT_FLOAT_EQ(ai_system.ai_update_timer(0), 0.0F);
  EXPECT_FLOAT_EQ(ai_system.ai_update_timer(1), 0.2F);
  EXPECT_FLOAT_EQ(ai_system.ai_update_timer(2), 0.4F);
}

TEST_F(AISystemTest, DifficultyChangesExecutionKnobsWithoutChangingStyleIdentity) {
  auto easy = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Balanced);
  Game::Systems::AI::AIStrategyFactory::apply_personality(easy, 0.72F, 0.38F, 0.41F);

  auto hard = easy;
  Game::Systems::AI::AIStrategyFactory::apply_difficulty(easy, "easy");
  Game::Systems::AI::AIStrategyFactory::apply_difficulty(hard, "hard");

  EXPECT_EQ(easy.reactive_attack_size, hard.reactive_attack_size);
  EXPECT_EQ(easy.proactive_attack_size, hard.proactive_attack_size);
  EXPECT_EQ(easy.desired_barracks_count, hard.desired_barracks_count);
  EXPECT_EQ(easy.target_builder_count, hard.target_builder_count);
  EXPECT_FLOAT_EQ(easy.attack_formation_spacing, hard.attack_formation_spacing);
  EXPECT_FLOAT_EQ(easy.gather_spacing, hard.gather_spacing);

  EXPECT_GT(easy.difficulty.update_interval_multiplier,
            hard.difficulty.update_interval_multiplier);
  EXPECT_LT(easy.difficulty.production_rate_multiplier,
            hard.difficulty.production_rate_multiplier);
}

TEST_F(AISystemTest, PersonalityChangesArmyCommitmentAndOrganization) {
  auto aggressive = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Balanced);
  auto defensive = aggressive;

  Game::Systems::AI::AIStrategyFactory::apply_personality(
      aggressive, 0.85F, 0.25F, 0.25F);
  Game::Systems::AI::AIStrategyFactory::apply_personality(
      defensive, 0.25F, 0.85F, 0.25F);

  EXPECT_LT(aggressive.reactive_attack_size, defensive.reactive_attack_size);
  EXPECT_LT(aggressive.proactive_attack_size, defensive.proactive_attack_size);
  EXPECT_LT(aggressive.reserve_units, defensive.reserve_units);
  EXPECT_LT(aggressive.attack_formation_spacing, defensive.attack_formation_spacing);
  EXPECT_GT(defensive.desired_defense_tower_count,
            aggressive.desired_defense_tower_count);
}

TEST_F(AISystemTest, PersonalityHarassmentControlsHarassForceSizing) {
  auto passive = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Harasser);
  auto active = passive;

  Game::Systems::AI::AIStrategyFactory::apply_personality(passive, 0.5F, 0.5F, 0.2F);
  Game::Systems::AI::AIStrategyFactory::apply_personality(active, 0.5F, 0.5F, 0.9F);

  EXPECT_EQ(passive.harass_units, 0);
  EXPECT_GT(active.harass_units, passive.harass_units);
}

TEST_F(AISystemTest, AIReasonerBuildsBaseAnchorFromUnitClusterWithoutBarracks) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.friendly_units = {
      make_unit(1, 28.0F, 25.0F),
      make_unit(2, 30.0F, 27.0F),
      make_unit(3, 48.0F, 58.0F),
      make_unit(4, 50.0F, 56.0F),
      make_unit(5, 58.0F, 60.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  EXPECT_TRUE(context.has_base_anchor);
  EXPECT_EQ(context.primary_barracks, 0U);
  EXPECT_FLOAT_EQ(context.base_pos_x, 52.0F);
  EXPECT_FLOAT_EQ(context.base_pos_z, 58.0F);
  EXPECT_FLOAT_EQ(context.station.x, 47.0F);
  EXPECT_FLOAT_EQ(context.station.z, 58.0F);
}

TEST_F(AISystemTest, AIReasonerKeepsPrimaryBarracksAnchoredToOriginalBase) {
  Game::Systems::AI::AISnapshot initial_snapshot;
  initial_snapshot.player_id = 3;
  initial_snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 38.0F, 40.0F),
      make_unit(2, 36.0F, 40.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(initial_snapshot, context);
  ASSERT_EQ(context.primary_barracks, 50U);

  Game::Systems::AI::AISnapshot expanded_snapshot;
  expanded_snapshot.player_id = 3;
  expanded_snapshot.friendly_units = {
      make_building(60, 90.0F, 80.0F, Game::Units::SpawnType::Barracks),
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 38.0F, 40.0F),
      make_unit(2, 36.0F, 40.0F),
  };

  Game::Systems::AI::AIReasoner::update_context(expanded_snapshot, context);

  EXPECT_EQ(context.primary_barracks, 50U);
  EXPECT_FLOAT_EQ(context.base_pos_x, 40.0F);
  EXPECT_FLOAT_EQ(context.base_pos_z, 40.0F);
}

TEST_F(
    AISystemTest,
    AIReasonerChoosesExpansionSiteFromEnemyStrategicObjectiveAndIgnoresNeutralBarracks) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_building(60, 35.0F, 36.0F, Game::Units::SpawnType::Home),
      make_building(61, 34.0F, 44.0F, Game::Units::SpawnType::Home),
      make_building(62, 45.0F, 37.0F, Game::Units::SpawnType::Home),
      make_builder(10, 38.0F, 38.0F),
      make_unit(1, 36.0F, 40.0F),
      make_unit(2, 34.0F, 39.0F),
      make_unit(3, 35.0F, 42.0F),
  };

  auto neutral_barracks = make_enemy(201, 52.0F, 40.0F);
  neutral_barracks.is_building = true;
  neutral_barracks.spawn_type = Game::Units::SpawnType::Barracks;
  neutral_barracks.owner_id = Game::Core::NEUTRAL_OWNER_ID;

  auto enemy_base = make_enemy(301, 100.0F, 40.0F);
  enemy_base.is_building = true;
  enemy_base.spawn_type = Game::Units::SpawnType::Barracks;
  enemy_base.owner_id = 7;

  snapshot.strategic_objectives = {neutral_barracks, enemy_base};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Expansionist);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  EXPECT_TRUE(context.has_expansion_site);
  EXPECT_GT(context.expansion_site_x, 60.0F);
  EXPECT_LT(context.expansion_site_x, 80.0F);
  EXPECT_FLOAT_EQ(context.expansion_site_z, 40.0F);
}

TEST_F(AISystemTest, GatherBehaviorUsesUnitAnchorWithoutBarracks) {
  Game::Systems::AI::GatherBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.friendly_units = {make_unit(1, 10.0F, 10.0F)};

  Game::Systems::AI::AIContext context;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.has_base_anchor = true;
  context.station.x = 40.0F;
  context.station.z = 50.0F;

  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.1F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type, Game::Systems::AI::AICommandType::MoveUnits);
  ASSERT_EQ(commands.front().units.size(), 1U);
  EXPECT_EQ(commands.front().units.front(), 1U);
}

TEST_F(AISystemTest, AIReasonerKeepsDefensiveAIInGatheringWhenEnemyIsDistant) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_unit(1, 30.0F, 20.0F),
      make_unit(2, 32.0F, 22.0F),
      make_unit(3, 34.0F, 24.0F),
  };
  snapshot.visible_enemies = {make_enemy(101, 140.0F, 140.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Gathering;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;

  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);

  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Gathering);
}

TEST_F(AISystemTest,
       AttackBehaviorDoesNotAdvanceDefensiveGatheringForceTowardDistantEnemy) {
  Game::Systems::AI::AttackBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.friendly_units = {
      make_unit(1, 30.0F, 20.0F),
      make_unit(2, 32.0F, 22.0F),
      make_unit(3, 34.0F, 24.0F),
  };
  snapshot.visible_enemies = {make_enemy(101, 90.0F, 90.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.total_units = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.6F, commands);

  EXPECT_TRUE(commands.empty());
}

TEST_F(AISystemTest, SepulcherStrategyParsesAliasesAndDisablesEconomyTargets) {
  EXPECT_EQ(Game::Systems::AI::AIStrategyFactory::parse_strategy("sepulcher_defense"),
            Game::Systems::AI::AIStrategy::SepulcherDefense);
  EXPECT_EQ(Game::Systems::AI::AIStrategyFactory::parse_strategy("undead_defense"),
            Game::Systems::AI::AIStrategy::SepulcherDefense);

  const auto config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::SepulcherDefense);
  EXPECT_EQ(config.target_builder_count, 0);
  EXPECT_EQ(config.base_home_target, 0);
  EXPECT_EQ(config.desired_barracks_count, 0);
  EXPECT_EQ(config.desired_defense_tower_count, 0);
  EXPECT_EQ(config.desired_outpost_barracks_count, 0);
  EXPECT_EQ(config.harass_units, 0);
  EXPECT_GT(config.reserve_units, 0);
}

TEST_F(AISystemTest, SnapshotBuilderAddsShrineAndRuinDefenseAnchorsForSepulcherAI) {
  register_sepulcher_nation();
  initialize_world_props({{1, Game::Map::WorldProp::Type::MagicShrine, 12.0F, 14.0F},
                          {2, Game::Map::WorldProp::Type::Ruins, 18.0F, 20.0F},
                          {3, Game::Map::WorldProp::Type::Tent, 2.0F, 3.0F}});

  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "Sepulcher");
  owners.register_owner_with_id(7, Game::Systems::OwnerType::Player, "Enemy");
  (void)add_world_unit(world, 3, 10.0F, 10.0F, 12.0F, true, false);

  const auto snapshot = Game::Systems::AI::AISnapshotBuilder::build(world, 3);

  ASSERT_EQ(snapshot.defense_anchors.size(), 2U);
  EXPECT_FLOAT_EQ(snapshot.defense_anchors[0].pos_x, 12.0F);
  EXPECT_FLOAT_EQ(snapshot.defense_anchors[1].pos_x, 18.0F);
}

TEST_F(AISystemTest, SepulcherReasonerPrefersStructuralShrineAnchorWithoutBarracks) {
  register_sepulcher_nation();

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.friendly_units = {
      make_unit(1, 13.0F, 11.0F),
      make_unit(2, 12.0F, 9.0F),
      make_unit(3, 70.0F, 70.0F),
  };
  snapshot.defense_anchors = {
      make_enemy(901, 12.0F, 10.0F),
      make_enemy(902, 80.0F, 80.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      snapshot, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  EXPECT_TRUE(context.has_base_anchor);
  EXPECT_TRUE(context.anchor_is_structural);
  EXPECT_EQ(context.primary_barracks, 0U);
  EXPECT_FLOAT_EQ(context.base_pos_x, 12.0F);
  EXPECT_FLOAT_EQ(context.base_pos_z, 10.0F);
  EXPECT_FLOAT_EQ(context.station.x, 12.0F);
  EXPECT_FLOAT_EQ(context.station.z, 10.0F);
}

TEST_F(AISystemTest, NoEconomyBehaviorsDoNotRequestProductionBuildersOrExpansion) {
  register_sepulcher_nation();

  Game::Systems::AI::ProductionBehavior production_behavior;
  Game::Systems::AI::BuilderBehavior builder_behavior;
  Game::Systems::AI::ExpandBehavior expand_behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_builder(11, 18.0F, 12.0F),
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 42.0F, 40.0F),
      make_unit(2, 43.0F, 41.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.nation = Game::Systems::NationRegistry::instance().get_nation_for_player(
      context.player_id);
  context.state = Game::Systems::AI::AIState::Expanding;
  context.builder_count = 1;
  context.total_units = 3;
  context.max_troops_per_player = 500;
  context.has_expansion_site = true;

  EXPECT_FALSE(production_behavior.should_execute(snapshot, context));
  EXPECT_FALSE(builder_behavior.should_execute(snapshot, context));
  EXPECT_FALSE(expand_behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  production_behavior.execute(snapshot, context, 2.0F, commands);
  builder_behavior.execute(snapshot, context, 4.0F, commands);
  expand_behavior.execute(snapshot, context, 2.0F, commands);
  EXPECT_TRUE(commands.empty());
}

TEST_F(AISystemTest, EstablishedSepulcherShrinesRaiseOnlyOneDragon) {
  using namespace Game::Systems::AI;
  using Game::Units::SpawnType;
  using Game::Units::TroopType;
  auto& nations = Game::Systems::NationRegistry::instance();
  Game::Systems::initialize_default_content(nations);
  AIContext context;
  context.player_id = 3;
  context.nation = nations.get_nation(Game::Systems::NationID::IronSepulcher);
  ASSERT_NE(context.nation, nullptr);
  AISnapshot snapshot;
  snapshot.sepulcher_expansion_enabled = true;
  snapshot.max_troops_per_player = 360;
  for (int id : {11, 12}) {
    auto shrine = make_building(id, 12.0F, 10.0F, SpawnType::Barracks);
    shrine.production.has_component = true;
    snapshot.friendly_units.push_back(shrine);
  }
  for (int id = 1; id <= 5; ++id) {
    auto unit = make_unit(id, 14.0F, 10.0F);
    unit.spawn_type = SpawnType::SkeletonSwordsman;
    snapshot.friendly_units.push_back(unit);
  }
  const auto dragons_ordered = [&] {
    ProductionBehavior behavior;
    std::vector<AICommand> orders;
    behavior.execute(snapshot, context, 16.0F, orders);
    return std::count_if(orders.begin(), orders.end(), [](const AICommand& order) {
      return order.type == AICommandType::StartProduction &&
             order.product_type == TroopType::IronDragon;
    });
  };
  EXPECT_EQ(dragons_ordered(), 0);
  auto priest = make_unit(6, 14.0F, 10.0F);
  priest.spawn_type = SpawnType::GravePriest;
  snapshot.friendly_units.push_back(priest);
  snapshot.sepulcher_dragon_reserved = true;
  EXPECT_EQ(dragons_ordered(), 0);
  snapshot.sepulcher_dragon_reserved = false;
  EXPECT_EQ(dragons_ordered(), 1);
  snapshot.friendly_units.front().production.queued = {TroopType::IronDragon};
  EXPECT_EQ(dragons_ordered(), 0);
  snapshot.friendly_units.front().production.queued.clear();
  auto dragon = make_unit(7, 14.0F, 10.0F);
  dragon.spawn_type = SpawnType::IronDragon;
  snapshot.friendly_units.push_back(dragon);
  EXPECT_EQ(dragons_ordered(), 0);
}

TEST_F(AISystemTest, SepulcherStateMachineStaysLocalAndReturnsToGathering) {
  register_sepulcher_nation();

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 20.0F;
  snapshot.friendly_units = {
      make_unit(1, 12.0F, 10.0F),
      make_unit(2, 13.0F, 9.0F),
      make_unit(3, 14.0F, 10.0F),
  };
  snapshot.visible_enemies = {make_enemy(101, 60.0F, 60.0F)};
  snapshot.defense_anchors = {make_enemy(901, 12.0F, 10.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::SepulcherDefense);
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Gathering;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;

  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);
  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Gathering);

  context.state = Game::Systems::AI::AIState::Defending;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;
  context.nearby_threat_count = 0;
  context.barracks_under_threat = false;
  context.buildings_under_attack.clear();
  context.last_local_threat_time = 5.0F;

  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);
  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Gathering);
}

TEST_F(AISystemTest, DefensiveAILeavesDefendingWhenOnlyDistantEnemyRemainsVisible) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 20.0F;
  snapshot.friendly_units = {
      make_unit(1, 30.0F, 20.0F),
      make_unit(2, 32.0F, 22.0F),
      make_unit(3, 34.0F, 24.0F),
  };
  snapshot.visible_enemies = {make_enemy(101, 120.0F, 120.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Defending;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Defending;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;
  context.last_local_threat_time = 10.0F;

  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);

  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Gathering);
}

TEST_F(AISystemTest, BuildingAttackMemoryKeepsAIInDefendingState) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 20.0F;
  auto barracks = make_unit(44, 32.0F, 22.0F);
  barracks.is_building = true;
  barracks.spawn_type = Game::Units::SpawnType::Barracks;
  snapshot.friendly_units = {
      make_unit(1, 30.0F, 20.0F),
      make_unit(2, 32.0F, 22.0F),
      make_unit(3, 34.0F, 24.0F),
      barracks,
  };
  snapshot.visible_enemies = {make_enemy(101, 120.0F, 120.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Defending;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);
  context.last_local_threat_time = 5.0F;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Defending;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;
  context.buildings_under_attack[44] = 19.5F;

  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);

  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Defending);
}

TEST_F(AISystemTest, StructuralBaseRequiresArmyAssemblyBeforeProactiveAttack) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 70.0F, 70.0F),
      make_unit(2, 72.0F, 70.0F),
      make_unit(3, 74.0F, 70.0F),
      make_unit(4, 76.0F, 70.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Aggressive);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  EXPECT_TRUE(context.anchor_is_structural);
  EXPECT_LT(context.assembled_unit_count, context.macro_targets.assembly_size);

  context.state = Game::Systems::AI::AIState::Gathering;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;
  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);
  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Gathering);

  snapshot.game_time = 12.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 35.0F, 40.0F),
      make_unit(2, 36.0F, 40.0F),
      make_unit(3, 34.0F, 39.0F),
      make_unit(4, 35.0F, 42.0F),
  };

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  EXPECT_GE(context.assembled_unit_count, context.macro_targets.assembly_size);

  context.state = Game::Systems::AI::AIState::Gathering;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;
  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);
  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Attacking);
}

TEST_F(AISystemTest, AIReasonerTransitionsToExpandingForOutpostPlan) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_building(60, 35.0F, 36.0F, Game::Units::SpawnType::Home),
      make_building(61, 34.0F, 44.0F, Game::Units::SpawnType::Home),
      make_building(62, 45.0F, 37.0F, Game::Units::SpawnType::Home),
      make_builder(10, 38.0F, 38.0F),
      make_unit(1, 36.0F, 40.0F),
      make_unit(2, 34.0F, 39.0F),
      make_unit(3, 35.0F, 42.0F),
  };
  auto enemy_base = make_enemy(301, 100.0F, 40.0F);
  enemy_base.is_building = true;
  enemy_base.spawn_type = Game::Units::SpawnType::Barracks;
  snapshot.strategic_objectives = {enemy_base};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Expansionist);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  EXPECT_TRUE(context.has_expansion_site);
  EXPECT_EQ(context.builder_count, 1);
  EXPECT_EQ(context.outpost_barracks_count, 0);
  EXPECT_EQ(context.outpost_home_count, 0);
  EXPECT_EQ(context.effective_reserve_units, 1);
  EXPECT_GE(context.assembled_unit_count, 3);
  context.state = Game::Systems::AI::AIState::Gathering;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;

  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);

  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Expanding);
}

TEST_F(AISystemTest, AIReasonerKeepsStableReserveAssignmentsAcrossUpdates) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 40.5F, 40.0F),
      make_unit(2, 41.0F, 40.0F),
      make_unit(3, 52.0F, 40.0F),
      make_unit(4, 54.0F, 40.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Balanced);
  context.strategy_config.reserve_units = 2;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_EQ(context.reserve_unit_ids.size(), 2U);
  const auto first_reserve_ids = context.reserve_unit_ids;

  snapshot.game_time = 12.0F;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  EXPECT_EQ(context.reserve_unit_ids, first_reserve_ids);
}

TEST_F(AISystemTest, AIReasonerKeepsStableHarassAssignmentsAcrossUpdates) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 40.5F, 40.0F),
      make_unit(2, 41.0F, 40.0F),
      make_unit(3, 58.0F, 42.0F),
      make_unit(4, 60.0F, 44.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Harasser);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_EQ(context.effective_harass_units, 2);
  ASSERT_EQ(context.harass_unit_ids.size(), 2U);
  const auto first_harass_ids = context.harass_unit_ids;

  snapshot.game_time = 12.0F;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  EXPECT_EQ(context.harass_unit_ids, first_harass_ids);
}

TEST_F(AISystemTest, AIReasonerDoesNotCountHarassUnitsTowardProactiveAttackThreshold) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 15.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 35.0F, 40.0F),
      make_unit(2, 36.0F, 40.0F),
      make_unit(3, 37.0F, 40.0F),
      make_unit(4, 52.0F, 42.0F),
      make_unit(5, 56.0F, 44.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Aggressive);
  context.strategy_config.harass_units = 3;
  context.strategy_config.harassment_range = 60.0F;
  context.strategy_config.reactive_attack_size = 2;
  context.strategy_config.proactive_attack_size = 5;
  context.strategy_config.desired_assembly_size = 5;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Gathering;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;

  ASSERT_EQ(context.effective_harass_units, 3);

  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);

  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Gathering);
}

TEST_F(AISystemTest, AIReasonerUsesExplicitProactiveAttackThreshold) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 35.0F, 40.0F),
      make_unit(2, 36.0F, 40.0F),
      make_unit(3, 34.0F, 39.0F),
      make_unit(4, 35.0F, 42.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Balanced);
  context.strategy_config.desired_assembly_size = 4;
  context.strategy_config.proactive_attack_size = 6;
  context.strategy_config.reserve_units = 0;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Gathering;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;
  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);
  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Gathering);

  context.strategy_config.proactive_attack_size = 4;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  EXPECT_EQ(context.assembled_unit_count, 4);
  EXPECT_EQ(context.macro_targets.assembly_size, 4);
  context.state = Game::Systems::AI::AIState::Gathering;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;
  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);
  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Attacking);
}

} // namespace
