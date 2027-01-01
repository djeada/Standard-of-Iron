#include <QDebug>
#include <QTimer>

#include <memory>
#include <optional>

#include "app/audio/audio_coordinator.h"
#include "app/audio/audio_resource_loader.h"
#include "app/core/audio_services.h"
#include "app/core/game_engine.h"
#include "app/core/game_speed.h"
#include "app/core/mission_session.h"
#include "app/economy/economy_read_model.h"
#include "app/economy/production_manager.h"
#include "app/input/cursor_manager.h"
#include "app/input/hover_tracker.h"
#include "app/input/rts_camera_controller.h"
#include "app/models/loading_tips.h"
#include "app/orders/command_controller.h"
#include "app/persistence/game_state_restorer.h"
#include "app/persistence/save_slot_controller.h"
#include "app/session/environment_runtime.h"
#include "app/session/loading_progress_tracker.h"
#include "app/session/replay_coordinator.h"
#include "app/session/skirmish_runtime_coordinator.h"
#include "app/viewmodels/activity_view_model.h"
#include "app/viewmodels/camera_view_model.h"
#include "app/viewmodels/commander_view_model.h"
#include "app/viewmodels/match_setup_view_model.h"
#include "app/viewmodels/multiplayer_view_model.h"
#include "app/world/battle_stats.h"
#include "app/world/minimap_events.h"
#include "game/audio/audio_system.h"
#include "game/core/startup_profiler.h"
#include "game/core/world.h"
#include "game/map/map_context.h"
#include "game/map/skirmish_options.h"
#include "game/mission/campaign_manager.h"
#include "game/mission/skirmish_setup.h"
#include "game/session/map_session.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/ai_system.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/victory_service.h"
#include "render/ground/terrain_scatter_manager.h"
#include "render/scene/scene_renderer.h"

void GameEngine::launch_match(const App::Core::MatchLaunch& launch) {
  if (renderer_has_failed()) {
    return;
  }
  clear_error();
  if (!m_launching_multiplayer) {
    drop_multiplayer_match();
  }
  if (const auto* header = m_replay->pending_header();
      header != nullptr &&
      (header->rng_seed != m_session->rng_seed() ||
       header->tick_seconds != m_session->clock().tick_seconds())) {
    set_error(
        tr("This replay uses a simulation seed or tick rate the match cannot load."));
    return;
  }
  if (!m_replay->seek_tick()) {
    set_game_speed(App::Core::GameSpeed::k_default);
  }
  m_replay->note_launch({.kind = launch.kind,
                         .reference = launch.reference,
                         .player_configs = launch.player_configs,
                         .starting_gold = launch.starting_gold,
                         .difficulty = launch.difficulty,
                         .record_match = launch.record_replay,
                         .record_view = launch.record_replay_view});
  start_skirmish_internal(launch);
}

auto GameEngine::can_load_world() const -> bool {
  return m_world != nullptr && m_renderer && m_client.active_camera != nullptr;
}

void GameEngine::start_skirmish_internal(const App::Core::MatchLaunch& launch) {
  auto world_freeze = std::make_shared<WorldFreeze>(*this);
  if (!world_freeze->acquired()) {
    set_error(world_freeze_refused_message());
    return;
  }

  clear_error();
  reset_preload_interaction_state();
  reset_mission_runtime_state();

  m_level.map_path = launch.map_path;
  m_level.map_name = launch.map_path;

  if (launch.kind == QLatin1String("skirmish")) {
    m_session->set_match_mode(Game::Session::skirmish_mode(launch.economy_only));
    if (m_campaign_manager) {
      m_campaign_manager->set_skirmish_context(launch.map_path);
    }
  } else {
    m_session->set_match_mode(Game::Session::MatchMode::Mission);
  }

  reset_match_outcome();

  if (!m_runtime.initialized) {
    ensure_initialized();
  }

  if (!can_load_world()) {
    set_error(tr("Cannot start skirmish: renderer not initialized"));
    return;
  }

  const quint64 load = begin_match_loading(launch.map_path);
  QTimer::singleShot(50, this, [this, launch, load, world_freeze]() {
    if (load != m_loading_overlay.current_load()) {
      return;
    }
    preload_mission_audio();
    complete_match_load(launch);
  });
}

