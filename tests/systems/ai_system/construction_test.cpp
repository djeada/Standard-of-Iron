#include <QVector2D>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <vector>

#include "game/systems/ai_system/ai_base_manager.h"
#include "game/systems/ai_system/ai_doctrine_catalog.h"
#include "game/systems/ai_system/ai_reasoner.h"
#include "game/systems/ai_system/ai_settlement_frame.h"
#include "game/systems/ai_system/ai_strategy.h"
#include "game/systems/ai_system/behaviors/builder_affordability.h"
#include "game/systems/ai_system/behaviors/builder_behavior.h"
#include "game/systems/ai_system/behaviors/builder_catalog.h"
#include "game/systems/ai_system/behaviors/builder_ledger.h"
#include "game/systems/ai_system/behaviors/builder_orders.h"
#include "game/systems/ai_system/behaviors/builder_site_geometry.h"
#include "game/systems/ai_system/behaviors/builder_site_planner.h"
#include "game/systems/ai_system/behaviors/builder_town_plan.h"
#include "game/systems/economy/build_site.h"
#include "game/systems/harvest_yields.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "tests/systems/ai_system/ai_system_fixture.h"

namespace {

using TestSupport::AISystemTest;

TEST_F(AISystemTest, BuilderBehaviorRequestsBarracksWhenNoneExist) {
  Game::Systems::AI::BuilderBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 5.0F;
  snapshot.friendly_units = {make_builder(11, 18.0F, 12.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.builder_count = 1;
  context.home_count = 2;
  context.defense_tower_count = 1;
  context.barracks_count = 0;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 55.0F;

  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.1F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type,
            Game::Systems::AI::AICommandType::StartBuilderConstruction);
  ASSERT_NE(commands.front().construction_type, nullptr);
  EXPECT_STREQ(commands.front().construction_type, "barracks");
}

TEST_F(AISystemTest, BuilderBehaviorHarvestsMissingStoneBeforeConstruction) {
  Game::Systems::AI::BuilderBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 5.0F;
  snapshot.friendly_units = {make_builder(11, 18.0F, 12.0F)};
  snapshot.has_resource_snapshot = true;
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 100);
  snapshot.resources.set(Game::Systems::ResourceType::Stone, 10);
  snapshot.resource_nodes.push_back(
      {77, Game::Map::WorldProp::Type::Boulder, 22.0F, 14.0F, false});

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.builder_count = 1;
  context.home_count = 2;
  context.defense_tower_count = 1;
  context.barracks_count = 0;
  context.base_pos_x = 20.0F;
  context.base_pos_z = 15.0F;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.1F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type,
            Game::Systems::AI::AICommandType::StartBuilderHarvest);
  EXPECT_STREQ(commands.front().construction_type, "collect_stone");
  EXPECT_EQ(commands.front().resource_target_id, 77U);
}

