#include "app/core/game_engine.h"

#include <QCoreApplication>
#include <QDebug>
#include <QMap>

#include <algorithm>
#include <chrono>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>

#include "app/audio/audio_coordinator.h"
#include "app/core/audio_services.h"
#include "app/core/frame_ui_coordinator.h"
#include "app/core/game_speed.h"
#include "app/core/mission_session.h"
#include "app/core/order_feedback_presenter.h"
#include "app/core/presentation_frame.h"
#include "app/core/user_settings.h"
#include "app/persistence/save_slot_controller.h"
#include "app/session/environment_runtime.h"
#include "app/session/replay_coordinator.h"
#include "app/session/world_bootstrap.h"
#include "app/viewmodels/activity_view_model.h"
#include "app/viewmodels/camera_view_model.h"
#include "app/viewmodels/commander_view_model.h"
#include "app/viewmodels/minimap_view_model.h"
#include "app/viewmodels/multiplayer_view_model.h"
#include "app/viewmodels/orders_view_model.h"
#include "app/viewmodels/placement_view_model.h"
#include "app/viewmodels/production_view_model.h"
#include "app/world/ally_announcements.h"
#include "app/world/battle_stats.h"
#include "app/world/minimap_events.h"
#include "app/world/visibility_coordinator.h"
#include "game/command/replay.h"
#include "game/commander/rampage_system.h"
#include "game/core/component_core.h"
#include "game/core/ownership_constants.h"
#include "game/core/render_phase.h"
#include "game/core/startup_profiler.h"
#include "game/core/world.h"
#include "game/game_config.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/victory_service.h"
#include "game/units/spawn_type.h"
#include "render/backend/render_backend_factory.h"
#include "render/entity/building_archetype_library.h"
#include "render/frame/graphics_settings.h"
#include "render/geom/shared_geometry_cache.h"
#include "render/ground/ambient_fog_renderer.h"
#include "render/ground/fog_renderer.h"
#include "render/ground/map_boundary_fog_renderer.h"
#include "render/ground/rain_renderer.h"
#include "render/ground/terrain_feature_manager.h"
#include "render/ground/terrain_renderer.h"
#include "render/ground/terrain_scatter_manager.h"
#include "render/ground/terrain_surface_manager.h"
#include "render/overlay/projectile_renderer.h"
#include "render/profiling/frame_profile.h"
#include "render/scene/scene_renderer.h"
#include "render/scene/terrain_scene_proxy.h"

namespace {

// The first pictures can take many seconds, while the graphics driver of a slow
// computer compiles the shaders. The loading screen is up, so waiting is right. Only a
// driver that hangs takes longer than this.
constexpr auto k_render_frame_wait_budget = std::chrono::seconds(60);
constexpr auto k_render_frame_wait_poll = std::chrono::microseconds(250);

} // namespace

void GameEngine::cleanup_opengl_resources() {
  qInfo() << "Cleaning up OpenGL resources...";

  const bool has_valid_context = Render::RenderBackendFactory::has_current_context();

  if (!has_valid_context) {
    qInfo() << "No valid OpenGL context, skipping OpenGL cleanup";
  }

  if (m_renderer && has_valid_context) {
    m_renderer->shutdown();
    qInfo() << "Renderer shut down";
  }

  m_terrain_scene.reset();

  m_surface.reset();
  m_features.reset();
  m_scatter.reset();
  m_fog.reset();
  m_boundary_fog.reset();
  m_ambient_fog.reset();
  m_rain.reset();
  m_environment->release();

  m_renderer.reset();
  m_runtime.initialized = false;

  qInfo() << "OpenGL resources cleaned up";
}

void GameEngine::set_active_camera(Render::GL::Camera* camera) {
  if (free_replay_camera()) {
    camera = m_rts_camera.get();
  }
  m_client.active_camera = camera;
  adopt_view_size();
  place_audio_listener();
}

void GameEngine::report_view_size(qreal width, qreal height) {
  m_view_size.report(width, height);
}

// A click lands where it was aimed only while the camera that reads it has the shape of
// the view it is shown in, so both cameras follow the view and never keep one of their
// own.
void GameEngine::adopt_view_size() {
  if (const ViewportState latest = m_view_size.latest(); latest.known()) {
    m_viewport = latest;
  }
  if (!m_viewport.known()) {
    return;
  }
  for (auto* camera : {m_rts_camera.get(), m_commander_camera.get()}) {
    if (camera != nullptr) {
      camera->set_aspect(m_viewport.aspect());
    }
  }
}

