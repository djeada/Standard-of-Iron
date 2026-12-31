#include <algorithm>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

#include "game/session/session_context.h"
#include "game/systems/ai_system/ai_base_manager.h"
#include "game/systems/ai_system/ai_behavior_registry.h"
#include "game/systems/ai_system/ai_command_applier.h"
#include "game/systems/ai_system/ai_executor.h"
#include "game/systems/ai_system/ai_reasoner.h"
#include "game/systems/ai_system/ai_settlement_frame.h"
#include "game/systems/ai_system/ai_snapshot_builder.h"
#include "game/systems/ai_system/ai_utils.h"
#include "game/systems/ai_system/behaviors/defend_behavior.h"
#include "game/systems/ai_system/behaviors/production_behavior.h"
#include "game/systems/player_resource_registry.h"
#include "tests/systems/ai_system/ai_system_fixture.h"

namespace {

using TestSupport::AISystemTest;

TEST_F(AISystemTest, BaseManagerClustersBuildingsIntoDistinctBases) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(60, 36.0F, 42.0F, Game::Units::SpawnType::Home),
      make_building(61, 44.0F, 38.0F, Game::Units::SpawnType::Home),
      make_barracks(70, 100.0F, 40.0F),
      make_building(71, 104.0F, 42.0F, Game::Units::SpawnType::Home),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  ASSERT_EQ(context.bases.size(), 2U);
  EXPECT_NE(context.bases[0].id, context.bases[1].id);

  const auto* main = Game::Systems::AI::AIBaseManager::main_base(context);
  ASSERT_NE(main, nullptr);
  EXPECT_EQ(main->role, Game::Systems::AI::BaseRole::Main);
  EXPECT_EQ(main->primary_barracks, 50U);
  EXPECT_EQ(main->barracks_count, 1);
  EXPECT_EQ(main->home_count, 2);

  const auto* second =
      Game::Systems::AI::AIBaseManager::base_for_position(context, 100.0F, 40.0F);
  ASSERT_NE(second, nullptr);
  EXPECT_NE(second->id, main->id);
  EXPECT_EQ(second->primary_barracks, 70U);
  EXPECT_NE(second->role, Game::Systems::AI::BaseRole::Main);
}

TEST_F(AISystemTest, BaseManagerSeparatesProductionAndDefensiveResponsibilities) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(60, 36.0F, 42.0F, Game::Units::SpawnType::Home),
      make_barracks(70, 100.0F, 40.0F),
      make_building(80, 40.0F, 100.0F, Game::Units::SpawnType::DefenseTower),
      make_building(81, 44.0F, 104.0F, Game::Units::SpawnType::Home),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  ASSERT_EQ(context.bases.size(), 3U);

  const auto* production =
      Game::Systems::AI::AIBaseManager::base_for_position(context, 100.0F, 40.0F);
  const auto* defensive =
      Game::Systems::AI::AIBaseManager::base_for_position(context, 40.0F, 100.0F);
  ASSERT_NE(production, nullptr);
  ASSERT_NE(defensive, nullptr);

  EXPECT_GT(production->barracks_count, 0);
  EXPECT_EQ(defensive->barracks_count, 0);
  EXPECT_EQ(defensive->role, Game::Systems::AI::BaseRole::Defensive);
  EXPECT_NE(production->role, Game::Systems::AI::BaseRole::Defensive);
}

TEST_F(AISystemTest, ASoldierOnTheOuterSlotOfAWideStationIsStationedNotLeftAtSpawn) {

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 0.0F, 10.0F),
      make_unit(60, 0.0F, 11.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.station.x = 0.0F;
  context.station.z = 22.0F;
  context.macro_targets.assembly_radius = 9.0F;
  context.station.required_radius = 12.0F;

  Game::Systems::AI::update_station_report(snapshot, context);

  EXPECT_EQ(context.station_report.stationed, 1)
      << "a soldier on its outer slot, inside the ground the formation needs, "
         "was not counted at its station";
  EXPECT_EQ(context.station_report.at_spawn, 0)
      << "a soldier the AI stationed was reported as left by its barracks";
}