void GameEngine::preload_mission_audio() {
  if (renderer_has_failed()) {
    return;
  }
  if (m_release_self_test_mode) {
    qInfo() << "SOI_AUDIO_SELF_TEST: mission preload skipped after manifest "
               "validation";
    return;
  }
  const Engine::Core::ScopedStartupPhase phase("audio.mission_preload");
  AudioResourceLoader::load_audio_resources(AudioLoadPolicy::Mission);
}

void GameEngine::clear_verdict() {
  if (!m_runtime.victory_state.isEmpty()) {
    m_runtime.victory_state = "";
    m_runtime.outcome_reason.clear();
    emit victory_state_changed();
  }
}

void GameEngine::reset_match_outcome() {
  clear_verdict();
  if (m_victory_service) {
    m_victory_service->reset();
  }
  if (m_battle_stats->reset()) {
    emit enemy_troops_defeated_changed();
  }
}

auto GameEngine::begin_match_loading(const QString& map_path) -> quint64 {
  const quint64 load = m_loading_overlay.begin();
  const auto hints = App::Core::SkirmishRuntimeCoordinator::loading_tip_hints(
      m_campaign_manager.get());
  LoadingTips::instance()->prefer_for_load(
      map_path, hints.mission_id, hints.mission_has_undead);
  if (m_loading_progress_tracker) {
    m_loading_progress_tracker->start_loading();
  }
  emit is_loading_changed();

  Engine::Core::StartupProfiler::instance().begin_run(map_path.toStdString());
  Game::Map::MapContextStore::reset_statistics();

  present_loading_stage(m_loading_progress_tracker.get(),
                        LoadingProgressTracker::LoadingStage::LOADING_AUDIO);
  return load;
}

void GameEngine::handle_first_frames_timeout() {
  if (renderer_has_failed()) {
    return;
  }
  const QString error = tr("Timed out waiting for the battlefield to render. The last "
                           "loading stage was %1.")
                            .arg(loading_stage_text());
  const WorldFreeze world_freeze(*this);
  if (!world_freeze.acquired()) {
    report_renderer_failure(error);
    return;
  }
  reset_preload_interaction_state();
  end_match_after_failed_load();
  set_error(error);
}

void GameEngine::fail_loading(const QString& error) {
  drop_multiplayer_match();
  set_error(error);
  m_loading_overlay.abort();
  emit is_loading_changed();
}

void GameEngine::complete_match_load(const App::Core::MatchLaunch& launch) {
  if (renderer_has_failed()) {
    if (m_loading_overlay.active()) {
      end_match_after_failed_load();
    }
    return;
  }
  if (!m_loading_overlay.loading_world()) {
    return;
  }
  if (!can_load_world()) {
    end_match_after_failed_load();
    set_error(tr("Cannot start skirmish: renderer not initialized"));
    return;
  }

  if (m_hover_tracker) {
    m_hover_tracker->update_hover(-1, -1, *m_world, *m_client.active_camera, 0, 0);
  }

  const auto load_effects = load_match_world(launch);

  if (load_effects.updated_player_id != m_selected_player_id) {
    m_selected_player_id = load_effects.updated_player_id;
    emit selected_player_id_changed();
  }

  if (!load_effects.success) {
    if (m_replay->playback_pending()) {
      end_match_after_failed_load();
      set_error(tr("Cannot load the replay battlefield: %1").arg(load_effects.error));
      return;
    }
    fail_loading(load_effects.error);
    return;
  }

  m_client.local_owner_id = load_effects.updated_player_id;
  m_audio->coordinator().configure_audio_manifest_mappings(m_client.local_owner_id);

  configure_loaded_match(launch, load_effects.resolved_player_configs);
  if (!seek_loaded_replay()) {
    end_match_after_failed_load();
    set_error(
        tr("Could not restore this replay position. Try watching from the beginning."));
    return;
  }
  if (!renderer_has_failed()) {
    finalize_match_load();
  }
}

