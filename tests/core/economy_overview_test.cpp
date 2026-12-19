#include <QSettings>
#include <QTemporaryDir>
#include <QVariantList>
#include <QVariantMap>

#include <gtest/gtest.h>
#include <memory>
#include <string>

#include "app/core/user_settings.h"
#include "app/economy/economy_overview.h"
#include "app/viewmodels/economy_view_model.h"
#include "game/core/component_economy.h"
#include "game/core/event_manager.h"
#include "game/core/world.h"
#include "game/systems/builder_product_types.h"
#include "game/systems/default_content.h"
#include "game/systems/economy/nation_economy_system.h"
#include "game/systems/harvest_yields.h"
#include "game/systems/nation_registry.h"
#include "game/systems/owner_queries.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/resource_types.h"
#include "game/systems/troop_count_registry.h"
#include "game/systems/troop_profile_service.h"
#include "game/units/spawn_type.h"
#include "game/units/squad.h"
#include "game/units/troop_type.h"

namespace {

using Game::Systems::ResourceType;

constexpr int k_owner = 1;
constexpr int k_manpower_cap = 600;

class EconomyOverviewTest : public ::testing::Test {
protected:
  void SetUp() override {
    auto& nations = Game::Systems::NationRegistry::instance();
    nations.clear();
    Game::Systems::initialize_default_content(nations);
    Game::Systems::PlayerResourceRegistry::instance().clear();
    Game::Systems::TroopCountRegistry::instance().clear();
  }

  void TearDown() override {
    Game::Systems::PlayerResourceRegistry::instance().clear();
    Game::Systems::TroopCountRegistry::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
  }

  [[nodiscard]] auto request() const -> App::Core::EconomyOverviewRequest {
    return {.world = const_cast<Engine::Core::World*>(&world),
            .nations = &Game::Systems::NationRegistry::instance(),
            .resources = &Game::Systems::PlayerResourceRegistry::instance(),
            .owner_id = k_owner,
            .nation_id = Game::Systems::NationID::RomanRepublic,
            .manpower_cap = k_manpower_cap};
  }

  auto add_unit(Game::Units::SpawnType spawn_type,
                int owner_id = k_owner) -> Engine::Core::Entity* {
    auto* entity = world.create_entity();
    entity->add_component<Engine::Core::TransformComponent>(0.0F, 0.0F, 0.0F);
    auto* unit =
        entity->add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 1.0F);
    unit->owner_id = owner_id;
    unit->spawn_type = spawn_type;
    unit->nation_id = Game::Systems::NationID::RomanRepublic;
    return entity;
  }

  static auto entry_for(const QVariantList& entries,
                        const QString& key) -> QVariantMap {
    for (const auto& value : entries) {
      const auto map = value.toMap();
      if (map.value(QStringLiteral("key")).toString() == key) {
        return map;
      }
    }
    return {};
  }

  static auto item_for(const QVariantList& entries,
                       const QString& field,
                       const QString& key) -> QVariantMap {
    for (const auto& value : entries) {
      const auto map = value.toMap();
      if (map.value(field).toString() == key) {
        return map;
      }
    }
    return {};
  }

  Engine::Core::World world;
};

TEST_F(EconomyOverviewTest, EveryResourceTheEngineTracksIsReported) {
  const QVariantList entries = App::Core::build_resource_overview(request());
  ASSERT_EQ(entries.size(),
            static_cast<qsizetype>(Game::Systems::k_resource_type_count));
  for (const auto type : Game::Systems::k_all_resource_types) {
    const QString key = QLatin1String(Game::Systems::resource_type_key(type));
    EXPECT_FALSE(entry_for(entries, key).isEmpty()) << key.toStdString();
  }
}

TEST_F(EconomyOverviewTest, FoodIsReportedAndStaysRelevantWhileTheMissionHoldsIt) {
  Game::Systems::PlayerResourceRegistry::instance().set(
      k_owner, ResourceType::Food, 380);

  const QVariantMap food =
      entry_for(App::Core::build_resource_overview(request()), QStringLiteral("food"));
  ASSERT_FALSE(food.isEmpty());
  EXPECT_EQ(food.value(QStringLiteral("amount")).toInt(), 380);
  EXPECT_TRUE(food.value(QStringLiteral("relevant")).toBool());
  EXPECT_TRUE(food.value(QStringLiteral("gatherable")).toBool())
      << "farms and sheep make food something a builder brings home";
  EXPECT_EQ(food.value(QStringLiteral("yield_per_trip")).toInt(),
            Game::Systems::k_harvest_grain_food_reward);
}

