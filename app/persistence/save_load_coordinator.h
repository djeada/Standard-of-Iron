#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>

#include <functional>
#include <optional>

#include "app/core/app_scene_context.h"
#include "app/core/client_context.h"
#include "app/core/entity_cache.h"
#include "app/input/cursor_mode.h"
#include "app/persistence/saved_match_state.h"
#include "game/map/mission_context.h"
#include "game/mission/difficulty_profile.h"
#include "game/systems/match_snapshot.h"
#include "game/systems/persistence/save_format.h"

class AudioCoordinator;
class CampaignManager;
class LoadingProgressTracker;

namespace Engine::Core {
class World;
}

namespace Game::Session {
class SessionContext;
}

namespace Game::Systems {
class SaveLoadService;
} // namespace Game::Systems

namespace Render::GL {
class Camera;
}

namespace App::Core {

struct SaveRuntimeContext {
  Game::Session::SessionContext& session;
  bool paused = false;
  float time_scale = 1.0F;
  int local_owner_id = 1;
  QString victory_state;
  CursorMode cursor_mode{CursorMode::Normal};
  int selected_player_id = 1;
  bool follow_selection = false;
};

struct ApplyRuntimeContext {
  Game::Session::SessionContext& session;
  bool& paused;
  float& time_scale;
  int& local_owner_id;
  QString& victory_state;
  CursorMode& cursor_mode;
  int& selected_player_id;
  bool& follow_selection;
};

struct SaveToSlotContext {
  Engine::Core::World& world;
  Game::Systems::SaveLoadService& save_load_service;
  Render::GL::Camera* camera = nullptr;
  const Game::Systems::LevelSnapshot& level;
  const Game::Systems::RuntimeSnapshot& runtime_snapshot;
  QString slot;
  QString title;
  QString map_name;
  std::optional<Game::Mission::MissionContext> mission_context;
  std::optional<MatchLaunch> launch;

  const Game::Mission::MatchDifficulty* difficulty = nullptr;

  QString mission_title;
  Game::Systems::Save::SlotKind kind = Game::Systems::Save::SlotKind::Manual;
  double play_time_seconds = 0.0;
  int autosave_retention = 0;
  SavedMatchState match;
};

struct SaveToSlotEffects {
  bool queued = false;
  quint64 job_id = 0;
  QString error;
};

struct LoadFromSlotContext {
  Engine::Core::World& world;
  Game::Systems::SaveLoadService& save_load_service;
  QString slot;
  CampaignManager* campaign_manager = nullptr;
  Game::Systems::LevelSnapshot& level;
  int viewport_width = 0;
  int viewport_height = 0;
  Game::Systems::RuntimeSnapshot& runtime_snapshot;
  std::function<void(const Game::Systems::RuntimeSnapshot&)> apply_runtime_snapshot;
  std::function<void()> before_world_replace;
  AppSceneContext scene;
  EntityCache& entity_cache;
  AudioCoordinator* audio_coordinator = nullptr;
  LoadingProgressTracker* progress_tracker = nullptr;
  std::function<void()> configure_victory;
  std::function<void()> emit_troop_count_changed;
  std::function<void(const SavedMatchState&)> restore_match;
};

struct LoadFromSlotEffects {
  bool success = false;

  Game::Mission::MatchDifficulty match_difficulty;
  std::optional<MatchLaunch> launch;
  QJsonObject commander_view_state;

  QString error;

  bool world_discarded = false;

  QString warning;
};

// A save carries the launch of its battle, so that the battle can be fought again.
void write_launch(const MatchLaunch& launch, QJsonObject& saved);
[[nodiscard]] auto read_launch(const QJsonObject& saved,
                               const QString& map_path) -> std::optional<MatchLaunch>;

class SaveLoadCoordinator {
public:
  [[nodiscard]] static auto to_runtime_snapshot(const SaveRuntimeContext& context)
      -> Game::Systems::RuntimeSnapshot;
  static void apply_runtime_snapshot(const Game::Systems::RuntimeSnapshot& snapshot,
                                     ApplyRuntimeContext context);

  [[nodiscard]] static auto
  begin_save_to_slot(const SaveToSlotContext& context) -> SaveToSlotEffects;
  [[nodiscard]] static auto
  load_from_slot(const LoadFromSlotContext& context) -> LoadFromSlotEffects;
};

} // namespace App::Core