TEST_F(AISystemTest, BuilderBehaviorUsesStrategyDrivenBarracksTargets) {
  Game::Systems::AI::BuilderBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 5.0F;
  snapshot.friendly_units = {make_builder(11, 18.0F, 12.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.builder_count = 1;
  context.home_count = 3;
  context.defense_tower_count = 1;
  context.barracks_count = 1;
  context.marketplace_count = 1;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 55.0F;
  context.macro_targets.home_count = 3;
  context.macro_targets.defense_tower_count = 1;
  context.macro_targets.barracks_count = 3;

  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.1F, commands);

  ASSERT_EQ(commands.size(), 1U);
  ASSERT_NE(commands.front().construction_type, nullptr);
  EXPECT_STREQ(commands.front().construction_type, "barracks");
}

TEST_F(AISystemTest, BuilderBehaviorUsesExpansionSiteForOutpostBarracks) {
  Game::Systems::AI::BuilderBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 8.0F;
  snapshot.friendly_units = {make_builder(11, 78.0F, 58.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Expanding;
  context.builder_count = 1;
  context.home_count = 3;
  context.barracks_count = 1;
  context.has_expansion_site = true;
  context.expansion_site_x = 80.0F;
  context.expansion_site_z = 60.0F;
  context.strategy_config.base_home_target = 3;
  context.strategy_config.desired_outpost_barracks_count = 1;
  context.outpost_barracks_count = 0;

  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.1F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type,
            Game::Systems::AI::AICommandType::StartBuilderConstruction);
  ASSERT_NE(commands.front().construction_type, nullptr);
  EXPECT_STREQ(commands.front().construction_type, "barracks");
  EXPECT_FLOAT_EQ(commands.front().construction_site_x, 80.0F);
  EXPECT_FLOAT_EQ(commands.front().construction_site_z, 60.0F);
}

TEST_F(AISystemTest, BuilderBehaviorSkipsDuplicateExpansionConstructionWhilePending) {
  Game::Systems::AI::BuilderBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 8.0F;
  snapshot.friendly_units = {make_builder(11, 78.0F, 58.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Expanding;
  context.builder_count = 1;
  context.home_count = 3;
  context.barracks_count = 1;
  context.has_expansion_site = true;
  context.expansion_site_x = 80.0F;
  context.expansion_site_z = 60.0F;
  context.expansion_construction_pending = true;
  context.strategy_config.base_home_target = 3;
  context.strategy_config.desired_outpost_barracks_count = 1;
  context.outpost_barracks_count = 0;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.1F, commands);

  for (const auto& command : commands) {
    if (command.type != Game::Systems::AI::AICommandType::StartBuilderConstruction) {
      continue;
    }
    EXPECT_FALSE(command.construction_site_x == 80.0F &&
                 command.construction_site_z == 60.0F)
        << "a second outpost was ordered on top of the one already being raised";
  }
}

void split_map_with_a_river() {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 121;
  map_def.grid.height = 121;
  map_def.grid.tile_size = 1.0F;
  map_def.coordSystem = Game::Map::CoordSystem::World;
  map_def.rivers.push_back(
      {QVector3D(0.0F, 0.0F, -60.0F), QVector3D(0.0F, 0.0F, 60.0F), 8.0F});
  Game::Map::TerrainService::instance().initialize(map_def);
  Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);
  if (auto* pathfinder = Game::Systems::NavGrid::get_pathfinder()) {
    pathfinder->update_navigation_grid();
  }
}

TEST_F(AISystemTest, BuildersAreNotSentToASiteAcrossAnImpassableRiver) {
  split_map_with_a_river();
  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  const QVector3D west(-30.0F, 0.0F, 10.0F);
  const QVector3D east(30.0F, 0.0F, 10.0F);
  ASSERT_TRUE(Game::Systems::NavGrid::is_world_position_walkable(west));
  ASSERT_TRUE(Game::Systems::NavGrid::is_world_position_walkable(east));
  ASSERT_FALSE(
      pathfinder->can_reach(Game::Systems::NavGrid::world_to_grid(west.x(), west.z()),
                            Game::Systems::NavGrid::world_to_grid(east.x(), east.z())))
      << "the fixture must cut the map in two";

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.friendly_units = {make_builder(11, -30.0F, 0.0F)};

  EXPECT_TRUE(
      Game::Systems::AI::builders_can_reach_site(snapshot, "home", west.x(), west.z()));
  EXPECT_FALSE(
      Game::Systems::AI::builders_can_reach_site(snapshot, "home", east.x(), east.z()))
      << "a house ordered on the far bank can never be walked to";
  EXPECT_TRUE(Game::Systems::AI::builders_can_reach_site(
      snapshot, "wall_segment", east.x(), east.z()))
      << "walls are raised by the wall-network builders, not by the approach walk";

  snapshot.friendly_units.clear();
  EXPECT_TRUE(
      Game::Systems::AI::builders_can_reach_site(snapshot, "home", east.x(), east.z()))
      << "with no builder to judge from there is nothing to veto";
}

TEST_F(AISystemTest, TheSitePlannerSkipsASlotTheBuildersCannotWalkTo) {
  split_map_with_a_river();
  const QVector3D builder_spot(-30.0F, 0.0F, 0.0F);
  const QVector3D first_field(18.0F, 0.0F, 14.0F);
  ASSERT_EQ(Game::Systems::site_access_on_foot(
                builder_spot.x(), builder_spot.z(), first_field.x(), first_field.z()),
            Game::Systems::SiteAccess::CutOff)
      << "the fixture must put the second field slot across the river";

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_builder(11, builder_spot.x(), builder_spot.z())};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.base_pos_x = 0.0F;
  context.base_pos_z = 0.0F;

  const Game::Systems::AI::ConstructionLedger ledger;
  int counter = 1;
  const auto site = Game::Systems::AI::find_free_site(
      snapshot, context, ledger, Game::Systems::AI::BUILDING_TYPE_FARM, counter);

  ASSERT_TRUE(site.resolved);
  EXPECT_LT(site.x, 0.0F)
      << "the planner picked the field slot on the far side of the river";
  EXPECT_TRUE(Game::Systems::AI::builders_can_reach_site(
      snapshot, Game::Systems::AI::BUILDING_TYPE_FARM, site.x, site.z));
}

TEST_F(AISystemTest, TheSitePlannerDoesNotRetryASiteThatWasAbandonedAsUnreachable) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_builder(11, 0.0F, 0.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.base_pos_x = 0.0F;
  context.base_pos_z = 0.0F;

  Game::Systems::AI::ConstructionLedger ledger;
  int counter = 0;
  const auto first = Game::Systems::AI::find_free_site(
      snapshot, context, ledger, Game::Systems::AI::BUILDING_TYPE_FARM, counter);
  ASSERT_TRUE(first.resolved);

  ledger.note_site_order(first.x, first.z, -1, snapshot.game_time);
  ledger.note_unreachable_site(
      first.x + 3.0F, first.z - 2.0F, snapshot.game_time + 20.0F);

  snapshot.game_time = 40.0F;
  counter = 0;
  const auto again = Game::Systems::AI::find_free_site(
      snapshot, context, ledger, Game::Systems::AI::BUILDING_TYPE_FARM, counter);
  ASSERT_TRUE(again.resolved);
  EXPECT_GT(std::hypot(again.x - first.x, again.z - first.z), 4.0F)
      << "the planner picked the slot its builders had just given up on";

  snapshot.game_time = 700.0F;
  counter = 0;
  const auto later = Game::Systems::AI::find_free_site(
      snapshot, context, ledger, Game::Systems::AI::BUILDING_TYPE_FARM, counter);
  ASSERT_TRUE(later.resolved);
  EXPECT_FLOAT_EQ(later.x, first.x)
      << "the memory of an abandoned slot must fade so the ground can be retried";
  EXPECT_FLOAT_EQ(later.z, first.z);
}

TEST_F(AISystemTest, OneAbandonedWallLinkLeavesItsNeighboursAvailable) {
  using namespace Game::Systems::AI;
  ConstructionLedger ledger;
  ledger.note_site_order(40.0F, 40.0F, 3, 5.0F, true);
  ledger.note_unreachable_site(40.0F, 40.0F, 50.0F);
  AISnapshot snapshot;
  snapshot.game_time = 60.0F;
  EXPECT_FALSE(
      site_is_workable(snapshot, ledger, BUILDING_TYPE_WALL_SEGMENT, 40.0F, 40.0F));
  EXPECT_TRUE(
      site_is_workable(snapshot, ledger, BUILDING_TYPE_WALL_SEGMENT, 42.0F, 40.0F));
  EXPECT_FALSE(site_is_workable(snapshot, ledger, BUILDING_TYPE_HOME, 42.0F, 40.0F));
  EXPECT_FALSE(ledger.blocked_plan_slots_at(60.0F).empty());
  EXPECT_TRUE(ledger.blocked_plan_slots_at(150.0F).empty());
  EXPECT_FALSE(ledger.site_was_abandoned(40.0F, 40.0F, 150.0F, true));
}

TEST_F(AISystemTest, TheLedgerBlocksThePlanSlotOfAnAbandonedSiteForAWhile) {
  Game::Systems::AI::ConstructionLedger ledger;
  ledger.note_site_order(40.0F, 40.0F, 3, 5.0F);
  ledger.note_unreachable_site(46.0F, 44.0F, 50.0F);

  EXPECT_TRUE(ledger.site_was_abandoned(40.0F, 40.0F, 60.0F))
      << "the ordered slot, not only the nudged spot the crew walked to, is remembered";
  EXPECT_TRUE(ledger.site_was_abandoned(46.0F, 44.0F, 60.0F));
  EXPECT_FALSE(ledger.site_was_abandoned(80.0F, 80.0F, 60.0F));

  const auto blocked = ledger.blocked_plan_slots_at(60.0F);
  EXPECT_NE(std::find(blocked.begin(), blocked.end(), 3), blocked.end());

  ledger.note_unreachable_site(46.5F, 44.0F, 55.0F);
  EXPECT_EQ(ledger.blocked_plan_slots_at(60.0F).size(), 1U)
      << "every crew of one abandoned site reports it; that is still one site";

  EXPECT_FALSE(ledger.site_was_abandoned(40.0F, 40.0F, 5000.0F));
  EXPECT_TRUE(ledger.blocked_plan_slots_at(5000.0F).empty());
}

TEST_F(AISystemTest, BuilderBehaviorDoesNotReorderAnOutpostItsBuildersGaveUpOn) {
  Game::Systems::AI::AIContext fresh;
  fresh.player_id = 3;
  fresh.state = Game::Systems::AI::AIState::Expanding;
  fresh.builder_count = 1;
  fresh.home_count = 3;
  fresh.barracks_count = 1;
  fresh.has_expansion_site = true;
  fresh.expansion_site_x = 80.0F;
  fresh.expansion_site_z = 60.0F;
  fresh.strategy_config.base_home_target = 3;
  fresh.strategy_config.desired_outpost_barracks_count = 1;
  fresh.outpost_barracks_count = 0;

  const auto ordered_at_the_outpost =
      [](const std::vector<Game::Systems::AI::AICommand>& commands) {
        return std::any_of(
            commands.begin(),
            commands.end(),
            [](const Game::Systems::AI::AICommand& command) {
              return command.type ==
                         Game::Systems::AI::AICommandType::StartBuilderConstruction &&
                     std::hypot(command.construction_site_x - 80.0F,
                                command.construction_site_z - 60.0F) < 4.0F;
            });
      };

  Game::Systems::AI::BuilderBehavior behavior;
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 8.0F;
  snapshot.friendly_units = {make_builder(11, 78.0F, 58.0F)};

  auto context = fresh;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.1F, commands);
  ASSERT_TRUE(ordered_at_the_outpost(commands)) << "the fixture must order the outpost";

  auto gave_up = make_builder(11, 78.0F, 58.0F);
  gave_up.builder_production.gave_up_site_unreachable = true;
  gave_up.builder_production.construction_site_x = 80.0F;
  gave_up.builder_production.construction_site_z = 60.0F;
  snapshot.game_time = 40.0F;
  snapshot.friendly_units = {gave_up};

  context = fresh;
  commands.clear();
  behavior.execute(snapshot, context, 3.1F, commands);

  snapshot.game_time = 50.0F;
  snapshot.friendly_units = {make_builder(11, 78.0F, 58.0F)};
  context = fresh;
  commands.clear();
  behavior.execute(snapshot, context, 3.1F, commands);
  EXPECT_FALSE(ordered_at_the_outpost(commands))
      << "the planner paid for, abandoned and re-ordered the same unreachable outpost";
}

