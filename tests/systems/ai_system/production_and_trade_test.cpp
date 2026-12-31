#include <algorithm>
#include <gtest/gtest.h>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "game/systems/ai_system/ai_doctrine_catalog.h"
#include "game/systems/ai_system/ai_reasoner.h"
#include "game/systems/ai_system/ai_snapshot_builder.h"
#include "game/systems/ai_system/ai_utils.h"
#include "game/systems/ai_system/behaviors/builder_catalog.h"
#include "game/systems/ai_system/behaviors/builder_intent.h"
#include "game/systems/ai_system/behaviors/builder_ledger.h"
#include "game/systems/ai_system/behaviors/economy_behavior.h"
#include "game/systems/ai_system/behaviors/gold_vein_behavior.h"
#include "game/systems/ai_system/behaviors/production_behavior.h"
#include "game/systems/default_content.h"
#include "game/units/combat_role.h"
#include "tests/systems/ai_system/ai_system_fixture.h"

namespace {

using TestSupport::AISystemTest;

TEST_F(AISystemTest, ProductionBehaviorSetsRallyPointPerBase) {
  register_economy_nation();
  Game::Systems::AI::ProductionBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_barracks(70, 140.0F, 140.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.max_troops_per_player = 500;

  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      snapshot, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 5.0F, commands);

  std::unordered_map<Engine::Core::EntityID, std::pair<float, float>> rally_by_building;
  for (const auto& cmd : commands) {
    if (cmd.type == Game::Systems::AI::AICommandType::SetRallyPoint) {
      rally_by_building[cmd.building_id] = {cmd.rally_x, cmd.rally_z};
    }
  }

  ASSERT_EQ(rally_by_building.size(), 2U);
  EXPECT_FLOAT_EQ(rally_by_building[50].first, 35.0F);
  EXPECT_FLOAT_EQ(rally_by_building[50].second, 40.0F);
  EXPECT_FLOAT_EQ(rally_by_building[70].first, 135.0F);
  EXPECT_FLOAT_EQ(rally_by_building[70].second, 140.0F);
}

void register_priced_roman_nation() {
  Game::Systems::Nation nation;
  nation.id = Game::Systems::NationID::RomanRepublic;
  nation.display_name = "Rome";
  nation.playable = true;
  nation.has_economy = true;
  nation.ai_profile = "standard";
  auto troop =
      [&nation](Game::Units::TroopType type, int cost, int wood, int iron, bool melee) {
        Game::Systems::TroopType entry;
        entry.unit_type = type;
        entry.cost = cost;
        entry.is_melee = melee;
        entry.priority = 1;
        entry.resource_costs.set(Game::Systems::ResourceType::Wood, wood);
        entry.resource_costs.set(Game::Systems::ResourceType::Iron, iron);
        nation.available_troops.push_back(entry);
      };
  troop(Game::Units::TroopType::Builder, 12, 20, 0, true);
  troop(Game::Units::TroopType::Spearman, 24, 30, 15, true);
  troop(Game::Units::TroopType::Archer, 20, 30, 10, false);
  Game::Systems::NationRegistry::instance().register_nation(std::move(nation));
  Game::Systems::NationRegistry::instance().set_player_nation(
      3, Game::Systems::NationID::RomanRepublic);
}

auto started_products(const std::vector<Game::Systems::AI::AICommand>& commands)
    -> std::vector<Game::Units::TroopType> {
  std::vector<Game::Units::TroopType> started;
  for (const auto& command : commands) {
    if (command.type == Game::Systems::AI::AICommandType::StartProduction) {
      started.push_back(command.product_type);
    }
  }
  return started;
}

TEST_F(AISystemTest, AFootHeavyTownStillRaisesTheBuilderItHasNone) {
  register_priced_roman_nation();

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  auto barracks = make_barracks(50, 40.0F, 40.0F);
  barracks.production.manpower_available = 42;
  snapshot.friendly_units.push_back(barracks);
  for (Engine::Core::EntityID id = 1; id <= 6; ++id) {
    snapshot.friendly_units.push_back(
        make_unit(id, 40.0F + static_cast<float>(id), 50.0F));
  }
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 320);
  snapshot.resources.set(Game::Systems::ResourceType::Iron, 130);
  snapshot.has_resource_snapshot = true;

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.max_troops_per_player = 500;
  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      snapshot, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_EQ(context.builder_count, 0);

