#include <QCoreApplication>
#include <QDebug>
#include <QQuickWindow>
#include <QThread>

#include <algorithm>
#include <mutex>

#include "app/core/audio_services.h"
#include "app/core/frame_ui_coordinator.h"
#include "app/core/game_engine.h"
#include "app/core/game_speed.h"
#include "app/core/mission_session.h"
#include "app/core/order_feedback_presenter.h"
#include "app/economy/economy_read_model.h"
#include "app/input/cursor_manager.h"
#include "app/models/selected_units_model.h"
#include "app/orders/command_controller.h"
#include "app/session/replay_coordinator.h"
#include "app/viewmodels/activity_view_model.h"
#include "app/viewmodels/camera_view_model.h"
#include "app/viewmodels/commander_message_view_model.h"
#include "app/viewmodels/commander_view_model.h"
#include "app/viewmodels/economy_view_model.h"
#include "app/viewmodels/match_setup_view_model.h"
#include "app/viewmodels/minimap_view_model.h"
#include "app/viewmodels/mission_view_model.h"
#include "app/viewmodels/multiplayer_view_model.h"
#include "app/viewmodels/orders_view_model.h"
#include "app/viewmodels/placement_view_model.h"
#include "app/viewmodels/production_view_model.h"
#include "app/viewmodels/save_slots_view_model.h"
#include "app/viewmodels/wave_view_model.h"
#include "app/world/battle_stats.h"
#include "game/audio/audio_cues.h"
#include "game/core/component_core.h"
#include "game/core/world.h"
#include "game/render_bridge/selection_controller.h"
#include "game/session/selection_service.h"
#include "game/session/selection_utils.h"
#include "game/session/session_context.h"
#include "game/systems/nation_id.h"
#include "game/systems/nation_registry.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_type.h"

void GameEngine::set_error(const QString& error_message) {
  if (m_runtime.last_error != error_message) {
    m_runtime.last_error = error_message;
    qCritical() << "GameEngine error:" << error_message;
    emit last_error_changed();
  }
}

void GameEngine::setWindow(QQuickWindow* window) {
  if (m_client.window != nullptr) {
    disconnect(
        m_client.window, &QWindow::visibilityChanged, &m_loading_overlay, nullptr);
    if (m_replay_pointer_tap != nullptr) {
      m_client.window->removeEventFilter(m_replay_pointer_tap);
    }
  }
  m_client.window = window;
  m_loading_overlay.set_window_minimized(window != nullptr &&
                                         window->visibility() == QWindow::Minimized);
  if (window != nullptr) {
    if (m_replay_pointer_tap == nullptr) {
      m_replay_pointer_tap =
          new App::Session::ReplayPointerTap(m_replay->view_track(), this);
    }
    window->installEventFilter(m_replay_pointer_tap);
    connect(window,
            &QWindow::visibilityChanged,
            &m_loading_overlay,
            [this](QWindow::Visibility visibility) {
              m_loading_overlay.set_window_minimized(visibility == QWindow::Minimized);
            });
  }
}

void GameEngine::set_cursor_mode(CursorMode mode) {
  if (!m_cursor_manager) {
    return;
  }
  m_cursor_manager->set_mode(mode);
}

void GameEngine::set_cursor_mode(const QString& mode) {
  set_cursor_mode(CursorModeUtils::fromString(mode));
}

auto GameEngine::cursor_mode() const -> QString {
  if (!m_cursor_manager) {
    return "normal";
  }
  return m_cursor_manager->mode_string();
}

auto GameEngine::global_cursor_x() const -> qreal {
  if (!m_cursor_manager) {
    return 0;
  }
  return m_cursor_manager->global_cursor_x(m_client.window);
}

auto GameEngine::global_cursor_y() const -> qreal {
  if (!m_cursor_manager) {
    return 0;
  }
  return m_cursor_manager->global_cursor_y(m_client.window);
}

auto GameEngine::enemy_troops_defeated() const -> int {
  return m_battle_stats->enemy_troops_defeated();
}

auto GameEngine::selected_player_state() const -> QVariantMap {
  return m_economy->selected_player_state();
}

void GameEngine::set_selected_player_id(int id) {
  // In a shared match the seat is the lobby's to decide.
  if (!networked_match()) {
    set_selected_player_id_for_match(id);
  }
}

void GameEngine::set_selected_player_id_for_match(int id) {
  if (m_selected_player_id == id) {
    return;
  }
  m_selected_player_id = id;
  sync_selected_player_state();
  emit selected_player_id_changed();
}

auto GameEngine::get_player_stats(int owner_id) -> QVariantMap {
  const std::lock_guard<std::recursive_mutex> frame_lock(m_lifecycle.frame_mutex());
  auto stats = App::World::BattleStats::player_stats(*m_session, owner_id);
  stats["timeline"] = m_battle_stats->timeline_of(owner_id);
  return stats;
}