void GameEngine::place_audio_listener() {
  if (m_client.active_camera == nullptr) {
    return;
  }
  std::optional<Engine::Core::EntityID> commander;
  if (m_commander_view_model->active()) {
    commander = m_commander_view_model->controlled_commander_id();
  }
  App::Core::AudioServices::place_listener(*m_client.active_camera, m_world, commander);
}

void GameEngine::report_renderer_failure(QString error) {
  if (m_renderer_failed.exchange(true, std::memory_order_acq_rel)) {
    return;
  }
  if (error.isEmpty()) {
    error = QStringLiteral("OpenGL renderer initialization failed.");
  }
  QMetaObject::invokeMethod(
      this,
      [this, error = std::move(error)]() {
        m_loading_overlay.abort();
        m_saves->stop_autosave_timer();
        qCritical().noquote() << "Gameplay renderer failed." << error;
        emit is_loading_changed();
        emit renderer_failed(error);
      },
      Qt::QueuedConnection);
}

void GameEngine::ensure_initialized() {
  if (renderer_has_failed() || !m_renderer || (m_client.active_camera == nullptr)) {
    return;
  }
  if (!m_runtime.initialized && !Render::RenderBackendFactory::has_current_context()) {
    return;
  }
  const bool was_initialized = m_runtime.initialized;
  QString error;
  App::Core::WorldBootstrap::ensure_initialized(
      m_runtime.initialized, *m_renderer, *m_client.active_camera, &error);
  if (!m_runtime.initialized) {
    report_renderer_failure(std::move(error));
    return;
  }
  if (!was_initialized && !renderer_has_failed()) {
    remember_first_launch_graphics_quality();
    emit renderer_initialized_changed();
  }
}

void GameEngine::remember_first_launch_graphics_quality() {

  auto& graphics = Render::GraphicsSettings::instance();
  if (graphics.quality_chosen_by_user()) {
    return;
  }
  const bool forced_software_gl =
      QCoreApplication::arguments().contains(QStringLiteral("--force-software")) ||
      qEnvironmentVariableIntValue("LIBGL_ALWAYS_SOFTWARE") != 0 ||
      qEnvironmentVariable("QT_OPENGL")
              .compare(QStringLiteral("software"), Qt::CaseInsensitive) == 0;
  if (forced_software_gl) {
    qInfo() << "GameEngine: software OpenGL was forced for this session; leaving"
            << Render::graphics_quality_key(graphics.quality())
            << "unsaved so hardware launches still pick their own default";
    return;
  }
  App::Core::UserSettings::save_graphics_quality_level(
      static_cast<int>(graphics.quality()));
  qInfo() << "GameEngine: first launch, keeping the"
          << Render::graphics_quality_key(graphics.quality())
          << "graphics preset as the player's choice";
}

auto GameEngine::scene_context() const -> AppSceneContext {
  return AppSceneContext{.session = m_session.get(),
                         .world = m_world,
                         .renderer = m_renderer.get(),
                         .active_camera = m_client.active_camera,
                         .terrain = m_surface ? m_surface->terrain() : nullptr,
                         .features = m_features.get(),
                         .scatter = m_scatter.get(),
                         .fog = m_fog.get(),
                         .boundary_fog = m_boundary_fog.get(),
                         .ambient_fog = m_ambient_fog.get(),
                         .rain = m_rain.get(),
                         .minimap_manager = m_minimap_manager.get(),
                         .visibility_coordinator = m_visibility_coordinator.get(),
                         .victory_service = m_victory_service.get(),
                         .rain_manager = m_environment->rain_manager(),
                         .weather_audio = m_environment->weather_audio(),
                         .environment_clock = m_environment->clock(),
                         .defer_presentation = [queue = &m_deferred_presentation](
                                                   std::function<void()> job) {
                           queue->post(std::move(job));
                         }};
}

