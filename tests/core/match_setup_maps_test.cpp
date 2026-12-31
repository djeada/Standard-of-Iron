#include <QFile>
#include <QIODevice>
#include <QJSEngine>
#include <QJSValue>
#include <QJsonObject>
#include <QSet>
#include <QString>
#include <QTemporaryDir>
#include <QVariantList>
#include <QVariantMap>

#include <gtest/gtest.h>
#include <memory>
#include <mutex>
#include <set>

#include "app/core/client_context.h"
#include "app/input/cursor_mode.h"
#include "app/viewmodels/match_setup_view_model.h"
#include "game/map/map_catalog.h"
#include "game/map/map_loader.h"
#include "game/map/terrain_topology_audit.h"
#include "game/session/session_context.h"
#include "game/systems/default_content.h"
#include "game/systems/nation_registry.h"

namespace {

class StubClientHost : public App::Core::ClientHost {
public:
  void ensure_initialized() override {}

  auto lock_frame() -> std::unique_lock<std::recursive_mutex> override {
    return std::unique_lock<std::recursive_mutex>(m_mutex);
  }

  void set_cursor_mode(CursorMode) override {}

private:
  std::recursive_mutex m_mutex;
};

class ObserverRosterTest : public ::testing::Test {
protected:
  void SetUp() override {
    auto& session = Game::Session::SessionContext::active();
    session.nations().clear();
    Game::Systems::initialize_default_content(session.nations());
    m_context.session = &session;
    m_context.local_owner_id = 1;
    m_view_model =
        std::make_unique<App::ViewModels::MatchSetupViewModel>(m_context, m_host);
  }

  void TearDown() override {
    m_view_model.reset();
    Game::Session::SessionContext::active().nations().clear();
  }

  App::Core::ClientContext m_context{};
  StubClientHost m_host;
  std::unique_ptr<App::ViewModels::MatchSetupViewModel> m_view_model;
};

} // namespace

TEST_F(ObserverRosterTest, EverySlotIsSeatedUnderComputerControl) {
  const auto configs = m_view_model->build_observer_player_configs(
      QStringLiteral("assets/maps/map_spanish_grove.json"));

  ASSERT_EQ(configs.size(), 4) << "Sunbaked Terraces authors four camps";

  std::set<int> player_ids;
  std::set<int> teams;
  for (const QVariant& entry : configs) {
    const QVariantMap config = entry.toMap();
    EXPECT_FALSE(config.value("isHuman").toBool())
        << "an observed match seated a human";
    EXPECT_FALSE(config.value("nationId").toString().isEmpty());
    EXPECT_FALSE(config.value("commanderTroop").toString().isEmpty())
        << "an observed army marched without a commander";
    player_ids.insert(config.value("player_id").toInt());
    teams.insert(config.value("team_id").toInt());
  }

  EXPECT_EQ(player_ids, (std::set<int>{1, 2, 3, 4}));
  EXPECT_EQ(teams.size(), 2U) << "an observed match needs two sides to fight";
}

TEST_F(ObserverRosterTest, APlayedSkirmishSeatsExactlyOneHumanInTheFirstSlot) {
  const auto configs = m_view_model->build_observer_player_configs(
      QStringLiteral("assets/maps/map_spanish_grove.json"), true);

  ASSERT_EQ(configs.size(), 4);
  int humans = 0;
  for (const QVariant& entry : configs) {
    humans += entry.toMap().value("isHuman").toBool() ? 1 : 0;
  }
  EXPECT_EQ(humans, 1);
  EXPECT_TRUE(configs.first().toMap().value("isHuman").toBool());
  EXPECT_FALSE(configs.first().toMap().value("commanderTroop").toString().isEmpty());
  EXPECT_NE(configs.at(0).toMap().value("team_id").toInt(),
            configs.at(1).toMap().value("team_id").toInt())
      << "the player needs an opponent";
}

TEST_F(ObserverRosterTest, ATwoCampMapMakesAOneOnOne) {
  const auto configs = m_view_model->build_observer_player_configs(
      QStringLiteral("assets/maps/map_rivers.json"));

  ASSERT_EQ(configs.size(), 2);
  EXPECT_NE(configs.at(0).toMap().value("team_id").toInt(),
            configs.at(1).toMap().value("team_id").toInt());
}

TEST_F(ObserverRosterTest, AMapWithNothingToWatchIsRefused) {
  EXPECT_TRUE(m_view_model
                  ->build_observer_player_configs(
                      QStringLiteral("assets/maps/does_not_exist.json"))
                  .isEmpty());
  EXPECT_FALSE(m_view_model->start_observed_skirmish(
      QStringLiteral("assets/maps/does_not_exist.json")));
}