void GameEngine::update_cursor_position() {
  if (QThread::currentThread() != thread()) {
    QMetaObject::invokeMethod(
        this, [this]() { update_cursor_position(); }, Qt::QueuedConnection);
    return;
  }
  if (m_cursor_manager != nullptr) {
    m_cursor_manager->sample_position(m_client.window);
  }
}

void GameEngine::drop_lost_selection() {
  if (m_world == nullptr || m_level.is_spectator_mode ||
      m_loading_overlay.loading_world()) {
    return;
  }
  auto& selection = m_session->selection();
  const auto& selected = selection.get_selected_units();
  const bool lost =
      std::any_of(selected.begin(), selected.end(), [this](Engine::Core::EntityID id) {
        const auto* unit = m_world->try_get<Engine::Core::UnitComponent>(id);
        return unit == nullptr || unit->health <= 0 ||
               unit->owner_id != m_client.local_owner_id;
      });
  if (!lost) {
    return;
  }
  Game::Selection::sanitize_selection(m_world, &selection, m_client.local_owner_id);
  QMetaObject::invokeMethod(
      this,
      [this]() {
        const auto frame_lock = lock_frame();
        sync_selection_flags();
        emit selected_units_changed();
      },
      Qt::QueuedConnection);
}

void GameEngine::sync_selection_flags() {
  if (!m_world) {
    return;
  }
  Game::Selection::sanitize_selection(m_world, &m_session->selection());
  const auto prune_effects =
      App::Core::FrameUiCoordinator::prune_selection_action_context(
          {.world = m_world,
           .cursor_manager = m_cursor_manager.get(),
           .production_manager = m_production_manager.get(),
           .command_controller = m_command_controller.get(),
           .local_owner_id = m_client.local_owner_id,
           .hud_action_states = m_orders_view_model->action_states()});
  if (prune_effects.cancel_construction) {
    m_placement_view_model->on_construction_cancel();
  }
  if (prune_effects.cancel_formation) {
    m_placement_view_model->on_formation_cancel();
  }
  switch (prune_effects.cursor_resolution) {
  case App::Core::FrameUiCoordinator::CursorResolution::CancelBarracksRallyPlacement:
    m_commander_view_model->cancel_barracks_rally();
    break;
  case App::Core::FrameUiCoordinator::CursorResolution::CancelCommanderFlagRally:
    m_commander_view_model->cancel_flag_rally();
    break;
  case App::Core::FrameUiCoordinator::CursorResolution::ResetToNormal:
    if (prune_effects.clear_patrol_first_waypoint && m_command_controller) {
      m_command_controller->clear_patrol_first_waypoint();
    }
    set_cursor_mode(CursorMode::Normal);
    break;
  case App::Core::FrameUiCoordinator::CursorResolution::None:
    break;
  }
}

void GameEngine::report_late_command_rejection(const Game::Command::Command& command,
                                               Game::Command::Rejection reason) {
  const auto outcome =
      App::Core::OrderFeedbackPresenter::late_rejection(command, reason);
  if (!outcome.has_value()) {
    return;
  }
  QMetaObject::invokeMethod(
      this,
      [this, outcome = *outcome]() { handle_order_feedback(outcome); },
      Qt::QueuedConnection);
}

void GameEngine::handle_order_feedback(const App::Core::OrderOutcome& outcome) {
  const auto announcement = m_order_feedback->present(outcome);
  if (!announcement.has_value()) {
    return;
  }
  emit order_feedback(announcement->kind,
                      announcement->accepted,
                      announcement->message,
                      announcement->failure);
}

auto GameEngine::selected_units_model() -> QAbstractItemModel* {
  return m_selected_units_model;
}

auto GameEngine::audio_system() -> QObject* {
  return m_audio->proxy();
}

void GameEngine::set_audio_frontend_context(const QString& context) {
  m_audio->set_frontend_context(context);
}

void GameEngine::set_paused(bool paused) {
  const auto frame_lock = lock_frame();
  if (networked_match()) {
    // Nobody stops a shared match alone: this is one vote.
    m_multiplayer_view_model->match().set_pause_vote(paused);
    m_multiplayer_view_model->publish();
    return;
  }
  if (m_runtime.paused == paused) {
    return;
  }
  m_runtime.paused = paused;
  if (m_session != nullptr && !m_session->log_follower()) {
    m_session->submit_clock_change({.paused = paused});
  }
  m_mission->tutorial.notes().speed_changed = true;
}

void GameEngine::set_game_speed(float speed) {
  const auto frame_lock = lock_frame();
  const float sanitized = App::Core::GameSpeed::sanitize(speed);
  if (networked_match() && !qFuzzyCompare(sanitized, App::Core::GameSpeed::k_default)) {
    emit time_scale_changed();
    return;
  }
  if (qFuzzyCompare(m_runtime.time_scale, sanitized)) {
    return;
  }
  m_runtime.time_scale = sanitized;
  if (m_session != nullptr && !m_session->log_follower()) {
    m_session->submit_clock_change({.speed = sanitized});
  }
  m_mission->tutorial.notes().speed_changed = true;
  Game::Audio::play_cue(Game::Audio::Cue::k_state_speed_change);
  emit time_scale_changed();
}