void GameEngine::note_dropped_simulation_ticks(std::uint64_t dropped, float real_dt) {
  m_dropped_tick_report_cooldown =
      std::max(0.0F, m_dropped_tick_report_cooldown - std::max(real_dt, 0.0F));
  if (dropped == 0) {
    return;
  }

  m_dropped_simulation_ticks += dropped;
  Render::Profiling::global_profile().dropped_sim_ticks.store(
      m_dropped_simulation_ticks, std::memory_order_relaxed);
  if (m_dropped_tick_report_cooldown > 0.0F) {
    return;
  }

  m_dropped_tick_report_cooldown = k_dropped_tick_report_interval;
  qWarning() << "Simulation could not keep up at" << m_runtime.time_scale
             << "x speed: dropped" << dropped << "tick(s) this frame,"
             << m_dropped_simulation_ticks << "since the mission started";
}

void GameEngine::update_active_runtime_simulation(float dt) {
  if (m_world == nullptr) {
    return;
  }

  static const bool profile_simulation =
      qEnvironmentVariableIntValue("SOI_PROFILE_SIMULATION") != 0;
  if (profile_simulation) {
    m_world->system_profiler().set_enabled(true);
  }
  m_commander_view_model->apply_logged_actions();
  if (m_commander_view_model->active()) {
    m_commander_view_model->update_control_mode(dt);
    m_world->update(
        dt, [this, dt]() { m_commander_view_model->publish_commander_tick(dt); });
    m_commander_view_model->restore_direct_control_if_ready();
  } else {
    m_world->update(dt);
  }
  if (profile_simulation) {
    // The renderer samples this without taking the simulation lock.
    Render::Profiling::global_profile().simulation_tick.store(
        m_session->clock().tick(), std::memory_order_relaxed);
  }
}

auto GameEngine::world_freeze_refused_message() -> QString {
  return tr("The previous frame is still running; the match could not be "
            "changed. Please try again.");
}

GameEngine::WorldFreeze::WorldFreeze(GameEngine& engine)
    : m_engine(engine) {
  const auto result = m_engine.m_lifecycle.barrier().try_freeze(
      k_render_frame_wait_budget, k_render_frame_wait_poll);
  if (result != App::Core::FrameBarrier::FreezeResult::Acquired) {
    qWarning() << "GameEngine: the"
               << (result == App::Core::FrameBarrier::FreezeResult::RenderBusy
                       ? "render"
                       : "simulation")
               << "thread did not acknowledge the world freeze within"
               << static_cast<int>(k_render_frame_wait_budget.count())
               << "s; refusing the world transition and keeping the current world";
    return;
  }
  m_acquired = true;
}

GameEngine::WorldFreeze::~WorldFreeze() {
  if (!m_acquired) {
    return;
  }
  m_engine.m_lifecycle.barrier().release_freeze();
}

void GameEngine::wait_for_graphics_card() {
  if (m_renderer) {
    m_renderer->wait_for_graphics_card();
  }
}

void GameEngine::frame_handed_over() {
  if (m_renderer) {
    m_renderer->frame_handed_over();
  }
}

auto GameEngine::try_begin_render_frame() -> bool {
  return m_lifecycle.barrier().try_begin_render();
}

void GameEngine::end_render_frame() {
  m_lifecycle.barrier().end_render();
}

auto GameEngine::try_begin_simulation_tick() -> bool {
  return m_lifecycle.barrier().try_begin_simulation();
}

void GameEngine::end_simulation_tick() {
  m_lifecycle.barrier().end_simulation();
}

void GameEngine::start_simulation_thread() {
  m_lifecycle.start([this](float dt) { run_simulation_tick(dt); },
                    [this]() { (void)m_deferred_presentation.drain(); });
}

void GameEngine::stop_simulation_thread() {
  m_lifecycle.stop();
}

void GameEngine::run_simulation_tick(float dt) {
  m_presentation_frame.begin_tick(m_lifecycle.tick_time());
  simulate(dt);
  update_presentation(dt);
  m_presentation_frame.finish_tick();
  m_saves->drain_pending_capture();
}

void GameEngine::film_step(float dt) {
  {
    const std::lock_guard<std::recursive_mutex> frame_lock(m_lifecycle.frame_mutex());
    if (!try_begin_simulation_tick()) {
      return;
    }
    simulate(dt);

    if (m_world != nullptr && !m_loading_overlay.loading_world()) {
      Engine::Core::publish_creature_presentations(*m_world);
    }
    update_presentation(dt);
    m_saves->drain_pending_capture();
    end_simulation_tick();
  }
  (void)m_deferred_presentation.drain();
}