TEST_F(EconomyOverviewTest, AResourceAMissionObjectiveAsksForIsNeverHidden) {
  App::Core::EconomyOverviewRequest asking = request();
  asking.objective_resources.set(ResourceType::Food, 400);

  const QVariantMap food =
      entry_for(App::Core::build_resource_overview(asking), QStringLiteral("food"));
  ASSERT_FALSE(food.isEmpty());
  EXPECT_EQ(food.value(QStringLiteral("amount")).toInt(), 0);
  EXPECT_EQ(food.value(QStringLiteral("objective_target")).toInt(), 400);
  EXPECT_TRUE(food.value(QStringLiteral("relevant")).toBool())
      << "an objective the player has no stock of must still be on the bar";

  const QVariantMap unused =
      entry_for(App::Core::build_resource_overview(request()), QStringLiteral("food"));
  EXPECT_EQ(unused.value(QStringLiteral("objective_target")).toInt(), 0);
}

TEST_F(EconomyOverviewTest, AGatherableResourceCarriesItsYieldAndStorageCap) {
  const QVariantMap wood =
      entry_for(App::Core::build_resource_overview(request()), QStringLiteral("wood"));
  ASSERT_FALSE(wood.isEmpty());
  EXPECT_TRUE(wood.value(QStringLiteral("gatherable")).toBool());
  EXPECT_EQ(wood.value(QStringLiteral("yield_per_trip")).toInt(),
            Game::Systems::k_cut_tree_wood_reward);
  EXPECT_GT(wood.value(QStringLiteral("display_cap")).toInt(), 0);
}

TEST_F(EconomyOverviewTest, EveryResourceSaysWhatItIsSpentOn) {
  const QVariantList entries = App::Core::build_resource_overview(request());
  for (const char* key : {"wood", "stone", "iron", "gold"}) {
    const QVariantMap entry = entry_for(entries, QLatin1String(key));
    EXPECT_FALSE(entry.value(QStringLiteral("used_by")).toStringList().isEmpty())
        << key << " is spent on nothing the player can see";
  }
}

TEST_F(EconomyOverviewTest, AShortfallNamesTheCheapestItemItBlocks) {
  const QVariantMap wood =
      entry_for(App::Core::build_resource_overview(request()), QStringLiteral("wood"));
  ASSERT_FALSE(wood.isEmpty());
  EXPECT_GT(wood.value(QStringLiteral("shortfall")).toInt(), 0);
  EXPECT_FALSE(wood.value(QStringLiteral("shortfall_item")).toString().isEmpty());

  Game::Systems::PlayerResourceRegistry::instance().set(
      k_owner, ResourceType::Wood, 9999);
  const QVariantMap rich =
      entry_for(App::Core::build_resource_overview(request()), QStringLiteral("wood"));
  EXPECT_EQ(rich.value(QStringLiteral("shortfall")).toInt(), 0);
}

TEST_F(EconomyOverviewTest, GatheringAndHaulingShowUpAgainstTheResourceBeingGathered) {
  auto* builder = add_unit(Game::Units::SpawnType::Builder);
  auto* production = builder->add_component<Engine::Core::BuilderProductionComponent>();
  production->product_type = std::string(Game::Systems::k_builder_product_cut_tree);
  production->in_progress = true;
  production->has_task_target = true;

  auto* hauler = add_unit(Game::Units::SpawnType::Builder);
  auto* carry = hauler->add_component<Engine::Core::ResourceCarryComponent>();
  carry->amounts.set(ResourceType::Stone, 35);

  const QVariantList entries = App::Core::build_resource_overview(request());
  EXPECT_EQ(entry_for(entries, QStringLiteral("wood"))
                .value(QStringLiteral("gathering_workers"))
                .toInt(),
            1);
  EXPECT_EQ(entry_for(entries, QStringLiteral("stone"))
                .value(QStringLiteral("carrying"))
                .toInt(),
            35);
}

