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
#include "game/map/mission_context.h"
#include "game/mission/difficulty_profile.h"
#include "game/systems/match_snapshot.h"
#include "game/systems/persistence/save_format.h"

class AudioCoordinator;
class CampaignManager;

namespace Engine::Core {
class World;
}

namespace Game::Session {
class SessionContext;
}

namespace Game::Systems {
class SaveLoadService;
class VictoryService;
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
  QJsonObject mission_wave_state;
  QJsonObject mission_stage_state;
  QJsonObject commander_message_state;
  QJsonObject commander_view_state;
  QJsonObject tutorial_state;
  QJsonObject battle_stats;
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
  Render::GL::Camera* camera = nullptr;
  int viewport_width = 0;
  int viewport_height = 0;
  Game::Systems::RuntimeSnapshot& runtime_snapshot;
  std::function<void(const Game::Systems::RuntimeSnapshot&)> apply_runtime_snapshot;
  int& selected_player_id;
  AppSceneContext scene;
  EntityCache& entity_cache;
  AudioCoordinator* audio_coordinator = nullptr;
  Game::Systems::VictoryService* victory_service = nullptr;
  std::function<void()> configure_victory;
  std::function<void()> emit_troop_count_changed;
  std::function<void(const QJsonObject&)> restore_mission_waves;
  std::function<void(const QJsonObject&)> restore_mission_stages;
  std::function<void(const QJsonObject&)> restore_commander_messages;
  std::function<void(const QJsonObject&)> restore_tutorial;
  std::function<void(const QJsonObject&)> restore_battle_stats;
};

struct LoadFromSlotEffects {
  bool success = false;

  Game::Mission::MatchDifficulty match_difficulty;
  std::optional<MatchLaunch> launch;
  QJsonObject commander_view_state;

  bool emit_selected_units_changed = false;
  bool emit_owner_info_changed = false;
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
  [[nodiscard]] auto to_runtime_snapshot(const SaveRuntimeContext& context) const
      -> Game::Systems::RuntimeSnapshot;
  void apply_runtime_snapshot(const Game::Systems::RuntimeSnapshot& snapshot,
                              ApplyRuntimeContext context) const;

  [[nodiscard]] auto
  begin_save_to_slot(const SaveToSlotContext& context) const -> SaveToSlotEffects;
  [[nodiscard]] auto
  load_from_slot(const LoadFromSlotContext& context) const -> LoadFromSlotEffects;
};

} // namespace App::Core