TEST_F(AISystemTest, BaseManagerKeepsBaseIdentityAcrossUpdates) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_barracks(70, 100.0F, 40.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_EQ(context.bases.size(), 2U);
  const int main_id = context.main_base_id;
  const auto* second_before =
      Game::Systems::AI::AIBaseManager::base_for_position(context, 100.0F, 40.0F);
  ASSERT_NE(second_before, nullptr);
  const int second_id = second_before->id;

  snapshot.game_time = 20.0F;
  snapshot.friendly_units.push_back(
      make_building(71, 103.0F, 41.0F, Game::Units::SpawnType::Home));

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  ASSERT_EQ(context.bases.size(), 2U);
  EXPECT_EQ(context.main_base_id, main_id);
  const auto* second_after =
      Game::Systems::AI::AIBaseManager::base_for_position(context, 101.0F, 40.0F);
  ASSERT_NE(second_after, nullptr);
  EXPECT_EQ(second_after->id, second_id);
}

TEST_F(AISystemTest, ProductionContinuesFromSurvivingBaseWhenMainBaseIsDestroyed) {
  register_economy_nation();
  Game::Systems::AI::ProductionBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(60, 36.0F, 42.0F, Game::Units::SpawnType::Home),
      make_barracks(70, 100.0F, 40.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.max_troops_per_player = 500;

  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      snapshot, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  const auto* main = Game::Systems::AI::AIBaseManager::main_base(context);
  ASSERT_NE(main, nullptr);
  ASSERT_EQ(main->primary_barracks, 50U);
  const int destroyed_base_id = main->id;

  Game::Systems::AI::AISnapshot after_loss;
  after_loss.player_id = 3;
  after_loss.game_time = 25.0F;
  supply_barracks(after_loss);
  after_loss.friendly_units = {make_barracks(70, 100.0F, 40.0F)};

  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      after_loss, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(after_loss, context);

  ASSERT_EQ(context.bases.size(), 1U);
  EXPECT_NE(context.main_base_id, destroyed_base_id);
  EXPECT_EQ(context.primary_barracks, 70U);
  EXPECT_FLOAT_EQ(context.base_pos_x, 100.0F);

  std::vector<Game::Systems::AI::AICommand> commands;
  ASSERT_TRUE(behavior.should_execute(after_loss, context));
  behavior.execute(after_loss, context, 5.0F, commands);

  const auto production_commands = std::count_if(
      commands.begin(), commands.end(), [](const Game::Systems::AI::AICommand& cmd) {
        return cmd.type == Game::Systems::AI::AICommandType::StartProduction;
      });
  EXPECT_EQ(production_commands, 1);
  for (const auto& cmd : commands) {
    if (cmd.type == Game::Systems::AI::AICommandType::StartProduction) {
      EXPECT_EQ(cmd.building_id, 70U);
    }
  }
}

TEST_F(AISystemTest, BaseManagerReleasesAssignmentsOwnedByADestroyedBase) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_barracks(70, 100.0F, 40.0F),
      make_unit(1, 101.0F, 41.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  const auto* outpost =
      Game::Systems::AI::AIBaseManager::base_for_position(context, 100.0F, 40.0F);
  ASSERT_NE(outpost, nullptr);

  const auto claimed =
      Game::Systems::AI::claim_units({1},
                                     Game::Systems::AI::BehaviorPriority::High,
                                     "defending",
                                     context,
                                     snapshot.game_time,
                                     2.0F,
                                     outpost->id);
  ASSERT_EQ(claimed.size(), 1U);
  ASSERT_TRUE(context.assigned_units.contains(1));

  Game::Systems::AI::AISnapshot after_loss;
  after_loss.player_id = 3;
  after_loss.game_time = 12.0F;
  after_loss.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_unit(1, 101.0F, 41.0F),
  };

  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      after_loss, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(after_loss, context);

  EXPECT_EQ(context.reassigned_units_last_update, 1);
  EXPECT_FALSE(context.assigned_units.contains(1));
}

TEST_F(AISystemTest, BaseManagerMigratesStrategicCenterToStrongerForwardBase) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_barracks(70, 100.0F, 40.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  const auto* main = Game::Systems::AI::AIBaseManager::main_base(context);
  ASSERT_NE(main, nullptr);
  ASSERT_EQ(main->primary_barracks, 50U);

  snapshot.game_time = 40.0F;
  snapshot.friendly_units.push_back(make_barracks(71, 104.0F, 42.0F));
  snapshot.friendly_units.push_back(
      make_building(72, 96.0F, 44.0F, Game::Units::SpawnType::Home));
  snapshot.friendly_units.push_back(
      make_building(73, 103.0F, 36.0F, Game::Units::SpawnType::Home));

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  const auto* migrated = Game::Systems::AI::AIBaseManager::main_base(context);
  ASSERT_NE(migrated, nullptr);
  EXPECT_EQ(migrated->primary_barracks, 70U);
  EXPECT_EQ(context.primary_barracks, 70U);
  EXPECT_FLOAT_EQ(context.base_pos_x, 100.0F);
}