TEST_F(EconomyOverviewTest, TheHelpViewCostsEveryBuildingAndUnitTheNationCanRaise) {
  const QVariantMap help = App::Core::build_production_help(request());
  const auto buildings = help.value(QStringLiteral("buildings")).toList();
  const auto units = help.value(QStringLiteral("units")).toList();
  ASSERT_FALSE(buildings.isEmpty());
  ASSERT_FALSE(units.isEmpty());

  const QVariantMap home =
      item_for(buildings, QStringLiteral("item_type"), QStringLiteral("home"));
  ASSERT_FALSE(home.isEmpty());
  EXPECT_GT(home.value(QStringLiteral("build_time")).toDouble(), 0.0);
  EXPECT_FALSE(home.value(QStringLiteral("resource_costs")).toMap().isEmpty());

  const QVariantMap archer =
      item_for(units, QStringLiteral("unit_type"), QStringLiteral("archer"));
  ASSERT_FALSE(archer.isEmpty());
  EXPECT_GT(archer.value(QStringLiteral("cost")).toInt(), 0);
  EXPECT_FALSE(archer.value(QStringLiteral("display_name")).toString().isEmpty());
}

TEST_F(EconomyOverviewTest, TheConstructionGuideShowsTheNationsBuilderOptions) {
  using Game::Systems::NationID;
  for (const auto nation : {NationID::RomanRepublic, NationID::Carthage}) {
    auto options = request();
    options.nation_id = nation;
    const auto buildings =
        App::Core::build_production_help(options).value("buildings").toList();
    const bool roman = nation == NationID::RomanRepublic;
    EXPECT_EQ(buildings.size(), 15);
    EXPECT_FALSE(item_for(buildings, "item_type", "barracks").isEmpty());
    EXPECT_EQ(item_for(buildings, "item_type", "fabrica").isEmpty(), !roman);
    EXPECT_EQ(item_for(buildings, "item_type", "castra").isEmpty(), !roman);
    EXPECT_EQ(item_for(buildings, "item_type", "mercenary_camp").isEmpty(), roman);
    EXPECT_EQ(item_for(buildings, "item_type", "elephant_stables").isEmpty(), roman);
  }
}

TEST_F(EconomyOverviewTest, TheHelpViewQuotesThePriceTheBarracksCharges) {
  const QVariantMap help = App::Core::build_production_help(request());
  const auto units = help.value(QStringLiteral("units")).toList();
  ASSERT_FALSE(units.isEmpty());

  auto& profiles = Game::Systems::TroopProfileService::instance();
  for (const QVariant& value : units) {
    const QVariantMap unit = value.toMap();
    const auto troop_type = Game::Units::try_parse_troop_type(
        unit.value(QStringLiteral("unit_type")).toString().toStdString());
    ASSERT_TRUE(troop_type.has_value());
    const auto profile =
        profiles.get_profile(Game::Systems::NationID::RomanRepublic, *troop_type);
    EXPECT_EQ(unit.value(QStringLiteral("cost")).toInt(), profile.production.cost)
        << unit.value(QStringLiteral("unit_type")).toString().toStdString()
        << ": the help view quotes a manpower price the barracks does not spend";
  }
}

TEST_F(EconomyOverviewTest, TheFieldIsCountedInMenNotInSquadsOrPrices) {
  auto* archer = add_unit(Game::Units::SpawnType::Archer);
  add_unit(Game::Units::SpawnType::RomanFieldCommander);
  const auto& archer_profile =
      Game::Systems::TroopProfileService::instance().get_profile_ref(
          Game::Systems::NationID::RomanRepublic, Game::Units::TroopType::Archer);
  const int full_squad = archer_profile.individuals_per_unit;
  ASSERT_GT(full_squad, 1);

  EXPECT_EQ(Game::Systems::troop_count_for(world, k_owner), full_squad + 1)
      << "a commander is one man and a squad is its soldiers";

  auto* unit = archer->get_component<Engine::Core::UnitComponent>();
  unit->squad_strength =
      Game::Units::squad_establishment(Game::Units::SpawnType::Archer) / 2;
  Game::Systems::TroopCountRegistry::instance().clear();
  EXPECT_NEAR(Game::Systems::troop_count_for(world, k_owner), full_squad / 2 + 1, 1)
      << "a half squad fields half its men";
}

