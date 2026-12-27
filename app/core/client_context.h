#pragma once

#include <QString>
#include <QVariantList>

#include <mutex>

#include "app/core/player_feedback.h"
#include "app/input/cursor_mode.h"
#include "game/core/local_audience.h"

class CampaignManager;
class CursorManager;
class InputCommandHandler;
class MinimapManager;
class ProductionManager;
class QQuickWindow;
class RtsCameraController;
class VisibilityCoordinator;
struct ViewportState;

namespace Engine::Core {
class World;
}

namespace Game::Session {
class SessionContext;
}

namespace Game::Systems {
class PickingService;
class SaveLoadService;
class SelectionController;
struct LevelSnapshot;
} // namespace Game::Systems

namespace Render::GL {
class Camera;
} // namespace Render::GL

namespace App::Controllers {
class CommandController;
}

namespace App::Core {

struct PacedMotion;

struct ClientContext {
  Game::Session::SessionContext* session = nullptr;
  Engine::Core::World* world = nullptr;
  const Game::Systems::LevelSnapshot* level = nullptr;
  int local_owner_id = 1;
  // A match shared with other players: single-player controls are off.
  bool networked = false;

  [[nodiscard]] auto audience() const -> Engine::Core::LocalAudience {
    return Engine::Core::LocalAudience{local_owner_id};
  }

  Render::GL::Camera* active_camera = nullptr;
  Render::GL::Camera* rts_camera = nullptr;
  Render::GL::Camera* commander_camera = nullptr;

  Game::Systems::PickingService* picking = nullptr;
  Game::Systems::SelectionController* selection = nullptr;

  RtsCameraController* camera_controller = nullptr;
  MinimapManager* minimap = nullptr;
  VisibilityCoordinator* visibility = nullptr;
  InputCommandHandler* input = nullptr;
  App::Controllers::CommandController* commands = nullptr;
  ProductionManager* production = nullptr;
  CursorManager* cursor = nullptr;

  CampaignManager* campaign = nullptr;
  Game::Systems::SaveLoadService* saves = nullptr;

  const ViewportState* viewport = nullptr;
  const PacedMotion* motion = nullptr;
  QQuickWindow* window = nullptr;

  PlayerFeedbackBus* feedback = nullptr;
};

struct MatchLaunch {

  QString kind;
  QString reference;
  QString map_path;
  QVariantList player_configs;
  bool economy_only = false;
  // The gold a skirmish was set up with. Below zero the map's own stock counts.
  int starting_gold = -1;

  QString difficulty;
  bool record_replay = false;
  bool record_replay_view = false;
};

class ClientHost {
public:
  ClientHost() = default;
  ClientHost(const ClientHost&) = delete;
  ClientHost(ClientHost&&) = delete;
  auto operator=(const ClientHost&) -> ClientHost& = delete;
  auto operator=(ClientHost&&) -> ClientHost& = delete;
  virtual ~ClientHost() = default;

  virtual void ensure_initialized() = 0;

  [[nodiscard]] virtual auto lock_frame() -> std::unique_lock<std::recursive_mutex> = 0;

  [[nodiscard]] virtual auto
  try_lock_frame() -> std::unique_lock<std::recursive_mutex> {
    return lock_frame();
  }

  virtual void set_cursor_mode(CursorMode mode) = 0;
};

} // namespace App::Core