void GameEngine::film_spectate() {
  const std::lock_guard<std::recursive_mutex> frame_lock(m_lifecycle.frame_mutex());
  m_level.is_spectator_mode = true;
  m_victory_service->set_spectator_mode(true);
  m_visibility_coordinator->reveal_to_spectator();
  m_presentation_frame.look().cinematic = true;
  emit spectator_mode_changed();
}

void GameEngine::film_roll_call(double at_seconds) {
  const std::lock_guard<std::recursive_mutex> frame_lock(m_lifecycle.frame_mutex());
  QMap<int, QStringList> roll;
  for (auto [entity, unit, transform] :
       m_world->entity_view<Engine::Core::UnitComponent,
                            Engine::Core::TransformComponent>()) {
    if (unit.health <= 0) {
      continue;
    }
    roll[unit.owner_id].append(
        QStringLiteral("%1,%2,%3")
            .arg(Game::Units::spawn_typeToQString(unit.spawn_type))
            .arg(transform.position.x, 0, 'f', 1)
            .arg(transform.position.z, 0, 'f', 1));
  }
  for (auto it = roll.cbegin(); it != roll.cend(); ++it) {
    qInfo().noquote() << "SOI_FILM: roll" << at_seconds << it.key()
                      << it.value().join(QLatin1Char(';'));
  }
}

void GameEngine::simulate(float dt) {
  if (renderer_has_failed() || m_loading_overlay.loading_world()) {
    return;
  }

  const bool overlay_up = m_loading_overlay.waiting_for_first_frame();

  const bool networked = networked_match();
  if (networked) {
    m_multiplayer_view_model->pump_match();
  }
  const auto* replay = m_session->replay_player();
  const float game_speed = networked ? 1.0F : m_runtime.time_scale;
  // Once the verdict is in and its closing shot is over, the field is held as
  // the battle report describes it. The dead do not wait for the report.
  const bool settled = !networked && replay == nullptr &&
                       !m_runtime.victory_state.isEmpty() &&
                       !m_commander_view_model->finale_active() &&
                       !(m_world && Game::Commander::the_dead_run_amok(*m_world));
  App::Core::GameSpeed::Pacing pace{
      .loading_overlay = overlay_up, .paused = m_runtime.paused, .settled = settled};
  if (networked) {
    pace.shared_may_tick = !overlay_up && m_multiplayer_view_model->match().may_tick();
  } else if (replay != nullptr) {
    pace.replay_has_next_tick =
        !replay->divergence() && m_session->clock().tick() < replay->file().last_tick();
  } else {
    pace.commander_scale = m_commander_view_model->time_effect_scale();
    if (!m_commander_view_model->active()) {
      pace.commander_scale = m_activity_view_model->death_time_scale();
    }
  }
  const float pacing_scale = pace.scale();
  const float simulation_time_scale = game_speed * pacing_scale;
  m_simulation_time_scale.store(simulation_time_scale, std::memory_order_release);

  m_mission->runtime.publish_deadline(m_mission->binding());

  const bool decided = !m_runtime.victory_state.isEmpty();
  m_mission->messages.update(m_mission->commander_binding(),
                             {.may_release_start_cue = !is_loading() &&
                                                       !m_runtime.paused &&
                                                       m_runtime.initialized,
                              .match_decided = decided},
                             decided ? dt : dt * simulation_time_scale);

  RuntimeFrameState frame_state{
      .simulation_time_scale = pacing_scale,
      .playback_speed =
          replay != nullptr ? std::optional<double>{game_speed} : std::nullopt};
  m_frame_orchestrator.advance_simulation(
      scene_context(), frame_state, dt, [this](float step_dt) {
        advance_match_tick(step_dt);
      });
  note_dropped_simulation_ticks(frame_state.dropped_simulation_ticks, dt);

  const bool clock_stopped =
      networked ? m_session->clock().paused() : m_runtime.paused || settled;
  if (clock_stopped && !overlay_up && m_world != nullptr) {
    m_session->service_stopped_clock();
  }
  // The clock stands still behind the loading screen, so no tick publishes
  // the world that was just loaded. Without this the frames under the screen
  // warm up an empty scene, and the match opens on bare terrain until its
  // first tick ends: 0.4 s in Rome, followed by the hitch of a whole city
  // arriving at once.
  if (const quint64 load = m_loading_overlay.armed_load();
      load != 0 &&
      load != m_load_with_standing_snapshot.load(std::memory_order_acquire) &&
      m_world != nullptr && m_world->publish_standing_snapshot()) {
    m_load_with_standing_snapshot.store(load, std::memory_order_release);
  }
  m_replay->finish_verification_if_done(m_session.get());
}