TEST_F(AISystemTest, BuilderBehaviorDoesNotOrderAnOutpostAcrossAnImpassableRiver) {
  split_map_with_a_river();

  Game::Systems::AI::BuilderBehavior behavior;
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 8.0F;
  snapshot.friendly_units = {make_builder(11, -30.0F, 0.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Expanding;
  context.builder_count = 1;
  context.home_count = 3;
  context.barracks_count = 1;
  context.has_base_anchor = true;
  context.base_pos_x = -30.0F;
  context.base_pos_z = 0.0F;
  context.has_expansion_site = true;
  context.expansion_site_x = 30.0F;
  context.expansion_site_z = 10.0F;
  context.strategy_config.base_home_target = 3;
  context.strategy_config.desired_outpost_barracks_count = 1;
  context.outpost_barracks_count = 0;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.1F, commands);

  for (const auto& command : commands) {
    if (command.type != Game::Systems::AI::AICommandType::StartBuilderConstruction) {
      continue;
    }
    EXPECT_LT(command.construction_site_x, 0.0F)
        << "an order was sent to a site no builder can walk to";
  }
}

TEST_F(AISystemTest, BuilderBehaviorFortifiesThreatenedSecondaryBase) {
  Game::Systems::AI::BuilderBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(60, 36.0F, 42.0F, Game::Units::SpawnType::Home),
      make_building(61, 44.0F, 38.0F, Game::Units::SpawnType::Home),
      make_barracks(70, 140.0F, 140.0F),
      make_builder(11, 120.0F, 120.0F),
  };
  snapshot.visible_enemies = {make_enemy(200, 145.0F, 142.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_EQ(context.builder_count, 1);

  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 4.0F, commands);

  ASSERT_EQ(commands.size(), 1U);
  const auto& command = commands.front();
  EXPECT_EQ(command.type, Game::Systems::AI::AICommandType::StartBuilderConstruction);
  ASSERT_NE(command.construction_type, nullptr);
  EXPECT_STREQ(command.construction_type, "defense_tower");

  const float dx = command.construction_site_x - 140.0F;
  const float dz = command.construction_site_z - 140.0F;
  EXPECT_LE(std::sqrt((dx * dx) + (dz * dz)), 20.0F)
      << "the tower must be raised beside the threatened outpost";
  EXPECT_FALSE(command.construction_site_x == 140.0F &&
               command.construction_site_z == 140.0F)
      << "the tower must not be sited on top of the outpost barracks, which would "
         "have the order refused every tick";
}

TEST_F(AISystemTest, BuilderBehaviorDividesOneWorkSquadIntoSeveralParties) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;

  auto builders = make_builder(11, 40.0F, 40.0F);
  builders.squad_strength = 12;
  builders.squad_establishment = 12;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(60, 36.0F, 42.0F, Game::Units::SpawnType::Home),
      make_building(61, 44.0F, 38.0F, Game::Units::SpawnType::Home),
      builders,
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  Game::Systems::AI::BuilderBehavior behavior;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 4.0F, commands);

  const auto divide = std::find_if(
      commands.begin(), commands.end(), [](const Game::Systems::AI::AICommand& cmd) {
        return cmd.type == Game::Systems::AI::AICommandType::DivideSquads;
      });
  ASSERT_NE(divide, commands.end())
      << "one twelve-strong work squad cannot cover a town's jobs at once";
  ASSERT_EQ(divide->units.size(), 1U);
  EXPECT_EQ(divide->units.front(), 11U);
}