  Game::Systems::AI::ProductionBehavior behavior;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 5.0F, commands);

  const auto started = started_products(commands);
  ASSERT_FALSE(started.empty())
      << "the barracks waited for a builder it had already passed over";
  EXPECT_EQ(started.front(), Game::Units::TroopType::Builder)
      << "a builder is a worker, not a share of the foot";
}

TEST_F(AISystemTest, ABesiegedTownSpendsNoTimberOnASpareBuilder) {
  register_priced_roman_nation();

  auto spare_builder_bought = [](bool besieged) {
    Game::Systems::AI::AISnapshot snapshot;
    snapshot.player_id = 3;
    snapshot.game_time = 10.0F;
    auto barracks = make_barracks(50, 40.0F, 40.0F);
    barracks.production.manpower_available = 42;
    snapshot.friendly_units.push_back(barracks);
    for (Engine::Core::EntityID id = 1; id <= 6; ++id) {
      auto archer = make_unit(id, 40.0F + static_cast<float>(id), 50.0F);
      archer.spawn_type = Game::Units::SpawnType::Archer;
      snapshot.friendly_units.push_back(archer);
    }
    for (Engine::Core::EntityID id = 20; id <= 27; ++id) {
      auto builder = make_unit(id, 30.0F + static_cast<float>(id - 20), 30.0F);
      builder.spawn_type = Game::Units::SpawnType::Builder;
      snapshot.friendly_units.push_back(builder);
    }
    snapshot.resources.set(Game::Systems::ResourceType::Wood, 25);
    snapshot.has_resource_snapshot = true;

    Game::Systems::AI::AIContext context;
    context.player_id = 3;
    context.max_troops_per_player = 500;
    Game::Systems::AI::AISnapshotBuilder::attach_nation(
        snapshot, context.player_id, Game::Systems::NationRegistry::instance());
    Game::Systems::AI::AIReasoner::update_context(snapshot, context);
    context.barracks_under_threat = besieged;

    Game::Systems::AI::ProductionBehavior behavior;
    std::vector<Game::Systems::AI::AICommand> commands;
    behavior.execute(snapshot, context, 5.0F, commands);
    const auto started = started_products(commands);
    return std::find(started.begin(), started.end(), Game::Units::TroopType::Builder) !=
           started.end();
  };

  EXPECT_TRUE(spare_builder_bought(false))
      << "a quiet town that cannot afford a soldier puts the timber into another crew";
  EXPECT_FALSE(spare_builder_bought(true))
      << "the last of the timber went on a ninth builder while the walls were under "
         "attack";
}

TEST_F(AISystemTest, ProductionBehaviorRespectsPerBaseQueueLimit) {
  register_economy_nation();
  Game::Systems::AI::ProductionBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  supply_barracks(snapshot);
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F, 4),
      make_barracks(51, 44.0F, 44.0F, 1),
      make_barracks(70, 140.0F, 140.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.max_troops_per_player = 500;

  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      snapshot, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 5.0F, commands);

  std::vector<Engine::Core::EntityID> produced_at;
  for (const auto& cmd : commands) {
    if (cmd.type == Game::Systems::AI::AICommandType::StartProduction) {
      produced_at.push_back(cmd.building_id);
    }
  }

  EXPECT_EQ(std::count(produced_at.begin(), produced_at.end(), 70U), 1);
  EXPECT_LE(std::count(produced_at.begin(), produced_at.end(), 50U) +
                std::count(produced_at.begin(), produced_at.end(), 51U),
            1);
}

TEST_F(AISystemTest, AMarketTownBuysTheResourceItHasRunOutOf) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(70, 44.0F, 42.0F, Game::Units::SpawnType::Marketplace),
  };
  snapshot.has_resource_snapshot = true;
  snapshot.resources.set(Game::Systems::ResourceType::Gold, 900);
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 300);
  snapshot.resources.set(Game::Systems::ResourceType::Food, 300);
  snapshot.resources.set(Game::Systems::ResourceType::Iron, 300);
  snapshot.resources.set(Game::Systems::ResourceType::Stone, 5);

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_EQ(context.marketplace_count, 1);

  Game::Systems::AI::EconomyBehavior behavior;
  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 10.0F, commands);

  ASSERT_FALSE(commands.empty());
  for (const auto& command : commands) {
    EXPECT_EQ(command.type, Game::Systems::AI::AICommandType::TradeResource);
    EXPECT_EQ(command.trade_resource, Game::Systems::ResourceType::Stone);
    EXPECT_TRUE(command.trade_is_purchase)
        << "gold the town cannot spend is worth less than the stone it is short of";
  }
}

