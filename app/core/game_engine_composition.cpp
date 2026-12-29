#include <mutex>

#include "app/audio/audio_coordinator.h"
#include "app/core/audio_services.h"
#include "app/core/game_engine.h"
#include "app/core/mission_session.h"
#include "app/core/order_feedback_presenter.h"
#include "app/economy/economy_read_model.h"
#include "app/economy/production_manager.h"
#include "app/input/cursor_manager.h"
#include "app/input/hover_tracker.h"
#include "app/input/rts_camera_controller.h"
#include "app/models/selected_units_model.h"
#include "app/orders/command_controller.h"
#include "app/persistence/save_slot_controller.h"
#include "app/session/environment_runtime.h"
#include "app/session/loading_progress_tracker.h"
#include "app/session/renderer_bootstrap.h"
#include "app/session/replay_coordinator.h"
#include "app/session/replay_library.h"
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
#include "app/viewmodels/replay_view_model.h"
#include "app/viewmodels/save_slots_view_model.h"
#include "app/viewmodels/wave_view_model.h"
#include "app/world/ally_announcements.h"
#include "app/world/battle_stats.h"
#include "app/world/minimap_events.h"
#include "app/world/minimap_manager.h"
#include "app/world/visibility_coordinator.h"
#include "game/command/command_log.h"
#include "game/command/command_queue.h"
#include "game/core/world.h"
#include "game/mission/campaign_manager.h"
#include "game/render_bridge/camera_service.h"
#include "game/render_bridge/picking_service.h"
#include "game/render_bridge/selection_controller.h"
#include "game/session/session_context.h"
#include "game/session/session_snapshot.h"
#include "game/systems/default_content.h"
#include "game/systems/global_stats_registry.h"
#include "game/systems/owner_registry.h"
#include "game/systems/persistence/save_load_service.h"
#include "game/systems/victory_service.h"
#include "render/ground/ambient_fog_renderer.h"
#include "render/ground/fog_renderer.h"
#include "render/ground/map_boundary_fog_renderer.h"
#include "render/ground/rain_renderer.h"
#include "render/ground/terrain_feature_manager.h"
#include "render/ground/terrain_scatter_manager.h"
#include "render/ground/terrain_surface_manager.h"
#include "render/scene/scene_renderer.h"
#include "render/scene/terrain_scene_proxy.h"
#include "scene/camera.h"

GameEngine::GameEngine(QObject* parent)
    : QObject(parent)
    , m_save_load_service(Game::Systems::SaveLoadService::instance())
    , m_selected_units_model(new SelectedUnitsModel(m_client, this)) {
  build_client_and_view_models();
  build_services_and_controllers();
  connect(&m_loading_overlay,
          &App::Session::LoadingOverlay::first_frames_timed_out,
          this,
          &GameEngine::handle_first_frames_timeout);
}

GameEngine::~GameEngine() {
  Game::Session::SessionSnapshot::forget_contributor("victory");
  stop_simulation_thread();
  Game::Systems::PickingService::unbind_surface(m_world);

  if (m_orders_view_model) {
    m_orders_view_model->detach_from_events();
  }

  if (m_saves) {
    m_saves->shutdown();
  }
  if (m_audio) {
    m_audio->shutdown(m_level.map_path.toStdString());
  }
}

void GameEngine::build_client_and_view_models() {
  create_session();
  create_view_models();
  create_feature_runtimes();
  wire_view_models();

  Game::Systems::initialize_default_content(m_session->nations());
  m_session->stats().initialize();
}

void GameEngine::create_session() {
  m_session = std::make_unique<Game::Session::SessionContext>();
  m_session_scope = std::make_unique<Game::Session::ScopedSession>(*m_session);
  m_world = &m_session->world();
  m_world->request_render_snapshots(true);
  m_session->commands().set_rejection_observer(
      [this](const Game::Command::Command& command, Game::Command::Rejection reason) {
        report_late_command_rejection(command, reason);
      });

  publish_client_context();
}

