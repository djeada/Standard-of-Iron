#include <QVector3D>

#include <chrono>
#include <cstddef>
#include <gtest/gtest.h>
#include <vector>

#include "game/session/session_context.h"
#include "game/systems/ai_system.h"
#include "game/systems/ai_system/ai_command_applier.h"
#include "game/systems/ai_system/ai_command_filter.h"
#include "game/systems/ai_system/ai_stall_recovery.h"
#include "game/systems/ai_system/ai_utils.h"
#include "game/systems/default_content.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/player_resource_registry.h"
#include "tests/systems/ai_system/ai_system_fixture.h"

namespace {

using TestSupport::AISystemTest;

TEST_F(AISystemTest, ClaimUnitsRefreshesExistingSameTaskAssignments) {
  Game::Systems::AI::AIContext context;
  context.assigned_units[7] = {
      Game::Systems::AI::BehaviorPriority::Normal, 1.0F, "gathering"};

  const auto claimed =
      Game::Systems::AI::claim_units({7},
                                     Game::Systems::AI::BehaviorPriority::Normal,
                                     "gathering",
                                     context,
                                     5.0F,
                                     2.0F);

  ASSERT_EQ(claimed.size(), 1U);
  EXPECT_EQ(claimed.front(), 7U);
  ASSERT_TRUE(context.assigned_units.contains(7));
  EXPECT_FLOAT_EQ(context.assigned_units.at(7).assignment_time, 5.0F);
}

TEST_F(AISystemTest, ARefreshedLowClaimYieldsToAHigherOneOnceItsLockHasRun) {
  Game::Systems::AI::AIContext context;
  for (float t = 0.0F; t <= 3.0F; t += 0.5F) {
    ASSERT_EQ(
        Game::Systems::AI::claim_units(
            {7}, Game::Systems::AI::BehaviorPriority::Low, "gathering", context, t)
            .size(),
        1U);
  }

  const auto stolen = Game::Systems::AI::claim_units(
      {7}, Game::Systems::AI::BehaviorPriority::High, "defending", context, 3.0F);

  ASSERT_EQ(stolen.size(), 1U)
      << "a gather station re-claiming its unit every update reset the lock each "
         "time, so no higher priority could ever take the unit";
  EXPECT_STREQ(context.assigned_units.at(7).assigned_task, "defending");
}

TEST_F(AISystemTest, AFreshLowClaimStillHoldsForItsLock) {
  Game::Systems::AI::AIContext context;
  ASSERT_EQ(
      Game::Systems::AI::claim_units(
          {7}, Game::Systems::AI::BehaviorPriority::Low, "gathering", context, 0.0F)
          .size(),
      1U);

  EXPECT_TRUE(
      Game::Systems::AI::claim_units(
          {7}, Game::Systems::AI::BehaviorPriority::High, "defending", context, 1.0F)
          .empty());
}

TEST_F(AISystemTest, CleanupDeadUnitsRemovesStaleAssignmentsForAliveUnits) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_unit(7, 12.0F, 8.0F)};

  Game::Systems::AI::AIContext context;
  context.assigned_units[7] = {
      Game::Systems::AI::BehaviorPriority::Normal, 1.0F, "attacking"};

  const auto alive =
      Game::Systems::AI::cleanup_dead_units(snapshot, context, snapshot.game_time);

  EXPECT_EQ(alive.size(), 1U);
  EXPECT_TRUE(context.assigned_units.empty());
}

TEST_F(AISystemTest, EntityEngagementRequiresNearbyEnemyNotOldDamage) {
  auto unit = make_unit(7, 10.0F, 10.0F);
  unit.health = 80;

  EXPECT_FALSE(Game::Systems::AI::is_entity_engaged(unit, {}));
  EXPECT_TRUE(
      Game::Systems::AI::is_entity_engaged(unit, {make_enemy(9, 12.0F, 10.0F)}));
}