TEST_F(AISystemTest, ATownWithAThinPurseKeepsItsGoldInsteadOfTrading) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(70, 44.0F, 42.0F, Game::Units::SpawnType::Marketplace),
  };
  snapshot.has_resource_snapshot = true;

  snapshot.resources.set(Game::Systems::ResourceType::Gold, 120);
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 300);
  snapshot.resources.set(Game::Systems::ResourceType::Food, 300);
  snapshot.resources.set(Game::Systems::ResourceType::Iron, 300);
  snapshot.resources.set(Game::Systems::ResourceType::Stone, 5);

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  Game::Systems::AI::EconomyBehavior behavior;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 10.0F, commands);

  for (const auto& command : commands) {
    EXPECT_FALSE(command.trade_is_purchase)
        << "a town this poor should be selling its glut, never spending its last gold";
  }
}

TEST_F(AISystemTest, ATownWithoutAMarketNeverTrades) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_barracks(50, 40.0F, 40.0F)};
  snapshot.has_resource_snapshot = true;
  snapshot.resources.set(Game::Systems::ResourceType::Gold, 500);
  snapshot.resources.set(Game::Systems::ResourceType::Stone, 0);

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  Game::Systems::AI::EconomyBehavior behavior;
  EXPECT_FALSE(behavior.should_execute(snapshot, context));
}

TEST_F(AISystemTest, ATownThatCannotBuildForWantOfStoneSellsTimberForIt) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(70, 44.0F, 42.0F, Game::Units::SpawnType::Marketplace),
  };
  snapshot.has_resource_snapshot = true;
  snapshot.resources.set(Game::Systems::ResourceType::Gold, 30);
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 250);
  snapshot.resources.set(Game::Systems::ResourceType::Stone, 0);

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.construction_need.set(Game::Systems::ResourceType::Wood, 50);
  context.construction_need.set(Game::Systems::ResourceType::Stone, 15);

  Game::Systems::AI::EconomyBehavior behavior;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 10.0F, commands);

  ASSERT_FALSE(commands.empty())
      << "a town stripped of stone sat on its timber and never raised another home";
  EXPECT_EQ(commands.front().trade_resource, Game::Systems::ResourceType::Wood);
  EXPECT_FALSE(commands.front().trade_is_purchase);
  for (const auto& command : commands) {
    EXPECT_FALSE(command.trade_resource == Game::Systems::ResourceType::Wood &&
                 command.trade_is_purchase)
        << "bought back the timber it had just sold";
  }
}

TEST_F(AISystemTest, ATownSittingOnAPileOfTimberSellsItForTheStoneItLacks) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(70, 44.0F, 42.0F, Game::Units::SpawnType::Marketplace),
  };
  snapshot.has_resource_snapshot = true;
  snapshot.resources.set(Game::Systems::ResourceType::Gold, 60);
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 3000);
  snapshot.resources.set(Game::Systems::ResourceType::Food, 300);
  snapshot.resources.set(Game::Systems::ResourceType::Iron, 300);
  snapshot.resources.set(Game::Systems::ResourceType::Stone, 0);

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.construction_need.set(Game::Systems::ResourceType::Stone, 15);

  Game::Systems::AI::EconomyBehavior behavior;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 10.0F, commands);

  int timber_sold = 0;
  int stone_bought = 0;
  for (const auto& command : commands) {
    if (command.trade_resource == Game::Systems::ResourceType::Wood &&
        !command.trade_is_purchase) {
      ++timber_sold;
    }
    if (command.trade_resource == Game::Systems::ResourceType::Stone &&
        command.trade_is_purchase) {
      ++stone_bought;
    }
  }
  EXPECT_GT(timber_sold, 1) << "one lot a visit never dents a pile of 3000";
  EXPECT_GE(stone_bought, 1) << "the timber's gold never bought the stone it lacked";
}