TEST_F(AISystemTest, TheConstructionLedgerDefersEachBuildingOnItsOwnClock) {
  Game::Systems::AI::ConstructionLedger ledger;
  ledger.defer("ram", 60.0F);
  ledger.defer("barracks", 61.0F);

  EXPECT_TRUE(ledger.is_deferred("ram", 10.0F))
      << "deferring the barracks gave the ram its turn back";
  EXPECT_TRUE(ledger.is_deferred("barracks", 10.0F));
  EXPECT_FALSE(ledger.is_deferred("farm", 10.0F));
  EXPECT_FALSE(ledger.is_deferred("ram", 60.5F));
}

TEST_F(AISystemTest, ForwardPlanAbandonsOutpostSiteAfterRepeatedFailures) {
  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Expansionist);

  auto build_snapshot = [](float game_time) {
    Game::Systems::AI::AISnapshot snapshot;
    snapshot.player_id = 3;
    snapshot.game_time = game_time;
    snapshot.friendly_units = {
        make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
        make_building(60, 35.0F, 36.0F, Game::Units::SpawnType::Home),
        make_building(61, 34.0F, 44.0F, Game::Units::SpawnType::Home),
        make_building(62, 45.0F, 37.0F, Game::Units::SpawnType::Home),
        make_builder(10, 38.0F, 38.0F),
    };
    auto enemy_base = make_enemy(301, 140.0F, 40.0F);
    enemy_base.is_building = true;
    enemy_base.spawn_type = Game::Units::SpawnType::Barracks;
    snapshot.strategic_objectives = {enemy_base};
    return snapshot;
  };

  auto snapshot = build_snapshot(10.0F);
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_TRUE(context.has_expansion_site);
  const float first_site_x = context.expansion_site_x;
  const float first_site_z = context.expansion_site_z;

  float now = 10.0F;
  for (int attempt = 0;
       attempt < Game::Systems::AI::AIBaseManager::k_max_outpost_failures;
       ++attempt) {
    Game::Systems::AI::AIBaseManager::note_expansion_order(
        context, now, context.expansion_site_x, context.expansion_site_z);
    now += Game::Systems::AI::AIBaseManager::k_outpost_attempt_timeout + 1.0F;
    auto later = build_snapshot(now);
    Game::Systems::AI::AIReasoner::update_context(later, context);
  }

  EXPECT_EQ(context.forward_plan.abandoned_count, 1);
  ASSERT_EQ(context.abandoned_expansion_sites.size(), 1U);
  EXPECT_FLOAT_EQ(context.abandoned_expansion_sites.front().x, first_site_x);
  EXPECT_TRUE(Game::Systems::AI::AIBaseManager::site_is_abandoned(
      context, first_site_x, first_site_z, now));

  auto next = build_snapshot(now + 1.0F);
  Game::Systems::AI::AIReasoner::update_context(next, context);

  ASSERT_TRUE(context.has_expansion_site);
  EXPECT_FALSE(Game::Systems::AI::AIBaseManager::site_is_abandoned(
      context, context.expansion_site_x, context.expansion_site_z, now + 1.0F));
  EXPECT_GT(std::abs(context.expansion_site_z - first_site_z), 1.0F);
}

