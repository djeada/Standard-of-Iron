#include "app/viewmodels/camera_view_model.h"

#include <QVector3D>

#include <chrono>
#include <cmath>
#include <mutex>
#include <utility>

#include "app/core/client_context.h"
#include "app/input/input_command_handler.h"
#include "app/input/rts_camera_controller.h"
#include "app/utils/engine_view_helpers.h"
#include "game/core/component_core.h"
#include "game/core/world.h"
#include "game/render_bridge/camera_follow_system.h"
#include "game/render_bridge/picking_service.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"
#include "scene/camera.h"

namespace App::ViewModels {

CameraViewModel::CameraViewModel(const App::Core::ClientContext& context,
                                 App::Core::ClientHost& host,
                                 QObject* parent)
    : QObject(parent)
    , m_context(context)
    , m_host(host) {
}

void CameraViewModel::move(float dx, float dz) {
  m_host.ensure_initialized();
  {
    const std::lock_guard<std::mutex> pending_lock(m_pending_move_mutex);
    m_pending_move_x += dx;
    m_pending_move_z += dz;
  }
  emit moved();
  const auto frame_lock = m_host.try_lock_frame();
  if (frame_lock.owns_lock()) {
    apply_pending_move();
  }
}

void CameraViewModel::hold(HeldPan& pan, float dx, float dz) {
  const bool moving = dx != 0.0F || dz != 0.0F;
  {
    const std::lock_guard<std::mutex> pending_lock(m_pending_move_mutex);
    pan = {.dx = dx, .dz = dz, .renewed = Clock::now()};
  }
  if (moving) {
    emit moved();
  }
}

void CameraViewModel::hold_key_pan(float dx, float dz) {
  hold(m_key_pan, dx, dz);
}

void CameraViewModel::hold_edge_pan(float dx, float dz) {
  hold(m_edge_pan, dx, dz);
}

void CameraViewModel::steer() {
  // The interface renews what is held many times a second. If it has gone quiet this
  // long it has stalled, and the view must not drift off while nobody can stop it.
  constexpr std::chrono::milliseconds k_hold_expires{400};
  float dx = 0.0F;
  float dz = 0.0F;
  {
    const std::lock_guard<std::mutex> pending_lock(m_pending_move_mutex);
    const auto now = Clock::now();
    const auto stronger = [](float a, float b) {
      return std::abs(a) >= std::abs(b) ? a : b;
    };
    for (const HeldPan* pan : {&m_key_pan, &m_edge_pan}) {
      if (now - pan->renewed < k_hold_expires) {
        dx = stronger(dx, pan->dx);
        dz = stronger(dz, pan->dz);
      }
    }
  }
  apply_pending_move();
  if (dx == 0.0F && dz == 0.0F) {
    return;
  }
  if (auto* camera = m_context.camera_controller) {
    camera->move(dx, dz);
  }
}

void CameraViewModel::apply_pending_move() {
  float dx = 0.0F;
  float dz = 0.0F;
  {
    const std::lock_guard<std::mutex> pending_lock(m_pending_move_mutex);
    dx = std::exchange(m_pending_move_x, 0.0F);
    dz = std::exchange(m_pending_move_z, 0.0F);
  }
  if (dx == 0.0F && dz == 0.0F) {
    return;
  }
  if (auto* camera = m_context.camera_controller) {
    camera->move(dx, dz);
  }
}

void CameraViewModel::elevate(float dy) {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  emit moved();
  if (auto* camera = m_context.camera_controller) {
    camera->elevate(dy);
  }
}

void CameraViewModel::zoom(float delta) {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  emit moved();
  if (auto* camera = m_context.camera_controller) {
    camera->zoom(delta);
    emit distance_changed();
  }
}

namespace {
constexpr float k_orbit_drag_yaw_degrees_per_pixel = 0.35F;
constexpr float k_orbit_drag_pitch_degrees_per_pixel = 0.2F;
} // namespace

auto CameraViewModel::ground_under_screen(float sx,
                                          float sy,
                                          QVector3D& out) const -> bool {
  const auto* camera = m_context.active_camera;
  if (camera == nullptr || m_context.viewport == nullptr ||
      !m_context.viewport->known()) {
    return false;
  }
  return camera->screen_to_ground(
      sx, sy, m_context.viewport->width, m_context.viewport->height, out);
}

void CameraViewModel::zoom_at_screen(float delta, float sx, float sy) {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  emit moved();
  auto* controller = m_context.camera_controller;
  auto* camera = m_context.active_camera;
  if (controller == nullptr) {
    return;
  }
  controller->zoom(delta);
  if (camera != nullptr && m_context.viewport != nullptr &&
      m_context.viewport->known()) {
    camera->set_zoom_anchor(sx / static_cast<float>(m_context.viewport->width),
                            sy / static_cast<float>(m_context.viewport->height));
  }
  emit distance_changed();
}

void CameraViewModel::drag_pan_begin(float sx, float sy) {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  m_drag_pan_last_x = sx;
  m_drag_pan_last_y = sy;
  m_drag_pan_ground_valid = ground_under_screen(sx, sy, m_drag_pan_anchor);
  m_drag_pan_active = true;
  set_following_selection(false);
}

void CameraViewModel::drag_pan_update(float sx, float sy) {
  if (!m_drag_pan_active) {
    return;
  }
  const float dx = sx - m_drag_pan_last_x;
  const float dy = sy - m_drag_pan_last_y;
  m_drag_pan_last_x = sx;
  m_drag_pan_last_y = sy;
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  auto* camera = m_context.active_camera;
  QVector3D current;
  if (m_drag_pan_ground_valid && camera != nullptr &&
      ground_under_screen(sx, sy, current)) {
    camera->translate(m_drag_pan_anchor - current);
    emit moved();
    return;
  }
  if (auto* controller = m_context.camera_controller) {
    if (std::isfinite(dx) && std::isfinite(dy) &&
        (std::abs(dx) > 0.01F || std::abs(dy) > 0.01F)) {
      controller->move(-dx * 0.06F, dy * 0.06F);
      emit moved();
    }
  }
}

void CameraViewModel::drag_pan_end() {
  m_drag_pan_active = false;
  m_drag_pan_ground_valid = false;
}

void CameraViewModel::orbit_drag_begin(float sx, float sy) {
  m_host.ensure_initialized();
  m_orbit_drag_active = true;
  m_orbit_drag_last_x = sx;
  m_orbit_drag_last_y = sy;
}

void CameraViewModel::orbit_drag_update(float sx, float sy) {
  if (!m_orbit_drag_active) {
    return;
  }
  float const dx = sx - m_orbit_drag_last_x;
  float const dy = sy - m_orbit_drag_last_y;
  m_orbit_drag_last_x = sx;
  m_orbit_drag_last_y = sy;
  if (!std::isfinite(dx) || !std::isfinite(dy)) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (auto* camera = m_context.active_camera) {
    camera->rotate_immediate(dx * k_orbit_drag_yaw_degrees_per_pixel,
                             dy * k_orbit_drag_pitch_degrees_per_pixel);
    emit moved();
  }
}

void CameraViewModel::orbit_drag_end() {
  m_orbit_drag_active = false;
}

void CameraViewModel::yaw(float degrees) {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  emit moved();
  if (auto* camera = m_context.camera_controller) {
    camera->yaw(degrees);
  }
}

void CameraViewModel::orbit(float yaw_deg, float pitch_deg) {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  emit moved();
  if (auto* camera = m_context.camera_controller) {
    camera->orbit(yaw_deg, pitch_deg);
  }
}

void CameraViewModel::tilt(int direction, bool shift) {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  emit moved();
  if (auto* camera = m_context.camera_controller) {
    camera->tilt(direction, shift);
  }
}

void CameraViewModel::reset() {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  set_following_selection(false);
  emit moved();
  auto* camera = m_context.camera_controller;
  if (camera == nullptr || m_context.level == nullptr) {
    return;
  }
  camera->reset(m_context.local_owner_id, *m_context.level);
  emit distance_changed();
}

auto CameraViewModel::world_target() const -> QVector3D {
  const auto frame_lock = m_host.lock_frame();
  return m_context.active_camera != nullptr ? m_context.active_camera->get_target()
                                            : QVector3D{};
}

void CameraViewModel::look_at_world(float x, float z) {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  auto* camera = m_context.active_camera;
  if (camera == nullptr) {
    return;
  }

  const QVector3D target(x, Game::Systems::PickingService::surface_height_at(x, z), z);
  const QVector3D offset = camera->get_position() - camera->get_target();
  camera->look_at(target + offset, target, camera->get_up_vector());
  set_following_selection(false);
  emit moved();
}

void CameraViewModel::hold_film_pose(const QVector3D& eye,
                                     const QVector3D& look,
                                     float fov_degrees) {
  const auto frame_lock = m_host.lock_frame();
  auto* camera = m_context.active_camera;
  if (camera == nullptr) {
    return;
  }
  // Letting go of a followed troop restores the player's zoom limit, so it goes first.
  set_following_selection(false);
  camera->cancel_eased_motion();
  camera->set_rts_constraints(false);
  camera->clear_map_bounds();
  camera->set_perspective(
      fov_degrees, camera->get_aspect(), camera->get_near(), camera->get_far());
  camera->look_at(eye, look, QVector3D(0.0F, 1.0F, 0.0F));
}

auto CameraViewModel::center_on_selection() -> bool {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  auto* camera = m_context.active_camera;
  if (camera == nullptr || m_context.world == nullptr) {
    return false;
  }
  auto& selection = Game::Session::session_for(*m_context.world).selection();
  if (selection.get_selected_units().empty()) {
    return false;
  }
  Game::Systems::CameraFollowSystem::snap_to_selection(
      *m_context.world, selection, *camera);
  emit moved();
  return true;
}

auto CameraViewModel::center_on_unit(qulonglong unit_id) -> bool {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  auto* camera = m_context.active_camera;
  if (camera == nullptr || m_context.world == nullptr) {
    return false;
  }
  const auto* transform = m_context.world->try_get<Engine::Core::TransformComponent>(
      static_cast<Engine::Core::EntityID>(unit_id));
  if (transform == nullptr) {
    return false;
  }
  const QVector3D target(transform->position.x,
                         Game::Systems::PickingService::surface_height_at(
                             transform->position.x, transform->position.z),
                         transform->position.z);
  const QVector3D offset = camera->get_position() - camera->get_target();
  camera->look_at(target + offset, target, camera->get_up_vector());
  emit moved();
  return true;
}

void CameraViewModel::follow_selection(bool enable) {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  set_following_selection(enable);
}

void CameraViewModel::set_follow_lerp(float alpha) {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (auto* camera = m_context.camera_controller) {
    camera->set_follow_lerp(alpha);
  }
}

void CameraViewModel::publish_frame() {
  const auto* camera = m_context.active_camera;
  if (camera == nullptr || m_context.viewport == nullptr ||
      !m_context.viewport->known()) {
    return;
  }
  auto lens = *camera;
  lens.set_ground_height_sampler({});
  m_projection.publish({.camera = lens,
                        .motion = m_context.motion != nullptr
                                      ? *m_context.motion
                                      : App::Core::PacedMotion{},
                        .viewport_width = m_context.viewport->width,
                        .viewport_height = m_context.viewport->height,
                        .distance = m_context.camera_controller != nullptr
                                        ? m_context.camera_controller->distance()
                                        : camera->get_distance()});
  ++m_published;
}

auto CameraViewModel::shown_view_projection(
    const App::Core::Published<App::Core::CameraProjection>::Snapshot& projection) const
    -> const QMatrix4x4& {
  constexpr std::chrono::milliseconds k_same_picture{2};
  const auto now = Clock::now();
  if (projection != m_shown_projection || now - m_shown_at > k_same_picture) {
    const bool resized =
        !m_shown_projection ||
        m_shown_projection->viewport_width != projection->viewport_width ||
        m_shown_projection->viewport_height != projection->viewport_height;
    m_shown_projection = projection;
    m_shown_at = now;
    if (const auto shown = projection->view_projection_at(now);
        resized || !qFuzzyCompare(shown, m_shown_view_projection)) {
      m_shown_view_projection = shown;
      ++m_shown_view;
    }
  }
  return m_shown_view_projection;
}

auto CameraViewModel::shown_view() const -> int {
  if (const auto projection = m_projection.read()) {
    (void)shown_view_projection(projection);
  }
  return m_shown_view;
}

auto CameraViewModel::project_world(float x, float y, float z) const -> QVariantMap {

  QVariantMap result;
  result["valid"] = false;
  result["x"] = 0.0;
  result["y"] = 0.0;
  const auto projection = m_projection.read();
  QPointF screen;
  if (projection && projection->project(shown_view_projection(projection),
                                        QVector3D(x, y, z),
                                        screen)) {
    result["valid"] = true;
    result["x"] = screen.x();
    result["y"] = screen.y();
  }
  return result;
}

auto CameraViewModel::distance() const -> float {
  const auto projection = m_projection.read();
  return projection ? projection->distance : 0.0F;
}

void CameraViewModel::update_follow() {
  if (auto* camera = m_context.camera_controller) {
    camera->update_follow(m_following_selection);
  }
}

void CameraViewModel::set_following_selection(bool enable) {
  if (auto* camera = m_context.camera_controller) {
    camera->follow_selection(enable);
  }
  if (m_following_selection == enable) {
    return;
  }
  m_following_selection = enable;
  emit following_selection_changed();
}

} // namespace App::ViewModels