TEST_F(AISystemTest, AnIdlePairIsSentToClaimTheNearestGoldVein) {
  Game::Systems::AI::GoldVeinBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 100.0F;
  snapshot.friendly_units = {make_unit(1, 40.0F, 50.0F),
                             make_unit(2, 41.0F, 50.0F),
                             make_unit(3, 42.0F, 50.0F)};
  snapshot.gold_veins = {
      {.anchor_id = 90, .owner_id = -1, .pos_x = 140.0F, .pos_z = 50.0F},
      {.anchor_id = 91, .owner_id = -1, .pos_x = 80.0F, .pos_z = 50.0F}};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;

  ASSERT_TRUE(behavior.should_execute(snapshot, context));
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);
  ASSERT_EQ(commands.size(), 1U) << "the veins lay unclaimed all match";
  const auto move = commands.front();
  ASSERT_EQ(move.units.size(), 2U) << "two soldiers claim a vein; the rest stay home";
  for (float x : move.move_target_x) {
    EXPECT_NEAR(x, 76.0F, 3.0F) << "the nearer vein is claimed first";
  }

  snapshot.gold_veins[1].owner_id = 3;
  snapshot.game_time = 160.0F;
  commands.clear();
  behavior.execute(snapshot, context, 2.0F, commands);
  EXPECT_TRUE(commands.empty());
  for (const auto id : move.units) {
    EXPECT_EQ(context.assigned_units.find(id), context.assigned_units.end())
        << "a won vein's cursed ground was left occupied";
  }
}

TEST_F(AISystemTest, ADoctrineThatWantsHorseRecruitsHorse) {
  Game::Systems::initialize_default_content(Game::Systems::NationRegistry::instance());
  Game::Systems::NationRegistry::instance().set_player_nation(
      3, Game::Systems::NationID::RomanRepublic);
  Game::Systems::AI::AIDoctrine doctrine;
  doctrine.recruitment.cavalry_share = 0.5F;
  doctrine.recruitment.ranged_share = 0.2F;
  doctrine.recruitment.siege_share = 0.0F;
  doctrine.recruitment.preferred = {"horse_swordsman"};

  Game::Systems::AI::ProductionBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 60.0F;
  snapshot.friendly_units = {make_barracks(50, 40.0F, 40.0F),
                             make_builder(11, 38.0F, 40.0F),
                             make_builder(12, 39.0F, 41.0F),
                             make_builder(13, 41.0F, 41.0F),
                             make_builder(14, 42.0F, 41.0F),
                             make_builder(15, 43.0F, 41.0F),
                             make_builder(16, 44.0F, 41.0F)};
  snapshot.has_resource_snapshot = true;
  snapshot.resources.set(Game::Systems::ResourceType::Food, 400);
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 400);
  snapshot.resources.set(Game::Systems::ResourceType::Stone, 400);
  snapshot.resources.set(Game::Systems::ResourceType::Iron, 400);

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.max_troops_per_player = 500;
  context.strategy_config.doctrine = &doctrine;
  context.strategy_config.target_builder_count = 0;

  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      snapshot, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.strategy_config.doctrine = &doctrine;
  context.strategy_config.target_builder_count = 0;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 5.0F, commands);

  bool asked_for_horse = false;
  std::string asked;
  for (const auto& command : commands) {
    if (command.type != Game::Systems::AI::AICommandType::StartProduction) {
      continue;
    }
    asked += Game::Units::troop_typeToString(command.product_type) + " ";
    asked_for_horse = asked_for_horse ||
                      Game::Units::is_cavalry(
                          Game::Units::spawn_typeFromTroopType(command.product_type));
  }
  EXPECT_TRUE(asked_for_horse)
      << "a doctrine that asks for half its army on horseback must recruit horse; it "
         "asked for: "
      << (asked.empty() ? std::string("nothing") : asked);
}

