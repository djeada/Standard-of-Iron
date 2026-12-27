#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <gtest/gtest.h>

#include "app/core/mod_manager.h"
#include "app/session/multiplayer_coordinator.h"
#include "game/command/replay.h"
#include "game/map/json_file.h"
#include "game/map/map_catalog.h"
#include "game/map/map_context.h"
#include "game/map/mission_catalog.h"
#include "game/map/mission_loader.h"
#include "game/mods/mod_registry.h"
#include "game/systems/persistence/save_load_service.h"

namespace {

using Game::Map::MapCatalog;
using Game::Map::MissionCatalog;
using Game::Mods::registry;
using Game::Systems::SaveLoadService;

class ModRuntimeTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(directory.isValid());
    ASSERT_TRUE(QDir(directory.path()).mkdir("hillwatch"));
    ASSERT_TRUE(write("manifest.json", manifest));
    ASSERT_TRUE(registry().initialize(directory.path()));
    ASSERT_FALSE(registry().has_active_mods());
  }

  void TearDown() override {
    Game::Map::MapContextStore::clear();
    EXPECT_TRUE(registry().initialize(QString{}));
  }

  auto path(const QString& name) const -> QString {
    return directory.filePath(QStringLiteral("hillwatch/") + name);
  }

  auto write(const QString& name, const QJsonObject& object) const -> bool {
    QFile file(path(name));
    const auto bytes = QJsonDocument(object).toJson(QJsonDocument::Compact);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
  }

  QTemporaryDir directory;
  QJsonObject manifest{{"id", "hillwatch"},
                       {"schema", 1},
                       {"engine", "0.4"},
                       {"name", "Hillwatch"},
                       {"version", "1.0.0"}};
};

TEST_F(ModRuntimeTest, ManagerKeepsTheSavedOrderWhenAChangeIsRejected) {
  manifest["author"] = "Hillwatch Team";
  manifest["dependencies"] = QJsonArray{"valley"};
  ASSERT_TRUE(write("manifest.json", manifest));
  ASSERT_TRUE(QDir(directory.path()).mkdir("valley"));
  auto base = manifest;
  base["id"] = "valley";
  base["name"] = "Valley";
  base.remove("dependencies");
  ASSERT_TRUE(write("../valley/manifest.json", base));

  ModManager manager;
  manager.refresh(false);
  ASSERT_EQ(manager.entries().size(), 2);
  manager.set_enabled("valley", true);
  manager.set_enabled("hillwatch", true);
  ASSERT_TRUE(manager.error().isEmpty()) << manager.error().toStdString();
  EXPECT_TRUE(manager.selection_valid());
  EXPECT_TRUE(manager.needs_restart());
  EXPECT_EQ(manager.active_count(), 0);
  EXPECT_EQ(manager.selected_count(), 2);
  const auto entries = manager.entries();
  EXPECT_EQ(entries.front().toMap().value("author").toString(), "Hillwatch Team");
  EXPECT_EQ(entries.front().toMap().value("folder").toString(), "hillwatch");
  EXPECT_EQ(entries.front().toMap().value("load_position").toInt(), 2);
  EXPECT_EQ(entries.back().toMap().value("load_position").toInt(), 1);

  manager.set_enabled("valley", false);
  EXPECT_FALSE(manager.error().isEmpty());
  EXPECT_TRUE(manager.selection_valid());
  EXPECT_TRUE(manager.needs_restart());
  EXPECT_EQ(manager.entries(), entries);
  ASSERT_TRUE(registry().initialize(directory.path()));
  EXPECT_EQ(registry().active_ids(), (QStringList{"valley", "hillwatch"}));
  EXPECT_FALSE(registry().needs_restart());
}

TEST_F(ModRuntimeTest, RemovingAPackageKeepsItActionableUntilRestart) {
  ASSERT_TRUE(QDir(directory.path()).mkdir("valley"));
  auto other = manifest;
  other["id"] = "valley";
  ASSERT_TRUE(write("../valley/manifest.json", other));
  ASSERT_TRUE(registry().set_enabled("valley", true));
  ASSERT_TRUE(registry().set_enabled("hillwatch", true));
  ASSERT_TRUE(registry().initialize(directory.path()));

  ModManager manager;
  ASSERT_TRUE(QFile::remove(path("manifest.json")));
  manager.refresh(true);
  EXPECT_FALSE(manager.selection_valid());
  EXPECT_FALSE(manager.needs_restart());
  EXPECT_EQ(manager.active_count(), 2);
  EXPECT_EQ(manager.selected_count(), 2);
  ASSERT_EQ(manager.entries().size(), 2);
  const auto missing = manager.entries().back().toMap();
  EXPECT_EQ(missing.value("id").toString(), "hillwatch");
  EXPECT_TRUE(missing.value("enabled").toBool());
  EXPECT_FALSE(missing.value("error").toString().isEmpty());
  EXPECT_EQ(missing.value("load_position").toInt(), 0);

  manager.set_enabled("hillwatch", false);
  ASSERT_TRUE(manager.selection_valid()) << manager.error().toStdString();
  EXPECT_TRUE(manager.needs_restart());
  EXPECT_EQ(manager.selected_count(), 1);
  EXPECT_EQ(manager.active_count(), 2);
  EXPECT_TRUE(manager.error().isEmpty());
  ASSERT_TRUE(registry().initialize(directory.path()));
  manager.refresh(false);
  EXPECT_EQ(manager.entries().size(), 1);
  EXPECT_EQ(registry().active_ids(), QStringList{"valley"});
}