void GameEngine::advance_match_tick(float dt) {
  update_mission_waves(dt);
  update_mission_stages(dt);
  update_active_runtime_simulation(dt);
  if (m_world != nullptr && m_visibility_coordinator != nullptr) {
    m_visibility_coordinator->advance_simulation(
        *m_world,
        m_client.local_owner_id,
        dt,
        Game::GameConfig::instance().gameplay().visibility_update_interval,
        m_level.is_spectator_mode);
  }
}

void GameEngine::update_mission_waves(float dt) {
  if (!m_world || !m_mission || !m_runtime.victory_state.isEmpty()) {
    return;
  }
  auto& director = m_mission->runtime.waves().director();
  if (const auto* replay = m_session->replay_player();
      replay && director.preparing_bridge()) {
    // Match the recorded start tick, independent of this profile's unlocks.
    for (const auto& entry : replay->file().entries_at(m_session->clock().tick())) {
      const auto* change = std::get_if<Game::Command::ClockChange>(&entry->payload);
      if (change && change->start_assault_endless) {
        director.unlock_endless();
        director.start_bridge_assault(*change->start_assault_endless);
        break;
      }
    }
  }
  const auto result = m_mission->runtime.advance_waves(
      m_mission->binding(), dt, m_mission->tutorial.holds_mission_clock(), [this]() {
        sync_selected_player_state();
      });
  if (result.owner_info_changed) {
    emit owner_info_changed();
  }
}

void GameEngine::update_mission_stages(float delta_time) {
  m_mission->runtime.advance_stages(m_mission->binding(), delta_time);
}

void GameEngine::update_presentation(float dt) {
  if (renderer_has_failed() || m_loading_overlay.loading_world()) {
    return;
  }

  adopt_view_size();
  m_order_feedback->update_markers(dt);
  announce_player_defeats(dt);
  if (m_world != nullptr && m_session != nullptr) {
    m_battle_stats->sample_timeline(*m_session, *m_world);
  }
  m_ally_announcements->announce_all(m_session.get(),
                                     m_level.is_spectator_mode
                                         ? Game::Core::NEUTRAL_OWNER_ID
                                         : m_client.local_owner_id);
  m_activity_view_model->advance_feedback(dt);
  if (!m_runtime.paused && m_runtime.victory_state.isEmpty()) {
    auto const notice =
        m_activity_view_model->advance_tactics(dt, m_commander_view_model->active());
    using App::Core::Tactics::Signal;
    if (notice.opponent >= 0 &&
        (notice.signal == Signal::Flanked || notice.signal == Signal::Encircled ||
         notice.signal == Signal::Routed)) {
      QString const kind = notice.signal == Signal::Routed ? QStringLiteral("rout")
                           : notice.signal == Signal::Encircled
                               ? QStringLiteral("encirclement")
                               : QStringLiteral("flank");
      m_mission->messages.director().notify_fact(
          {.trigger = Game::Mission::CommanderMessageTrigger::TacticalSetback,
           .subject_owner_id = notice.opponent,
           .actor_owner_id = m_client.local_owner_id,
           .subject_type = kind});
    }
  }

  m_camera_view_model->steer();
  advance_frame_orchestrator(dt);
  update_control_presentation(dt);
  m_replay->present_view(m_session.get(), m_client.active_camera);
  m_presentation_frame.record_motion(*m_commander_view_model);
  {
    Render::Profiling::AccumulatorScope const sync_scope(
        &Render::Profiling::global_profile().view_model_sync_us);
    drop_lost_selection();
    publish_frame_snapshots();
    m_minimap_events->publish_overlays(dt);
    m_mission->runtime.flush_announcements(dt);
    place_audio_listener();
    if (m_world != nullptr && m_audio != nullptr) {
      const auto& lighting = m_presentation_frame.look().lighting;
      m_audio->coordinator().update_mission_ambience(
          dt, m_world, lighting ? lighting->darkness_amount() : 0.0F, m_runtime.paused);
    }
    sync_scatter_world_props();
    sync_selected_player_state();
    sync_economy_state();
    m_presentation_frame.update_targets(dt,
                                        *m_activity_view_model,
                                        m_commander_view_model->led_commander_id(),
                                        *m_environment,
                                        m_hover_tracker.get());
    m_mission->update_tutorial(dt,
                               m_placement_view_model.get(),
                               m_runtime.victory_state,
                               m_battle_stats->enemy_units_defeated(),
                               m_runtime.initialized && !is_loading());
  }

  publish_presentation_frame();
}