auto GameEngine::load_match_world(const App::Core::MatchLaunch& launch)
    -> App::Core::PerformSkirmishLoadEffects {
  const auto rules = m_session->rules();
  const auto* replay_header = m_replay->pending_header();
  const int selected_player_id =
      replay_header != nullptr
          ? replay_header->launch.value("local_owner_id").toInt(m_selected_player_id)
          : m_selected_player_id;
  const Engine::Core::ScopedStartupPhase world_phase("world.load");
  return App::Core::SkirmishRuntimeCoordinator::perform_load(
      {*m_world,
       m_level,
       m_entity_cache,
       launch.map_path,
       launch.player_configs,
       selected_player_id,
       scene_context(),
       rules.is_skirmish(),
       rules.mode != Game::Session::MatchMode::Skirmish || m_replay->playback_pending(),
       m_loading_progress_tracker.get(),
       [this]() {
         emit owner_info_changed();
       }});
}

void GameEngine::configure_loaded_match(const App::Core::MatchLaunch& launch,
                                        const QVariantList& resolved_player_configs) {
  m_mission->runtime.set_difficulty(App::Mission::MissionRuntime::resolve_difficulty(
      m_campaign_manager.get(),
      resolved_player_configs.isEmpty() ? launch.player_configs
                                        : resolved_player_configs));
  const auto& difficulty = m_mission->runtime.difficulty();
  // Every player of a shared match must scale the forces and the stock from the
  // same seat, which is the host's.
  const auto* shared = m_multiplayer_view_model->match().match_start();
  const int anchor_owner =
      shared != nullptr ? shared->lobby.host_owner : m_client.local_owner_id;
  App::Core::SkirmishRuntimeCoordinator::apply_difficulty_forces(
      *m_world, difficulty, anchor_owner);
  {
    const Engine::Core::ScopedStartupPhase phase("audio.mission_ambience");
    m_audio->coordinator().apply_mission_ambience(
        m_mission->current_definition(), launch.map_path, m_client.local_owner_id);
  }

  {
    const Engine::Core::ScopedStartupPhase phase("mission.commander_setup");
    m_mission->runtime.apply_skirmish_commander_setup(m_mission->binding(),
                                                      launch.player_configs);
  }
  {
    const Engine::Core::ScopedStartupPhase phase("mission.setup");
    apply_mission_setup();
  }
  {
    const Engine::Core::ScopedStartupPhase phase("mission.equipment");
    const auto* header = m_replay->pending_header();
    m_mission->equip_commander(m_save_load_service, header ? &header->launch : nullptr);
  }
  const auto options = launch.kind == QLatin1String("skirmish") && shared == nullptr
                           ? Game::Map::SkirmishOptions::read(launch.player_configs)
                           : Game::Map::SkirmishOptions{};
  options.supplies.apply_to(m_level.starting_resources);
  int starting_gold = launch.starting_gold;
  if (const auto* header = m_replay->pending_header();
      header != nullptr && header->launch.contains("starting_gold")) {
    starting_gold = header->launch.value("starting_gold").toInt(-1);
  }
  App::Core::SkirmishRuntimeCoordinator::initialize_player_resources(
      {*m_session,
       m_level,
       anchor_owner,
       m_mission->authored_definition(),
       &difficulty,
       starting_gold});
  m_mission->configure_victory();
  if (m_session->rules().mode == Game::Session::MatchMode::Skirmish &&
      !m_level.is_spectator_mode && shared == nullptr) {
    Game::Mission::activate_skirmish_rules(*m_world, options, m_victory_service.get());
  }

  m_mission->runtime.publish_stages(m_mission->binding());
  m_mission->runtime.publish_wave_status(m_mission->binding());
  m_environment->configure_rain(m_level, m_rain.get());
  m_environment->reset_clock(m_level);

  if (m_replay->playback_pending()) {
    m_replay->arm_for_started_match(m_session.get());
    if (!m_replay->following_view()) {
      set_active_camera(m_rts_camera.get());
    }
  } else if (m_multiplayer_view_model->match().role() !=
             App::Session::MultiplayerCoordinator::Role::Guest) {
    App::Core::SkirmishRuntimeCoordinator::prepare_ai_state(m_world, m_session.get());
  }
  App::Core::SkirmishRuntimeCoordinator::record_startup_counters(*m_world);
}