TEST_F(EconomyOverviewTest, TheTopBarCapIsTheMapsHardLimit) {
  add_unit(Game::Units::SpawnType::Archer);
  auto* barracks = add_unit(Game::Units::SpawnType::Barracks);
  auto* production = barracks->add_component<Engine::Core::ProductionComponent>();
  production->manpower_available = 60;
  auto* home = add_unit(Game::Units::SpawnType::Home);
  home->add_component<Engine::Core::ProductionComponent>()->manpower_available = 40;

  const int fielded = Game::Systems::troop_count_for(world, k_owner);
  const auto summary =
      App::Core::build_manpower_summary(&world, k_owner, k_manpower_cap);
  EXPECT_EQ(summary.fielded, fielded);
  EXPECT_EQ(summary.reserve, 60) << "a Home's families are not soldiers in reserve";
  EXPECT_EQ(summary.cap, k_manpower_cap)
      << "the cap is the map's hard limit, however full the reserve is";
  EXPECT_TRUE(summary.cap_is_reserve_bound());

  const auto tight = App::Core::build_manpower_summary(&world, k_owner, fielded + 10);
  EXPECT_EQ(tight.cap, fielded + 10) << "a map cap below the reserve is the limit too";
  EXPECT_FALSE(tight.cap_is_reserve_bound());

  const QVariantMap state = App::Core::manpower_summary_map(summary);
  EXPECT_EQ(state.value(QStringLiteral("manpower")).toInt(), fielded);
  EXPECT_EQ(state.value(QStringLiteral("manpower_cap")).toInt(), k_manpower_cap);
  EXPECT_EQ(state.value(QStringLiteral("manpower_reserve")).toInt(), 60);
  EXPECT_EQ(state.value(QStringLiteral("manpower_map_cap")).toInt(), k_manpower_cap);
  EXPECT_EQ(state.value(QStringLiteral("manpower_cap_source")).toString(),
            QStringLiteral("reserve"));
  EXPECT_FALSE(state.value(QStringLiteral("manpower_tooltip")).toString().isEmpty());

  production->manpower_available = 400;
  EXPECT_EQ(App::Core::build_manpower_summary(&world, k_owner, k_manpower_cap).cap,
            k_manpower_cap)
      << "a refilling reserve must never raise the cap above the map's limit";

  const QVariantMap help = App::Core::build_production_help(request());
  EXPECT_EQ(help.value(QStringLiteral("manpower_cap")).toInt(), k_manpower_cap)
      << "the help panel and the top bar must quote the same cap";
}

TEST_F(EconomyOverviewTest, AnUnaffordableItemReportsWhatIsMissingAndByHowMuch) {
  const QVariantMap help = App::Core::build_production_help(request());
  const QVariantMap home = item_for(help.value(QStringLiteral("buildings")).toList(),
                                    QStringLiteral("item_type"),
                                    QStringLiteral("home"));
  ASSERT_FALSE(home.isEmpty());
  EXPECT_FALSE(home.value(QStringLiteral("affordable")).toBool());
  const QVariantMap missing = home.value(QStringLiteral("missing")).toMap();
  ASSERT_FALSE(missing.isEmpty());
  EXPECT_GT(missing.value(QStringLiteral("wood")).toInt(), 0);
}