TEST_F(AISystemTest, ForwardPlanKeepsSiteWhileConstructionIsStillPending) {
  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Expansionist);

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_building(60, 35.0F, 36.0F, Game::Units::SpawnType::Home),
      make_building(61, 34.0F, 44.0F, Game::Units::SpawnType::Home),
      make_building(62, 45.0F, 37.0F, Game::Units::SpawnType::Home),
      make_builder(10, 38.0F, 38.0F),
  };
  auto enemy_base = make_enemy(301, 140.0F, 40.0F);
  enemy_base.is_building = true;
  enemy_base.spawn_type = Game::Units::SpawnType::Barracks;
  snapshot.strategic_objectives = {enemy_base};

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_TRUE(context.has_expansion_site);

  Game::Systems::AI::AIBaseManager::note_expansion_order(
      context, 10.0F, context.expansion_site_x, context.expansion_site_z);

  snapshot.game_time =
      10.0F + Game::Systems::AI::AIBaseManager::k_outpost_attempt_timeout + 5.0F;
  snapshot.friendly_units[4].builder_production.has_construction_site = true;
  snapshot.friendly_units[4].builder_production.construction_site_x =
      context.expansion_site_x;
  snapshot.friendly_units[4].builder_production.construction_site_z =
      context.expansion_site_z;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  EXPECT_TRUE(context.expansion_construction_pending);
  EXPECT_EQ(context.forward_plan.failed_attempts, 0);
  EXPECT_TRUE(context.has_expansion_site);
  EXPECT_TRUE(context.abandoned_expansion_sites.empty());
}