TEST_F(AISystemTest, HomeIsTheCampTheCommanderHoldsEvenIfAnotherIsLarger) {
  auto commander = make_unit(1, 48.0F, 44.0F);
  commander.is_commander = true;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_barracks(70, 200.0F, 40.0F),
      make_building(71, 196.0F, 44.0F, Game::Units::SpawnType::Home),
      make_building(72, 203.0F, 36.0F, Game::Units::SpawnType::Home),
      make_building(73, 206.0F, 44.0F, Game::Units::SpawnType::DefenseTower),
      commander,
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  for (const float now : {10.0F, 12.0F}) {
    snapshot.game_time = now;
    Game::Systems::AI::AIReasoner::update_context(snapshot, context);
    const auto* home = Game::Systems::AI::AIBaseManager::main_base(context);
    ASSERT_NE(home, nullptr);
    EXPECT_EQ(home->primary_barracks, 50U) << "at " << now;
  }

  snapshot.game_time = 14.0F;
  snapshot.friendly_units.pop_back();
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  const auto* heaviest = Game::Systems::AI::AIBaseManager::main_base(context);
  ASSERT_NE(heaviest, nullptr);
  EXPECT_EQ(heaviest->primary_barracks, 70U) << "weight decides once nobody holds it";
}

TEST_F(AISystemTest, IsolatedBaseKeepsOwnRallyAndReportsItsOwnThreat) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(60, 36.0F, 42.0F, Game::Units::SpawnType::Home),
      make_barracks(70, 140.0F, 140.0F),
  };
  snapshot.visible_enemies = {make_enemy(200, 142.0F, 141.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  const auto* isolated =
      Game::Systems::AI::AIBaseManager::base_for_position(context, 140.0F, 140.0F);
  const auto* main = Game::Systems::AI::AIBaseManager::main_base(context);
  ASSERT_NE(isolated, nullptr);
  ASSERT_NE(main, nullptr);

  EXPECT_TRUE(isolated->under_threat);
  EXPECT_FALSE(main->under_threat);
  EXPECT_FLOAT_EQ(isolated->rally_x, 135.0F);
  EXPECT_FLOAT_EQ(isolated->rally_z, 140.0F);
  EXPECT_FLOAT_EQ(main->rally_x, 35.0F);
  EXPECT_FLOAT_EQ(isolated->last_threat_time, 10.0F);
}

TEST_F(AISystemTest, DefendBehaviorDefendsThreatenedSecondaryBase) {
  Game::Systems::AI::DefendBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_barracks(70, 140.0F, 140.0F),
      make_unit(1, 60.0F, 60.0F),
      make_unit(2, 62.0F, 62.0F),
  };
  snapshot.visible_enemies = {make_enemy(200, 145.0F, 142.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Defending;

  const auto* threatened =
      Game::Systems::AI::AIBaseManager::base_for_position(context, 140.0F, 140.0F);
  ASSERT_NE(threatened, nullptr);
  ASSERT_TRUE(threatened->under_threat);

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  ASSERT_FALSE(commands.empty());
  const auto& response = commands.front();
  EXPECT_EQ(response.type, Game::Systems::AI::AICommandType::AttackTarget);
  EXPECT_EQ(response.target_id, 200U);
  ASSERT_FALSE(response.units.empty());

  for (const auto unit_id : response.units) {
    ASSERT_TRUE(context.assigned_units.contains(unit_id));
    EXPECT_EQ(context.assigned_units[unit_id].base_id, threatened->id);
  }
}

TEST_F(AISystemTest, PipelineKeepsSecondBaseProducingAfterMainBaseIsDestroyed) {
  register_economy_nation();

  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");

  auto* main_barracks = add_world_unit(
      world, 3, 40.0F, 40.0F, 20.0F, true, true, Game::Units::SpawnType::Barracks);
  auto* main_home = add_world_unit(
      world, 3, 36.0F, 42.0F, 20.0F, true, true, Game::Units::SpawnType::Home);
  auto* outpost_barracks = add_world_unit(
      world, 3, 100.0F, 40.0F, 20.0F, true, true, Game::Units::SpawnType::Barracks);

  auto& economy = Game::Session::session_for(world).economy();
  economy.ensure_owner(3);
  for (const auto type : Game::Systems::k_all_resource_types) {
    economy.set(3, type, 500);
  }
  for (auto* barracks : {main_barracks, outpost_barracks}) {
    auto* production = barracks->add_component<Engine::Core::ProductionComponent>();
    ASSERT_NE(production, nullptr);
    production->max_units = 280;
    production->manpower_available = 280;
  }

  Game::Systems::AI::AIBehaviorRegistry registry;
  registry.register_behavior(std::make_unique<Game::Systems::AI::ProductionBehavior>());

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.nation = Game::Systems::NationRegistry::instance().get_nation_for_player(3);
  context.max_troops_per_player = 500;

  auto run_pipeline = [&](float delta_time) {
    const auto snapshot = Game::Systems::AI::AISnapshotBuilder::build(world, 3);
    Game::Systems::AI::AIReasoner::update_context(snapshot, context);
    std::vector<Game::Systems::AI::AICommand> commands;
    Game::Systems::AI::AIExecutor::run(
        snapshot, context, delta_time, registry, commands);
    Game::Systems::AI::AICommandApplier::apply(world, 3, commands);
    return commands;
  };

  const auto first_commands = run_pipeline(5.0F);

  ASSERT_EQ(context.bases.size(), 2U);
  EXPECT_EQ(context.primary_barracks, main_barracks->get_id());

  const auto* main_production =
      main_barracks->get_component<Engine::Core::ProductionComponent>();
  const auto* outpost_production =
      outpost_barracks->get_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(main_production, nullptr);
  ASSERT_NE(outpost_production, nullptr);
  EXPECT_TRUE(main_production->rally_set);
  EXPECT_TRUE(outpost_production->rally_set);
  EXPECT_FLOAT_EQ(main_production->rally_x, 35.0F);
  EXPECT_FLOAT_EQ(outpost_production->rally_x, 95.0F);

  const auto produced_for_outpost = std::count_if(
      first_commands.begin(),
      first_commands.end(),
      [&](const Game::Systems::AI::AICommand& cmd) {
        return cmd.type == Game::Systems::AI::AICommandType::StartProduction &&
               cmd.building_id == outpost_barracks->get_id();
      });
  EXPECT_EQ(produced_for_outpost, 1);

  const auto destroyed_base_id = context.main_base_id;
  world.destroy_entity(main_barracks->get_id());
  world.destroy_entity(main_home->get_id());

  const auto second_commands = run_pipeline(5.0F);

  ASSERT_EQ(context.bases.size(), 1U);
  EXPECT_NE(context.main_base_id, destroyed_base_id);
  EXPECT_EQ(context.primary_barracks, outpost_barracks->get_id());
  EXPECT_EQ(context.bases.front().role, Game::Systems::AI::BaseRole::Main);

  const auto still_producing = std::count_if(
      second_commands.begin(),
      second_commands.end(),
      [&](const Game::Systems::AI::AICommand& cmd) {
        return cmd.type == Game::Systems::AI::AICommandType::StartProduction &&
               cmd.building_id == outpost_barracks->get_id();
      });
  EXPECT_EQ(still_producing, 1);
}

TEST_F(AISystemTest, EnemyBuildingsNearABaseAreNotCountedAsThreats) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_barracks(50, 40.0F, 40.0F),
                             make_unit(1, 38.0F, 40.0F)};
  snapshot.visible_enemies = {make_enemy_building(200, 55.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  EXPECT_EQ(context.nearby_threat_count, 0);
  EXPECT_FALSE(context.barracks_under_threat);
  EXPECT_FALSE(context.any_base_under_threat);
}

TEST_F(AISystemTest, HomesWithoutBarracksStillAnchorTheBase) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Home),
      make_building(51, 46.0F, 40.0F, Game::Units::SpawnType::Home),
      make_unit(1, 80.0F, 80.0F),
      make_unit(2, 82.0F, 82.0F),
      make_unit(3, 84.0F, 84.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  EXPECT_TRUE(context.has_base_anchor);
  EXPECT_TRUE(context.anchor_is_structural);
  EXPECT_EQ(context.primary_barracks, 0U);
  EXPECT_NEAR(context.base_pos_x, 43.0F, 0.01F);
  EXPECT_NEAR(context.base_pos_z, 40.0F, 0.01F);
}

} // namespace