TEST_F(ModRuntimeTest, RefreshReloadsOnlyTheUnchangedActiveProfile) {
  manifest["translations"] = QJsonObject{{"de", "de.json"}};
  ASSERT_TRUE(write("de.json", {{"Keep", "Burg"}}));
  ASSERT_TRUE(write("manifest.json", manifest));
  ASSERT_TRUE(registry().set_enabled("hillwatch", true));
  ASSERT_TRUE(registry().initialize(directory.path()));
  ModManager manager;
  int reloads = 0;
  QObject::connect(&manager,
                   &ModManager::translations_reloaded,
                   &manager,
                   [&reloads]() { ++reloads; });
  ASSERT_TRUE(write("de.json", {{"Keep", "Festung"}}));
  manager.refresh(true);
  EXPECT_EQ(reloads, 1);
  EXPECT_EQ(registry().translate("de", "Keep"), "Festung");
  EXPECT_FALSE(manager.needs_restart());

  manifest["version"] = "1.0.1";
  ASSERT_TRUE(write("manifest.json", manifest));
  ASSERT_TRUE(write("de.json", {{"Keep", "Turm"}}));
  manager.refresh(true);
  EXPECT_TRUE(manager.needs_restart());
  EXPECT_TRUE(manager.selection_valid());
  EXPECT_EQ(registry().translate("de", "Keep"), "Festung");
  EXPECT_EQ(reloads, 1);
  manager.disable_all();
  EXPECT_TRUE(manager.needs_restart());
  EXPECT_EQ(manager.selected_count(), 0);
  EXPECT_EQ(manager.active_count(), 1);
}

