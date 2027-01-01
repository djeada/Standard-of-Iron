#include "app/core/runtime_frame_orchestrator.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "app/audio/weather_audio.h"
#include "app/core/battlefield_look.h"
#include "app/world/ambient_state_manager.h"
#include "app/world/minimap_manager.h"
#include "app/world/visibility_coordinator.h"
#include "game/core/presentation_coverage.h"
#include "game/core/world.h"
#include "game/game_config.h"
#include "game/map/environment_lighting.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/rain_manager.h"
#include "game/systems/victory_service.h"
#include "game/wildlife/wildlife_system.h"
#include "render/profiling/frame_profile.h"
#include "scene/camera.h"

namespace {
constexpr int k_selection_refresh_interval = 15;
constexpr float k_minimap_unit_update_interval = 0.05F;
constexpr int k_max_simulation_steps_per_frame = 8;
constexpr int k_simulation_step_ceiling = 64;

auto simulation_step_budget(double time_scale) -> int {
  const double scaled =
      std::ceil(static_cast<double>(k_max_simulation_steps_per_frame) *
                std::max(1.0, time_scale));
  return std::clamp(static_cast<int>(scaled),
                    k_max_simulation_steps_per_frame,
                    k_simulation_step_ceiling);
}

void update_weather(const AppSceneContext& scene, RuntimeFrameState& state, float dt) {
  if (state.look != nullptr) {
    state.look->weather.reset();
    state.look->lighting.reset();
  }
  if (scene.rain_manager != nullptr) {
    Render::Profiling::AccumulatorScope const weather_scope(
        &Render::Profiling::global_profile().weather_lighting_us);
    scene.rain_manager->update(dt);
    if (scene.weather_audio != nullptr) {
      scene.weather_audio->update(scene.rain_manager);
    }
    if (scene.rain_manager->is_enabled()) {
      Engine::Core::note_coverage(Engine::Core::CoverageEvent::WeatherActive);
    }
    if (state.look != nullptr) {
      state.look->weather = App::Core::WeatherLook{
          .enabled = scene.rain_manager->is_enabled(),
          .type = scene.rain_manager->get_weather_type(),
          .intensity = scene.rain_manager->get_intensity(),
          .wind_strength = std::max(0.0F, scene.rain_manager->get_wind_strength()),
          .wind_direction_deg = scene.rain_manager->get_wind_direction_deg()};
    }
  }

  if (scene.environment_clock != nullptr && state.look != nullptr) {
    Render::Profiling::AccumulatorScope const lighting_scope(
        &Render::Profiling::global_profile().weather_lighting_us);
    Game::Map::WeatherLightingInput weather;
    const auto& falling = state.look->weather;
    if (falling && falling->enabled) {
      if (falling->type == Game::Map::WeatherType::Snow) {
        weather.snow = falling->intensity;
      } else {
        weather.rain = falling->intensity;
        weather.storm = std::clamp((weather.rain - 0.65F) / 0.35F, 0.0F, 1.0F);
      }
    }
    auto lighting = scene.environment_clock->lighting(weather);
    if (falling && falling->enabled) {
      lighting.surface_wind =
          Game::Map::weather_wind_vector(falling->wind_direction_deg) *
          falling->wind_strength;
    }
    state.look->lighting = lighting;
  }
}
} // namespace

void RuntimeFrameOrchestrator::advance_simulation(
    const AppSceneContext& scene,
    RuntimeFrameState& state,
    float real_dt,
    const SimulationStep& simulation_step) const {
  const double time_scale =
      std::max(0.0, static_cast<double>(state.simulation_time_scale));
  const float frame_seconds = std::max(real_dt, 0.0F);
  state.dropped_simulation_ticks = 0;
  if (scene.world == nullptr) {
    return;
  }

  Game::Session::SessionContext& session =
      scene.session != nullptr ? *scene.session
                               : Game::Session::session_for(*scene.world);

  {
    Render::Profiling::AccumulatorScope const world_scope(
        &Render::Profiling::global_profile().world_update_us);
    session.advance(
        static_cast<double>(frame_seconds),
        simulation_step_budget(
            time_scale * state.playback_speed.value_or(session.clock().time_scale())),
        Game::Session::SessionContext::OverloadPolicy::DiscardBacklog,
        [&](float step) {
          if (simulation_step) {
            simulation_step(step);
          }
          if (scene.victory_service != nullptr) {
            Render::Profiling::AccumulatorScope const victory_scope(
                &Render::Profiling::global_profile().victory_update_us);
            scene.victory_service->update(*scene.world, step);
          }
        },
        time_scale,
        state.playback_speed);
  }

  state.dropped_simulation_ticks = session.clock().consume_dropped_ticks();
}

