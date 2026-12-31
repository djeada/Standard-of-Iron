#include "app/core/presentation_publisher.h"

#include <atomic>
#include <utility>

#include "app/core/client_context.h"
#include "app/core/frame_ui_coordinator.h"
#include "app/core/order_feedback_presenter.h"
#include "app/core/presentation_frame.h"
#include "app/core/simulation_lifecycle.h"
#include "app/economy/production_manager.h"
#include "app/input/cursor_manager.h"
#include "app/input/hover_tracker.h"
#include "app/input/viewport_state.h"
#include "app/orders/command_controller.h"
#include "app/session/environment_runtime.h"
#include "app/utils/engine_view_helpers.h"
#include "app/viewmodels/commander_view_model.h"
#include "app/world/visibility_coordinator.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"
#include "game/systems/match_snapshot.h"

namespace App::Core {

PresentationPublisher::PresentationPublisher(const ClientContext& client)
    : m_client(client)
    , m_delay(SimulationLifecycle::k_tick_period) {
}

void PresentationPublisher::finish_tick() {
  if (m_tick_time) {
    m_delay.observe_tick_cost(MotionTrack::Clock::now() - *m_tick_time);
    m_tick_time.reset();
  }
}

void PresentationPublisher::record_motion(
    const ViewModels::CommanderViewModel& commander) {
  const auto* camera = m_client.active_camera;
  if (camera == nullptr) {
    return;
  }
  const bool cut = std::exchange(m_recorded_camera, camera) != camera;
  m_motion.track.record(m_tick_time.value_or(MotionTrack::Clock::now()),
                        {.eye = camera->get_position(),
                         .target = camera->get_target(),
                         .fov_degrees = camera->get_fov(),
                         .animation_time = m_look.animation_time,
                         .commander = commander.presented_pose()},
                        cut);
  m_motion.delay = m_tick_time ? std::optional{m_delay.value()} : std::nullopt;
}

auto PresentationPublisher::focus_inputs(ViewModels::ActivityViewModel& activity,
                                         Engine::Core::EntityID led_commander) const
    -> World::FocusInputs {
  return {.world = m_client.world,
          .session = m_client.session,
          .visibility = m_client.visibility,
          .activity = &activity,
          .local_owner_id = m_client.local_owner_id,
          .spectator_mode = m_client.level->is_spectator_mode,
          .led_commander = led_commander};
}

void PresentationPublisher::refresh_focus(ViewModels::ActivityViewModel& activity,
                                          Engine::Core::EntityID led_commander) {
  m_focus.sync_focus_targets(focus_inputs(activity, led_commander));
}

void PresentationPublisher::update_targets(
    float dt,
    ViewModels::ActivityViewModel& activity,
    Engine::Core::EntityID led_commander,
    const Session::EnvironmentRuntime& environment,
    const HoverTracker* hover) {
  const auto focus = focus_inputs(activity, led_commander);
  const World::TargetingInputs targeting{
      .attack = {.world = focus.world,
                 .hover = hover,
                 .cursor = m_client.cursor,
                 .camera = m_client.active_camera,
                 .local_owner_id = focus.local_owner_id,
                 .spectator_mode = focus.spectator_mode},
      .session = focus.session,
      .shown_world_props = environment.shown_world_props(),
      .production = m_client.production,
      .activity = focus.activity,
      .commander_active = focus.led_commander != Engine::Core::NULL_ENTITY,
      .cursor_screen = m_client.cursor->last_position(),
      .screen_to_ground = [this](const QPointF& screen, QVector3D& ground) {
        return Utils::screen_to_ground(m_client.picking,
                                       m_client.active_camera,
                                       m_client.window,
                                       m_client.viewport->width,
                                       m_client.viewport->height,
                                       screen,
                                       ground);
      }};
  m_targeting.sync_attack_targeting(targeting);
  m_targeting.sync_interaction_targeting(dt, targeting);
  m_targeting.sync_attack_range_rings(targeting);
  m_focus.sync_focus_targets(focus);
  m_focus.sync_target_focus_markers(focus);
  m_focus.sync_great_foe(focus, dt);
}

void PresentationPublisher::publish(const ViewModels::CommanderViewModel& commander,
                                    bool free_camera,
                                    const OrderFeedbackPresenter& orders,
                                    const HoverTracker* hover,
                                    const std::optional<QVector3D>& objective) {
  auto frame = std::make_shared<PresentationFrame>();
  frame->has_camera = m_client.active_camera != nullptr;
  if (frame->has_camera) {
    frame->camera = *m_client.active_camera;
    // The terrain under the camera belongs to the simulation.
    frame->camera.set_ground_height_sampler({});
  }
  frame->motion = m_motion;
  frame->look = m_look;
  frame->look.commander_view = commander.rpg_mode() && !free_camera;
  frame->look.followed_commander =
      frame->look.commander_view ? commander.controlled_commander_id() : 0;
  frame->look.fog_of_war = m_client.visibility->fog_of_war();
  if (m_client.production != nullptr) {
    frame->construction_previews = m_client.production->construction_preview_world();
  }
  const auto& selected = m_client.session->selection().get_selected_units();
  frame->selected_ids.reserve(selected.size());
  for (const auto id : selected) {
    if (commander.should_render_selected_entity(id)) {
      frame->selected_ids.push_back(id);
    }
  }
  frame->attack_targeting = m_targeting.attack_targeting();
  frame->interaction_targeting = m_targeting.interaction_targeting();
  frame->attack_range_rings = m_targeting.attack_range_rings();
  frame->order_markers = orders.markers();
  frame->target_focus = m_focus.markers();
  frame->objective_marker = objective;
  frame->commander_rally_preview_pos = commander.rally_preview_position();
  frame->formation_placement = FrameUiCoordinator::capture_formation_placement(
      m_client.commands, m_client.session, m_client.local_owner_id);
  if (m_client.commands != nullptr) {
    frame->patrol_preview_waypoint = m_client.commands->patrol_first_waypoint();
  }
  if (hover != nullptr) {
    frame->hovered_entity_id = hover->get_last_hovered_entity();
  }
  frame->local_owner_id = m_client.local_owner_id;
  frame->spectator_mode = m_client.level->is_spectator_mode;

  std::atomic_store_explicit(&m_latest,
                             std::shared_ptr<const PresentationFrame>(std::move(frame)),
                             std::memory_order_release);
}

auto PresentationPublisher::acquire() const
    -> std::shared_ptr<const PresentationFrame> {
  return std::atomic_load_explicit(&m_latest, std::memory_order_acquire);
}

void PresentationPublisher::clear() {
  m_focus.forget_great_foe();
  std::atomic_store_explicit(
      &m_latest, std::shared_ptr<const PresentationFrame>{}, std::memory_order_release);
  m_motion.track.clear();
  m_recorded_camera = nullptr;
  m_look = {.animation_time = m_look.animation_time, .cinematic = m_look.cinematic};
}

} // namespace App::Core
