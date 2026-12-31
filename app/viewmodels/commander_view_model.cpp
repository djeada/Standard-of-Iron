#include "app/viewmodels/commander_view_model.h"

#include <QQuickWindow>
#include <QtCore/qscopeguard.h>

#include <optional>
#include <utility>

#include "app/commander/commander_mode_coordinator.h"
#include "app/core/client_context.h"
#include "app/viewmodels/camera_view_model.h"
#include "app/viewmodels/placement_view_model.h"
#include "game/accessibility/motion_settings.h"
#include "game/audio/audio_cues.h"
#include "game/audio/audio_system.h"
#include "game/command/command.h"
#include "game/command/command_queue.h"
#include "game/command/command_system.h"
#include "game/commander/commander_entity_access.h"
#include "game/commander/commander_handoff.h"
#include "game/core/component_combat.h"
#include "game/core/component_commander.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/match_snapshot.h"
#include "scene/camera.h"

namespace App::ViewModels {

CommanderViewModel::CommanderViewModel(const App::Core::ClientContext& context,
                                       App::Core::ClientHost& host,
                                       CameraViewModel& camera,
                                       PlacementViewModel& placement,
                                       QObject* parent)
    : QObject(parent)
    , m_context(context)
    , m_host(host)
    , m_camera(camera)
    , m_placement(placement)
    , m_rally(context, host) {
}

CommanderViewModel::~CommanderViewModel() = default;

auto CommanderViewModel::control_mode() const -> QString {
  return active() ? QStringLiteral("commander") : QStringLiteral("rts");
}

auto CommanderViewModel::game_mode() const -> QString {
  return rpg_mode() ? QStringLiteral("rpg") : QStringLiteral("rts");
}

auto CommanderViewModel::mode_state() const -> QString {
  return QString::fromLatin1(App::Core::to_string(m_mode.state()));
}

void CommanderViewModel::emit_mode_signal_changes(
    App::Core::CommanderModeState before) {
  const auto after = m_mode.state();
  using App::Core::CommanderModeState;
  const bool active_changed =
      (before == CommanderModeState::Active) != (after == CommanderModeState::Active);
  if (active_changed) {
    emit game_mode_changed();
  }
  if (before != after) {
    emit mode_state_changed();
  }
  if (active_changed) {
    emit control_mode_changed();
  }
}

void CommanderViewModel::bookmark_rts_camera() {
  if (m_context.rts_camera == nullptr) {
    return;
  }
  m_rts_camera_bookmark = App::Core::RtsCameraBookmark::capture(*m_context.rts_camera);
}

void CommanderViewModel::restore_rts_camera() {
  if (m_context.rts_camera == nullptr || !m_rts_camera_bookmark.valid) {
    return;
  }
  m_context.rts_camera->cancel_eased_motion();
  m_rts_camera_bookmark.restore(*m_context.rts_camera);
}

auto CommanderViewModel::available() const -> bool {
  const auto frame_lock = m_host.lock_frame();
  return find_local_commander() != nullptr;
}

auto CommanderViewModel::find_local_commander() const -> Engine::Core::Entity* {
  auto* world = m_context.world;
  if (world == nullptr) {
    return nullptr;
  }
  return Game::Commander::find_commander(*world, m_context.local_owner_id);
}

auto CommanderViewModel::controlled_commander_entity() const -> Engine::Core::Entity* {
  auto* world = m_context.world;
  if (world == nullptr || m_controlled_commander_id == 0) {
    return nullptr;
  }
  return world->get_entity(m_controlled_commander_id);
}

void CommanderViewModel::toggle_mode() {
  if (ignores_player_input() || m_context.networked) {
    return;
  }
  const auto frame_lock = m_host.lock_frame();
  const auto action = active() ? Game::Command::CommanderAction::ExitControl
                               : Game::Command::CommanderAction::EnterControl;
  if (queue_action(action)) {
    return;
  }
  if (active()) {
    leave_commander_mode();
  } else {
    enter_mode();
  }
}

void CommanderViewModel::enter_mission_mode() {
  enter_mission_view({});
}

void CommanderViewModel::enter_mission_view(const QJsonObject& saved) {
  const auto frame_lock = m_host.lock_frame();
  // Prepare the view behind the loading screen even while the first tick
  // is held back by the briefing. No request should survive a failed entry.
  {
    const bool previous = std::exchange(m_applying_logged_action, true);
    const auto restore = qScopeGuard([&] { m_applying_logged_action = previous; });
    enter_view(saved, false);
  }
  // The simulation still takes control through the log.
  if (active()) {
    static_cast<void>(queue_action(Game::Command::CommanderAction::EnterControl));
  }
}

auto CommanderViewModel::capture_view_state() const -> QJsonObject {
  const auto* entity = active() ? controlled_commander_entity() : nullptr;
  const auto* world = m_context.world;
  const auto id = entity != nullptr ? entity->get_id() : Engine::Core::EntityID{0};
  const auto* unit =
      entity != nullptr ? world->try_get<Engine::Core::UnitComponent>(id) : nullptr;
  if (unit == nullptr || unit->health <= 0 || finale_active()) {
    return {{"active", false}};
  }
  QJsonObject view{{"active", true},
                   {"yaw", m_control.view_yaw()},
                   {"pitch", m_control.view_pitch()}};
  if (const auto* data = world->try_get<Engine::Core::CommanderComponent>(id)) {
    view["close_camera"] = data->close_camera_mode;
  }
  if (const auto* aim = world->try_get<Engine::Core::RpgCommanderAimComponent>(id);
      aim != nullptr && aim->stance_resolved) {
    view["bow"] = aim->stance == Engine::Core::FpvWeaponStance::Bow;
  }
  return view;
}

void CommanderViewModel::restore_view_state(const QJsonObject& state) {
  const auto frame_lock = m_host.lock_frame();
  const auto* commander = find_local_commander();
  if (commander == nullptr) {
    return;
  }
  // The saved body can still be holding a ledge when the view returns.
  bool const resume = state.value("active").toBool();
  if (resume) {
    enter_mission_view(state);
  }
  if (!resume || !active()) {
    Game::Commander::end_control(m_context.world, commander->get_id());
  }
}

void CommanderViewModel::enter_mode() {
  enter_view({}, true);
}

void CommanderViewModel::enter_view(const QJsonObject& saved, bool animate_entry) {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (ignores_player_input() || m_context.networked ||
      queue_action(Game::Command::CommanderAction::EnterControl)) {
    return;
  }
  auto* commander = find_local_commander();
  auto* commander_camera = m_context.commander_camera;
  const bool spectator = m_context.level && m_context.level->is_spectator_mode;
  if (spectator || commander == nullptr || commander_camera == nullptr) {
    return;
  }
  if (!m_mode.begin_enter()) {
    return;
  }
  m_control.set_feedback_bus(m_context.feedback);

  const auto signals_before = m_mode.state();
  const auto emit_once = qScopeGuard(
      [this, signals_before]() { emit_mode_signal_changes(signals_before); });

  cancel_active_placement();
  m_host.set_cursor_mode(CursorMode::Normal);

  bookmark_rts_camera();
  store_rts_selection();
  const auto effects =
      m_mode.enter_commander_control_mode({.world = m_context.world,
                                           .commander = commander,
                                           .commander_camera = commander_camera,
                                           .commander_control = &m_control,
                                           .local_owner_id = m_context.local_owner_id,
                                           .is_spectator_mode = spectator});
  if (!effects.entered) {
    m_mode.abort_transition();
    return;
  }

  m_rts_follow_selection_snapshot = m_camera.following_selection();
  m_camera.set_following_selection(false);

  m_controlled_commander_id = effects.controlled_commander_id;
  if (auto* system = m_context.world->get_system<Game::Command::CommandSystem>()) {
    m_control.bind_runtime(system->commander_runtime(m_context.local_owner_id));
  }
  restore_preferences(saved, effects.commander_view_yaw.value_or(m_control.view_yaw()));
  m_control.reset();
  emit active_camera_requested(commander_camera);

  if (auto* world = m_context.world) {
    m_control.update_camera_presentation(
        *world, m_controlled_commander_id, *commander_camera, 0.0F);
  }
  if (animate_entry && m_context.rts_camera != nullptr && m_rts_camera_bookmark.valid &&
      !Game::Accessibility::MotionSettings::reduced_motion()) {
    m_entry_dive.begin({.eye = m_context.rts_camera->get_position(),
                        .target = m_context.rts_camera->get_target(),
                        .fov = m_context.rts_camera->get_fov()});
    show_entry_dive();
  } else {
    m_entry_dive.end();
  }
  select_controlled_commander();
  m_mode.complete_transition();
  if (m_context.feedback != nullptr) {
    App::Core::PlayerFeedbackEvent event;
    event.type = App::Core::PlayerFeedbackType::CommanderModeEntered;
    event.entity = m_controlled_commander_id;
    m_context.feedback->publish(std::move(event));
  }
  Game::Audio::play_cue(Game::Audio::Cue::k_state_commander_enter);
}

void CommanderViewModel::exit_mode() {
  const auto frame_lock = m_host.lock_frame();
  if (!m_applying_logged_action && follows_replay()) {
    return;
  }
  if (!finale_active() && queue_action(Game::Command::CommanderAction::ExitControl)) {
    return;
  }
  leave_commander_mode();
}

void CommanderViewModel::leave_commander_mode() {
  const auto frame_lock = m_host.lock_frame();
  const bool was_active = active();
  const bool arena_finale = finale_active() && m_context.session != nullptr &&
                            m_context.session->terrain().arena_games();
  if (was_active && !follows_replay()) {
    center_army_camera_on_commander();
  }
  clear_finale();
  m_entry_dive.end();
  m_finishing_blow.reset();
  const auto signals_before = m_mode.state();
  const auto emit_once = qScopeGuard(
      [this, signals_before]() { emit_mode_signal_changes(signals_before); });
  static_cast<void>(m_mode.begin_exit());
  m_control.reset();
  m_pointer_center.reset();
  m_control.release_pointer();
  static_cast<void>(m_mode.exit_commander_control_mode(
      {.world = m_context.world,
       .controlled_commander_id = m_controlled_commander_id}));
  enter_rts_runtime_mode();

  restore_rts_camera();
  emit active_camera_requested(m_context.rts_camera);
  if (const auto follow =
          std::exchange(m_rts_follow_selection_snapshot, std::nullopt)) {
    m_camera.set_following_selection(*follow);
  }
  restore_rts_selection();

  m_mode.force_inactive();

  if (was_active) {
    (void)queue_action(Game::Command::CommanderAction::ExitControl);
    if (m_context.feedback != nullptr) {
      App::Core::PlayerFeedbackEvent event;
      event.type = App::Core::PlayerFeedbackType::CommanderModeExited;
      m_context.feedback->publish(std::move(event));
    }
    if (!arena_finale) {
      Game::Audio::play_cue(Game::Audio::Cue::k_state_commander_exit);
    }
  }
}

void CommanderViewModel::enter_rts_runtime_mode() {
  m_controlled_commander_id = 0;
  m_control.bind_runtime(nullptr);
}

void CommanderViewModel::restore_preferences(const QJsonObject& saved,
                                             float initial_yaw) {
  m_control.set_view_yaw(static_cast<float>(saved.value("yaw").toDouble(initial_yaw)));
  m_control.set_view_pitch(static_cast<float>(
      saved.value("pitch").toDouble(k_commander_rest_view_pitch_degrees)));
  const auto flag = [&saved](const char* key) -> std::optional<bool> {
    const auto value = saved.value(QLatin1String(key));
    return value.isBool() ? std::optional<bool>(value.toBool()) : std::nullopt;
  };
  Game::Commander::restore_view_preferences(
      *m_context.world, m_controlled_commander_id, flag("close_camera"), flag("bow"));
}

void CommanderViewModel::center_army_camera_on_commander() {
  const auto* commander = controlled_commander_entity();
  if (commander == nullptr || !m_rts_camera_bookmark.valid) {
    return;
  }
  const auto* unit = commander->get_component<Engine::Core::UnitComponent>();
  const auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  if (unit == nullptr || unit->health <= 0 || transform == nullptr) {
    return;
  }
  const auto& position = transform->position;
  const QVector3D target(position.x, position.y, position.z);
  m_rts_camera_bookmark.position += target - m_rts_camera_bookmark.target;
  m_rts_camera_bookmark.target = target;

  // Following the old selection would pull the camera away on the next frame.
  if (m_saved_rts_selection_ids.size() != 1 ||
      m_saved_rts_selection_ids.front() != m_controlled_commander_id) {
    m_rts_follow_selection_snapshot.reset();
  }
}

void CommanderViewModel::cancel_active_placement() {
  if (m_placement.is_placing_formation()) {
    m_placement.on_formation_cancel();
  }
  if (m_placement.is_placing_construction()) {
    m_placement.on_construction_cancel();
  }
}

void CommanderViewModel::store_rts_selection() {
  m_saved_rts_selection_ids =
      m_mode.store_rts_selection({.selection_controller = m_context.selection});
}

void CommanderViewModel::select_controlled_commander() {
  m_mode.select_controlled_commander(
      {.selection_controller = m_context.selection,
       .controlled_commander_id = m_controlled_commander_id,
       .local_owner_id = m_context.local_owner_id});
}

void CommanderViewModel::restore_rts_selection() {
  const bool restored = m_mode.restore_rts_selection(
      {.world = m_context.world,
       .local_owner_id = m_context.local_owner_id,
       .saved_rts_selection_ids = &m_saved_rts_selection_ids});
  if (restored) {
    emit rts_selection_restored();
  }
  m_saved_rts_selection_ids.clear();
}

void CommanderViewModel::update_control_mode(float dt) {
  if (m_finale.active() && !m_finale_body_live) {
    return;
  }
  const auto effects = m_mode.update_commander_control_mode(
      {.world = m_context.world,
       .commander_camera = m_context.commander_camera,
       .commander_control = &m_control,
       .controlled_commander_id = m_controlled_commander_id,
       .local_owner_id = m_context.local_owner_id,
       .dt = dt});
  if (!effects.should_exit_commander_mode) {
    return;
  }
  if (m_finale.active()) {
    m_finale_body_live = false;
    return;
  }
  leave_commander_mode();
}

void CommanderViewModel::sample_frame_intent() {
  if (!active()) {
    return;
  }
  reconcile_pointer();
  if (equipment_bag_open()) {
    // No mouse look while the equipment panel has the cursor.
    m_control.sample_frame_intent(nullptr);
    return;
  }
  m_control.sample_frame_intent(m_context.window);
}

void CommanderViewModel::publish_commander_tick(float dt) {
  if (active() && m_context.world != nullptr) {
    m_control.publish_runtime_tick(*m_context.world, m_controlled_commander_id, dt);
  }
}

void CommanderViewModel::restore_direct_control_if_ready() {
  const auto effects = m_mode.restore_controlled_commander_direct_control_if_ready(
      {.world = m_context.world,
       .controlled_commander_id = m_controlled_commander_id,
       .commander_mode_active = active(),
       .placing_commander_rally = is_placing_rally()});
  if (effects.reset_commander_input) {
    m_control.release_for_rally();
  }
}

auto CommanderViewModel::follows_replay() const -> bool {
  auto* world = m_context.world;
  if (world == nullptr) {
    return false;
  }
  auto* session = Game::Session::SessionContext::for_world(*world);
  return session != nullptr && session->log_follower();
}

auto CommanderViewModel::ignores_player_input() const -> bool {
  return !m_applying_logged_action && (finale_active() || follows_replay());
}

auto CommanderViewModel::queue_action(Game::Command::CommanderAction action,
                                      const QString& item_key) -> bool {
  auto* world = m_context.world;
  if (m_applying_logged_action || world == nullptr ||
      world->get_system<Game::Command::CommandSystem>() == nullptr) {
    return false;
  }
  auto* session = Game::Session::SessionContext::for_world(*world);
  return session != nullptr &&
         session->commands().log().submit(
             Game::Command::Source::LocalPlayer,
             m_context.local_owner_id,
             Game::Command::CommanderActionRecord{.action = action,
                                                  .view_yaw = m_control.view_yaw(),
                                                  .view_pitch = m_control.view_pitch(),
                                                  .item_key = item_key.toStdString()});
}

void CommanderViewModel::apply_logged_actions() {
  auto* world = m_context.world;
  if (world == nullptr) {
    return;
  }
  auto* session = Game::Session::SessionContext::for_world(*world);
  if (session == nullptr) {
    return;
  }
  const auto due = session->commands().log().entries_at(session->clock().tick());
  const bool previous = std::exchange(m_applying_logged_action, true);
  const auto restore = qScopeGuard([&] { m_applying_logged_action = previous; });
  for (const auto& entry : due) {
    if (entry->owner != m_context.local_owner_id) {
      continue;
    }
    if (const auto* record =
            std::get_if<Game::Command::CommanderActionRecord>(&entry->payload)) {
      apply_logged_action(*record);
    }
  }
}

void CommanderViewModel::apply_logged_action(
    const Game::Command::CommanderActionRecord& record) {
  using Game::Command::CommanderAction;
  switch (record.action) {
  case CommanderAction::EnterControl:
    if (!active()) {
      enter_mode();
    }
    break;
  case CommanderAction::ExitControl:
    if (active()) {
      exit_mode();
    }
    break;
  case CommanderAction::ToggleControl:
    toggle_mode();
    break;
  case CommanderAction::ReleaseForRally:
    release_for_rally();
    break;
  default:
    break;
  }
}

void CommanderViewModel::release_for_rally() {
  const auto frame_lock = m_host.lock_frame();
  if (!active()) {
    return;
  }
  m_control.release_for_rally();
  m_rally.clear();
}

void CommanderViewModel::reset_for_new_match() {
  m_finishing_blow.reset();
  const auto signals_before = m_mode.state();
  const auto emit_once = qScopeGuard(
      [this, signals_before]() { emit_mode_signal_changes(signals_before); });
  clear_finale();
  m_mode.force_inactive();
  enter_rts_runtime_mode();
  m_saved_rts_selection_ids.clear();
  m_rts_follow_selection_snapshot.reset();
  m_rally.clear();
  m_hud.reset();
}

} // namespace App::ViewModels
