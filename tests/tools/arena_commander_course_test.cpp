#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>
#include <gtest/gtest.h>

#include "app/core/benchmark_action_fixture.h"
#include "game/commander/commander_handoff.h"
#include "game/commander/commander_runtime.h"
#include "game/commander/commander_trace_json.h"
#include "game/core/system_context.h"
#include "game/core/world.h"
#include "game/map/map_loader.h"
#include "game/map/match_loader.h"
#include "game/map/mission_loader.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/systems/default_content.h"
#include "game/systems/ford_system.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/navigation_service.h"
#include "game/systems/navigation/walkability.h"
#include "game/systems/navigation/wall_network_service.h"
#include "game/systems/navigation/wall_walk_network.h"
#include "game/systems/stamina_system.h"
#include "game/units/factory.h"

namespace {

constexpr auto k_directory = "tools/arena/feel/";

TEST(ArenaCommanderCourseTest, ProductionMissionHasStairsDryBridgeAndWetFord) {
  Game::Mission::MissionDefinition mission;
  QString error;
  ASSERT_TRUE(Game::Mission::MissionLoader::load_from_json_file(
      QString::fromLatin1(k_directory) + "course.mission.json", mission, &error))
      << error.toStdString();

  Game::Session::SessionContext session;
  const Game::Session::ScopedSession scope(session);
  Game::Systems::initialize_default_content(session.nations());
  auto& world = session.world();
  const auto match = Game::Map::load_match(mission.map_path, world, false);
  ASSERT_TRUE(match.ok) << match.error_message.toStdString();
  EXPECT_EQ(match.biome_seed, 4471U);
  ASSERT_EQ(match.grid_width, 128);
  ASSERT_EQ(match.grid_height, 128);
  const auto* commander = Game::Commander::find_commander(world, 1);
  ASSERT_NE(commander, nullptr);
  EXPECT_EQ(commander->get_id(), match.player_unit_id);
  ASSERT_NE(Game::Commander::find_commander(world, 2), nullptr);

  Game::Systems::NavGrid::initialize(match.grid_width, match.grid_height);
  Game::Systems::WallNetworkService::refresh_world(world);
  // Authored grid coordinates are half a tile off the centred world origin.
  const auto w = [](float cell) {
    return cell - 63.5F;
  };
  const auto& terrain = session.terrain();
  EXPECT_GT(terrain.ford_water_depth_at(w(52), w(64)), 0.0F);
  EXPECT_TRUE(terrain.is_walkable(52, 64));
  EXPECT_FALSE(terrain.is_walkable(68, 64));
  EXPECT_FALSE(terrain.is_on_bridge(w(68), w(64)));
  EXPECT_TRUE(terrain.is_on_bridge(w(84), w(64)));
  EXPECT_FLOAT_EQ(terrain.ford_water_depth_at(w(84), w(64)), 0.0F);
  EXPECT_GT(terrain.get_terrain_height(w(84), w(90)), 1.0F);
  EXPECT_GT(terrain.get_terrain_height(w(110), w(82)), 4.0F);
  EXPECT_GT(terrain.get_terrain_height(w(31), w(45)), 0.1F);

  // A stair leads up to the walk of the wall he runs along.
  const auto& walls = session.navigation().wall_walks().places();
  EXPECT_TRUE(std::ranges::any_of(walls, [&](const auto& place) {
    return place.piece.stair != 0 && place.middle.z == w(36);
  }));
}

auto course_routes() -> QJsonObject {
  QFile file(QString::fromLatin1(k_directory) + "course.routes.json");
  if (!file.open(QIODevice::ReadOnly)) {
    return {};
  }
  return QJsonDocument::fromJson(file.readAll()).object()["routes"].toObject();
}

TEST(ArenaCommanderCourseTest, AllRouteFixturesCanPlayThroughReturnToArmyView) {
  const auto routes = course_routes();
  ASSERT_FALSE(routes.isEmpty());
  for (auto it = routes.begin(); it != routes.end(); ++it) {
    SCOPED_TRACE(it.key().toStdString());
    const auto route = it.value().toObject();
    QString error;
    const auto fixture = App::Core::load_benchmark_action_fixture(
        QString::fromLatin1(k_directory) + route["fixture"].toString() + ".action.json",
        &error);
    ASSERT_TRUE(fixture.has_value()) << error.toStdString();
    EXPECT_DOUBLE_EQ(fixture->loop_seconds, 0.0);
    EXPECT_LT(fixture->duration_seconds(), route["seconds"].toDouble());
    ASSERT_GE(fixture->actions.size(), 3U);
    EXPECT_EQ(fixture->actions[1].action, QStringLiteral("commander_enter"));
    EXPECT_EQ(fixture->actions.back().action, QStringLiteral("commander_exit"));
  }
}

// Exercise the forward input on both crossing lanes without a GL context.
// The separate film runs add the complete mission, camera, AI and handoffs.
TEST(ArenaCommanderCourseTest, SprintCrossesTheFordAndBridgeWithDifferentSupport) {
  const auto routes = course_routes();
  QFile trace_file(qEnvironmentVariable("SOI_COMMANDER_COURSE_TRACE"));
  if (!trace_file.fileName().isEmpty()) {
    ASSERT_TRUE(trace_file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        << trace_file.errorString().toStdString();
  }
  for (const auto* lane : {"ford", "bridge"}) {
    SCOPED_TRACE(lane);
    Game::Session::SessionContext session;
    const Game::Session::ScopedSession scope(session);
    Game::Systems::initialize_default_content(session.nations());
    auto units = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*units);
    session.set_units(units);
    auto& world = session.world();
    Game::Map::MapDefinition map;
    QString error;
    ASSERT_TRUE(Game::Map::MapLoader::load_from_json_file(
        QString::fromLatin1(k_directory) + "course.map.json", map, &error))
        << error.toStdString();
    const auto start = routes[lane].toObject()["start"].toArray();
    ASSERT_EQ(start.size(), 2);
    ASSERT_FALSE(map.spawns.empty());
    map.spawns.front().x = start[0].toInt();
    map.spawns.front().z = start[1].toInt();
    auto& terrain = session.terrain();
    terrain.initialize(map);
    Game::Map::MapTransformer::apply_to_world(map, world);
    Game::Systems::NavGrid::initialize(map.grid.width, map.grid.height);
    Game::Systems::Walkability::refresh();
    auto* player = Game::Commander::find_commander(world, 1);
    ASSERT_NE(player, nullptr);
    Game::Commander::begin_control(*player);

    using Input = Game::Command::CommanderInputFrame;
    Input input{.commander = player->get_id(), .buttons = Input::Forward | Input::Run};
    Game::Commander::CommanderRuntime runtime;
    runtime.set_trace_enabled(true);
    Game::Systems::FordSystem fords({terrain});
    Game::Systems::StaminaSystem stamina;
    constexpr float dt = 1.0F / 60.0F;
    Engine::Core::SystemContext context(world, dt);
    int wet_ticks = 0;
    int deck_ticks = 0;
    float peak = 0.0F;
    for (int tick = 1; tick <= 690; ++tick) {
      input.sequence = tick;
      fords.update(&world, dt);
      ASSERT_TRUE(runtime.advance(world, input.commander, 1, input, dt));
      stamina.run(context);
      const auto& position = runtime.trace().motor.position;
      const auto depth = terrain.ford_water_depth_at(position.x(), position.z());
      const auto on_bridge = terrain.is_on_bridge(position.x(), position.z());
      wet_ticks += depth > 0;
      deck_ticks += on_bridge;
      peak = std::max(peak, position.y());
      if (trace_file.isOpen()) {
        auto trace = Game::Commander::commander_trace_json(runtime.trace());
        // Wall-clock profiling values vary even when the simulation is identical.
        trace.remove(QStringLiteral("costs"));
        const QJsonObject sample{
            {QStringLiteral("route"), QString::fromLatin1(lane)},
            {QStringLiteral("tick"), tick},
            {QStringLiteral("seed"), QString::number(session.rng_seed(), 16)},
            {QStringLiteral("ford_depth"), depth},
            {QStringLiteral("on_bridge"), on_bridge},
            {QStringLiteral("commander"), trace}};
        const auto line = QJsonDocument(sample).toJson(QJsonDocument::Compact) + '\n';
        ASSERT_EQ(trace_file.write(line), line.size());
      }
    }
    const bool ford = QString::fromLatin1(lane) == QStringLiteral("ford");
    EXPECT_EQ(runtime.trace().sequence, 690U);
    EXPECT_EQ(wet_ticks > 0, ford);
    EXPECT_EQ(deck_ticks > 0, !ford);
    const auto grid_z = runtime.trace().motor.position.z() + 63.5F;
    EXPECT_GT(grid_z, ford ? 69.0F : 89.0F);
    if (!ford) {
      EXPECT_GT(peak, 1.0F);
    }
    RecordProperty(std::string(lane) + "_wet_ticks", wet_ticks);
    RecordProperty(std::string(lane) + "_deck_ticks", deck_ticks);
    RecordProperty(std::string(lane) + "_end_z", std::to_string(grid_z));
  }
  if (trace_file.isOpen()) {
    ASSERT_TRUE(trace_file.flush());
  }
}

} // namespace