void GameEngine::advance_frame_orchestrator(float dt) {
  const float simulation_time_scale =
      m_simulation_time_scale.load(std::memory_order_acquire);

  RuntimeFrameState frame_state{.local_owner_id = m_client.local_owner_id,
                                .spectator_mode = m_level.is_spectator_mode,
                                .viewport_width = m_viewport.width,
                                .viewport_height = m_viewport.height,
                                .selection_refresh_enabled =
                                    (m_selected_units_model != nullptr),
                                .simulation_time_scale = simulation_time_scale,
                                .look = &m_presentation_frame.look()};
  const FrameUpdateCallbacks callbacks{
      .on_minimap_image_changed =
          [this]() { m_minimap_view_model->notify_image_changed(); },
      .on_selected_units_data_changed =
          [this]() {
            emit selected_units_data_changed();
          }};

  m_frame_orchestrator.update(scene_context(),
                              frame_state,
                              m_entity_cache,
                              m_runtime.paused ? nullptr : m_environment->ambient(),
                              m_runtime.victory_state,
                              dt,
                              callbacks,
                              {});
}

void GameEngine::update_control_presentation(float dt) {
  if (free_replay_camera()) {
    return;
  }
  if (m_commander_view_model->active()) {
    m_commander_view_model->sample_frame_intent();
    m_commander_view_model->update_camera_presentation(dt);
  } else {
    m_camera_view_model->update_follow();
  }
}

void GameEngine::publish_presentation_frame() {
  m_presentation_frame.publish(*m_commander_view_model,
                               free_replay_camera(),
                               *m_order_feedback,
                               m_hover_tracker.get(),
                               m_mission->runtime.stages().active_target());
}

void GameEngine::announce_player_defeats(float dt) {
  if (m_world == nullptr || m_level.is_spectator_mode ||
      m_session->rules().economy_only()) {
    return;
  }

  m_battle_stats->announce_defeats(
      *m_world,
      m_client.local_owner_id,
      dt,
      [this](const auto& defeat) {
        emit player_defeated(App::World::format_defeat_announcement(defeat),
                             defeat.ally,
                             defeat.owner_id);
      },
      [this](int owner_id) {
        return m_mission->runtime.waves().owner_has_unspawned_waves(owner_id);
      });
}

void GameEngine::publish_frame_snapshots() {
  m_camera_view_model->publish_frame();
  m_commander_view_model->publish_frame();
  m_production_view_model->publish_frame();
  m_orders_view_model->publish_frame();
  m_placement_view_model->publish_frame();
}

void GameEngine::update(float dt) {
  {
    const std::lock_guard<std::recursive_mutex> frame_lock(m_lifecycle.frame_mutex());
    simulate(dt);
    update_presentation(dt);
    if (!replay_playing()) {
      m_match_stats.note_army_size(m_entity_cache.player_troop_count);
      m_achievements.army_size(m_entity_cache.player_troop_count);
    }
  }
  (void)m_deferred_presentation.drain();
}

