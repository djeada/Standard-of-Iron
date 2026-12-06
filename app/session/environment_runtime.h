#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "app/world/ambient_state_manager.h"
#include "game/map/remembered_world_props.h"
#include "game/systems/match_snapshot.h"
#include "render/ground/tree_renderer.h"

namespace Game::Session {
class SessionContext;
}

namespace Game::Systems {
class RainManager;
}

namespace Game::Map {
class EnvironmentClock;
}

namespace Render::GL {
class Renderer;
class RainRenderer;
class TerrainScatterManager;
} // namespace Render::GL

namespace App::Core {
class WeatherAudio;
}

struct EntityCache;

namespace App::Session {

class EnvironmentRuntime {
public:
  EnvironmentRuntime();
  ~EnvironmentRuntime();
  EnvironmentRuntime(const EnvironmentRuntime&) = delete;
  auto operator=(const EnvironmentRuntime&) -> EnvironmentRuntime& = delete;
  EnvironmentRuntime(EnvironmentRuntime&&) = delete;
  auto operator=(EnvironmentRuntime&&) -> EnvironmentRuntime& = delete;

  [[nodiscard]] auto rain_manager() const -> Game::Systems::RainManager* {
    return m_rain_manager.get();
  }
  [[nodiscard]] auto weather_audio() const -> App::Core::WeatherAudio* {
    return m_weather_audio.get();
  }
  [[nodiscard]] auto clock() const -> Game::Map::EnvironmentClock* {
    return m_clock.get();
  }
  [[nodiscard]] auto ambient() const -> AmbientStateManager* { return m_ambient.get(); }

  void configure_rain(const Game::Systems::LevelSnapshot& level,
                      Render::GL::RainRenderer* rain);

  void reset_clock(const Game::Systems::LevelSnapshot& level);

  void restore_after_load(const Game::Systems::LevelSnapshot& level,
                          Render::GL::Renderer* renderer,
                          Render::GL::RainRenderer* rain);

  void capture_into(Game::Systems::LevelSnapshot& level) const;

  void reset_ambient();

  // The landscape the local player is shown (see RememberedWorldProps), or
  // null before it has been worked out for this match.
  [[nodiscard]] auto
  shown_world_props() const -> const std::vector<Game::Map::WorldProp>* {
    return m_remembered_props.primed() ? &m_remembered_props.props() : nullptr;
  }

  void sync_scatter_world_props(Game::Session::SessionContext& session,
                                Render::GL::TerrainScatterManager* scatter);

  void release();

private:
  std::unique_ptr<Game::Systems::RainManager> m_rain_manager;
  std::unique_ptr<App::Core::WeatherAudio> m_weather_audio;
  std::unique_ptr<Game::Map::EnvironmentClock> m_clock;
  std::unique_ptr<AmbientStateManager> m_ambient;
  Game::Map::RememberedWorldProps m_remembered_props;
  std::vector<Render::GL::AnchoredTree> m_anchored_trees;
  bool m_anchored_trees_synced = false;
};

} // namespace App::Session