void GameEngine::create_view_models() {
  App::Core::ClientHost& host = *this;
  m_camera_view_model =
      std::make_unique<App::ViewModels::CameraViewModel>(m_client, host, this);
  m_match_setup_view_model =
      std::make_unique<App::ViewModels::MatchSetupViewModel>(m_client, host, this);
  m_production_view_model =
      std::make_unique<App::ViewModels::ProductionViewModel>(m_client, host, this);
  m_minimap_view_model = std::make_unique<App::ViewModels::MinimapViewModel>(
      m_client, host, *m_camera_view_model, this);
  m_mission_view_model = std::make_unique<App::ViewModels::MissionViewModel>(
      m_client, host, *m_camera_view_model, this);
  m_placement_view_model =
      std::make_unique<App::ViewModels::PlacementViewModel>(m_client, host, this);
  m_activity_view_model =
      std::make_unique<App::ViewModels::ActivityViewModel>(m_client, host, this);
  m_commander_view_model = std::make_unique<App::ViewModels::CommanderViewModel>(
      m_client, host, *m_camera_view_model, *m_placement_view_model, this);
  m_orders_view_model = std::make_unique<App::ViewModels::OrdersViewModel>(
      m_client, host, *m_placement_view_model, *m_commander_view_model, this);
  m_save_slots_view_model =
      std::make_unique<App::ViewModels::SaveSlotsViewModel>(m_save_load_service, this);
  m_wave_view_model = std::make_unique<App::ViewModels::WaveViewModel>(this);
  m_commander_message_view_model =
      std::make_unique<App::ViewModels::CommanderMessageViewModel>(this);
  m_economy_view_model = std::make_unique<App::ViewModels::EconomyViewModel>(this);
  m_multiplayer_view_model =
      std::make_unique<App::ViewModels::MultiplayerViewModel>(m_client, host, this);
  m_match_setup_view_model->set_multiplayer(m_multiplayer_view_model.get());
}

void GameEngine::create_feature_runtimes() {
  m_economy = std::make_unique<App::Core::EconomyReadModel>(m_economy_view_model.get());
  m_mission = std::make_unique<App::Core::MissionSession>(
      [this]() {
        return App::Mission::MissionBinding{.world = m_world,
                                            .session = m_session.get(),
                                            .campaign = m_campaign_manager.get(),
                                            .level = &m_level,
                                            .victory_service = m_victory_service.get(),
                                            .minimap = m_minimap_manager.get(),
                                            .local_owner_id = m_client.local_owner_id};
      },
      [this](const QString& text, bool headline) {
        emit mission_announcement(text, headline);
      },
      m_mission_view_model.get(),
      m_wave_view_model.get(),
      m_commander_message_view_model.get(),
      this);
  connect(m_wave_view_model.get(),
          &App::ViewModels::WaveViewModel::assault_requested,
          this,
          [this](bool endless) {
            const std::lock_guard<std::recursive_mutex> frame_lock(
                m_lifecycle.frame_mutex());
            if (!replay_playing() && m_runtime.victory_state.isEmpty() &&
                m_mission->runtime.waves().director().start_bridge_assault(endless)) {
              m_session->submit_clock_change({.start_assault_endless = endless});
              m_mission->runtime.publish_wave_status(m_mission->binding());
            }
          });
  connect(m_wave_view_model.get(),
          &App::ViewModels::WaveViewModel::status_changed,
          this,
          [this]() {
            if (m_audio) {
              m_audio->coordinator().update_bridge_music(m_wave_view_model->bridge());
            }
          });
  m_mission->tutorial.director()->set_command_mutex(&m_lifecycle.frame_mutex());
  m_battle_stats = std::make_unique<App::World::BattleStats>();
  m_replay = std::make_unique<App::Session::ReplayCoordinator>();
  m_replay_library = std::make_unique<App::Session::ReplayLibrary>();
  App::ViewModels::ReplayPlayback& playback = *this;
  m_replay_view_model = std::make_unique<App::ViewModels::ReplayViewModel>(playback);
  m_match_setup_view_model->set_replay(m_replay_view_model.get());
  connect(this,
          &GameEngine::replay_changed,
          m_replay_view_model.get(),
          &App::ViewModels::ReplayViewModel::changed);
  m_environment = std::make_unique<App::Session::EnvironmentRuntime>();
  m_ally_announcements = std::make_unique<App::World::AllyAnnouncementPresenter>(
      App::World::AllyAnnouncementSink{
          .exchange = [this](const QString& text,
                             bool positive) { emit ally_exchange(text, positive); },
          .appeal_opened =
              [this](const QVariantMap& card) { emit ally_appeal_opened(card); },
          .appeal_closed =
              [this](quint32 appeal_id) { emit ally_appeal_closed(appeal_id); },
          .commander_fact =
              [this](const Game::Mission::CommanderMessageFact& fact) {
                m_mission->messages.director().notify_fact(fact);
              },
          .appeal_markers =
              [this](const QVariantList& markers) {
                m_minimap_view_model->set_ally_markers(markers);
              }});
}

