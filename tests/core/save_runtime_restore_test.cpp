#include <QJsonObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <cstdint>
#include <gtest/gtest.h>
#include <utility>
#include <vector>

#include "app/core/client_context.h"
#include "app/persistence/save_load_coordinator.h"
#include "game/map/visibility_service.h"
#include "game/render_bridge/game_state_serializer.h"
#include "game/session/session_context.h"
#include "game/systems/match_snapshot.h"

namespace {

using App::Core::SaveLoadCoordinator;

struct RuntimeState {
  bool paused = false;
  float time_scale = 1.0F;
  int local_owner_id = 1;
  QString victory_state;
  CursorMode cursor_mode{CursorMode::Normal};
  int selected_player_id = 1;
  bool follow_selection = false;

  auto
  as_context(Game::Session::SessionContext& session) -> App::Core::ApplyRuntimeContext {
    return {.session = session,
            .paused = paused,
            .time_scale = time_scale,
            .local_owner_id = local_owner_id,
            .victory_state = victory_state,
            .cursor_mode = cursor_mode,
            .selected_player_id = selected_player_id,
            .follow_selection = follow_selection};
  }
};

TEST(SaveRuntimeRestoreTest, ALoadedMatchResumesEvenWhenTheSaveWasPaused) {
  Game::Session::SessionContext session;
  const Game::Session::ScopedSession scope(session);

  Game::Systems::RuntimeSnapshot snapshot;
  snapshot.paused = true;
  snapshot.time_scale = 2.0F;
  snapshot.local_owner_id = 3;

  RuntimeState runtime;
  const SaveLoadCoordinator coordinator;
  coordinator.apply_runtime_snapshot(snapshot, runtime.as_context(session));

  EXPECT_FALSE(runtime.paused) << "a restored battle must run";
  EXPECT_FLOAT_EQ(runtime.time_scale, 2.0F);
  EXPECT_EQ(runtime.local_owner_id, 3);
}

TEST(SaveRuntimeRestoreTest, ARunningSaveAlsoResumes) {
  Game::Session::SessionContext session;
  const Game::Session::ScopedSession scope(session);

  Game::Systems::RuntimeSnapshot snapshot;
  snapshot.paused = false;

  RuntimeState runtime;
  runtime.paused = true;
  const SaveLoadCoordinator coordinator;
  coordinator.apply_runtime_snapshot(snapshot, runtime.as_context(session));

  EXPECT_FALSE(runtime.paused);
}

TEST(SaveRuntimeRestoreTest, CrewsStillKnowTheGroundThatWasScoutedBeforeTheSave) {
  constexpr int k_size = 16;
  std::vector<std::uint8_t> scouted(static_cast<std::size_t>(k_size) * k_size, 0U);
  scouted[(3 * k_size) + 5] = 1U;

  Game::Session::SessionContext fought;
  QJsonObject metadata;
  {
    const Game::Session::ScopedSession scope(fought);
    fought.visibility().initialize(k_size, k_size, 1.0F);
    ASSERT_TRUE(fought.visibility().restore_explored(scouted, k_size, k_size));
    metadata = Game::Systems::GameStateSerializer::build_metadata(
        fought.world(), nullptr, {}, {});
  }

  Game::Session::SessionContext loaded;
  const Game::Session::ScopedSession scope(loaded);
  loaded.visibility().initialize(k_size, k_size, 1.0F);
  Game::Systems::GameStateSerializer::restore_visibility_from_metadata(
      loaded, 1, metadata);

  const auto* known = std::as_const(loaded.simulation_visibility()).grid_for(1);
  ASSERT_NE(known, nullptr) << "a crew would gather only what is in sight";
  EXPECT_EQ(known->state_at(5, 3), Game::Map::VisibilityState::Explored);
  EXPECT_EQ(known->state_at(9, 9), Game::Map::VisibilityState::Unseen);
}

TEST(SaveRuntimeRestoreTest, ASaveBringsBackTheLaunchOfItsBattle) {
  const QString map = QStringLiteral(":/assets/maps/map_rivers.json");
  const App::Core::MatchLaunch launch{
      .kind = QStringLiteral("skirmish"),
      .reference = map,
      .map_path = map,
      .player_configs = {QVariantMap{{"player_id", 2},
                                     {"team_id", 1},
                                     {"isHuman", true},
                                     {"nationId", "carthaginian_empire"}}},
      .starting_gold = 2000};
  QJsonObject saved{{"economy_only", true}, {"difficulty", "hard"}};
  App::Core::write_launch(launch, saved);

  const auto loaded = App::Core::read_launch(saved, map);
  ASSERT_TRUE(loaded.has_value());
  EXPECT_EQ(loaded->kind, launch.kind);
  EXPECT_EQ(loaded->reference, map);
  EXPECT_EQ(loaded->map_path, map);
  EXPECT_EQ(loaded->starting_gold, 2000);
  EXPECT_TRUE(loaded->economy_only);
  EXPECT_EQ(loaded->difficulty, QStringLiteral("hard"));
  ASSERT_EQ(loaded->player_configs.size(), 1);
  const QVariantMap seat = loaded->player_configs.front().toMap();
  EXPECT_EQ(seat.value("player_id").toInt(), 2);
  EXPECT_TRUE(seat.value("isHuman").toBool());
  EXPECT_EQ(seat.value("nationId").toString(), QStringLiteral("carthaginian_empire"));

  EXPECT_FALSE(App::Core::read_launch({}, map).has_value())
      << "a save without a launch has nothing to repeat";
}

} // namespace