TEST_F(AISystemTest, CommandFilterKeepsNonDuplicateUnitsInMultiUnitMoveCommands) {
  Game::Systems::AI::AICommandFilter filter;

  Game::Systems::AI::AICommand initial;
  initial.type = Game::Systems::AI::AICommandType::MoveUnits;
  initial.units = {1U, 2U};
  initial.move_target_x = {10.0F, 20.0F};
  initial.move_target_y = {0.0F, 0.0F};
  initial.move_target_z = {10.0F, 20.0F};

  auto first_pass = filter.filter({initial}, 0.0F);
  ASSERT_EQ(first_pass.size(), 1U);

  Game::Systems::AI::AICommand follow_up = initial;
  follow_up.move_target_x = {10.0F, 35.0F};
  follow_up.move_target_z = {10.0F, 35.0F};

  auto second_pass = filter.filter({follow_up}, 1.0F);

  ASSERT_EQ(second_pass.size(), 1U);
  ASSERT_EQ(second_pass.front().units.size(), 1U);
  EXPECT_EQ(second_pass.front().units.front(), 2U);
  ASSERT_EQ(second_pass.front().move_target_x.size(), 1U);
  EXPECT_FLOAT_EQ(second_pass.front().move_target_x.front(), 35.0F);
  EXPECT_FLOAT_EQ(second_pass.front().move_target_z.front(), 35.0F);
}

TEST_F(AISystemTest, CommandFilterForwardsOrdersThatCarryNoUnits) {
  Game::Systems::AI::AICommandFilter filter;

  Game::Systems::AI::AICommand trade;
  trade.type = Game::Systems::AI::AICommandType::TradeResource;
  trade.trade_resource = Game::Systems::ResourceType::Iron;
  trade.trade_is_purchase = true;

  auto forwarded = filter.filter({trade}, 0.0F);

  ASSERT_EQ(forwarded.size(), 1U)
      << "a marketplace order names no unit, so the duplicate filter must let it "
         "through instead of dropping the town's whole gold trade";
  EXPECT_EQ(forwarded.front().type, Game::Systems::AI::AICommandType::TradeResource);
  EXPECT_EQ(forwarded.front().trade_resource, Game::Systems::ResourceType::Iron);

  auto again = filter.filter({trade}, 0.1F);
  EXPECT_EQ(again.size(), 1U) << "a second lot at the same market is not a duplicate";
}

TEST_F(AISystemTest, ApplierWritesPerBaseRallyPointOntoBarracks) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");

  auto* main_barracks = add_world_unit(
      world, 3, 40.0F, 40.0F, 10.0F, true, true, Game::Units::SpawnType::Barracks);
  auto* outpost_barracks = add_world_unit(
      world, 3, 140.0F, 140.0F, 10.0F, true, true, Game::Units::SpawnType::Barracks);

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

  Game::Systems::AI::AICommand main_rally;
  main_rally.type = Game::Systems::AI::AICommandType::SetRallyPoint;
  main_rally.building_id = main_barracks->get_id();
  main_rally.rally_x = 35.0F;
  main_rally.rally_z = 40.0F;

  Game::Systems::AI::AICommand outpost_rally;
  outpost_rally.type = Game::Systems::AI::AICommandType::SetRallyPoint;
  outpost_rally.building_id = outpost_barracks->get_id();
  outpost_rally.rally_x = 135.0F;
  outpost_rally.rally_z = 140.0F;

  Game::Systems::AI::AICommandApplier::apply(world, 3, {main_rally, outpost_rally});

  const auto* main_production =
      main_barracks->get_component<Engine::Core::ProductionComponent>();
  const auto* outpost_production =
      outpost_barracks->get_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(main_production, nullptr);
  ASSERT_NE(outpost_production, nullptr);

  EXPECT_TRUE(main_production->rally_set);
  EXPECT_FLOAT_EQ(main_production->rally_x, 35.0F);
  EXPECT_FLOAT_EQ(main_production->rally_z, 40.0F);

  EXPECT_TRUE(outpost_production->rally_set);
  EXPECT_FLOAT_EQ(outpost_production->rally_x, 135.0F);
  EXPECT_FLOAT_EQ(outpost_production->rally_z, 140.0F);
}