TEST_F(AISystemTest, ForwardPlanClearsFailureCountOnceOutpostStructureExists) {
  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Expansionist);

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_building(60, 35.0F, 36.0F, Game::Units::SpawnType::Home),
      make_building(61, 34.0F, 44.0F, Game::Units::SpawnType::Home),
      make_building(62, 45.0F, 37.0F, Game::Units::SpawnType::Home),
      make_builder(10, 38.0F, 38.0F),
  };
  auto enemy_base = make_enemy(301, 140.0F, 40.0F);
  enemy_base.is_building = true;
  enemy_base.spawn_type = Game::Units::SpawnType::Barracks;
  snapshot.strategic_objectives = {enemy_base};

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_TRUE(context.has_expansion_site);

  Game::Systems::AI::AIBaseManager::note_expansion_order(
      context, 10.0F, context.expansion_site_x, context.expansion_site_z);
  context.forward_plan.failed_attempts = 2;

  snapshot.game_time = 100.0F;
  snapshot.friendly_units.push_back(make_building(90,
                                                  context.expansion_site_x,
                                                  context.expansion_site_z,
                                                  Game::Units::SpawnType::Barracks));

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  EXPECT_EQ(context.outpost_barracks_count, 1);
  EXPECT_EQ(context.forward_plan.failed_attempts, 0);
  EXPECT_FALSE(context.forward_plan.attempt_in_flight);
  EXPECT_TRUE(context.abandoned_expansion_sites.empty());
}

TEST_F(AISystemTest, WallLinksExcludeTowersAndLadders) {
  using namespace Game::Systems::AI;
  EXPECT_FALSE(is_fortification(nullptr));
  for (const auto* link : {"wall_segment", "wall_gate"}) {
    EXPECT_TRUE(is_fortification(link));
    EXPECT_TRUE(is_fortification_or_tower(link));
  }
  EXPECT_FALSE(is_fortification("defense_tower"));
  EXPECT_TRUE(is_fortification_or_tower("defense_tower"));
  for (const auto* other : {"home", "wall_ladder", "unknown"}) {
    EXPECT_FALSE(is_fortification(other));
    EXPECT_FALSE(is_fortification_or_tower(other));
  }
}

TEST_F(AISystemTest, NodeOrdersExcludeFoodAndRetainBothFoodRewards) {
  using namespace Game::Systems;
  using AI::harvest_type_for_resource;
  EXPECT_STREQ(harvest_type_for_resource(ResourceType::Wood), "cut_tree");
  EXPECT_STREQ(harvest_type_for_resource(ResourceType::Iron), "collect_iron_ore");
  EXPECT_STREQ(harvest_type_for_resource(ResourceType::Stone), "collect_stone");
  for (auto type : {ResourceType::Food, ResourceType::Gold, ResourceType::Count}) {
    EXPECT_EQ(harvest_type_for_resource(type), nullptr);
  }
  EXPECT_EQ(harvest_product_for_resource(ResourceType::Food), "harvest_grain");
  EXPECT_EQ(resource_for_harvest_product("slaughter_sheep"), ResourceType::Food);
  EXPECT_EQ(harvest_product_yield("slaughter_sheep"), 35);
  EXPECT_EQ(harvest_yield(ResourceType::Food), 60);
  EXPECT_FALSE(resource_for_harvest_product("").has_value());
  EXPECT_EQ(harvest_product_yield("unknown"), 0);
}