TEST_F(EconomyOverviewTest, PrerequisitesAreReportedSeparatelyFromCost) {
  Game::Systems::PlayerResourceRegistry::instance().set(
      k_owner, ResourceType::Wood, 9999);
  Game::Systems::PlayerResourceRegistry::instance().set(
      k_owner, ResourceType::Stone, 9999);

  const QVariantMap without_builder = App::Core::build_production_help(request());
  const QVariantMap home_blocked =
      item_for(without_builder.value(QStringLiteral("buildings")).toList(),
               QStringLiteral("item_type"),
               QStringLiteral("home"));
  EXPECT_TRUE(home_blocked.value(QStringLiteral("affordable")).toBool());
  EXPECT_FALSE(home_blocked.value(QStringLiteral("prerequisite_met")).toBool());

  add_unit(Game::Units::SpawnType::Builder)
      ->add_component<Engine::Core::BuilderProductionComponent>();
  const QVariantMap with_builder = App::Core::build_production_help(request());
  const QVariantMap home_ready =
      item_for(with_builder.value(QStringLiteral("buildings")).toList(),
               QStringLiteral("item_type"),
               QStringLiteral("home"));
  EXPECT_TRUE(home_ready.value(QStringLiteral("prerequisite_met")).toBool());
  EXPECT_EQ(with_builder.value(QStringLiteral("builder_count")).toInt(), 1);
}

TEST_F(EconomyOverviewTest, RecruitingReportsBarracksManpowerSeparatelyFromResources) {
  auto* barracks = add_unit(Game::Units::SpawnType::Barracks);
  auto* production = barracks->add_component<Engine::Core::ProductionComponent>();
  production->manpower_available = 0;

  QVariantMap help = App::Core::build_production_help(request());
  QVariantMap archer = item_for(help.value(QStringLiteral("units")).toList(),
                                QStringLiteral("unit_type"),
                                QStringLiteral("archer"));
  ASSERT_FALSE(archer.isEmpty());
  EXPECT_TRUE(archer.value(QStringLiteral("prerequisite_met")).toBool());
  EXPECT_FALSE(archer.value(QStringLiteral("reserve_met")).toBool());

  production->manpower_available = 500;
  help = App::Core::build_production_help(request());
  archer = item_for(help.value(QStringLiteral("units")).toList(),
                    QStringLiteral("unit_type"),
                    QStringLiteral("archer"));
  EXPECT_TRUE(archer.value(QStringLiteral("reserve_met")).toBool());
}

TEST_F(EconomyOverviewTest, PhilosophersUseTheTempleReserve) {
  auto* barracks = add_unit(Game::Units::SpawnType::Barracks);
  barracks->add_component<Engine::Core::ProductionComponent>()->manpower_available =
      500;
  auto philosopher = [&]() {
    const auto units =
        App::Core::build_production_help(request()).value("units").toList();
    return item_for(units, "unit_type", "philosopher");
  };
  auto state = philosopher();
  EXPECT_EQ(state.value("prerequisite").toString(), "temple");
  EXPECT_FALSE(state.value("prerequisite_met").toBool());
  auto* temple = add_unit(Game::Units::SpawnType::Temple);
  auto* prod = temple->add_component<Engine::Core::ProductionComponent>();
  prod->manpower_available = 0;
  state = philosopher();
  EXPECT_TRUE(state.value("prerequisite_met").toBool());
  EXPECT_FALSE(state.value("reserve_met").toBool());
  prod->manpower_available = state.value("cost").toInt();
  EXPECT_TRUE(philosopher().value("reserve_met").toBool());
}

TEST_F(EconomyOverviewTest, HousingUpdatesTheCapacityInTheGuide) {
  world.add_system(std::make_unique<Game::Systems::NationEconomySystem>());
  auto& research = world.get_system<Game::Systems::NationEconomySystem>()->research();
  auto* philosopher = add_unit(Game::Units::SpawnType::Philosopher);
  const auto basic = App::Core::build_production_help(request());
  EXPECT_EQ(basic.value("home_capacity").toInt(), 6);
  ASSERT_TRUE(research.start(
      world, k_owner, philosopher->get_id(), Game::Systems::ResearchTopic::Housing));
  research.update(world, Game::Systems::BuildingResearch::k_study_seconds, false);
  const auto upgraded = App::Core::build_production_help(request());
  EXPECT_EQ(upgraded.value("home_capacity").toInt(), 9);
  EXPECT_EQ(upgraded.value("home_reserve_bonus").toInt(),
            9 * upgraded.value("civilian_delivery_grant").toInt());
}

