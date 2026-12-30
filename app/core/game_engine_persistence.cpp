#include <QDebug>
#include <QImage>

#include <optional>
#include <utility>

#include "app/audio/audio_coordinator.h"
#include "app/core/audio_services.h"
#include "app/core/game_engine.h"
#include "app/core/game_speed.h"
#include "app/core/mission_session.h"
#include "app/input/cursor_manager.h"
#include "app/input/rts_camera_controller.h"
#include "app/models/loading_tips.h"
#include "app/persistence/save_load_coordinator.h"
#include "app/persistence/save_slot_controller.h"
#include "app/session/environment_runtime.h"
#include "app/session/loading_progress_tracker.h"
#include "app/session/replay_coordinator.h"
#include "app/viewmodels/camera_view_model.h"
#include "app/viewmodels/commander_view_model.h"
#include "app/viewmodels/match_setup_view_model.h"
#include "app/viewmodels/minimap_view_model.h"
#include "app/world/battle_stats.h"
#include "game/audio/audio_cues.h"
#include "game/mission/campaign_manager.h"
#include "game/mission/difficulty_forces.h"

auto GameEngine::last_save_capture_us() const -> std::uint64_t {
  return m_saves != nullptr ? m_saves->last_capture_us() : 0U;
}

auto GameEngine::capture_save_to_slot(const QString& slot_name,
                                      Game::Systems::Save::SlotKind kind,
                                      int autosave_retention)
    -> App::Core::SaveToSlotEffects {
  if (networked_match()) {
    return {.error = GameEngine::tr("A multiplayer match cannot be saved.")};
  }
  const Game::Systems::RuntimeSnapshot runtime_snapshot = to_runtime_snapshot();
  Game::Systems::LevelSnapshot level_snapshot = m_level;
  m_environment->capture_into(level_snapshot);
  std::optional<Game::Mission::MissionContext> mission_context;
  QString mission_title;
  if (m_campaign_manager) {
    mission_context = m_campaign_manager->current_mission_context();
    if (const auto* definition = m_mission->current_definition()) {
      mission_title = definition->title;
    }
  }

  return App::Core::SaveLoadCoordinator::begin_save_to_slot(
      {.world = *m_world,
       .save_load_service = *m_save_load_service,
       .camera = m_rts_camera.get(),
       .level = level_snapshot,
       .runtime_snapshot = runtime_snapshot,
       .slot = slot_name,
       .title = slot_name,
       .map_name = m_level.map_name,
       .mission_context = std::move(mission_context),
       .launch = m_match_setup_view_model->current_launch(),
       .difficulty = &m_mission->runtime.difficulty(),
       .mission_title = mission_title,
       .kind = kind,
       .play_time_seconds = m_mission->runtime.waves().elapsed(),
       .autosave_retention = autosave_retention,
       .match = {.waves = m_mission->runtime.waves().serialize(),
                 .stages = m_mission->runtime.serialize_stages(),
                 .messages = m_mission->messages.serialize(),
                 .commander_view = m_commander_view_model->capture_view_state(),
                 .tutorial = m_mission->tutorial.serialize(),
                 .battle_stats = m_battle_stats->serialize(m_session.get())}});
}

auto GameEngine::consume_screenshot_request() -> bool {
  return m_saves->consume_screenshot_request();
}

void GameEngine::submit_frame_image(const QImage& image) {
  if (image.isNull()) {
    return;
  }

  QMetaObject::invokeMethod(
      this,
      [this, image]() { m_saves->attach_screenshot(image); },
      Qt::QueuedConnection);
}

void GameEngine::load_game_from_slot(const QString& slot_name) {
  if (renderer_has_failed()) {
    return;
  }
  if ((m_save_load_service == nullptr) || !m_world) {
    set_error(tr("Load: not initialized"));
    return;
  }

  const WorldFreeze world_freeze(*this);
  if (!world_freeze.acquired()) {
    set_error(world_freeze_refused_message());
    return;
  }
  drop_multiplayer_match();

  if (!m_runtime.initialized) {
    ensure_initialized();
  }
  if (!m_runtime.initialized) {
    set_error(tr("Load: not initialized"));
    return;
  }

  if (m_commander_view_model->active()) {
    m_commander_view_model->leave_commander_mode();
  }

  reset_preload_interaction_state();
  begin_load_transition();

  Game::Systems::RuntimeSnapshot runtime_snapshot = to_runtime_snapshot();
  const App::Core::LoadFromSlotEffects effects =
      App::Core::SaveLoadCoordinator::load_from_slot(
          load_request(slot_name, runtime_snapshot));
  if (!effects.success) {
    fail_loading(effects.error);
    if (effects.world_discarded) {
      end_match_after_failed_load();
    }
    return;
  }
  finish_successful_load(effects);
}

void GameEngine::begin_load_transition() {
  reset_mission_runtime_state();
  if (m_battle_stats->reset()) {
    emit enemy_troops_defeated_changed();
  }

  m_loading_overlay.begin();
  m_loading_progress_tracker->start_loading();
  LoadingTips::instance()->set_preferred_tags({});
  emit is_loading_changed();
}