TEST_F(AISystemTest, BuilderCatalogPreservesConstructionNameIdentity) {
  using namespace Game::Systems::AI;
  for (const char* name : {BUILDING_TYPE_HOME,
                           BUILDING_TYPE_DEFENSE_TOWER,
                           BUILDING_TYPE_WALL_SEGMENT,
                           BUILDING_TYPE_WALL_GATE,
                           BUILDING_TYPE_BARRACKS,
                           BUILDING_TYPE_MARKETPLACE,
                           BUILDING_TYPE_CATAPULT,
                           BUILDING_TYPE_BALLISTA,
                           BUILDING_TYPE_RAM,
                           BUILDING_TYPE_SIEGE_TOWER,
                           BUILDING_TYPE_FARM}) {
    EXPECT_EQ(building_type_name(name), name) << name;
  }
}

TEST_F(AISystemTest, AuthoredTownPlanAdvancesPastCompletedHomes) {
  using namespace Game::Systems::AI;
  TownPlan plan;
  plan.steps = {{.building = "home", .x = 12.0F, .z = 12.0F},
                {.building = "farm", .x = 24.0F, .z = 12.0F}};
  AIDoctrine doctrine;
  doctrine.town_plan = &plan;
  AIContext context;
  context.strategy_config.doctrine = &doctrine;
  SettlementAssessment town;
  town.standing.homes = 2;
  town.targets.homes = 2;
  town.targets.farms = 1;
  PlanStepChoice choice;
  ASSERT_TRUE(authored_plan_step(context, {}, town, nullptr, {}, choice));
  EXPECT_STREQ(choice.building, "farm");
  EXPECT_EQ(choice.slot, 1);
}

TEST_F(AISystemTest, TheNearestCrewRaisesEachEndOfTheWall) {
  using namespace Game::Systems::AI;
  AISnapshot snapshot;
  snapshot.friendly_units = {make_builder(11, -16.0F, 10.0F),
                             make_builder(12, 16.0F, 10.0F)};
  snapshot.friendly_units[0].squad_strength = 12;
  snapshot.friendly_units[1].squad_strength = 4;
  auto pool = BuilderPool::gather(snapshot, WorkerStallWatch{});
  std::vector<AICommand> orders;
  ASSERT_TRUE(order_construction(
      snapshot, {}, pool, BUILDING_TYPE_WALL_SEGMENT, 16.0F, 12.0F, 0.0F, orders));
  ASSERT_TRUE(order_construction(
      snapshot, {}, pool, BUILDING_TYPE_WALL_SEGMENT, -16.0F, 12.0F, 0.0F, orders));
  ASSERT_EQ(orders.size(), 2U);
  ASSERT_EQ(orders.front().units.size(), 1U);
  ASSERT_EQ(orders.back().units.size(), 1U);
  EXPECT_EQ(orders.front().units.front(), 12U);
  EXPECT_EQ(orders.back().units.front(), 11U);
}