TEST_F(AISystemTest, ApplierIgnoresRallyCommandsForForeignBuildings) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");
  owners.register_owner_with_id(7, Game::Systems::OwnerType::Player, "Enemy");

  auto* enemy_barracks = add_world_unit(
      world, 7, 140.0F, 140.0F, 10.0F, false, true, Game::Units::SpawnType::Barracks);
  (void)enemy_barracks->add_component<Engine::Core::ProductionComponent>();

  Game::Systems::AI::AICommand rally;
  rally.type = Game::Systems::AI::AICommandType::SetRallyPoint;
  rally.building_id = enemy_barracks->get_id();
  rally.rally_x = 135.0F;
  rally.rally_z = 140.0F;

  Game::Systems::AI::AICommandApplier::apply(world, 3, {rally});

  const auto* production =
      enemy_barracks->get_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(production, nullptr);
  EXPECT_FALSE(production->rally_set);
}

TEST_F(AISystemTest, CommandFilterKeepsRallyCommandsThatCarryNoUnits) {
  Game::Systems::AI::AICommandFilter filter;

  Game::Systems::AI::AICommand rally;
  rally.type = Game::Systems::AI::AICommandType::SetRallyPoint;
  rally.building_id = 50;
  rally.rally_x = 35.0F;
  rally.rally_z = 40.0F;

  const auto filtered = filter.filter({rally}, 1.0F);

  ASSERT_EQ(filtered.size(), 1U);
  EXPECT_EQ(filtered.front().type, Game::Systems::AI::AICommandType::SetRallyPoint);
  EXPECT_EQ(filtered.front().building_id, 50U);
}

TEST_F(AISystemTest, OneMoveOwnerPerUnitInABatch) {
  Game::Systems::AI::AICommand detour;
  detour.type = Game::Systems::AI::AICommandType::MoveUnits;
  detour.units = {5U};
  detour.move_target_x = {11.0F};
  detour.move_target_y = {0.0F};
  detour.move_target_z = {12.0F};

  Game::Systems::AI::AICommand muster;
  muster.type = Game::Systems::AI::AICommandType::MoveUnits;
  muster.units = {5U, 6U};
  muster.move_target_x = {40.0F, 41.0F};
  muster.move_target_y = {0.0F, 0.0F};
  muster.move_target_z = {50.0F, 51.0F};

  const auto arbitrated =
      Game::Systems::AI::AICommandFilter::arbitrate_move_ownership({detour, muster});

  ASSERT_EQ(arbitrated.size(), 2U);
  EXPECT_EQ(arbitrated[0].units, (std::vector<Engine::Core::EntityID>{5U}));
  EXPECT_FLOAT_EQ(arbitrated[0].move_target_x.front(), 11.0F);
  EXPECT_EQ(arbitrated[1].units, (std::vector<Engine::Core::EntityID>{6U}));
  ASSERT_EQ(arbitrated[1].move_target_x.size(), 1U);
  EXPECT_FLOAT_EQ(arbitrated[1].move_target_x.front(), 41.0F);
  EXPECT_FLOAT_EQ(arbitrated[1].move_target_z.front(), 51.0F);
}

TEST_F(AISystemTest, ApplierDropsSubjectsAStaleSnapshotNoLongerOwns) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");
  owners.register_owner_with_id(7, Game::Systems::OwnerType::AI, "Rival");

  auto* mine = add_world_unit(world, 3, 10.0F, 10.0F, 10.0F, true);
  auto* theirs = add_world_unit(world, 7, 20.0F, 20.0F, 10.0F, true);
  ASSERT_NE(mine, nullptr);
  ASSERT_NE(theirs, nullptr);
  const auto ghost = theirs->get_id() + 1000U;

  Game::Systems::AI::AICommand move;
  move.type = Game::Systems::AI::AICommandType::MoveUnits;
  move.units = {mine->get_id(), theirs->get_id(), ghost};
  move.move_target_x = {50.0F, 51.0F, 52.0F};
  move.move_target_y = {0.0F, 0.0F, 0.0F};
  move.move_target_z = {50.0F, 51.0F, 52.0F};

  const auto report = Game::Systems::AI::AICommandApplier::apply(world, 3, {move});
  EXPECT_EQ(report.stale_subjects, 2)
      << "a rival's unit and a dead id are not this AI's to steer";

  const auto* rival_movement = theirs->get_component<Engine::Core::MovementComponent>();
  EXPECT_TRUE(rival_movement == nullptr || !rival_movement->is_under_way())
      << "the rival unit must not have been given an order";
}