TEST_F(AISystemTest, AHorseDoctrineStillRecruitsHorseOnceTheTownIsGrown) {
  Game::Systems::initialize_default_content(Game::Systems::NationRegistry::instance());
  Game::Systems::NationRegistry::instance().set_player_nation(
      3, Game::Systems::NationID::RomanRepublic);

  Game::Systems::AI::AIDoctrine doctrine;
  doctrine.recruitment.cavalry_share = 0.30F;
  doctrine.recruitment.ranged_share = 0.30F;
  doctrine.recruitment.siege_share = 0.0F;
  doctrine.recruitment.preferred = {"horse_swordsman", "swordsman"};

  Game::Systems::AI::ProductionBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 900.0F;
  snapshot.friendly_units = {make_barracks(50, 40.0F, 40.0F)};
  for (Engine::Core::EntityID id = 11; id <= 20; ++id) {
    snapshot.friendly_units.push_back(
        make_builder(id, 38.0F + static_cast<float>(id % 4), 41.0F));
  }
  for (Engine::Core::EntityID id = 30; id <= 31; ++id) {
    snapshot.friendly_units.push_back(make_unit(id, 42.0F, 42.0F));
  }
  for (Engine::Core::EntityID id = 40; id <= 42; ++id) {
    auto archer = make_unit(id, 43.0F, 43.0F);
    archer.spawn_type = Game::Units::SpawnType::Archer;
    snapshot.friendly_units.push_back(archer);
  }
  for (Engine::Core::EntityID id = 50; id <= 53; ++id) {
    auto engine = make_unit(id, 44.0F, 44.0F);
    engine.spawn_type = Game::Units::SpawnType::Catapult;
    snapshot.friendly_units.push_back(engine);
  }
  snapshot.has_resource_snapshot = true;
  snapshot.resources.set(Game::Systems::ResourceType::Food, 330);
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 300);
  snapshot.resources.set(Game::Systems::ResourceType::Stone, 200);
  snapshot.resources.set(Game::Systems::ResourceType::Iron, 180);

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.max_troops_per_player = 500;

  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      snapshot, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.strategy_config.doctrine = &doctrine;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 5.0F, commands);

  std::string asked;
  bool asked_for_horse = false;
  for (const auto& command : commands) {
    if (command.type != Game::Systems::AI::AICommandType::StartProduction) {
      continue;
    }
    asked += Game::Units::troop_typeToString(command.product_type) + " ";
    asked_for_horse = asked_for_horse ||
                      Game::Units::is_cavalry(
                          Game::Units::spawn_typeFromTroopType(command.product_type));
  }
  EXPECT_TRUE(asked_for_horse)
      << "a grown town whose doctrine wants a third of its army mounted must recruit "
         "horse; it asked for: "
      << (asked.empty() ? std::string("nothing") : asked);
}

TEST_F(AISystemTest, CheapestRecruitIgnoresMountsElephantsAndEngines) {
  using Game::Systems::AI::is_foot_line_recruit;
  using Game::Units::TroopType;
  EXPECT_TRUE(is_foot_line_recruit(TroopType::Spearman));
  EXPECT_TRUE(is_foot_line_recruit(TroopType::Archer));
  EXPECT_FALSE(is_foot_line_recruit(TroopType::Elephant));
  EXPECT_FALSE(is_foot_line_recruit(TroopType::MountedSwordsman));
  EXPECT_FALSE(is_foot_line_recruit(TroopType::Catapult));
  EXPECT_FALSE(is_foot_line_recruit(TroopType::Builder));
  EXPECT_FALSE(is_foot_line_recruit(TroopType::Civilian));
}

TEST_F(AISystemTest, CiviliansAreQueuedOnlyWhenTheHomeCanRaiseThemAndFoodPaysForThem) {
  Game::Systems::Nation nation;
  nation.id = Game::Systems::NationID::Carthage;
  nation.has_economy = true;
  Game::Systems::TroopType civilian;
  civilian.unit_type = Game::Units::TroopType::Civilian;
  civilian.cost = 1;
  civilian.resource_costs.set(Game::Systems::ResourceType::Food, 20);
  nation.available_troops.push_back(civilian);

  auto home = make_building(60, 40.0F, 40.0F, Game::Units::SpawnType::Home);
  home.owner_id = 3;
  home.production.has_component = true;
  home.production.max_units = 3;
  home.production.manpower_available = 3;

  const auto civilians_ordered = [&](int food, int home_manpower) {
    Game::Systems::AI::ProductionBehavior behavior;
    Game::Systems::AI::AISnapshot snapshot;
    snapshot.player_id = 3;
    snapshot.game_time = 10.0F;
    auto house = home;
    house.production.manpower_available = home_manpower;
    snapshot.friendly_units = {house};
    snapshot.has_resource_snapshot = true;
    snapshot.resources.set(Game::Systems::ResourceType::Food, food);
    Game::Systems::AI::AIContext context;
    context.player_id = 3;
    context.max_troops_per_player = 500;
    context.nation = &nation;
    std::vector<Game::Systems::AI::AICommand> commands;
    behavior.execute(snapshot, context, 5.0F, commands);
    return std::count_if(commands.begin(), commands.end(), [](const auto& command) {
      return command.type == Game::Systems::AI::AICommandType::StartProduction &&
             command.product_type == Game::Units::TroopType::Civilian;
    });
  };

  EXPECT_EQ(civilians_ordered(5, 3), 0) << "five food cannot raise a civilian";
  EXPECT_EQ(civilians_ordered(100, 0), 0) << "a Home that has raised its three is done";
  EXPECT_EQ(civilians_ordered(100, 3), 1);
}