void GameEngine::finalize_match_load() {
  const Engine::Core::ScopedStartupPhase phase("match.finalize");
  m_loading_overlay.arm_after_load();
  m_loading_overlay.set_show_objectives_after_loading(
      !replay_playing() && m_match_setup_view_model->is_mission_match());
  emit is_loading_changed();

  GameStateRestorer::rebuild_entity_cache(
      m_world, m_entity_cache, m_client.local_owner_id);
  emit troop_count_changed();
  sync_scatter_world_props();
  sync_selected_player_state();
  m_environment->reset_ambient();
  if (m_input_handler) {
    m_input_handler->set_spectator_mode(m_level.is_spectator_mode || replay_playing());
  }
  emit owner_info_changed();
  emit spectator_mode_changed();

  const bool networked = networked_match();
  if (!networked) {
    arm_match_recording();
  } else if (!attach_multiplayer_match()) {
    end_match_after_failed_load();
    set_error(tr("The connection to the host was lost while loading."));
    return;
  }
  if (m_session != nullptr && !m_session->log_follower()) {
    m_session->submit_clock_change({.speed = m_runtime.time_scale});
  }
  if (!replay_playing() && !networked) {
    m_mission->tutorial.activate_if_configured(m_campaign_manager.get());
    apply_mission_starting_control();
  }
  emit replay_changed();
}

void GameEngine::apply_mission_starting_control() {
  const auto* mission = m_mission->authored_definition();
  if (mission != nullptr && mission->start_in_commander_mode &&
      m_runtime.victory_state.isEmpty()) {
    m_commander_view_model->enter_mission_mode();
  }
}

void GameEngine::apply_mission_setup() {
  if (!m_world || !m_campaign_manager) {
    return;
  }

  const auto effects =
      m_mission->runtime.bind_setup(m_mission->binding(), m_selected_player_id);
  if (!effects.has_value()) {
    return;
  }
  m_mission->configure_stages();
  m_timeline.mission_started(m_campaign_manager->current_mission_id().toStdString());

  m_mission->runtime.publish_wave_status(m_mission->binding());
  m_mission->messages.arm_start_cue();
  if (effects->rebuild_entity_cache) {
    GameStateRestorer::rebuild_entity_cache(
        m_world, m_entity_cache, m_client.local_owner_id);
  }
  if (effects->selected_player_changed) {
    emit selected_player_id_changed();
  }
  if (effects->center_camera_on_local_forces) {
    // A new battle needs the map limits and terrain following before the view is
    // framed, or a hilltop army sits off-screen until the first camera input.
    if (m_camera_controller) {
      m_camera_controller->sync_map_bounds();
    }
    App::Core::SkirmishRuntimeCoordinator::center_camera_on_local_forces(
        {m_world, m_client.active_camera, m_client.local_owner_id});
  }
  if (effects->troop_count_changed) {
    emit troop_count_changed();
  }
  if (effects->owner_info_changed) {
    emit owner_info_changed();
  }
}

auto GameEngine::mission_startup_pending_components() const -> QStringList {
  QStringList pending;
  if (m_world != nullptr &&
      m_load_with_standing_snapshot.load(std::memory_order_acquire) !=
          m_loading_overlay.armed_load()) {
    pending << QStringLiteral("match snapshot");
  }
  if (m_scatter != nullptr && !m_scatter->is_gpu_ready()) {
    pending << QStringLiteral("terrain scatter");
  }
  if (m_renderer && m_renderer->has_pending_template_prewarm()) {
    pending << QStringLiteral("unit templates");
  }
  if (m_renderer && m_renderer->has_cold_programs()) {
    pending << QStringLiteral("first draws");
  }
  if (AudioSystem::get_instance().has_awaited_decodes()) {
    pending << QStringLiteral("mission audio");
  }
  if (!m_loading_overlay.awaits_initial_ai() || m_world == nullptr ||
      m_session == nullptr || m_session->log_follower()) {
    return pending;
  }
  const auto* ai = m_world->get_system<Game::Systems::AISystem>();
  if (ai != nullptr && !ai->initial_decisions_ready()) {
    pending << QStringLiteral("AI initial decisions");
  }
  return pending;
}

