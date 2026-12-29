#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <array>
#include <gtest/gtest.h>
#include <map>
#include <set>
#include <sstream>
#include <string>

#include "app/economy/production_readouts.h"
#include "app/orders/rts_action_model.h"
#include "app/session/skirmish_loader.h"
#include "core/component.h"
#include "core/world.h"
#include "game/command/command_validator.h"
#include "game/map/base_options.h"
#include "game/map/map_definition.h"
#include "game/map/map_loader.h"
#include "game/map/terrain_service.h"
#include "game/map/visibility_service.h"
#include "game/mission/skirmish_setup.h"
#include "game/session/map_session.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"
#include "game/systems/cursed_gold_vein_system.h"
#include "game/systems/default_content.h"
#include "game/systems/economy/build_site.h"
#include "game/systems/economy/nation_economy_system.h"
#include "game/systems/economy/nation_recruitment.h"
#include "game/systems/economy/production_service.h"
#include "game/systems/economy/recruitment_gate.h"
#include "game/systems/global_stats_registry.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/runtime_system_registry.h"
#include "game/systems/undead_awakening_system.h"
#include "game/systems/victory_service.h"
#include "game/units/spawn_type.h"
#include "game/wildlife/wildlife_system.h"
#include "render/scene/scene_renderer.h"
#include "scene/camera.h"

namespace {

constexpr std::array<const char*, 8> k_skirmish_maps = {
    "map_amber_delta.json",
    "map_carthage.json",
    "map_copper_canyons.json",
    "map_forest.json",
    "map_mountain.json",
    "map_rivers.json",
    "map_rome.json",
    "map_spanish_grove.json",
};

auto every_seat(const Game::Map::MapDefinition& def) -> QVariantList {
  std::set<int> seats;
  for (const auto& option : Game::Map::collect_base_options(def)) {
    if (option.default_player_id > 0) {
      seats.insert(option.default_player_id);
    }
  }
  QVariantList configs;
  for (const int seat : seats) {
    QVariantMap config;
    config["player_id"] = seat;
    config["team_id"] = seat;
    config["colorHex"] = QStringLiteral("#808080");
    config["isHuman"] = seat == 1;
    config["nationId"] =
        seat % 2 == 1 ? QStringLiteral("roman_republic") : QStringLiteral("carthage");
    configs.append(config);
  }
  return configs;
}

class SkirmishCampStartTest : public ::testing::TestWithParam<const char*> {
protected:
  void SetUp() override {
    auto& nations = Game::Systems::NationRegistry::instance();
    nations.clear();
    Game::Systems::initialize_default_content(nations);
    Game::Systems::OwnerRegistry::instance().clear();
    Game::Systems::GlobalStatsRegistry::instance().clear();
  }