void RuntimeFrameOrchestrator::update(const AppSceneContext& scene,
                                      RuntimeFrameState& state,
                                      EntityCache& entity_cache,
                                      AmbientStateManager* ambient_state_manager,
                                      const QString& victory_state,
                                      float real_dt,
                                      const FrameUpdateCallbacks& callbacks,
                                      const SimulationStep& simulation_step) {
  const double time_scale =
      std::max(0.0, static_cast<double>(state.simulation_time_scale));
  const float frame_seconds = std::max(real_dt, 0.0F);
  const float dt = static_cast<float>(static_cast<double>(frame_seconds) * time_scale);

  state.dropped_simulation_ticks = 0;

  if (scene.world != nullptr && ambient_state_manager != nullptr) {
    ambient_state_manager->update(
        dt, scene.world, state.local_owner_id, entity_cache, victory_state);
  }

  if (scene.environment_clock != nullptr && time_scale > 0.0) {
    scene.environment_clock->update(frame_seconds, false);
  }

  if (state.look != nullptr) {
    state.look->animation_time += dt;
    state.look->presentation_time += frame_seconds;
  }

  if (scene.active_camera != nullptr) {
    scene.active_camera->update(frame_seconds);
  }

  if (scene.world != nullptr && scene.active_camera != nullptr) {
    if (auto* wildlife = scene.world->get_system<Game::Wildlife::WildlifeSystem>()) {
      const QVector3D focus = scene.active_camera->get_target();
      wildlife->set_cosmetic_focus(focus.x(), focus.z());
    }
  }

  if (simulation_step) {
    advance_simulation(scene, state, real_dt, simulation_step);
  }

  if (scene.world != nullptr && scene.visibility_coordinator != nullptr) {
    Render::Profiling::AccumulatorScope const visibility_scope(
        &Render::Profiling::global_profile().visibility_update_us);
    scene.visibility_coordinator->update(state.spectator_mode);
  }
  update_minimap(scene, state, dt, callbacks);
  update_weather(scene, state, dt);
  refresh_selection(scene, state, callbacks);
}

void RuntimeFrameOrchestrator::stage_minimap_units(const AppSceneContext& scene,
                                                   int local_owner_id,
                                                   float dt) {
  m_minimap_elapsed += std::max(dt, 0.0F);
  const bool due = m_minimap_elapsed >= k_minimap_unit_update_interval;
  if (!due && !scene.minimap_manager->unit_overlay_stale()) {
    return;
  }
  scene.world->ensure_render_snapshot();
  const auto snapshot = scene.world->acquire_render_snapshot();
  if (snapshot == nullptr) {
    return;
  }
  auto& selection = Game::Session::session_for(*scene.world).selection();
  scene.minimap_manager->stage_units(snapshot.get(), &selection, local_owner_id);
  if (due) {
    m_minimap_elapsed = std::fmod(m_minimap_elapsed, k_minimap_unit_update_interval);
  }
}

void RuntimeFrameOrchestrator::update_minimap(const AppSceneContext& scene,
                                              const RuntimeFrameState& state,
                                              float dt,
                                              const FrameUpdateCallbacks& callbacks) {
  if (scene.world == nullptr || scene.minimap_manager == nullptr) {
    return;
  }
  Render::Profiling::AccumulatorScope const minimap_scope(
      &Render::Profiling::global_profile().minimap_update_us);
  stage_minimap_units(scene, state.local_owner_id, dt);
  scene.minimap_manager->stage_camera_viewport(
      scene.active_camera,
      static_cast<float>(state.viewport_width),
      static_cast<float>(state.viewport_height));

  auto paint = [minimap = scene.minimap_manager,
                notify = callbacks.on_minimap_image_changed]() {
    Render::Profiling::AccumulatorScope const paint_scope(
        &Render::Profiling::global_profile().minimap_update_us);
    minimap->paint_staged();
    if (minimap->consume_dirty_flag() && notify) {
      notify();
    }
  };
  if (scene.defer_presentation) {
    scene.defer_presentation(std::move(paint));
  } else {
    paint();
  }
}

void RuntimeFrameOrchestrator::refresh_selection(
    const AppSceneContext& scene,
    const RuntimeFrameState& state,
    const FrameUpdateCallbacks& callbacks) {
  if (!state.selection_refresh_enabled || scene.world == nullptr) {
    return;
  }
  const auto& selection = Game::Session::session_for(*scene.world).selection();
  if (selection.get_selected_units().empty()) {
    return;
  }
  if (++m_selection_frames < k_selection_refresh_interval) {
    return;
  }
  m_selection_frames = 0;
  if (callbacks.on_selected_units_data_changed) {
    callbacks.on_selected_units_data_changed();
  }
}