void GameEngine::finish_successful_load(const App::Core::LoadFromSlotEffects& effects) {
  m_replay->reset_match();
  emit replay_changed();
  m_match_setup_view_model->set_current_launch(effects.launch);
  m_mission->runtime.set_difficulty(effects.match_difficulty);
  if (m_world != nullptr) {
    (void)Game::Mission::apply_undead_wave_difficulty(*m_world,
                                                      m_mission->runtime.difficulty());
  }
  if (!effects.warning.isEmpty()) {
    set_error(effects.warning);
  }
  restore_environment_after_load();
  m_commander_view_model->restore_view_state(effects.commander_view_state);
  if (!effects.commander_view_state.value("active").isBool()) {
    apply_mission_starting_control();
  }
  m_saves->restore_checkpoint();
  emit victory_state_changed();
  release_loading_overlay_after_load();

  m_minimap_view_model->notify_image_changed();

  emit selected_units_changed();
  emit owner_info_changed();
}

auto GameEngine::load_request(const QString& slot_name,
                              Game::Systems::RuntimeSnapshot& runtime_snapshot)
    -> App::Core::LoadFromSlotContext {
  return {.world = *m_world,
          .save_load_service = *m_save_load_service,
          .slot = slot_name,
          .campaign_manager = m_campaign_manager.get(),
          .level = m_level,
          .viewport_width = m_viewport.width,
          .viewport_height = m_viewport.height,
          .runtime_snapshot = runtime_snapshot,
          .apply_runtime_snapshot =
              [this](const Game::Systems::RuntimeSnapshot& snapshot) {
                apply_runtime_snapshot(snapshot);
              },
          .selected_player_id = m_selected_player_id,
          .scene = scene_context(),
          .entity_cache = m_entity_cache,
          .audio_coordinator = &m_audio->coordinator(),
          .configure_victory = [this]() { m_mission->configure_victory(); },
          .emit_troop_count_changed = [this]() { emit troop_count_changed(); },
          .restore_match =
              [this](const App::Core::SavedMatchState& match) {
                m_mission->restore(match);
                restore_battle_stats(match.battle_stats);
              }};
}

void GameEngine::restore_environment_after_load() {
  m_environment->restore_after_load(m_level, m_renderer.get(), m_rain.get());

  sync_scatter_world_props();

  if (m_camera_controller) {
    m_camera_controller->sync_map_bounds();
  }

  m_audio->coordinator().apply_mission_ambience(
      m_mission->current_definition(), m_level.map_path, m_client.local_owner_id);
}

void GameEngine::release_loading_overlay_after_load() {
  m_loading_progress_tracker->set_stage(
      LoadingProgressTracker::LoadingStage::FINALIZING);
  // Restored battles already have live AI state. New-match preparation runs
  // before the simulation starts and is only required for a fresh match.
  m_loading_overlay.arm_after_load(/*wait_for_initial_ai=*/false);
  emit is_loading_changed();
  qInfo() << "Game load complete, victory/defeat checks re-enabled";
  Game::Audio::play_cue(Game::Audio::Cue::k_state_load_complete);
}

auto GameEngine::to_runtime_snapshot() const -> Game::Systems::RuntimeSnapshot {
  return App::Core::SaveLoadCoordinator::to_runtime_snapshot(
      {.session = *m_session,
       .paused = m_runtime.paused,
       .time_scale = m_runtime.time_scale,
       .local_owner_id = m_client.local_owner_id,
       .victory_state = m_runtime.victory_state,
       .cursor_mode = m_cursor_manager->mode(),
       .selected_player_id = m_selected_player_id,
       .follow_selection = m_camera_view_model->following_selection()});
}

void GameEngine::apply_runtime_snapshot(
    const Game::Systems::RuntimeSnapshot& snapshot) {
  bool follow_selection = m_camera_view_model->following_selection();
  auto cursor_mode = m_cursor_manager->mode();
  App::Core::SaveLoadCoordinator::apply_runtime_snapshot(
      snapshot,
      {.session = *m_session,
       .paused = m_runtime.paused,
       .time_scale = m_runtime.time_scale,
       .local_owner_id = m_client.local_owner_id,
       .victory_state = m_runtime.victory_state,
       .cursor_mode = cursor_mode,
       .selected_player_id = m_selected_player_id,
       .follow_selection = follow_selection});
  m_camera_view_model->set_following_selection(follow_selection);
  m_runtime.time_scale = App::Core::GameSpeed::sanitize(m_runtime.time_scale);
  emit time_scale_changed();
  set_cursor_mode(cursor_mode);
  sync_selected_player_state();
}

void GameEngine::restore_battle_stats(const QJsonObject& state) {
  if (m_battle_stats->restore(state, m_session.get())) {
    emit enemy_troops_defeated_changed();
  }
}