auto GameEngine::has_units_selected() const -> bool {
  return m_selection_controller && m_selection_controller->has_units_selected();
}

auto GameEngine::player_troop_count() const -> int {
  return m_entity_cache.player_troop_count;
}

void GameEngine::open_settings() {
  qInfo() << "Open settings requested";
}

void GameEngine::sync_selected_player_state() {
  int const owner_id =
      m_selected_player_id > 0 ? m_selected_player_id : m_client.local_owner_id;
  if (!m_economy->sync_selected_player_state(
          *m_session, owner_id, m_level.max_troops_per_player)) {
    return;
  }
  emit selected_player_state_changed();
  emit owner_info_changed();
}

void GameEngine::sync_economy_state() {
  m_economy->sync({.world = m_world,
                   .session = m_session.get(),
                   .campaign = m_campaign_manager.get(),
                   .selected_player_id = m_selected_player_id,
                   .local_owner_id = m_client.local_owner_id,
                   .manpower_cap = m_level.max_troops_per_player,
                   .spectator_mode = m_level.is_spectator_mode,
                   .mission_match = m_match_setup_view_model->is_mission_match(),
                   .loading = m_loading_overlay.loading_world()});
}

void GameEngine::exit_game() {
  qInfo() << "Exit game requested";
  if (renderer_has_failed()) {
    QCoreApplication::exit(10);
    return;
  }
  QCoreApplication::quit();
}

auto GameEngine::get_owner_info() const -> QVariantList {
  const std::lock_guard<std::recursive_mutex> frame_lock(m_lifecycle.frame_mutex());
  return App::Core::EconomyReadModel::build_owner_info(
      *m_session, m_client.local_owner_id, m_level.max_troops_per_player);
}

auto GameEngine::local_player_nation() const -> QString {
  const std::lock_guard<std::recursive_mutex> frame_lock(m_lifecycle.frame_mutex());

  const auto* nation =
      m_session->nations().get_nation_for_player(m_client.local_owner_id);
  if (nation == nullptr) {
    return {};
  }
  return QString::fromStdString(Game::Systems::nation_id_to_string(nation->id));
}

auto GameEngine::commander_message_speakers() const -> const QStringList& {
  return m_mission->messages.speaker_ids();
}

auto GameEngine::camera_view_model() const -> QObject* {
  return m_camera_view_model.get();
}

auto GameEngine::match_setup_view_model() const -> QObject* {
  return m_match_setup_view_model.get();
}

auto GameEngine::production_view_model() const -> QObject* {
  return m_production_view_model.get();
}

auto GameEngine::orders_view_model() const -> QObject* {
  return m_orders_view_model.get();
}

auto GameEngine::commander_view_model() const -> QObject* {
  return m_commander_view_model.get();
}

auto GameEngine::minimap_view_model() const -> QObject* {
  return m_minimap_view_model.get();
}

auto GameEngine::save_slots_view_model() const -> QObject* {
  return m_save_slots_view_model.get();
}

auto GameEngine::placement_view_model() const -> QObject* {
  return m_placement_view_model.get();
}

auto GameEngine::wave_view_model() const -> QObject* {
  return m_wave_view_model.get();
}

auto GameEngine::commander_message_view_model() const -> QObject* {
  return m_commander_message_view_model.get();
}

auto GameEngine::mission_view_model() const -> QObject* {
  return m_mission_view_model.get();
}

auto GameEngine::tutorial_view_model() const -> QObject* {
  return m_mission->tutorial.director();
}

auto GameEngine::activity_view_model() const -> QObject* {
  return m_activity_view_model.get();
}

auto GameEngine::economy_view_model() const -> QObject* {
  return m_economy_view_model.get();
}

namespace {

auto local_commander(int owner, Game::Units::SpawnType type, int local_owner) -> bool {
  if (owner != local_owner) {
    return false;
  }
  const auto troop = Game::Units::spawn_typeToTroopType(type);
  return troop && Game::Units::is_commander_troop(*troop);
}

} // namespace

void GameEngine::on_unit_spawned(const Engine::Core::UnitSpawnedEvent& event) {
  const int before = player_troop_count();
  m_entity_cache.apply_spawn(event, m_client.local_owner_id, m_session->owners());
  if (player_troop_count() != before) {
    emit troop_count_changed();
  }
  if (local_commander(event.owner_id, event.spawn_type, m_client.local_owner_id)) {
    m_commander_view_model->notify_availability_changed();
  }
}

void GameEngine::on_unit_died(const Engine::Core::UnitDiedEvent& event) {
  const int before = player_troop_count();
  m_entity_cache.apply_death(event, m_client.local_owner_id, m_session->owners());
  if (player_troop_count() != before) {
    emit troop_count_changed();
  }
  if (!local_commander(event.owner_id, event.spawn_type, m_client.local_owner_id)) {
    return;
  }
  if (m_commander_view_model->controlled_commander_id() == event.unit_id) {
    m_commander_view_model->controlled_commander_fell();
  }
  m_commander_view_model->notify_availability_changed();
}
