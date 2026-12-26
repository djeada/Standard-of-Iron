#pragma once

#include <QString>
#include <QVariantList>

#include <functional>
#include <optional>

#include "app/core/app_scene_context.h"
#include "app/core/entity_cache.h"
#include "game/map/mission_definition.h"
#include "game/mission/difficulty_profile.h"
#include "game/systems/match_snapshot.h"

class CampaignManager;
class LoadingProgressTracker;

namespace Engine::Core {
class World;
}

namespace Game::Session {
class SessionContext;
}

namespace Render::GL {
class Camera;
}

namespace App::Core {

struct PerformSkirmishLoadContext {
  Engine::Core::World& world;
  Game::Systems::LevelSnapshot& level;
  EntityCache& entity_cache;
  QString map_path;
  QVariantList player_configs;
  int selected_player_id = 1;
  AppSceneContext scene;
  bool allow_default_player_barracks = true;
  bool defer_ai_initialization = false;
  LoadingProgressTracker* loading_progress_tracker = nullptr;
  std::function<void()> emit_owner_info_changed;
};

struct PerformSkirmishLoadEffects {
  bool success = false;
  QString error;
  int updated_player_id = 1;

  QVariantList resolved_player_configs;
};

struct CenterCameraOnLocalForcesContext {
  Engine::Core::World* world = nullptr;
  Render::GL::Camera* camera = nullptr;
  int local_owner_id = 1;
};

struct InitializePlayerResourcesContext {
  Game::Session::SessionContext& session;
  const Game::Systems::LevelSnapshot& level;
  int local_owner_id = 1;
  const Game::Mission::MissionDefinition* mission_definition = nullptr;

  const Game::Mission::MatchDifficulty* difficulty = nullptr;
  std::optional<int> replay_starting_gold = {};
};

struct LoadingTipHints {
  QString mission_id;
  bool mission_has_undead = false;
};

class SkirmishRuntimeCoordinator {
public:
  [[nodiscard]] static auto perform_load(const PerformSkirmishLoadContext& ctx)
      -> PerformSkirmishLoadEffects;

  static void
  center_camera_on_local_forces(const CenterCameraOnLocalForcesContext& ctx);

  static void initialize_player_resources(const InitializePlayerResourcesContext& ctx);

  [[nodiscard]] static auto
  loading_tip_hints(const CampaignManager* campaign) -> LoadingTipHints;

  static void apply_difficulty_forces(Engine::Core::World& world,
                                      const Game::Mission::MatchDifficulty& difficulty,
                                      int local_owner_id);

  static void record_startup_counters(Engine::Core::World& world);

  static void prepare_ai_state(Engine::Core::World* world,
                               Game::Session::SessionContext* session);
};

} // namespace App::Core