TEST_F(ObserverRosterTest, ReopeningTheScreenShowsEachBattlefieldOnce) {
  m_view_model->refresh_maps();
  const auto maps = m_view_model->maps();
  ASSERT_FALSE(maps.isEmpty());

  m_view_model->refresh_maps();
  EXPECT_EQ(m_view_model->maps(), maps);
}

TEST(MatchSetupMapListTest, TheRealCatalogueCarriesTheKeysTheListRowsReadByName) {
  const auto maps = Game::Map::MapCatalog::available_maps();
  ASSERT_FALSE(maps.isEmpty()) << "the shipped battlefields did not load";

  for (const auto& row : maps) {
    const auto entry = row.toMap();
    ASSERT_TRUE(entry.contains(QStringLiteral("path")))
        << "a battlefield row has no map path, so it can draw no preview";
    EXPECT_FALSE(entry.value(QStringLiteral("path")).toString().isEmpty());
    EXPECT_TRUE(entry.contains(QStringLiteral("name")));
    EXPECT_TRUE(entry.contains(QStringLiteral("thumbnail")))
        << "the rows cannot tell an authored thumbnail from a missing one";
  }
}

TEST_F(ObserverRosterTest, GeneratedMapsRoundTripThroughTheSkirmishLoader) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  QFile script(QStringLiteral("ui/qml/skirmish_map.js"));
  ASSERT_TRUE(script.open(QIODevice::ReadOnly));
  // Skip the QML-only .pragma library directive.
  script.readLine();
  QJSEngine engine;
  const auto source = QString::fromUtf8(script.readAll());
  auto generate = engine.evaluate(source + QStringLiteral("\ngenerate"));
  ASSERT_TRUE(generate.isCallable()) << generate.toString().toStdString();

  auto options = engine.newObject();
  options.setProperty("size", 240);
  options.setProperty("players", 6);
  options.setProperty("barracks", 12);
  options.setProperty("biome", QStringLiteral("alpine"));
  options.setProperty("seed", 123456789);
  const auto roll = [&]() {
    const auto value = generate.call({options, QStringLiteral("Test"), QString()});
    EXPECT_FALSE(value.isError()) << value.toString().toStdString();
    return QJsonObject::fromVariantMap(value.toVariant().toMap());
  };
  using Game::Map::MapCatalog;
  QSet<QString> paths;
  for (const char* landscape : {"river", "lakes", "highlands", "twin", "pass"}) {
    SCOPED_TRACE(landscape);
    options.setProperty("landscape", QString::fromLatin1(landscape));
    const auto map = roll();
    EXPECT_EQ(map, roll());
    const auto entry = MapCatalog::save_generated_map(map, directory.path());
    ASSERT_EQ(entry.value("playerCount").toInt(), 6);
    EXPECT_EQ(entry, MapCatalog::save_generated_map(map, directory.path()));
    const auto path = entry.value("path").toString();
    EXPECT_FALSE(paths.contains(path));
    paths.insert(path);
    EXPECT_EQ(m_view_model->map_bases(path).size(), 12);
    const auto observers = m_view_model->build_observer_player_configs(path);
    ASSERT_EQ(observers.size(), 6);
    for (const auto& seat : observers) {
      const auto config = seat.toMap();
      const int id = config.value(QStringLiteral("player_id")).toInt();
      EXPECT_EQ(config.value(QStringLiteral("baseKey")).toString(),
                QStringLiteral("p%1_barracks").arg(id));
    }

    Game::Map::MapDefinition loaded;
    QString error;
    ASSERT_TRUE(Game::Map::MapLoader::load_from_json_file(path, loaded, &error))
        << error.toStdString();
    EXPECT_EQ(loaded.grid.width, 240);
    EXPECT_EQ(loaded.biome.seed, 123456789U);
    EXPECT_EQ(loaded.spawns.size(), 12U);
    const auto audit = Game::Map::audit_terrain_topology(loaded);
    EXPECT_TRUE(audit.passed()) << audit.details.join('\n').toStdString();
  }

  options.setProperty("seed", 1);
  const auto changed = roll();
  const auto other = MapCatalog::save_generated_map(changed, directory.path());
  ASSERT_FALSE(other.isEmpty());
  EXPECT_FALSE(paths.contains(other.value("path").toString()));
  for (const auto& path : paths) {
    EXPECT_EQ(MapCatalog::load_single_map(path).value("playerCount").toInt(), 6);
  }

  options.setProperty("barracks", 5);
  EXPECT_TRUE(roll().isEmpty());
  EXPECT_TRUE(MapCatalog::save_generated_map({}, directory.path()).isEmpty());
}