TEST_F(AISystemTest, ArbitrationGivesAUnitToTheHighestPriorityClaimNotTheFirst) {
  Game::Systems::AI::AICommand muster;
  muster.type = Game::Systems::AI::AICommandType::MoveUnits;
  muster.owner = Game::Systems::AI::BehaviorPriority::Low;
  muster.units = {5U, 6U};
  muster.move_target_x = {40.0F, 41.0F};
  muster.move_target_y = {0.0F, 0.0F};
  muster.move_target_z = {50.0F, 51.0F};

  Game::Systems::AI::AICommand detour;
  detour.type = Game::Systems::AI::AICommandType::MoveUnits;
  detour.owner = Game::Systems::AI::BehaviorPriority::High;
  detour.units = {5U};
  detour.move_target_x = {11.0F};
  detour.move_target_y = {0.0F};
  detour.move_target_z = {12.0F};

  const auto arbitrated =
      Game::Systems::AI::AICommandFilter::arbitrate_move_ownership({muster, detour});

  ASSERT_EQ(arbitrated.size(), 2U);
  EXPECT_EQ(arbitrated[0].units, (std::vector<Engine::Core::EntityID>{6U}))
      << "the low-priority muster keeps only the unit nobody outranked it for";
  EXPECT_FLOAT_EQ(arbitrated[0].move_target_x.front(), 41.0F);
  EXPECT_EQ(arbitrated[1].units, (std::vector<Engine::Core::EntityID>{5U}));
  EXPECT_FLOAT_EQ(arbitrated[1].move_target_x.front(), 11.0F);
}

TEST_F(AISystemTest, ADetourKeepsItsUnitAfterTheStallFlagClears) {
  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 10.0F;
  auto wedged = make_unit(1, 20.0F, 20.0F);
  wedged.movement.has_objective = true;
  wedged.movement.objective_x = 60.0F;
  wedged.movement.objective_z = 20.0F;
  wedged.movement.has_target = true;
  wedged.movement.stalled = true;
  snapshot.friendly_units = {wedged};

  std::vector<Game::Systems::AI::AICommand> commands;
  Game::Systems::AI::update_stall_recovery(snapshot, context, commands);
  ASSERT_EQ(commands.size(), 1U) << "a wedged soldier is given a detour";
  EXPECT_EQ(commands.front().owner, Game::Systems::AI::BehaviorPriority::High);
  EXPECT_TRUE(Game::Systems::AI::is_under_recovery(1U, context, snapshot.game_time));

  snapshot.friendly_units[0].movement.stalled = false;
  snapshot.game_time = 12.0F;
  commands.clear();
  Game::Systems::AI::update_stall_recovery(snapshot, context, commands);
  EXPECT_TRUE(Game::Systems::AI::is_under_recovery(1U, context, snapshot.game_time))
      << "the detour keeps the unit while it is walking it, not only while stalled";

  snapshot.game_time = 10.0F + Game::Systems::AI::k_stall_detour_lifetime + 1.0F;
  commands.clear();
  Game::Systems::AI::update_stall_recovery(snapshot, context, commands);
  EXPECT_FALSE(Game::Systems::AI::is_under_recovery(1U, context, snapshot.game_time))
      << "and lets go once the detour has had its time";
  EXPECT_TRUE(context.stalled_units.empty());
}