auto GameEngine::render(int pixel_width, int pixel_height) -> quint64 {
  const Engine::Core::RenderPhase::Scope render_phase;
  if (!m_renderer || !m_world || !renderer_initialized() ||
      m_loading_overlay.loading_world()) {
    return 0;
  }

  const quint64 rendered_load = m_loading_overlay.armed_load();
  const auto frame_started = std::chrono::steady_clock::now();

  const auto presentation = m_presentation_frame.acquire();
  if (presentation == nullptr) {
    return 0;
  }

  m_presenter.present(*presentation,
                      {.pixel_width = pixel_width,
                       .pixel_height = pixel_height,
                       .moment = frame_started});

  m_renderer->set_world_view(Render::WorldView::of(*m_session));
  m_renderer->set_loading_overlay_active(m_loading_overlay.active());

  if (m_loading_overlay.active()) {
    prewarm_overlay_gpu_resources();
  }

  Render::GL::WorldFrameSources frame;
  frame.world = m_world;
  frame.terrain = [this](Render::GL::Renderer& renderer) {
    if (!m_terrain_scene) {
      return;
    }
    m_terrain_scene->submit(renderer, renderer.resources());
    if (!m_loading_overlay.active() || m_scatter == nullptr) {
      return;
    }
    m_scatter->prepare_instance_blocks();
    (void)renderer.prewarm_instance_blocks(
        [this](const Render::GL::InstanceBlockVisitor& visit) {
          m_scatter->for_each_instance_block(visit);
        });
  };
  frame.overlays = [this, &presentation](Render::GL::Renderer& renderer) {
    if (presentation->construction_previews != nullptr) {
      renderer.render_construction_previews_public(
          presentation->construction_previews.get(), nullptr, false);
    }
    render_effects_pass(*presentation);
  };
  m_renderer->render_frame(frame);

  if (auto& profiler = Engine::Core::StartupProfiler::instance(); profiler.active()) {
    profiler.record_playable_frame(std::chrono::duration<double, std::milli>(
                                       std::chrono::steady_clock::now() - frame_started)
                                       .count());
  }
  update_cursor_position();
  if (rendered_load == 0 || !m_renderer->is_ready()) {
    return 0;
  }
  return m_renderer->has_gpu_backend() || m_renderer->last_software_frame() != nullptr
             ? rendered_load
             : 0;
}

void GameEngine::notify_loading_frame_presented(quint64 rendered_load) {
  if (rendered_load == 0) {
    return;
  }
  QMetaObject::invokeMethod(
      this,
      [this, rendered_load]() { update_loading_overlay(rendered_load); },
      Qt::QueuedConnection);
}

void GameEngine::prewarm_overlay_gpu_resources() {
  auto& rigged = m_renderer->rigged_mesh_cache();
  (void)rigged.prepare_gpu_data();
  Render::GL::Renderer& renderer = *m_renderer;
  if (!renderer.has_gpu_backend()) {
    return;
  }
  (void)renderer.prewarm_rigged_meshes(
      [&rigged](const std::function<void(const Render::GL::RiggedMesh&)>& visit) {
        rigged.for_each_mesh(visit);
      });
  (void)renderer.prewarm_instance_blocks(
      [&rigged](const Render::GL::InstanceBlockVisitor& visit) {
        rigged.for_each_palette_block(visit);
      });
  (void)renderer.prewarm_static_meshes(Render::GL::requested_building_meshes());
  using Render::GL::MeshVisitor;
  (void)renderer.prewarm_meshes(
      [](const MeshVisitor& visit) { Render::GL::for_each_projectile_mesh(visit); });
  (void)renderer.prewarm_meshes([](const MeshVisitor& visit) {
    Render::GL::SharedGeometryCache::instance().for_each_mesh(visit);
  });
  if (m_terrain_scene != nullptr) {
    (void)renderer.prewarm_meshes(
        [this](const MeshVisitor& visit) { m_terrain_scene->for_each_mesh(visit); });
  }
}

void GameEngine::render_effects_pass(const App::Core::PresentationFrame& presentation) {
  const std::shared_ptr<Engine::Core::World> effects_snapshot =
      m_world->acquire_render_snapshot();
  if (effects_snapshot == nullptr) {
    return;
  }
  App::Core::FrameUiCoordinator::render_effects(
      {.renderer = m_renderer.get(),
       .local_owner_id = presentation.local_owner_id,
       .commander_rally_preview_pos = presentation.commander_rally_preview_pos,
       .patrol_preview_waypoint = presentation.patrol_preview_waypoint,
       .formation_placement = presentation.formation_placement.has_value()
                                  ? &*presentation.formation_placement
                                  : nullptr,
       .selected_ids = &presentation.selected_ids,
       .attack_targeting = &presentation.attack_targeting,
       .attack_range_rings = &presentation.attack_range_rings,
       .order_markers = &presentation.order_markers,
       .target_focus = &presentation.target_focus,
       .interaction_targeting = &presentation.interaction_targeting,
       .objective_marker = presentation.objective_marker,
       .effects = &effects_snapshot->render_effects_frame(),
       .snapshot = effects_snapshot.get()});
}

auto GameEngine::last_software_frame() const -> const QImage* {
  return m_renderer ? m_renderer->last_software_frame() : nullptr;
}

void GameEngine::sync_scatter_world_props() {
  m_environment->sync_scatter_world_props(*m_session, m_scatter.get());
}