TEST_F(ModRuntimeTest, OnlyDeclaredSkirmishesAndMissionsReachTheirMenus) {
  const auto base_maps = MapCatalog::available_maps().size();
  const auto base_missions = MissionCatalog::standalone_missions().size();
  auto field = Game::Map::read_json_object("assets/maps/map_rivers.json");
  ASSERT_FALSE(field.isEmpty());
  field["name"] = "Hillwatch Crossing";
  field["player_map_version"] = 1;
  ASSERT_TRUE(write("crossing.json", field));
  auto terrain = Game::Map::read_json_object("assets/maps/map_sallow_ford.json");
  ASSERT_FALSE(terrain.isEmpty());
  terrain["name"] = "Hillwatch Pass";
  ASSERT_TRUE(write("pass.json", terrain));

  const QString id = QStringLiteral("hillwatch.ford");
  auto mission =
      Game::Map::read_json_object("assets/missions/hold_the_sallow_ford.json");
  ASSERT_FALSE(mission.isEmpty());
  mission["id"] = id;
  mission["title"] = "Defend Hillwatch";
  mission["map_path"] = "pass.json";
  auto player = mission.value("player_setup").toObject();
  player["nation"] = "hillwatch.guard";
  mission["player_setup"] = player;
  ASSERT_TRUE(write("scenario.json", mission));
  manifest["missions"] = QJsonArray{"scenario.json"};
  manifest["maps"] = QJsonArray{"crossing.json"};
  manifest["battlefields"] = QJsonArray{"pass.json"};
  manifest["troops"] = QJsonArray{QJsonObject{
      {"id", "hillwatch.pike"}, {"name", "Hillwatch Pike"}, {"base", "spearman"}}};
  manifest["nations"] =
      QJsonArray{QJsonObject{{"id", "hillwatch.guard"},
                             {"name", "Hillwatch Guard"},
                             {"base", "roman_republic"},
                             {"troops", QJsonObject{{"spearman", "hillwatch.pike"}}}}};
  ASSERT_TRUE(write("manifest.json", manifest));
  ASSERT_TRUE(registry().set_enabled("hillwatch", true))
      << registry().error().toStdString();
  EXPECT_TRUE(MissionCatalog::resolve_mission_file(id).isEmpty());
  EXPECT_EQ(MapCatalog::available_maps().size(), base_maps);

  ASSERT_TRUE(registry().initialize(directory.path()))
      << registry().error().toStdString();
  const auto maps = MapCatalog::available_maps();
  ASSERT_EQ(maps.size(), base_maps + 1);
  EXPECT_EQ(maps.back().toMap().value("path").toString(),
            QFileInfo(path("crossing.json")).canonicalFilePath());
  const auto missions = MissionCatalog::standalone_missions();
  ASSERT_EQ(missions.size(), base_missions + 1);
  QVariantMap row;
  for (const auto& entry : missions) {
    if (entry.toMap().value("mission_id").toString() == id) {
      row = entry.toMap();
    }
  }
  ASSERT_FALSE(row.isEmpty());
  EXPECT_EQ(row.value("player_nation_name").toString(),
            QStringLiteral("Hillwatch Guard"));
  bool named_pikes = false;
  const auto force = row.value("starting_force").toList();
  for (const auto& unit : force) {
    if (unit.toMap().value("mod_troop_id").toString() == "hillwatch.pike") {
      EXPECT_EQ(unit.toMap().value("display_name").toString(),
                QStringLiteral("Hillwatch Pike"));
      named_pikes = true;
    }
  }
  EXPECT_TRUE(named_pikes);
  const auto file = MissionCatalog::resolve_mission_file(id);
  EXPECT_EQ(file, QFileInfo(path("scenario.json")).canonicalFilePath());
  EXPECT_EQ(file, row.value("file_path").toString());
  Game::Mission::MissionDefinition definition;
  QString error;
  ASSERT_TRUE(
      Game::Mission::MissionLoader::load_from_json_file(file, definition, &error))
      << error.toStdString();
  EXPECT_EQ(definition.map_path, QFileInfo(path("pass.json")).canonicalFilePath());
  EXPECT_TRUE(Game::Map::MapContextStore::acquire(definition.map_path, &error).valid())
      << error.toStdString();

  const auto profile = registry().profile_id();
  ASSERT_TRUE(QDir(directory.path()).rename("hillwatch", "renamed"));
  ASSERT_TRUE(registry().initialize(directory.path()));
  EXPECT_EQ(registry().profile_id(), profile);
  const auto relocated = registry().mission_path(id);
  EXPECT_EQ(relocated,
            QFileInfo(directory.filePath("renamed/scenario.json")).canonicalFilePath());
  EXPECT_EQ(registry().mission_map(relocated),
            QFileInfo(directory.filePath("renamed/pass.json")).canonicalFilePath());
  ASSERT_TRUE(registry().reset());
  EXPECT_EQ(MissionCatalog::resolve_mission_file(id), relocated);
  ASSERT_TRUE(registry().initialize(directory.path()));
  EXPECT_TRUE(MissionCatalog::resolve_mission_file(id).isEmpty());
  EXPECT_EQ(MapCatalog::available_maps().size(), base_maps);
  EXPECT_EQ(MissionCatalog::standalone_missions().size(), base_missions);
}

TEST_F(ModRuntimeTest, SwitchingProfilesIsolatesSavesAndReplayCompatibility) {
  const auto base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  const auto database = SaveLoadService::database_path();
  EXPECT_EQ(database, base + "/saves/saves.sqlite");
  const Game::Command::ReplayHeader original;
  ASSERT_TRUE(registry().initialize(directory.path(), true))
      << registry().error().toStdString();
  const QString profile = registry().profile_id();
  ASSERT_FALSE(profile.isEmpty());
  const auto root = QDir(base).filePath("mod-profiles/" + profile);
  EXPECT_EQ(SaveLoadService::database_path(), root + "/saves/saves.sqlite");
  EXPECT_EQ(SaveLoadService::exports_directory(), root + "/saves/exports");
  EXPECT_FALSE(original.compatibility_error().isEmpty());
  const Game::Command::ReplayHeader modded;
  EXPECT_TRUE(modded.compatibility_error().isEmpty());
  ASSERT_TRUE(registry().initialize(directory.path()));
  EXPECT_EQ(SaveLoadService::database_path(), database);
  EXPECT_TRUE(original.compatibility_error().isEmpty());
  EXPECT_FALSE(modded.compatibility_error().isEmpty());
}

TEST_F(ModRuntimeTest, ModdedProfilesCannotHostJoinOrRejoin) {
  ASSERT_TRUE(registry().initialize(directory.path(), true))
      << registry().error().toStdString();
  using Coordinator = App::Session::MultiplayerCoordinator;
  Coordinator game;
  QString error;
  EXPECT_FALSE(game.host({}, "Host", 0, 1, &error));
  EXPECT_FALSE(error.isEmpty());
  EXPECT_EQ(game.port(), 0);
  EXPECT_FALSE(game.join("127.0.0.1", 1, "Guest", {}, &error));
  EXPECT_FALSE(game.join("127.0.0.1", 1, "Guest", "rejoin", &error));
  EXPECT_EQ(game.role(), Coordinator::Role::None);
  EXPECT_EQ(game.phase(), Coordinator::Phase::Idle);
}

} // namespace