TEST_F(AISystemTest, AnUnreachableDetourIsNotIssued) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 121;
  map_def.grid.height = 121;
  map_def.grid.tile_size = 1.0F;
  map_def.coordSystem = Game::Map::CoordSystem::World;
  map_def.rivers.push_back(
      {QVector3D(-60.0F, 0.0F, 0.0F), QVector3D(60.0F, 0.0F, 0.0F), 30.0F});
  Game::Map::TerrainService::instance().initialize(map_def);
  Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);
  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  const QVector3D north(0.0F, 0.0F, -30.0F);
  const QVector3D south(0.0F, 0.0F, 30.0F);
  ASSERT_TRUE(Game::Systems::NavGrid::is_world_position_walkable(north));
  ASSERT_TRUE(Game::Systems::NavGrid::is_world_position_walkable(south));
  ASSERT_FALSE(pathfinder->can_reach(
      Game::Systems::NavGrid::world_to_grid(north.x(), north.z()),
      Game::Systems::NavGrid::world_to_grid(south.x(), south.z())))
      << "the fixture must cut the map in two";

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 10.0F;
  auto wedged = make_unit(1, north.x(), north.z());
  wedged.movement.has_objective = true;
  wedged.movement.objective_x = south.x();
  wedged.movement.objective_z = south.z();
  wedged.movement.has_target = true;
  wedged.movement.stalled = true;
  snapshot.friendly_units = {wedged};

  std::vector<Game::Systems::AI::AICommand> commands;
  Game::Systems::AI::update_stall_recovery(snapshot, context, commands);
  for (const auto& command : commands) {
    for (std::size_t i = 0; i < command.units.size(); ++i) {
      EXPECT_TRUE(pathfinder->can_reach(
          Game::Systems::NavGrid::world_to_grid(north.x(), north.z()),
          Game::Systems::NavGrid::world_to_grid(command.move_target_x[i],
                                                command.move_target_z[i])))
          << "a detour must be somewhere the soldier can actually walk to";
    }
  }
}

TEST_F(AISystemTest, ADecisionThatOverrunsItsWallClockBudgetStillLandsOnItsOwnTick) {
  const auto first_decision_update = [](std::chrono::microseconds budget) {
    auto& owners = Game::Systems::OwnerRegistry::instance();
    owners.clear();
    owners.register_owner_with_id(1, Game::Systems::OwnerType::Player, "Player");
    owners.register_owner_with_id(2, Game::Systems::OwnerType::AI, "Opponent");
    owners.set_owner_team(1, 1);
    owners.set_owner_team(2, 2);
    owners.set_local_player_id(1);

    auto& nations = Game::Systems::NationRegistry::instance();
    nations.clear();
    Game::Systems::initialize_default_content(nations);
    nations.set_player_nation(1, Game::Systems::NationID::RomanRepublic);
    nations.set_player_nation(2, Game::Systems::NationID::Carthage);

    Engine::Core::World world;
    constexpr int k_host = 900;
    for (int index = 0; index < k_host; ++index) {
      const float x = static_cast<float>(index % 30);
      const float z = static_cast<float>(index / 30);
      (void)add_world_unit(world, 2, x, z, 20.0F, true);
      (void)add_world_unit(world, 1, x + 40.0F, z, 20.0F, false);
    }

    Game::Systems::AISystem ai_system(
        Game::Systems::AISystem::Services{.owners = owners, .nations = nations});
    ai_system.reinitialize();
    ai_system.set_update_interval(0.1F);
    ai_system.set_decision_wait_budget(budget);

    int updates = 0;
    while (updates < 400 && ai_system.completed_decision_count() == 0) {
      ai_system.update(&world, 0.1F);
      ++updates;
    }
    return updates;
  };

  const int with_room_to_spare = first_decision_update(std::chrono::seconds{5});
  const int with_no_budget_at_all = first_decision_update(std::chrono::microseconds{0});

  EXPECT_LT(with_room_to_spare, 400);
  EXPECT_EQ(with_room_to_spare, with_no_budget_at_all)
      << "how long the worker took must not decide which update applies its plan";
}

} // namespace