  void TearDown() override {
    Game::Map::TerrainService::instance().clear();
    Game::Map::VisibilityService::instance().reset();
    Game::Systems::GlobalStatsRegistry::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::OwnerRegistry::instance().clear();
  }
};

TEST_P(SkirmishCampStartTest, EverySeatStartsWithAWorkingCamp) {
  const QString path =
      QStringLiteral("assets/maps/%1").arg(QString::fromLatin1(GetParam()));
  Game::Map::MapDefinition def;
  QString error;
  ASSERT_TRUE(Game::Map::MapLoader::load_from_json_file(path, def, &error))
      << path.toStdString() << ": " << error.toStdString();

  Engine::Core::World world;
  Render::GL::Renderer renderer{Render::ShaderQuality::None};
  Render::GL::Camera camera;
  App::Core::SkirmishLoader loader{world, renderer, camera};
  loader.set_camp_start_enabled(true);
  Game::Systems::register_runtime_systems(world);
  int selected_player_id = 1;
  const auto result = loader.start(path, every_seat(def), 1, true, selected_player_id);
  ASSERT_TRUE(result.ok) << path.toStdString() << ": "
                         << result.error_message.toStdString();
  Game::Systems::NavGrid::prewarm();

  const auto& owners = Game::Systems::OwnerRegistry::instance();
  const auto& camps = loader.camp_start_reports();
  int seats = 0;
  for (const auto& camp : camps) {
    ++seats;
    std::ostringstream where;
    where << path.toStdString() << " owner " << camp.owner_id;
    ASSERT_TRUE(owners.is_player(camp.owner_id) || owners.is_ai(camp.owner_id))
        << where.str();

    int builders = 0;
    int owned_farms = 0;
    for (auto* entity : world.collect_entities_with<Engine::Core::UnitComponent>()) {
      const auto* unit = entity->get_component<Engine::Core::UnitComponent>();
      if (unit == nullptr || unit->owner_id != camp.owner_id || unit->health <= 0) {
        continue;
      }
      builders += unit->spawn_type == Game::Units::SpawnType::Builder ? 1 : 0;
      owned_farms += unit->spawn_type == Game::Units::SpawnType::Farm ? 1 : 0;
    }
    EXPECT_EQ(camp.homes.size(), 2U) << where.str() << ": homes raised";
    EXPECT_GE(owned_farms, 1) << where.str()
                              << ": no farm raised and none owned already";
    EXPECT_GE(builders, 3) << where.str() << ": builder crews";
    EXPECT_EQ(camp.squads.size(), 2U) << where.str() << ": fighting squads";

    const auto* hall = world.get_entity(camp.barracks);
    ASSERT_NE(hall, nullptr) << where.str();
    EXPECT_GE(
        hall->get_component<Engine::Core::ProductionComponent>()->manpower_available,
        200)
        << where.str() << ": barracks reserve";
    const auto gate = Game::Systems::barracks_gate(
                          *hall->get_component<Engine::Core::TransformComponent>())
                          .position;
    std::vector<Engine::Core::EntityID> raised = camp.homes;
    raised.insert(raised.end(), camp.farms.begin(), camp.farms.end());
    for (const auto id : raised) {
      const auto* transform =
          world.get_entity(id)->get_component<Engine::Core::TransformComponent>();
      EXPECT_NE(Game::Systems::site_access_on_foot(
                    gate.x(), gate.z(), transform->position.x, transform->position.z),
                Game::Systems::SiteAccess::CutOff)
          << where.str() << ": the camp building at " << transform->position.x << ","
          << transform->position.z << " cannot be walked to from the barracks gate";
    }
  }
  EXPECT_GE(seats, 2) << path.toStdString() << ": no seats were raised";
}

TEST(SkirmishRulesTest, TwoFordsCheckpointsPayAndTheHoldResetsOnRecapture) {
  using Game::Systems::NationEconomySystem;
  using Game::Systems::ResourceType;
  using Game::Units::SpawnType;
  Game::Session::SessionContext session;
  const Game::Session::ScopedSession active(session);
  auto& world = session.world();
  session.stats().initialize();
  Game::Systems::register_runtime_systems(world);
  Game::Systems::VictoryService victory{
      {session.stats(), session.owners(), session.nations(), session.economy()}};

  const QVariantMap rules{{"mode", "domination"},
                          {"checkpointIncome", true},
                          {"squads", 4},
                          {"wood", 600},
                          {"iron", 0}};
  const QVariantMap local{{"player_id", 1},
                          {"team_id", 1},
                          {"isHuman", true},
                          {"nationId", "roman_republic"},
                          {"skirmishRules", rules}};
  const QVariantMap rival{
      {"player_id", 2}, {"team_id", 2}, {"isHuman", false}, {"nationId", "carthage"}};
  const auto match = Game::Mission::set_up_skirmish(
      session,
      {.map_path = QStringLiteral("assets/maps/map_rivers.json"),
       .player_configs = {local, rival}},
      &victory);
  ASSERT_TRUE(match.ok) << match.error.toStdString();
  EXPECT_EQ(session.economy().get(1, ResourceType::Wood), 600);
  EXPECT_EQ(session.economy().get(2, ResourceType::Iron), 0);
  auto* economy = world.get_system<NationEconomySystem>();
  ASSERT_NE(economy, nullptr);
  EXPECT_EQ(economy->checkpoint_status(world, 1).total, 2);
  std::vector<Engine::Core::EntityID> camps;
  int squads = 0;
  for (auto [id, unit] : world.view<Engine::Core::UnitComponent>()) {
    if (unit.owner_id == 1 && (unit.spawn_type == SpawnType::Swordsman ||
                               unit.spawn_type == SpawnType::Spearman ||
                               unit.spawn_type == SpawnType::Velites)) {
      ++squads;
    }
    if (economy->is_checkpoint(id)) {
      camps.push_back(id);
      unit.owner_id = 1;
    }
  }
  EXPECT_EQ(squads, 4);
  ASSERT_EQ(camps.size(), 2U);
  const int gold = session.economy().get(1, ResourceType::Gold);
  economy->update(&world, 29.0F);
  EXPECT_EQ(session.economy().get(1, ResourceType::Gold), gold);
  const auto saved = economy->serialize_state();
  economy->restore_state(saved);
  economy->update(&world, 1.0F);
  EXPECT_EQ(session.economy().get(1, ResourceType::Gold), gold + 50);
  auto* camp = world.try_get<Engine::Core::UnitComponent>(camps[0]);
  ASSERT_NE(camp, nullptr);
  camp->owner_id = 2;
  economy->update(&world, 1.0F);
  EXPECT_EQ(economy->checkpoint_status(world, 1).seconds_held, 0);
  world.try_get<Engine::Core::UnitComponent>(camps[0])->owner_id = 1;
  economy->update(&world, 89.0F);
  victory.update(world, 1.0F);
  EXPECT_FALSE(victory.is_game_over());
  economy->update(&world, 1.0F);
  victory.update(world, 1.0F);
  EXPECT_EQ(victory.get_victory_state(), QStringLiteral("victory"));
}

TEST(EconomyOnlyTest, ACommanderOnlyMapStillStartsWithBuilders) {
  Game::Session::SessionContext session;
  const Game::Session::ScopedSession active(session);
  session.set_match_mode(Game::Session::MatchMode::EconomyOnly);
  Game::Systems::initialize_default_content(session.nations());
  session.stats().initialize();
  auto& world = session.world();
  Render::GL::Renderer renderer{Render::ShaderQuality::None};
  Render::GL::Camera camera;
  App::Core::SkirmishLoader loader{world, renderer, camera};
  loader.set_camp_start_enabled(true);
  int selected = 1;
  const auto match =
      loader.start("assets/maps/map_iron_sepulcher_watch.json",
                   {QVariantMap{{"player_id", 1}, {"team_id", 1}, {"isHuman", true}}},
                   selected,
                   true,
                   selected);
  ASSERT_TRUE(match.ok) << match.error_message.toStdString();
  int builders = 0;
  for (auto [id, unit] : world.view<Engine::Core::UnitComponent>()) {
    EXPECT_FALSE(Game::Units::is_combatant_spawn(unit.spawn_type));
    builders += unit.spawn_type == Game::Units::SpawnType::Builder;
  }
  EXPECT_GT(builders, 0);
}

TEST(EconomyOnlyTest, AWorkingSettlementHasNoArmyOrScriptedOpposition) {
  using Game::Systems::ProductionResult;
  using Game::Systems::ProductionService;
  using Game::Units::SpawnType;
  using Game::Units::TroopType;
  Game::Session::SessionContext session;
  const Game::Session::ScopedSession active(session);
  auto& world = session.world();
  session.stats().initialize();
  Game::Systems::register_runtime_systems(world);
  Game::Systems::VictoryService victory{
      {session.stats(), session.owners(), session.nations(), session.economy()}};

  const QString path = QStringLiteral("assets/maps/map_forest.json");
  const QVariantMap seat{{"player_id", 2},
                         {"team_id", 1},
                         {"isHuman", true},
                         {"nationId", "carthage"},
                         {"baseKey", "p1_barracks"}};
  const auto match = Game::Mission::set_up_skirmish(session,
                                                    {.map_path = path,
                                                     .player_configs = {seat},
                                                     .starting_gold = 1000,
                                                     .economy_only = true},
                                                    &victory);
  ASSERT_TRUE(match.ok) << match.error.toStdString();
  EXPECT_EQ(match.local_owner, 2);
  EXPECT_TRUE(session.owners().get_ai_owner_ids().empty());
  EXPECT_EQ(session.economy().get(2, Game::Systems::ResourceType::Gold), 1000);
  EXPECT_TRUE(victory.objectives().empty());
  auto* undead = world.get_system<Game::Systems::UndeadAwakeningSystem>();
  ASSERT_NE(undead, nullptr);
  EXPECT_FALSE(undead->has_zone("east_barrow"));
  auto* veins = world.get_system<Game::Systems::CursedGoldVeinSystem>();
  ASSERT_NE(veins, nullptr);
  EXPECT_EQ(veins->vein_count(), 0U);
  auto* wildlife = world.get_system<Game::Wildlife::WildlifeSystem>();
  ASSERT_NE(wildlife, nullptr);
  EXPECT_TRUE(wildlife->settings().sheep.enabled);
  EXPECT_FALSE(wildlife->settings().wolves.enabled);

  Engine::Core::EntityID barracks = 0;
  Engine::Core::EntityID builder = 0;
  int farms = 0;
  int homes = 0;
  for (auto [id, unit] : world.view<Engine::Core::UnitComponent>()) {
    EXPECT_EQ(unit.owner_id, 2);
    EXPECT_FALSE(Game::Units::is_combatant_spawn(unit.spawn_type));
    if (unit.spawn_type == SpawnType::Barracks) {
      barracks = id;
    } else if (unit.spawn_type == SpawnType::Builder) {
      builder = id;
    }
    farms += unit.spawn_type == SpawnType::Farm;
    homes += unit.spawn_type == SpawnType::Home;
  }
  ASSERT_NE(barracks, 0U);
  ASSERT_NE(builder, 0U);
  session.selection().select_unit(builder);
  const auto actions = App::Core::get_action_states({.world = &world});
  EXPECT_TRUE(actions.value("guard").toMap().value("hidden").toBool());
  EXPECT_TRUE(actions.value("build").toMap().value("enabled").toBool());
  EXPECT_TRUE(
      App::Core::filter_selected_units_for_action(&world, {builder}, "patrol").empty());
  EXPECT_GT(farms, 0);
  EXPECT_GT(homes, 0);
  const auto items = App::Economy::selected_builder_state(&world)
                         .value("buildable_items")
                         .toStringList();
  EXPECT_TRUE(items.contains("marketplace"));
  EXPECT_FALSE(items.contains("mercenary_camp"));
  EXPECT_FALSE(items.contains("catapult"));
  EXPECT_FALSE(
      Game::Command::validate(
          world,
          {.owner_id = 2,
           .payload = Game::Command::StartConstruction{{builder}, "defense_tower"}})
          .accepted());
  EXPECT_EQ(ProductionService::start_production(world, barracks, TroopType::Swordsman),
            ProductionResult::NotInRoster);
  EXPECT_FALSE(ProductionService::toggle_repeat(world, barracks, TroopType::Swordsman));
  EXPECT_EQ(ProductionService::start_production(world, barracks, TroopType::Builder),
            ProductionResult::Success);
  for (int tick = 0; tick < 60; ++tick) {
    session.step();
    victory.update(world, 1.0F / 60.0F);
  }
  EXPECT_FALSE(victory.is_game_over());

  // A normal solo match on the very same map keeps its scripted enemies.
  Game::Map::MapDefinition def;
  QString error;
  ASSERT_TRUE(Game::Map::MapLoader::load_from_json_file(path, def, &error));
  session.set_match_mode(Game::Session::MatchMode::Skirmish);
  Game::Session::configure_map_systems(world, def, &victory);
  EXPECT_TRUE(undead->has_zone("east_barrow"));
  EXPECT_TRUE(Game::Systems::nation_may_build(world, 2, "mercenary_camp"));
  session.set_match_mode(Game::Session::MatchMode::EconomyOnly);
  (void)Game::Session::restore_map_session(
      {.world = &world, .map = &def, .victory_service = &victory});
  EXPECT_FALSE(undead->has_zone("east_barrow"));
}

INSTANTIATE_TEST_SUITE_P(ShippedSkirmishMaps,
                         SkirmishCampStartTest,
                         ::testing::ValuesIn(k_skirmish_maps),
                         [](const ::testing::TestParamInfo<const char*>& info) {
                           std::string name = info.param;
                           name = name.substr(4, name.size() - 9);
                           return name;
                         });

} // namespace