TEST_F(AISystemTest, BuilderBehaviorTurnsPlannedWallsIntoTheSettlementFrame) {
  Game::Systems::AI::TownPlan plan;
  plan.id = "test_ring";
  plan.steps.push_back(
      {.building = "wall_segment", .x = 0.0F, .z = -12.0F, .rotation = 30.0F});
  Game::Systems::AI::AIDoctrine doctrine;
  doctrine.town_plan = &plan;

  Game::Systems::AI::BuilderBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 5.0F;
  snapshot.friendly_units = {make_builder(11, 18.0F, 12.0F),
                             make_barracks(5, 40.0F, 55.0F)};
  snapshot.visible_enemies = {make_enemy_building(90, 140.0F, 55.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.builder_count = 1;
  context.home_count = 2;
  context.farm_count = 2;
  context.barracks_count = 1;
  context.primary_barracks = 5;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 55.0F;
  context.has_base_anchor = true;
  context.strategy_config.doctrine = &doctrine;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.1F, commands);

  ASSERT_FALSE(commands.empty());
  const auto& command = commands.front();
  ASSERT_EQ(command.type, Game::Systems::AI::AICommandType::StartBuilderConstruction);
  EXPECT_STREQ(command.construction_type, "wall_segment");

  EXPECT_NEAR(command.construction_site_x, 40.0F + 12.0F, 0.01F)
      << "negative plan z faces the enemy, which stands in +x";
  EXPECT_NEAR(command.construction_site_z, 55.0F, 0.01F);

  EXPECT_NEAR(command.construction_rotation_y, 270.0F + 30.0F, 0.01F)
      << "a wall along the front runs along z here (yaw 270), plus the step's own turn";
  EXPECT_TRUE(context.settlement_facing_locked);
  EXPECT_NEAR(context.settlement_facing_x, -1.0F, 0.001F);
  EXPECT_NEAR(context.settlement_facing_z, 0.0F, 0.001F);
}

auto make_castrum_plan() -> Game::Systems::AI::TownPlan {
  Game::Systems::AI::TownPlan plan;
  plan.id = "test_castrum";
  plan.steps.push_back({.building = "wall_gate", .x = 0.0F, .z = -18.0F});
  for (float x = -20.0F; x <= 20.0F; x += 4.0F) {
    if (std::abs(x) > 3.0F) {
      plan.steps.push_back({.building = "wall_segment", .x = x, .z = -18.0F});
    }
    plan.steps.push_back({.building = "wall_segment", .x = x, .z = 18.0F});
  }
  for (float z = -16.0F; z <= 16.0F; z += 4.0F) {
    plan.steps.push_back({.building = "wall_segment", .x = -20.0F, .z = z});
    plan.steps.push_back({.building = "wall_segment", .x = 20.0F, .z = z});
  }
  plan.steps.push_back({.building = "home", .x = -12.0F, .z = 12.0F});
  plan.steps.push_back({.building = "defense_tower", .x = -8.0F, .z = -14.0F});
  return plan;
}

TEST_F(AISystemTest, SettlementStationsComeFromTheTownPlan) {
  const auto plan = make_castrum_plan();
  Game::Systems::AI::AIDoctrine doctrine;
  doctrine.town_plan = &plan;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 30.0F;

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.anchor_is_structural = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  context.settlement_facing_locked = true;
  context.settlement_facing_x = 0.0F;
  context.settlement_facing_z = -1.0F;
  context.station.x = 35.0F;
  context.station.z = 50.0F;
  context.strategy_config.doctrine = &doctrine;
  context.strategy_config.posture = Game::Systems::AI::AIPosture::Garrison;
  context.strategy_config.personality.aggression = 0.25F;

  Game::Systems::AI::apply_settlement_stations(snapshot, context);
  Game::Systems::AI::resolve_station(snapshot, context);
  ASSERT_TRUE(context.has_settlement_stations);
  EXPECT_FALSE(context.musters_outside) << "a garrison doctrine musters in its ward";

  const auto inside = plan.muster_offset(Game::Systems::AI::MusterSide::Inside);
  const auto expected = Game::Systems::AI::plan_offset_to_world(
      QVector2D(0.0F, -1.0F), inside.x, inside.z);
  EXPECT_NEAR(context.station.x, 40.0F + expected.x(), 0.01F);
  EXPECT_NEAR(context.station.z, 50.0F + expected.z(), 0.01F);
  EXPECT_GT(inside.z, -18.0F) << "the ward is behind the front wall";
  EXPECT_LT(inside.z, -Game::Systems::AI::TownPlan::k_anchor_clearance);

  context.strategy_config.posture = Game::Systems::AI::AIPosture::Field;
  context.strategy_config.personality.aggression = 0.85F;
  Game::Systems::AI::apply_settlement_stations(snapshot, context);
  Game::Systems::AI::resolve_station(snapshot, context);
  EXPECT_TRUE(context.musters_outside) << "a bold doctrine forms up before its gate";
  const auto outside = plan.muster_offset(Game::Systems::AI::MusterSide::Outside);
  EXPECT_LT(outside.z, -18.0F);
  EXPECT_NEAR(context.station.x, context.muster_outside_x, 0.01F);
  EXPECT_NEAR(context.station.z, context.muster_outside_z, 0.01F);
  EXPECT_NEAR(context.muster_inside_x, 40.0F + expected.x(), 0.01F);
}

TEST_F(AISystemTest, ABuildingSiteMustLieWhollyOnTheMap) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.has_map_bounds = true;
  snapshot.map_min_x = -63.5F;
  snapshot.map_max_x = 63.5F;
  snapshot.map_min_z = -63.5F;
  snapshot.map_max_z = 63.5F;

  EXPECT_TRUE(Game::Systems::AI::site_is_free(
      snapshot, Game::Systems::AI::BUILDING_TYPE_FARM, 38.5F, 38.5F));
  EXPECT_FALSE(Game::Systems::AI::site_is_free(
      snapshot, Game::Systems::AI::BUILDING_TYPE_FARM, 69.6F, 38.5F))
      << "a field beyond the map edge was offered, so the order was clamped onto "
         "ground the game refused and the crew stood idle";
  EXPECT_FALSE(Game::Systems::AI::site_is_free(
      snapshot, Game::Systems::AI::BUILDING_TYPE_HOME, 18.0F, 61.0F))
      << "a home hanging over the map edge was offered";
}

} // namespace