void GameEngine::wire_view_models() {
  connect(m_production_view_model.get(),
          &App::ViewModels::ProductionViewModel::refused,
          this,
          [this](const QString& message) { set_error(message); });
  connect(m_production_view_model.get(),
          &App::ViewModels::ProductionViewModel::player_state_stale,
          this,
          [this] {
            clear_error();
            sync_selected_player_state();
          });
  connect(m_match_setup_view_model.get(),
          &App::ViewModels::MatchSetupViewModel::launch_requested,
          this,
          &GameEngine::launch_match);
  connect(m_match_setup_view_model.get(),
          &App::ViewModels::MatchSetupViewModel::abandon_requested,
          this,
          [this] {
            const WorldFreeze world_freeze(*this);
            if (!world_freeze.acquired()) {
              set_error(world_freeze_refused_message());
              return;
            }
            if (m_commander_view_model->active()) {
              m_commander_view_model->leave_commander_mode();
            }
            reset_preload_interaction_state();
            end_match_after_failed_load();
          });
  connect(m_multiplayer_view_model.get(),
          &App::ViewModels::MultiplayerViewModel::match_ready,
          this,
          &GameEngine::launch_multiplayer_match);
  connect(m_multiplayer_view_model.get(),
          &App::ViewModels::MultiplayerViewModel::match_dropped,
          this,
          &GameEngine::end_dropped_multiplayer_match);
  connect(m_match_setup_view_model.get(),
          &App::ViewModels::MatchSetupViewModel::failed,
          this,
          [this](const QString& message) { set_error(message); });
  connect(m_camera_view_model.get(),
          &App::ViewModels::CameraViewModel::moved,
          this,
          [this] { m_mission->tutorial.notes().camera_used = true; });
  connect(m_commander_view_model.get(),
          &App::ViewModels::CommanderViewModel::active_camera_requested,
          this,
          &GameEngine::set_active_camera);
  connect(m_commander_view_model.get(),
          &App::ViewModels::CommanderViewModel::rts_selection_restored,
          this,
          [this] {
            sync_selection_flags();
            emit selected_units_changed();
          });
  connect(m_activity_view_model.get(),
          &App::ViewModels::ActivityViewModel::inspect_target_cleared,
          this,
          [this] {
            emit selected_units_changed();
            m_presentation_frame.refresh_focus(*m_activity_view_model,
                                               m_commander_view_model->active());
          });
  connect(
      m_commander_message_view_model.get(),
      &App::ViewModels::CommanderMessageViewModel::dismiss_requested,
      this,
      [this]() { m_mission->messages.dismiss_active(m_mission->commander_binding()); });
  connect(m_mission->tutorial.director(),
          &Game::Mission::TutorialDirector::start_requested,
          m_match_setup_view_model.get(),
          &App::ViewModels::MatchSetupViewModel::start_tutorial);
}

void GameEngine::build_services_and_controllers() {
  create_render_services();
  wire_victory_service();
  wire_loading_and_saves();
  wire_world_services();
  wire_audio();
  wire_production_and_placement();
  wire_command_controller();
  wire_selection_and_cursor();
  wire_event_subscriptions();

  publish_client_context();
}

void GameEngine::create_render_services() {
  auto rendering = RendererBootstrap::initialize_rendering();
  m_renderer = std::move(rendering.renderer);
  m_rts_camera = std::move(rendering.camera);
  m_commander_camera = std::make_unique<Render::GL::Camera>(*m_rts_camera);
  m_commander_camera->set_rts_constraints(false);
  m_client.rts_camera = m_rts_camera.get();
  m_client.commander_camera = m_commander_camera.get();
  set_active_camera(m_rts_camera.get());
  m_terrain_scene = std::move(rendering.terrain_scene);
  m_surface = std::move(rendering.surface);
  m_features = std::move(rendering.features);
  m_scatter = std::move(rendering.scatter);
  m_fog = std::move(rendering.fog);
  m_boundary_fog = std::move(rendering.boundary_fog);
  m_ambient_fog = std::move(rendering.ambient_fog);
  m_rain = std::move(rendering.rain);
  m_presenter.bind(
      {.renderer = m_renderer.get(), .fog = m_fog.get(), .rain = m_rain.get()});

  RendererBootstrap::initialize_world_systems(*m_world);

  m_picking_service = std::make_unique<Game::Systems::PickingService>();
}

void GameEngine::publish_client_context() {
  m_client.session = m_session.get();
  m_client.world = m_world;
  m_client.level = &m_level;

  m_client.feedback = &m_player_feedback;

  m_client.picking = m_picking_service.get();
  m_client.selection = m_selection_controller.get();

  m_client.camera_controller = m_camera_controller.get();
  m_client.minimap = m_minimap_manager.get();
  m_client.visibility = m_visibility_coordinator.get();
  m_client.input = m_input_handler.get();
  m_client.commands = m_command_controller.get();
  m_client.production = m_production_manager.get();
  m_client.cursor = m_cursor_manager.get();

  m_client.campaign = m_campaign_manager.get();
  m_client.saves = m_save_load_service;

  m_client.viewport = &m_viewport;
  m_client.motion = &m_presentation_frame.motion();
}