TEST_F(AISystemTest, ATownShortOfRoofsSavesForTheNextHome) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 30.0F;
  snapshot.has_resource_snapshot = true;
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 20);
  snapshot.resources.set(Game::Systems::ResourceType::Stone, 90);
  snapshot.resource_nodes.push_back(
      {77, Game::Map::WorldProp::Type::PineTree, 22.0F, 14.0F, false});

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.home_count = 2;

  Game::Systems::AI::ConstructionIntent home;
  home.type = Game::Systems::AI::BUILDING_TYPE_HOME;
  const std::vector<Game::Systems::AI::ConstructionIntent> intents{home};
  const Game::Systems::AI::ConstructionLedger ledger;

  const auto choice =
      Game::Systems::AI::choose_construction_intent(snapshot, context, intents, ledger);
  EXPECT_EQ(choice.chosen, nullptr);
  EXPECT_EQ(context.saving_for_a_roof.get(Game::Systems::ResourceType::Wood), 50)
      << "the builders waited on timber for a home and nobody kept it for them";

  context.home_count = 4;
  (void)Game::Systems::AI::choose_construction_intent(
      snapshot, context, intents, ledger);
  EXPECT_TRUE(context.saving_for_a_roof.empty())
      << "a town with its first roofs up still held its barracks back";
}

TEST_F(AISystemTest, TheBarracksDoesNotSpendTimberSavedForAHome) {
  Game::Systems::Nation nation;
  nation.id = Game::Systems::NationID::RomanRepublic;
  nation.display_name = "Rome";
  nation.playable = true;
  nation.has_economy = true;
  nation.ai_profile = "standard";
  Game::Systems::TroopType spearman;
  spearman.unit_type = Game::Units::TroopType::Spearman;
  spearman.display_name = "Spearman";
  spearman.is_melee = true;
  spearman.priority = 1;
  spearman.resource_costs.set(Game::Systems::ResourceType::Wood, 20);
  nation.available_troops.push_back(spearman);
  Game::Systems::NationRegistry::instance().register_nation(std::move(nation));
  Game::Systems::NationRegistry::instance().set_player_nation(
      3, Game::Systems::NationID::RomanRepublic);

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.has_resource_snapshot = true;
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 60);
  snapshot.friendly_units = {make_barracks(50, 40.0F, 40.0F)};
  for (Engine::Core::EntityID id = 60; id < 64; ++id) {
    auto guard = make_unit(id, 42.0F, 40.0F);
    guard.spawn_type = Game::Units::SpawnType::Archer;
    snapshot.friendly_units.push_back(guard);
  }

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.max_troops_per_player = 500;
  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      snapshot, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.melee_count = 0;
  context.ranged_count = 4;

  const auto recruits = [&] {
    Game::Systems::AI::ProductionBehavior behavior;
    std::vector<Game::Systems::AI::AICommand> commands;
    behavior.execute(snapshot, context, 5.0F, commands);
    return std::count_if(commands.begin(), commands.end(), [](const auto& command) {
      return command.type == Game::Systems::AI::AICommandType::StartProduction &&
             command.product_type == Game::Units::TroopType::Spearman;
    });
  };

  ASSERT_EQ(recruits(), 1) << "the barracks should recruit with timber to spare";

  context.saving_for_a_roof.set(Game::Systems::ResourceType::Wood, 50);
  EXPECT_EQ(recruits(), 0)
      << "the barracks spent the last of the timber the builders were saving "
         "for a home";

  context.barracks_under_threat = true;
  EXPECT_EQ(recruits(), 1) << "a barracks under attack held back its defenders";
}

} // namespace
