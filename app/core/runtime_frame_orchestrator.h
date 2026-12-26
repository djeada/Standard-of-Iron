#pragma once

#include <cstdint>
#include <functional>
#include <optional>

#include "app/core/app_scene_context.h"
#include "app/core/entity_cache.h"

class AmbientStateManager;
class QString;

namespace App::Core {
struct BattlefieldLook;
}

struct FrameUpdateCallbacks {
  std::function<void()> on_minimap_image_changed;
  std::function<void()> on_selected_units_data_changed;
};

struct RuntimeFrameState {
  int local_owner_id = 1;
  bool spectator_mode = false;
  int viewport_width = 0;
  int viewport_height = 0;
  bool selection_refresh_enabled = false;

  float simulation_time_scale = 1.0F;
  std::optional<double> playback_speed = {};

  std::uint64_t dropped_simulation_ticks = 0;

  // Where the light, the weather and the animation clock of this moment are written.
  App::Core::BattlefieldLook* look = nullptr;
};

class RuntimeFrameOrchestrator {
public:
  using SimulationStep = std::function<void(float)>;

  void advance_simulation(const AppSceneContext& scene,
                          RuntimeFrameState& state,
                          float dt,
                          const SimulationStep& simulation_step) const;

  void update(const AppSceneContext& scene,
              RuntimeFrameState& state,
              EntityCache& entity_cache,
              AmbientStateManager* ambient_state_manager,
              const QString& victory_state,
              float dt,
              const FrameUpdateCallbacks& callbacks,
              const SimulationStep& simulation_step);

  void reset_refresh_intervals() {
    m_selection_frames = 0;
    m_minimap_elapsed = 0.0F;
  }

private:
  void update_minimap(const AppSceneContext& scene,
                      const RuntimeFrameState& state,
                      float dt,
                      const FrameUpdateCallbacks& callbacks);
  void stage_minimap_units(const AppSceneContext& scene, int local_owner_id, float dt);
  void refresh_selection(const AppSceneContext& scene,
                         const RuntimeFrameState& state,
                         const FrameUpdateCallbacks& callbacks);

  int m_selection_frames = 0;
  float m_minimap_elapsed = 0.0F;
};