void GameEngine::reset_preload_interaction_state() {
  m_commander_view_model->reset_for_new_match();
  m_activity_view_model->clear_feedback();
  if (m_command_controller) {
    m_command_controller->reset_transient_state();
  }

  if (m_production_manager) {
    m_production_manager->reset_transient_state();
  }

  if (m_world) {
    auto& selection = m_session->selection();
    selection.clear_selection();
    selection.clear_control_groups();
  }
  m_presentation_frame.clear();

  if (m_hover_tracker && m_world && (m_client.active_camera != nullptr)) {
    m_hover_tracker->update_hover(-1, -1, *m_world, *m_client.active_camera, 0, 0);
  }

  if (m_cursor_manager && m_cursor_manager->mode() != CursorMode::Normal) {
    set_cursor_mode(CursorMode::Normal);
  }

  m_camera_view_model->set_following_selection(false);
  m_frame_orchestrator.reset_refresh_intervals();

  emit selected_units_changed();
}

void GameEngine::reset_mission_runtime_state() {
  m_saves->reset_checkpoint();
  m_mission->reset();
  m_minimap_events->reset();
  m_presentation_frame.reset_interaction();
  m_session->economy().clear();
  sync_selected_player_state();
  m_economy->reset();
  m_audio->end_match(m_level.map_path.toStdString());
}

void GameEngine::end_match_after_failed_load() {
  drop_multiplayer_match();
  m_session->set_replay_recorder(nullptr);
  m_session->set_replay_player(nullptr);
  m_replay->reset_match();
  m_loading_overlay.abort();
  emit is_loading_changed();

  if (m_victory_service) {
    m_victory_service->reset();
  }
  if (m_world) {
    m_world->clear();
  }
  m_entity_cache.reset();
  m_level = Game::Systems::LevelSnapshot{};
  m_runtime.initialized = false;
  clear_verdict();
  reset_mission_runtime_state();
  if (m_campaign_manager) {
    m_campaign_manager->restore_mission_context(Game::Mission::MissionContext{});
  }
  m_saves->stop_autosave_timer();
  emit troop_count_changed();
  emit selected_units_changed();
  m_timeline.match_ended();
  m_match_stats.match_ended();
  emit replay_changed();
  emit match_ended();
}

void GameEngine::update_loading_overlay(quint64 rendered_load) {
  if (renderer_has_failed()) {
    return;
  }

  QString detail;
  const auto release = m_loading_overlay.poll(rendered_load, [this, &detail]() {
    QStringList pending = mission_startup_pending_components();
    if (m_loading_progress_tracker) {
      detail = pending.isEmpty() ? tr("Preparing the first frames")
                                 : tr("Waiting for %1").arg(pending.join(", "));
    }
    for (const QString& component : pending) {
      Engine::Core::StartupProfiler::instance().note_waiting_for(
          component.toStdString());
    }
    return pending;
  });
  if (!release.released) {
    if (m_loading_progress_tracker && !detail.isEmpty()) {
      m_loading_progress_tracker->set_stage(
          LoadingProgressTracker::LoadingStage::FINALIZING,
          detail,
          m_loading_overlay.frame_progress());
    }
    return;
  }

  Engine::Core::StartupProfiler::instance().mark_overlay_released();
  if (Engine::Core::StartupProfiler::reporting_enabled()) {
    constexpr int k_startup_report_delay_ms = 5200;
    QTimer::singleShot(k_startup_report_delay_ms, this, []() {
      Engine::Core::StartupProfiler::instance().log_report();
    });
  }
  if (release.finalize_progress && m_loading_progress_tracker) {
    m_loading_progress_tracker->set_stage(
        LoadingProgressTracker::LoadingStage::COMPLETED);
  }
  m_saves->restart_autosave_timer();
  emit is_loading_changed();
  emit match_load_completed();

  if (release.show_objectives) {
    m_match_setup_view_model->notify_current_mission_changed();
  }
}

float GameEngine::loading_progress() const {
  if (m_loading_progress_tracker) {
    return m_loading_progress_tracker->progress();
  }
  return 0.0F;
}

QString GameEngine::loading_stage_text() const {
  if (!m_loading_progress_tracker) {
    return {};
  }
  const auto stage = m_loading_progress_tracker->current_stage();
  const auto name = m_loading_progress_tracker->stage_name(stage);
  const auto detail = m_loading_progress_tracker->current_detail();
  return detail.isEmpty() ? name : name + " - " + detail;
}
