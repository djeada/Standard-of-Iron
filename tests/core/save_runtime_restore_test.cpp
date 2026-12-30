#include <QJsonDocument>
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
#include "game/core/world.h"
#include "game/game_config.h"
#include "game/map/visibility_service.h"
#include "game/render_bridge/game_state_serializer.h"
#include "game/session/deterministic_rng.h"
#include "game/session/session_context.h"
#include "game/systems/match_snapshot.h"
#include "game/systems/nation_registry.h"
#include "game/systems/rain_manager.h"

namespace {

using App::Core::SaveLoadCoordinator;
using Game::Systems::GameStateSerializer;
using Game::Systems::ResourceType;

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

TEST(SaveRuntimeRestoreTest, SpectatorGridAndWeatherSurviveTheStoredJson) {
  Game::Session::SessionContext session;
  const Game::Session::ScopedSession scope(session);
  Game::Systems::LevelSnapshot level;
  level.max_troops_per_player =
      Game::GameConfig::instance().get_max_troops_per_player();
  level.is_spectator_mode = true;
  level.grid_width = 88;
  level.grid_height = 54;
  level.tile_size = 1.75F;
  level.biome_seed = 0xF1234567U;
  level.cam_fov = 52.0F;
  level.cam_near = 0.5F;
  level.cam_far = 400.0F;
  level.starting_resources.set(ResourceType::Iron, 42);
  level.rain.enabled = true;
  level.rain.type = Game::Map::WeatherType::Snow;
  level.rain.cycle_duration = 600.0F;
  level.rain.active_duration = 180.0F;
  level.rain.fade_duration = 10.0F;
  level.rain.intensity = 0.8F;
  level.weather_runtime = {.state = Game::Systems::RainState::FadingIn,
                           .cycle_time = 5.0F,
                           .state_time = 5.0F,
                           .intensity = 0.4F};

  const QJsonDocument saved(
      GameStateSerializer::build_metadata(session.world(), nullptr, level, {}));
  Game::Systems::LevelSnapshot loaded;
  GameStateSerializer::restore_level_from_metadata(
      QJsonDocument::fromJson(saved.toJson(QJsonDocument::Compact)).object(), loaded);

  EXPECT_TRUE(loaded.is_spectator_mode);
  EXPECT_EQ(loaded.grid_width, level.grid_width);
  EXPECT_EQ(loaded.grid_height, level.grid_height);
  EXPECT_FLOAT_EQ(loaded.tile_size, level.tile_size);
  EXPECT_EQ(loaded.biome_seed, level.biome_seed);
  EXPECT_FLOAT_EQ(loaded.cam_fov, level.cam_fov);
  EXPECT_FLOAT_EQ(loaded.cam_near, level.cam_near);
  EXPECT_FLOAT_EQ(loaded.cam_far, level.cam_far);
  EXPECT_EQ(loaded.starting_resources.get(ResourceType::Iron), 42);
  EXPECT_EQ(loaded.rain.type, Game::Map::WeatherType::Snow);
  EXPECT_FLOAT_EQ(loaded.rain.cycle_duration, level.rain.cycle_duration);
  EXPECT_FLOAT_EQ(loaded.rain.active_duration, level.rain.active_duration);
  EXPECT_FLOAT_EQ(loaded.rain.fade_duration, level.rain.fade_duration);
  EXPECT_FLOAT_EQ(loaded.rain.intensity, level.rain.intensity);
  EXPECT_FLOAT_EQ(loaded.weather_runtime.intensity, 0.4F);

  Game::Systems::RainManager weather;
  weather.configure(loaded.rain, loaded.biome_seed);
  weather.restore(loaded.weather_runtime);
  weather.update(1.0F);
  EXPECT_EQ(weather.get_state(), Game::Systems::RainState::FadingIn);
  EXPECT_FLOAT_EQ(weather.get_intensity(), 0.48F);
}

TEST(SaveRuntimeRestoreTest, RuntimeRestoresTheViewedPlayerEconomyAndNextRandomDraw) {
  Game::Session::SessionContext session;
  const Game::Session::ScopedSession scope(session);
  Game::Systems::RuntimeSnapshot snapshot;
  snapshot.local_owner_id = 2;
  snapshot.selected_player_id = 4;
  snapshot.simulation_tick = 123456;
  snapshot.rng_seed = 0xF0123456789ABCDEULL;
  snapshot.rng_draw_count = 37;
  Game::Systems::OwnerResourceState resources;
  resources.owner_id = 2;
  resources.amounts.set(ResourceType::Stone, 321);
  snapshot.resources_by_owner.push_back(resources);
  resources.amounts.set(ResourceType::Stone, 456);
  snapshot.harvested_by_owner.push_back(resources);

  const QJsonDocument saved(
      GameStateSerializer::build_metadata(session.world(), nullptr, {}, snapshot));
  Game::Systems::RuntimeSnapshot loaded;
  GameStateSerializer::restore_runtime_from_metadata(
      QJsonDocument::fromJson(saved.toJson(QJsonDocument::Compact)).object(), loaded);
  ASSERT_EQ(loaded.resources_by_owner.size(), 1U);
  EXPECT_EQ(loaded.resources_by_owner.front().owner_id, 2);
  EXPECT_EQ(loaded.resources_by_owner.front().amounts.get(ResourceType::Stone), 321);
  ASSERT_EQ(loaded.harvested_by_owner.size(), 1U);
  EXPECT_EQ(loaded.harvested_by_owner.front().amounts.get(ResourceType::Stone), 456);
  EXPECT_EQ(loaded.simulation_tick, snapshot.simulation_tick);
  EXPECT_EQ(loaded.rng_seed, snapshot.rng_seed);
  ASSERT_EQ(loaded.rng_draw_count, snapshot.rng_draw_count);

  RuntimeState runtime;
  SaveLoadCoordinator::apply_runtime_snapshot(loaded, runtime.as_context(session));
  EXPECT_EQ(runtime.local_owner_id, 2);
  EXPECT_EQ(runtime.selected_player_id, 4);
  Game::Session::DeterministicRng expected;
  expected.restore(snapshot.rng_seed, snapshot.rng_draw_count);
  EXPECT_EQ(session.rng().next_u64(), expected.next_u64());
}

TEST(SaveRuntimeRestoreTest, AbsentLegacyFieldsCannotInheritThePreviousMatch) {
  Game::Systems::RuntimeSnapshot runtime;
  runtime.simulation_tick = 400;
  runtime.rng_seed = 77;
  runtime.rng_draw_count = 32;
  runtime.selected_player_id = 7;
  runtime.follow_selection = true;
  runtime.resources_by_owner.emplace_back();
  runtime.harvested_by_owner.emplace_back();

  const QJsonObject metadata{{"local_owner_id", 3}};
  GameStateSerializer::restore_runtime_from_metadata(metadata, runtime);
  EXPECT_EQ(runtime.local_owner_id, 3);
  EXPECT_EQ(runtime.selected_player_id, 3);
  EXPECT_FALSE(runtime.follow_selection);
  EXPECT_TRUE(runtime.resources_by_owner.empty());
  EXPECT_TRUE(runtime.harvested_by_owner.empty());
  EXPECT_EQ(runtime.simulation_tick, 0U);
  EXPECT_EQ(runtime.rng_seed, Game::Session::SessionContext::Config{}.rng_seed);
  EXPECT_EQ(runtime.rng_draw_count, 0U);

  QJsonObject old_save;
  old_save["runtime"] = QJsonObject{{"simulation_tick", 347}};
  GameStateSerializer::restore_runtime_from_metadata(old_save, runtime);
  EXPECT_EQ(runtime.world_tick, 347U);

  Game::Session::SessionContext session;
  const Game::Session::ScopedSession scope(session);
  session.nations().set_player_nation(7, Game::Systems::NationID::RomanRepublic);
  GameStateSerializer::restore_player_nations_from_metadata(session.nations(),
                                                            metadata);
  EXPECT_TRUE(session.nations().player_nation_assignments().empty());
}

TEST(SaveRuntimeRestoreTest, LongMatchesResumeFromTheSavedGeneratorState) {
  Game::Session::SessionContext session;
  const Game::Session::ScopedSession scope(session);
  session.world().restore_tick_id(9876);
  auto state = session.rng().state();
  state.draws = 500'000'000;
  session.rng().restore(state);
  App::Core::SaveRuntimeContext context{.session = session};
  const auto snapshot = SaveLoadCoordinator::to_runtime_snapshot(context);
  const auto next = session.rng().next_u64();
  const QJsonDocument saved(
      GameStateSerializer::build_metadata(session.world(), nullptr, {}, snapshot));
  Game::Systems::RuntimeSnapshot loaded;
  GameStateSerializer::restore_runtime_from_metadata(
      QJsonDocument::fromJson(saved.toJson(QJsonDocument::Compact)).object(), loaded);

  ASSERT_TRUE(loaded.rng_words.has_value());
  EXPECT_EQ(*loaded.rng_words, state.words);
  session.world().restore_tick_id(17);
  RuntimeState runtime;
  SaveLoadCoordinator::apply_runtime_snapshot(loaded, runtime.as_context(session));
  EXPECT_EQ(session.world().tick_id(), 9876U);
  EXPECT_EQ(session.rng().draw_count(), state.draws);
  EXPECT_EQ(session.rng().next_u64(), next);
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