TEST_F(EconomyOverviewTest, TheCoachWalksGatherThenBuildThenRecruitThenArmy) {
  auto baseline = App::Core::capture_economy_coach_baseline(request());
  ASSERT_TRUE(baseline.captured);

  QVariantMap coach = App::Core::build_economy_coach_state(request(), baseline);
  EXPECT_EQ(coach.value(QStringLiteral("step")).toString(), QStringLiteral("gather"));
  EXPECT_FALSE(coach.value(QStringLiteral("complete")).toBool());

  Game::Systems::PlayerResourceRegistry::instance().add_harvested(
      k_owner, ResourceType::Wood, Game::Systems::k_cut_tree_wood_reward);
  coach = App::Core::build_economy_coach_state(request(), baseline);
  EXPECT_EQ(coach.value(QStringLiteral("step")).toString(), QStringLiteral("build"));

  add_unit(Game::Units::SpawnType::Home);
  coach = App::Core::build_economy_coach_state(request(), baseline);
  EXPECT_EQ(coach.value(QStringLiteral("step")).toString(), QStringLiteral("recruit"));

  auto* barracks = add_unit(Game::Units::SpawnType::Barracks);
  auto* production = barracks->add_component<Engine::Core::ProductionComponent>();
  production->in_progress = true;
  coach = App::Core::build_economy_coach_state(request(), baseline);
  EXPECT_EQ(coach.value(QStringLiteral("step")).toString(), QStringLiteral("army"));
  EXPECT_EQ(coach.value(QStringLiteral("steps")).toList().size(), 4);
}

TEST_F(EconomyOverviewTest, TheCoachDoesNotStepBackWhenProgressIsLost) {
  auto baseline = App::Core::capture_economy_coach_baseline(request());
  Game::Systems::PlayerResourceRegistry::instance().add_harvested(
      k_owner, ResourceType::Wood, Game::Systems::k_cut_tree_wood_reward);
  add_unit(Game::Units::SpawnType::Home);
  auto* barracks = add_unit(Game::Units::SpawnType::Barracks);
  auto* production = barracks->add_component<Engine::Core::ProductionComponent>();
  production->in_progress = true;
  QVariantMap coach = App::Core::build_economy_coach_state(request(), baseline);
  ASSERT_EQ(coach.value(QStringLiteral("step")).toString(), QStringLiteral("army"));

  production->in_progress = false;
  coach = App::Core::build_economy_coach_state(request(), baseline);
  EXPECT_EQ(coach.value(QStringLiteral("step")).toString(), QStringLiteral("army"));
  EXPECT_EQ(coach.value(QStringLiteral("step_index")).toInt(), 3);
}

TEST_F(EconomyOverviewTest, TheCoachFinishesOnceAnArmyHasBeenRaised) {
  auto baseline = App::Core::capture_economy_coach_baseline(request());
  Game::Systems::PlayerResourceRegistry::instance().add_harvested(
      k_owner, ResourceType::Wood, 40);
  add_unit(Game::Units::SpawnType::Home);

  for (int i = 0; i < 8; ++i) {
    add_unit(Game::Units::SpawnType::Archer);
  }
  ASSERT_GE(Game::Systems::troop_count_for(world, k_owner),
            App::Core::k_economy_coach_army_manpower);

  const QVariantMap coach = App::Core::build_economy_coach_state(request(), baseline);
  EXPECT_TRUE(coach.value(QStringLiteral("complete")).toBool())
      << coach.value(QStringLiteral("step")).toString().toStdString();
}

TEST_F(EconomyOverviewTest, AResumedMatchDoesNotRestartTheCoach) {
  Game::Systems::PlayerResourceRegistry::instance().add_harvested(
      k_owner, ResourceType::Wood, Game::Systems::k_cut_tree_wood_reward);

  auto baseline = App::Core::capture_economy_coach_baseline(request());
  const QVariantMap coach = App::Core::build_economy_coach_state(request(), baseline);
  EXPECT_TRUE(coach.value(QStringLiteral("complete")).toBool())
      << "a save loaded 25 minutes in should not tell the player to build a Home; step "
      << coach.value(QStringLiteral("step")).toString().toStdString();
}

TEST_F(EconomyOverviewTest, APrebuiltCityDoesNotPromptToBuildThreeHomes) {
  for (int i = 0; i < 4; ++i) {
    add_unit(Game::Units::SpawnType::Home);
  }
  for (int i = 0; i < 12; ++i) {
    add_unit(Game::Units::SpawnType::Archer);
  }
  ASSERT_GE(Game::Systems::troop_count_for(world, k_owner),
            App::Core::k_economy_coach_army_manpower * 2);

  auto baseline = App::Core::capture_economy_coach_baseline(request());
  const QVariantMap coach = App::Core::build_economy_coach_state(request(), baseline);
  EXPECT_TRUE(coach.value(QStringLiteral("complete")).toBool());
}

TEST_F(EconomyOverviewTest, AnotherOwnersWorkForceIsNotCounted) {
  auto* builder = add_unit(Game::Units::SpawnType::Builder, 2);
  auto* production = builder->add_component<Engine::Core::BuilderProductionComponent>();
  production->product_type = std::string(Game::Systems::k_builder_product_cut_tree);
  production->in_progress = true;
  production->has_task_target = true;

  const QVariantList entries = App::Core::build_resource_overview(request());
  EXPECT_EQ(entry_for(entries, QStringLiteral("wood"))
                .value(QStringLiteral("gathering_workers"))
                .toInt(),
            0);
  EXPECT_EQ(App::Core::build_production_help(request())
                .value(QStringLiteral("builder_count"))
                .toInt(),
            0);
}

class EconomyViewModelTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(settings_dir.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings_dir.path());
    App::Core::UserSettings::clear();
  }

  void TearDown() override { App::Core::UserSettings::clear(); }

  QTemporaryDir settings_dir;
};

TEST_F(EconomyViewModelTest, AResourceIsFoundByItsKey) {
  App::ViewModels::EconomyViewModel view_model;
  QVariantMap wood;
  wood[QStringLiteral("key")] = QStringLiteral("wood");
  wood[QStringLiteral("amount")] = 120;
  view_model.set_resources({wood});

  EXPECT_EQ(view_model.resource(QStringLiteral("wood"))
                .value(QStringLiteral("amount"))
                .toInt(),
            120);
  EXPECT_TRUE(view_model.resource(QStringLiteral("food")).isEmpty());
}

TEST_F(EconomyViewModelTest, ThePromptsAreShownUntilTheyAreDismissed) {
  App::ViewModels::EconomyViewModel view_model;
  EXPECT_TRUE(view_model.coach_enabled());
  EXPECT_FALSE(view_model.coach_visible()) << "nothing to show before a mission";

  QVariantMap coach;
  coach[QStringLiteral("step")] = QStringLiteral("gather");
  view_model.set_coach(coach);
  view_model.set_coach_available(true);
  EXPECT_TRUE(view_model.coach_visible());

  view_model.dismiss_coach();
  EXPECT_FALSE(view_model.coach_visible());
  EXPECT_FALSE(App::Core::UserSettings::load_ui_economy_coach())
      << "a dismissal must outlive the mission";
}

TEST_F(EconomyViewModelTest, AMissionWithoutACoachNeverShowsThePrompts) {
  App::ViewModels::EconomyViewModel view_model;
  QVariantMap coach;
  coach[QStringLiteral("step")] = QStringLiteral("gather");
  view_model.set_coach(coach);
  EXPECT_FALSE(view_model.coach_visible()) << "a spectated match has no coach";
}

TEST_F(EconomyViewModelTest, ClearingDropsEverythingTheLastMissionPushed) {
  App::ViewModels::EconomyViewModel view_model;
  QVariantMap entry;
  entry[QStringLiteral("key")] = QStringLiteral("wood");
  view_model.set_resources({entry});
  view_model.set_help(entry);
  view_model.set_coach(entry);
  view_model.set_coach_available(true);
  ASSERT_TRUE(view_model.coach_visible());

  view_model.clear();
  EXPECT_TRUE(view_model.resources().isEmpty());
  EXPECT_TRUE(view_model.help().isEmpty());
  EXPECT_TRUE(view_model.coach().isEmpty());
  EXPECT_FALSE(view_model.coach_visible());
}

} // namespace
