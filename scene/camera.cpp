#include "camera.h"

#include <QtMath>
#include <qglobal.h>
#include <qmath.h>
#include <qmatrix4x4.h>
#include <qnumeric.h>
#include <qpoint.h>
#include <qvectornd.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <ranges>
#include <utility>

namespace Render::GL {

namespace FrustumPlane {

inline constexpr int matrix_size = 16;
inline constexpr int index_0 = 0;
inline constexpr int index_1 = 1;
inline constexpr int index_2 = 2;
inline constexpr int index_3 = 3;
inline constexpr int index_4 = 4;
inline constexpr int index_5 = 5;
inline constexpr int index_6 = 6;
inline constexpr int index_7 = 7;
inline constexpr int index_8 = 8;
inline constexpr int index_9 = 9;
inline constexpr int index_10 = 10;
inline constexpr int index_11 = 11;
} // namespace FrustumPlane

using namespace FrustumPlane;

namespace {
constexpr float k_eps = 1e-6F;
constexpr float k_tiny = 1e-4F;
constexpr float k_min_dist = CameraDefaults::k_min_rts_distance;
constexpr float k_max_dist = CameraDefaults::k_max_rts_distance;
constexpr float k_min_fov = 1.0F;
constexpr float k_max_fov = 89.0F;

constexpr float k_min_margin_percent = 0.03F;
constexpr float k_max_margin_percent = 0.10F;
constexpr float k_boundary_smoothness = 0.3F;

constexpr float k_reference_height = 50.0F;
constexpr float k_height_factor_min = 0.5F;
constexpr float k_height_factor_max = 2.0F;

constexpr float k_max_pitch_angle = 90.0F;
constexpr float k_pitch_factor_min = 0.5F;
constexpr float k_pitch_factor_max = 1.5F;

constexpr float k_max_ortho_scale = 20.0F;
constexpr float k_min_ortho_scale = 0.05F;
constexpr float k_zoom_delta_multiplier = 0.1F;
constexpr float k_zoom_distance_delta = 0.15F;
constexpr float k_zoom_factor_min = 0.1F;
constexpr float k_zoom_factor_max = 10.0F;

constexpr double k_ndc_scale = 2.0;
constexpr double k_ndc_offset = 1.0;
constexpr double k_ndc_half = 0.5;

constexpr float k_boundary_panning_smoothness = 0.7F;

constexpr float k_pan_ease_tau = 0.09F;

constexpr float k_pan_input_ticks_per_second = 60.0F;
constexpr float k_zoom_ease_tau = 0.12F;
constexpr float k_motion_epsilon = 1e-3F;

inline auto ease_fraction(float dt, float tau) -> float {
  if (dt <= 0.0F) {
    return 0.0F;
  }
  return 1.0F - std::exp(-dt / tau);
}

inline auto finite(const QVector3D& v) -> bool {
  return qIsFinite(v.x()) && qIsFinite(v.y()) && qIsFinite(v.z());
}
inline auto finite(float v) -> bool {
  return qIsFinite(v);
}

inline auto safe_normalize(const QVector3D& v,
                           const QVector3D& fallback,
                           float eps = k_eps) -> QVector3D {
  if (!finite(v)) {
    return fallback;
  }
  float const len2 = v.lengthSquared();
  if (len2 < eps) {
    return fallback;
  }
  return v / std::sqrt(len2);
}

inline void orthonormalize(const QVector3D& front_in,
                           QVector3D& front_out,
                           QVector3D& right_out,
                           QVector3D& up_out) {
  QVector3D const world_up(0.F, 1.F, 0.F);
  QVector3D const f = safe_normalize(front_in, QVector3D(0, 0, -1));

  QVector3D u = (std::abs(QVector3D::dotProduct(f, world_up)) > 1.F - 1e-3F)
                    ? QVector3D(0, 0, 1)
                    : world_up;
  QVector3D r = QVector3D::crossProduct(f, u);
  if (r.lengthSquared() < k_eps) {
    r = QVector3D(1, 0, 0);
  }
  r = r.normalized();
  u = QVector3D::crossProduct(r, f).normalized();

  front_out = f;
  right_out = r;
  up_out = u;
}

inline void clamp_ortho_box(float& left, float& right, float& bottom, float& top) {
  if (left == right) {
    left -= 0.5F;
    right += 0.5F;
  } else if (left > right) {
    std::swap(left, right);
  }
  if (bottom == top) {
    bottom -= 0.5F;
    top += 0.5F;
  } else if (bottom > top) {
    std::swap(bottom, top);
  }
}

inline auto calculate_dynamic_margin(float base_margin,
                                     float camera_height,
                                     float pitch_deg) -> float {

  float const height_factor = std::clamp(
      camera_height / k_reference_height, k_height_factor_min, k_height_factor_max);

  float const pitch_factor = std::clamp(1.0F - std::abs(pitch_deg) / k_max_pitch_angle,
                                        k_pitch_factor_min,
                                        k_pitch_factor_max);

  return base_margin * height_factor * pitch_factor;
}

} // namespace

Camera::Camera() {
  update_vectors();
}

void Camera::set_position(const QVector3D& position) {
  if (!finite(position)) {
    return;
  }
  m_position = position;
  apply_soft_boundaries();

  QVector3D const new_front = (m_target - m_position);
  orthonormalize(new_front, m_front, m_right, m_up);
}

void Camera::set_target(const QVector3D& target) {
  if (!finite(target)) {
    return;
  }
  m_target = target;
  apply_soft_boundaries();

  QVector3D dir = (m_target - m_position);
  if (dir.lengthSquared() < k_eps) {
    m_target =
        m_position + (m_front.lengthSquared() < k_eps ? QVector3D(0, 0, -1) : m_front);
    dir = (m_target - m_position);
  }
  orthonormalize(dir, m_front, m_right, m_up);
}

void Camera::set_up(const QVector3D& up) {
  if (!finite(up)) {
    return;
  }
  QVector3D up_n = up;
  if (up_n.lengthSquared() < k_eps) {
    up_n = QVector3D(0, 1, 0);
  }

  orthonormalize(m_target - m_position, m_front, m_right, m_up);
  invalidate_cached_geometry();
}

void Camera::look_at(const QVector3D& position,
                     const QVector3D& target,
                     const QVector3D& up) {
  if (!finite(position) || !finite(target) || !finite(up)) {
    return;
  }
  m_position = position;
  m_target = (position == target) ? position + QVector3D(0, 0, -1) : target;

  apply_soft_boundaries();

  QVector3D const f = (m_target - m_position);
  m_up = up.lengthSquared() < k_eps ? QVector3D(0, 1, 0) : up.normalized();
  orthonormalize(f, m_front, m_right, m_up);
}

void Camera::place(const QVector3D& position, const QVector3D& target) {
  if (!finite(position) || !finite(target) || position == target) {
    return;
  }
  m_position = position;
  m_target = target;
  m_last_position = position;
  orthonormalize(m_target - m_position, m_front, m_right, m_up);
  invalidate_cached_geometry();
}

void Camera::set_aspect(float aspect) {
  if (!finite(aspect) || aspect <= 0.0F || aspect == m_aspect) {
    return;
  }
  m_aspect = aspect;
  invalidate_cached_geometry();
}

void Camera::set_perspective(float fov,
                             float aspect,
                             float near_plane,
                             float far_plane) {
  if (!finite(fov) || !finite(aspect) || !finite(near_plane) || !finite(far_plane)) {
    return;
  }

  m_is_perspective = true;

  m_fov = std::clamp(fov, k_min_fov, k_max_fov);
  m_aspect = std::max(aspect, 1e-6F);
  m_near_plane = std::max(near_plane, 1e-4F);
  m_far_plane = std::max(far_plane, m_near_plane + 1e-3F);
  invalidate_cached_geometry();
}

void Camera::set_orthographic(float left,
                              float right,
                              float bottom,
                              float top,
                              float near_plane,
                              float far_plane) {
  if (!finite(left) || !finite(right) || !finite(bottom) || !finite(top) ||
      !finite(near_plane) || !finite(far_plane)) {
    return;
  }

  m_is_perspective = false;
  clamp_ortho_box(left, right, bottom, top);
  m_ortho_left = left;
  m_ortho_right = right;
  m_ortho_bottom = bottom;
  m_ortho_top = top;
  m_near_plane = std::min(near_plane, far_plane - 1e-3F);
  m_far_plane = std::max(far_plane, m_near_plane + 1e-3F);
  invalidate_cached_geometry();
}

void Camera::move_forward(float distance) {
  if (!finite(distance)) {
    return;
  }
  m_position += m_front * distance;
  m_target = m_position + m_front;
  apply_soft_boundaries();
}

void Camera::move_right(float distance) {
  if (!finite(distance)) {
    return;
  }
  m_position += m_right * distance;
  m_target = m_position + m_front;
  apply_soft_boundaries();
}

void Camera::move_up(float distance) {
  if (!finite(distance)) {
    return;
  }
  m_position += QVector3D(0, 1, 0) * distance;
  m_target = m_position + m_front;
  apply_soft_boundaries();
}

void Camera::zoom(float delta) {
  if (!finite(delta)) {
    return;
  }
  if (m_is_perspective) {
    m_fov = qBound(k_min_fov, m_fov - delta, k_max_fov);
  } else {
    float scale = 1.0F + delta * k_zoom_delta_multiplier;
    if (!finite(scale) || scale <= k_min_ortho_scale) {
      scale = k_min_ortho_scale;
    }
    if (scale > k_max_ortho_scale) {
      scale = k_max_ortho_scale;
    }
    m_ortho_left *= scale;
    m_ortho_right *= scale;
    m_ortho_bottom *= scale;
    m_ortho_top *= scale;
    clamp_ortho_box(m_ortho_left, m_ortho_right, m_ortho_bottom, m_ortho_top);
  }
  invalidate_cached_geometry();
}

void Camera::zoom_distance(float delta) {
  zoom_distance(delta, k_min_dist, max_distance());
}

auto Camera::max_distance() const -> float {
  if (!m_rts_constraints || !m_map_bounds.valid()) {
    return k_max_dist;
  }
  float const width = static_cast<float>(m_map_bounds.width) * m_map_bounds.tile_size;
  float const depth = static_cast<float>(m_map_bounds.height) * m_map_bounds.tile_size;
  float const diagonal = std::sqrt(width * width + depth * depth);
  return std::clamp(diagonal * CameraDefaults::k_rts_max_distance_diagonal_ratio,
                    CameraDefaults::k_rts_min_max_distance,
                    k_max_dist);
}

auto Camera::pitch_max_for_distance(float distance) const -> float {
  if (!m_rts_constraints) {
    return m_pitch_max_deg;
  }
  float const span = std::max(max_distance() - k_min_dist, k_tiny);
  float const t = std::clamp((distance - k_min_dist) / span, 0.0F, 1.0F);
  float const coupled = std::lerp(
      CameraDefaults::k_rts_pitch_max_near, CameraDefaults::k_rts_pitch_max_far, t);
  return std::min(coupled, m_pitch_max_deg);
}

auto Camera::top_of_screen_ground_point(QVector3D& out_world) const -> bool {
  if (!m_is_perspective) {
    return false;
  }
  float const half_fov_rad = qDegreesToRadians(m_fov * 0.5F);
  QVector3D const top_dir =
      safe_normalize(m_front + m_up * std::tan(half_fov_rad), m_front);
  if (top_dir.y() >= -1e-4F) {
    return false;
  }
  float const t = (m_ground_y - m_position.y()) / top_dir.y();
  if (!qIsFinite(t) || t < 0.0F) {
    return false;
  }
  out_world = m_position + top_dir * t;
  return finite(out_world);
}

void Camera::clamp_target_to_map() {
  if (!m_map_bounds.valid()) {
    return;
  }
  const float half_x =
      (static_cast<float>(m_map_bounds.width) - 1.0F) * 0.5F * m_map_bounds.tile_size;
  const float half_z =
      (static_cast<float>(m_map_bounds.height) - 1.0F) * 0.5F * m_map_bounds.tile_size;

  const QVector3D shift(std::clamp(m_target.x(), -half_x, half_x) - m_target.x(),
                        0.0F,
                        std::clamp(m_target.z(), -half_z, half_z) - m_target.z());
  // Drop only momentum pushing into the limit. Tangential motion stays smooth,
  // and reversing input at a corner starts moving on the very next frame.
  if (shift.x() * m_pan_velocity.x() < 0.0F) {
    m_pan_velocity.setX(0.0F);
  }
  if (shift.z() * m_pan_velocity.z() < 0.0F) {
    m_pan_velocity.setZ(0.0F);
  }
  m_target += shift;
  m_position += shift;
  m_last_position = m_position;
  invalidate_cached_geometry();
}

void Camera::clamp_eye_above_terrain() {
  if (!m_rts_constraints || !m_ground_height_sampler) {
    return;
  }

  for (int pass = 0; pass < 3; ++pass) {
    float const terrain = m_ground_height_sampler(m_position.x(), m_position.z());
    if (!qIsFinite(terrain)) {
      return;
    }
    float const floor = terrain + CameraDefaults::k_rts_terrain_clearance;
    if (m_position.y() >= floor) {
      return;
    }
    QVector3D const offset = m_position - m_target;
    float const radius = offset.length();
    if (radius < k_tiny || offset.y() <= k_tiny) {
      m_position.setY(floor);
      break;
    }
    QVector3D const dir = offset / radius;
    float const needed = (floor - m_target.y()) / dir.y();
    m_position = m_target + dir * std::max(radius, needed);
  }
  m_last_position = m_position;
  invalidate_cached_geometry();
  orthonormalize((m_target - m_position), m_front, m_right, m_up);
}

void Camera::zoom_distance(float delta, float min_distance, float max_distance) {
  if (!finite(delta)) {
    return;
  }

  if (!finite(min_distance) || !finite(max_distance)) {
    return;
  }
  min_distance = std::max(min_distance, k_tiny);
  max_distance = std::max(max_distance, min_distance);

  QVector3D const offset = m_position - m_target;
  float r = offset.length();
  if (r < k_tiny) {
    r = k_tiny;
  }

  float factor = 1.0F - delta * k_zoom_distance_delta;
  if (!finite(factor)) {
    factor = 1.0F;
  }
  factor = std::clamp(factor, k_zoom_factor_min, k_zoom_factor_max);

  float const new_r = std::clamp(r * factor, min_distance, max_distance);
  QVector3D const dir = safe_normalize(offset, QVector3D(0, 0, 1));
  QVector3D const new_pos = m_target + dir * new_r;

  m_position = new_pos;

  apply_soft_boundaries();

  QVector3D const f = (m_target - m_position);
  orthonormalize(f, m_front, m_right, m_up);
}

void Camera::rotate(float yaw, float pitch) {
  orbit(yaw, pitch);
}

void Camera::pan(float right_dist, float forward_dist) {
  if (!finite(right_dist) || !finite(forward_dist)) {
    return;
  }

  QVector3D const right = m_right;
  QVector3D front = m_front;
  front.setY(0.0F);
  if (front.lengthSquared() > 0) {
    front.normalize();
  }

  QVector3D const delta = right * right_dist + front * forward_dist;
  if (!finite(delta)) {
    return;
  }

  m_position += delta;
  m_target += delta;

  apply_soft_boundaries(true);
}

void Camera::translate(const QVector3D& delta) {
  if (!finite(delta)) {
    return;
  }
  QVector3D const flat(delta.x(), 0.0F, delta.z());
  m_position += flat;
  m_target += flat;
  apply_soft_boundaries(true);
}

void Camera::rotate_immediate(float yaw_deg, float pitch_deg) {
  if (!finite(yaw_deg) || !finite(pitch_deg)) {
    return;
  }
  QVector3D const offset = m_position - m_target;
  float const radius = offset.length();
  if (radius < k_tiny) {
    return;
  }
  float cur_yaw = 0.0F;
  float cur_pitch = 0.0F;
  compute_yaw_pitch_from_offset(offset, cur_yaw, cur_pitch);
  float const new_yaw = cur_yaw + yaw_deg;
  float const new_pitch =
      qBound(m_pitch_min_deg, cur_pitch + pitch_deg, pitch_max_for_distance(radius));
  m_orbit_pending = false;

  float const yaw_rad = qDegreesToRadians(new_yaw);
  float const pitch_rad = qDegreesToRadians(new_pitch);
  QVector3D const dir(std::sin(yaw_rad) * std::cos(pitch_rad),
                      std::sin(pitch_rad),
                      std::cos(yaw_rad) * std::cos(pitch_rad));
  QVector3D const forward = safe_normalize(dir, m_front);
  m_position = m_target - forward * radius;
  apply_soft_boundaries();
  orthonormalize((m_target - m_position), m_front, m_right, m_up);
}

void Camera::elevate(float dy) {
  if (!finite(dy)) {
    return;
  }
  m_position.setY(m_position.y() + dy);
  apply_soft_boundaries();
}

void Camera::yaw(float degrees) {
  if (!finite(degrees)) {
    return;
  }

  orbit(degrees, 0.0F);
}

void Camera::orbit(float yaw_deg, float pitch_deg) {
  if (!finite(yaw_deg) || !finite(pitch_deg)) {
    return;
  }

  QVector3D const offset = m_position - m_target;
  float cur_yaw = 0.F;
  float cur_pitch = 0.F;
  compute_yaw_pitch_from_offset(offset, cur_yaw, cur_pitch);

  m_orbit_start_yaw = cur_yaw;
  m_orbit_start_pitch = cur_pitch;
  m_orbit_target_yaw = cur_yaw + yaw_deg;
  m_orbit_target_pitch = qBound(
      m_pitch_min_deg, cur_pitch + pitch_deg, pitch_max_for_distance(offset.length()));
  m_orbit_time = 0.0F;
  m_orbit_pending = true;
}

void Camera::pan_eased(float right_dist, float forward_dist) {
  if (!finite(right_dist) || !finite(forward_dist)) {
    return;
  }
  QVector3D front = m_front;
  front.setY(0.0F);
  if (front.lengthSquared() > 0) {
    front.normalize();
  }
  QVector3D const delta = m_right * right_dist + front * forward_dist;
  if (!finite(delta)) {
    return;
  }

  auto const larger = [](float a, float b) -> float {
    return std::abs(a) >= std::abs(b) ? a : b;
  };
  m_pan_request.setX(larger(m_pan_request.x(), delta.x()));
  m_pan_request.setZ(larger(m_pan_request.z(), delta.z()));
  m_pan_request_pending = true;
  m_zoom_anchor_valid = false;
}

void Camera::zoom_distance_eased(float delta) {
  if (!finite(delta)) {
    return;
  }
  m_zoom_limits_custom = false;
  float const current = m_zoom_goal_pending ? m_zoom_goal_distance : get_distance();
  float factor = 1.0F - delta * k_zoom_distance_delta;
  factor = std::clamp(factor, k_zoom_factor_min, k_zoom_factor_max);
  m_zoom_goal_distance = std::clamp(current * factor, k_min_dist, max_distance());
  m_zoom_goal_pending = true;
}

void Camera::zoom_distance_eased(float delta, float min_distance, float max_distance) {
  if (!finite(delta) || !finite(min_distance) || !finite(max_distance)) {
    return;
  }
  m_zoom_limit_min = std::max(min_distance, k_tiny);
  m_zoom_limit_max = std::max(max_distance, m_zoom_limit_min);
  m_zoom_limits_custom = true;
  float const current = m_zoom_goal_pending ? m_zoom_goal_distance : get_distance();
  float factor = 1.0F - delta * k_zoom_distance_delta;
  factor = std::clamp(factor, k_zoom_factor_min, k_zoom_factor_max);
  m_zoom_goal_distance =
      std::clamp(current * factor, m_zoom_limit_min, m_zoom_limit_max);
  m_zoom_goal_pending = true;
}

void Camera::cancel_eased_motion() {
  m_zoom_goal_pending = false;
  m_zoom_anchor_valid = false;
  m_pan_request = QVector3D(0, 0, 0);
  m_pan_request_pending = false;
  m_pan_velocity = QVector3D(0, 0, 0);
}

void Camera::set_zoom_anchor(float nx, float ny) {
  if (!qIsFinite(nx) || !qIsFinite(ny)) {
    m_zoom_anchor_valid = false;
    return;
  }
  m_zoom_anchor_nx = std::clamp(nx, 0.0F, 1.0F);
  m_zoom_anchor_ny = std::clamp(ny, 0.0F, 1.0F);
  m_zoom_anchor_valid = screen_to_ground(
      m_zoom_anchor_nx, m_zoom_anchor_ny, 1.0, 1.0, m_zoom_anchor_world);
}

void Camera::integrate_pan(float dt) {
  QVector3D const desired = m_pan_request_pending
                                ? m_pan_request * k_pan_input_ticks_per_second
                                : QVector3D(0, 0, 0);
  m_pan_request = QVector3D(0, 0, 0);
  m_pan_request_pending = false;
  if (desired.lengthSquared() <= 0.0F && m_pan_velocity.lengthSquared() <= 0.0F) {
    return;
  }
  float const fraction = ease_fraction(dt, k_pan_ease_tau);
  m_pan_velocity += (desired - m_pan_velocity) * fraction;
  if (desired.lengthSquared() <= 0.0F && m_pan_velocity.length() < k_motion_epsilon) {
    m_pan_velocity = QVector3D(0, 0, 0);
    return;
  }
  QVector3D const step = m_pan_velocity * std::max(dt, 0.0F);
  if (step.lengthSquared() <= 0.0F) {
    return;
  }
  m_position += step;
  m_target += step;
  apply_soft_boundaries(true);
}

void Camera::integrate_zoom(float dt) {
  if (!m_zoom_goal_pending) {
    return;
  }
  QVector3D const offset = m_position - m_target;
  float const r = std::max(offset.length(), k_tiny);
  float const goal =
      m_zoom_limits_custom
          ? std::clamp(m_zoom_goal_distance, m_zoom_limit_min, m_zoom_limit_max)
          : std::clamp(m_zoom_goal_distance, k_min_dist, max_distance());
  float new_r = r + (goal - r) * ease_fraction(dt, k_zoom_ease_tau);
  if (std::abs(goal - new_r) < k_motion_epsilon) {
    new_r = goal;
    m_zoom_goal_pending = false;
  }
  QVector3D const dir = safe_normalize(offset, QVector3D(0, 0, 1));
  m_position = m_target + dir * new_r;
  apply_soft_boundaries();

  if (m_zoom_anchor_valid) {
    QVector3D now;
    if (screen_to_ground(m_zoom_anchor_nx, m_zoom_anchor_ny, 1.0, 1.0, now)) {
      QVector3D const shift = m_zoom_anchor_world - now;
      m_position += QVector3D(shift.x(), 0.0F, shift.z());
      m_target += QVector3D(shift.x(), 0.0F, shift.z());
      apply_soft_boundaries(true);
    }
    if (!m_zoom_goal_pending) {
      m_zoom_anchor_valid = false;
    }
  }
  orthonormalize((m_target - m_position), m_front, m_right, m_up);
  if (m_follow_enabled) {
    capture_follow_offset();
  }
}

namespace {
auto camera_trace_enabled() -> bool {
  static const bool enabled = std::getenv("SOI_CAMERA_TRACE") != nullptr;
  return enabled;
}
} // namespace

void Camera::update(float dt) {
  if (!finite(dt)) {
    return;
  }
  if (camera_trace_enabled() && has_pending_motion()) {
    std::fprintf(stderr,
                 "[camera] dt=%.3f request=(%.2f,%.2f)%s velocity=(%.1f,%.1f) "
                 "zoom_goal=%s%.1f dist=%.1f target=(%.1f,%.1f) orbit=%d\n",
                 static_cast<double>(dt),
                 static_cast<double>(m_pan_request.x()),
                 static_cast<double>(m_pan_request.z()),
                 m_pan_request_pending ? "*" : "",
                 static_cast<double>(m_pan_velocity.x()),
                 static_cast<double>(m_pan_velocity.z()),
                 m_zoom_goal_pending ? "*" : "",
                 static_cast<double>(m_zoom_goal_distance),
                 static_cast<double>(get_distance()),
                 static_cast<double>(m_target.x()),
                 static_cast<double>(m_target.z()),
                 int(m_orbit_pending));
  }
  integrate_pan(dt);
  integrate_zoom(dt);
  integrate_orbit(dt);
  integrate_ground_follow(dt);
}

void Camera::settle_on_ground() {
  constexpr float k_long_enough_to_arrive = 60.0F;
  integrate_ground_follow(k_long_enough_to_arrive);
}

void Camera::integrate_ground_follow(float dt) {
  if (!m_rts_constraints || !m_ground_height_sampler || dt <= 0.0F) {
    return;
  }
  constexpr float k_sample_spacing = 3.0F;
  constexpr float k_follow_rate = 5.0F;
  float sum = 0.0F;
  int samples = 0;
  for (int dx = -1; dx <= 1; ++dx) {
    for (int dz = -1; dz <= 1; ++dz) {
      float const h = m_ground_height_sampler(
          m_target.x() + static_cast<float>(dx) * k_sample_spacing,
          m_target.z() + static_cast<float>(dz) * k_sample_spacing);
      if (qIsFinite(h)) {
        sum += h;
        ++samples;
      }
    }
  }
  if (samples == 0) {
    return;
  }
  float const goal = sum / static_cast<float>(samples);
  float const delta = goal - m_target.y();
  if (std::abs(delta) < 1.0e-3F) {
    return;
  }
  float const step = delta * (1.0F - std::exp(-k_follow_rate * dt));
  m_target.setY(m_target.y() + step);
  m_position.setY(m_position.y() + step);
  m_last_position = m_position;
  invalidate_cached_geometry();
  clamp_eye_above_terrain();
}

void Camera::integrate_orbit(float dt) {
  if (!m_orbit_pending) {
    return;
  }

  m_orbit_time += std::max(0.0F, dt);
  float const t = (m_orbit_duration <= 0.0F)
                      ? 1.0F
                      : std::clamp(m_orbit_time / m_orbit_duration, 0.0F, 1.0F);

  float const s = t * t * (3.0F - 2.0F * t);

  float const new_yaw =
      m_orbit_start_yaw + (m_orbit_target_yaw - m_orbit_start_yaw) * s;
  float const new_pitch =
      m_orbit_start_pitch + (m_orbit_target_pitch - m_orbit_start_pitch) * s;

  QVector3D const offset = m_position - m_target;
  float r = offset.length();
  if (r < k_tiny) {
    r = k_tiny;
  }

  float const yaw_rad = qDegreesToRadians(new_yaw);
  float const pitch_rad = qDegreesToRadians(new_pitch);
  QVector3D const new_dir(std::sin(yaw_rad) * std::cos(pitch_rad),
                          std::sin(pitch_rad),
                          std::cos(yaw_rad) * std::cos(pitch_rad));

  QVector3D const fwd = safe_normalize(new_dir, m_front);
  m_position = m_target - fwd * r;

  apply_soft_boundaries();

  orthonormalize((m_target - m_position), m_front, m_right, m_up);

  if (t >= 1.0F) {
    m_orbit_pending = false;
  }
}

auto Camera::screen_to_ground(qreal sx,
                              qreal sy,
                              qreal screen_w,
                              qreal screen_h,
                              QVector3D& out_world) const -> bool {
  QVector3D ray_origin;
  QVector3D ray_dir;
  if (!screen_to_world_ray(sx, sy, screen_w, screen_h, ray_origin, ray_dir)) {
    return false;
  }

  if (std::abs(ray_dir.y()) < k_eps) {
    return false;
  }

  float const t = (m_ground_y - ray_origin.y()) / ray_dir.y();
  if (!finite(t) || t < 0.0F) {
    return false;
  }

  out_world = ray_origin + ray_dir * t;
  return finite(out_world);
}

auto Camera::screen_to_world_ray(qreal sx,
                                 qreal sy,
                                 qreal screen_w,
                                 qreal screen_h,
                                 QVector3D& out_origin,
                                 QVector3D& out_direction) const -> bool {
  if (screen_w <= 0 || screen_h <= 0) {
    return false;
  }
  if (!qIsFinite(sx) || !qIsFinite(sy)) {
    return false;
  }

  double const x = (k_ndc_scale * sx / screen_w) - k_ndc_offset;
  double const y = k_ndc_offset - (k_ndc_scale * sy / screen_h);

  bool ok = false;
  QMatrix4x4 const inv_vp = get_view_projection_matrix().inverted(&ok);
  if (!ok) {
    return false;
  }

  QVector4D const near_clip(float(x), float(y), 0.0F, 1.0F);
  QVector4D const far_clip(float(x), float(y), 1.0F, 1.0F);
  QVector4D const near_world4 = inv_vp * near_clip;
  QVector4D const far_world4 = inv_vp * far_clip;

  if (std::abs(near_world4.w()) < k_eps || std::abs(far_world4.w()) < k_eps) {
    return false;
  }

  QVector3D const ray_origin = (near_world4 / near_world4.w()).toVector3D();
  QVector3D const ray_end = (far_world4 / far_world4.w()).toVector3D();
  if (!finite(ray_origin) || !finite(ray_end)) {
    return false;
  }

  QVector3D const ray_dir = safe_normalize(ray_end - ray_origin, QVector3D(0, -1, 0));
  if (!finite(ray_dir)) {
    return false;
  }

  out_origin = ray_origin;
  out_direction = ray_dir;
  return true;
}

auto ScreenProjector::project(const QVector3D& world,
                              QPointF& out_screen) const -> bool {
  if (m_screen_w <= 0 || m_screen_h <= 0) {
    return false;
  }
  if (!finite(world)) {
    return false;
  }

  QVector4D const clip = m_view_projection * QVector4D(world, 1.0F);
  if (std::abs(clip.w()) < k_eps) {
    return false;
  }

  QVector3D const ndc = (clip / clip.w()).toVector3D();
  if (!qIsFinite(ndc.x()) || !qIsFinite(ndc.y()) || !qIsFinite(ndc.z())) {
    return false;
  }
  if (ndc.z() < -1.0F || ndc.z() > 1.0F) {
    return false;
  }

  qreal const sx = (ndc.x() * k_ndc_half + k_ndc_half) * m_screen_w;
  qreal const sy = (k_ndc_offset - (ndc.y() * k_ndc_half + k_ndc_half)) * m_screen_h;
  out_screen = QPointF(sx, sy);
  return qIsFinite(sx) && qIsFinite(sy);
}

auto Camera::screen_projector(qreal screen_w, qreal screen_h) const -> ScreenProjector {
  return ScreenProjector(get_view_projection_matrix(), screen_w, screen_h);
}

auto Camera::world_to_screen(const QVector3D& world,
                             qreal screen_w,
                             qreal screen_h,
                             QPointF& out_screen) const -> bool {
  if (screen_w <= 0 || screen_h <= 0) {
    return false;
  }
  return screen_projector(screen_w, screen_h).project(world, out_screen);
}

void Camera::update_follow(const QVector3D& target_center) {
  if (!m_follow_enabled) {
    return;
  }
  if (!finite(target_center)) {
    return;
  }

  if (m_follow_offset.lengthSquared() < 1e-5F) {
    m_follow_offset = m_position - m_target;
  }

  QVector3D const new_target =
      (m_follow_lerp >= 0.999F)
          ? target_center
          : (m_target +
             (target_center - m_target) * std::clamp(m_follow_lerp, 0.0F, 1.0F));
  QVector3D const new_pos = new_target + m_follow_offset;

  if (!finite(new_pos) || !finite(new_target)) {
    return;
  }

  m_target = new_target;
  m_position = new_pos;

  apply_soft_boundaries();

  orthonormalize((m_target - m_position), m_front, m_right, m_up);
}

void Camera::set_rts_view(const QVector3D& center,
                          float distance,
                          float angle,
                          float yaw_deg) {
  if (!finite(center) || !finite(distance) || !finite(angle) || !finite(yaw_deg)) {
    return;
  }

  m_target = center;

  distance = std::max(distance, 0.01F);
  if (m_rts_constraints) {
    distance = std::clamp(distance, k_min_dist, max_distance());
  }
  float const pitch_rad = qDegreesToRadians(angle);
  float const yaw_rad = qDegreesToRadians(yaw_deg);

  float const y = distance * qSin(pitch_rad);
  float const horiz = distance * qCos(pitch_rad);

  float const x = std::sin(yaw_rad) * horiz;
  float const z = std::cos(yaw_rad) * horiz;

  m_position = center + QVector3D(x, y, z);

  QVector3D const f = (m_target - m_position);
  orthonormalize(f, m_front, m_right, m_up);

  apply_soft_boundaries();
}

void Camera::set_top_down_view(const QVector3D& center, float distance) {
  if (!finite(center) || !finite(distance)) {
    return;
  }

  m_target = center;
  m_position = center + QVector3D(0, std::max(distance, 0.01F), 0);
  m_up = QVector3D(0, 0, -1);
  m_front = safe_normalize((m_target - m_position), QVector3D(0, 0, 1));
  update_vectors();

  apply_soft_boundaries();
}

auto Camera::get_view_matrix() const -> QMatrix4x4 {
  const std::lock_guard<CacheLock> guard(m_cache_mutex);
  rebuild_cached_geometry();
  return m_cached_view;
}

auto Camera::get_projection_matrix() const -> QMatrix4x4 {
  const std::lock_guard<CacheLock> guard(m_cache_mutex);
  rebuild_cached_geometry();
  return m_cached_projection;
}

auto Camera::get_view_projection_matrix() const -> QMatrix4x4 {
  const std::lock_guard<CacheLock> guard(m_cache_mutex);
  rebuild_cached_geometry();
  return m_cached_view_projection;
}

void Camera::rebuild_cached_geometry() const {
  if (!m_cached_geometry_dirty) {
    return;
  }

  m_cached_view.setToIdentity();
  m_cached_view.lookAt(m_position, m_target, m_up);

  m_cached_projection.setToIdentity();
  if (m_is_perspective) {
    m_cached_projection.perspective(m_fov, m_aspect, m_near_plane, m_far_plane);
  } else {
    float left = m_ortho_left;
    float right = m_ortho_right;
    float bottom = m_ortho_bottom;
    float top = m_ortho_top;
    clamp_ortho_box(left, right, bottom, top);
    m_cached_projection.ortho(left, right, bottom, top, m_near_plane, m_far_plane);
  }
  m_cached_view_projection = m_cached_projection * m_cached_view;

  const float* matrix = m_cached_view_projection.constData();
  auto set_plane =
      [this](std::size_t index, float nx, float ny, float nz, float distance) {
        const float length = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (length < k_eps) {
          m_cached_frustum.planes[index] = {QVector3D(), 1.0F};
          return;
        }
        const float inverse_length = 1.0F / length;
        m_cached_frustum.planes[index] = {
            QVector3D(nx * inverse_length, ny * inverse_length, nz * inverse_length),
            distance * inverse_length};
      };

  set_plane(0,
            matrix[index_3] + matrix[index_0],
            matrix[index_7] + matrix[index_4],
            matrix[index_11] + matrix[index_8],
            matrix[15] + matrix[12]);
  set_plane(1,
            matrix[index_3] - matrix[index_0],
            matrix[index_7] - matrix[index_4],
            matrix[index_11] - matrix[index_8],
            matrix[15] - matrix[12]);
  set_plane(2,
            matrix[index_3] + matrix[index_1],
            matrix[index_7] + matrix[index_5],
            matrix[index_11] + matrix[index_9],
            matrix[15] + matrix[13]);
  set_plane(3,
            matrix[index_3] - matrix[index_1],
            matrix[index_7] - matrix[index_5],
            matrix[index_11] - matrix[index_9],
            matrix[15] - matrix[13]);
  set_plane(4,
            matrix[index_3] + matrix[index_2],
            matrix[index_7] + matrix[index_6],
            matrix[index_11] + matrix[index_10],
            matrix[15] + matrix[14]);
  set_plane(5,
            matrix[index_3] - matrix[index_2],
            matrix[index_7] - matrix[index_6],
            matrix[index_11] - matrix[index_10],
            matrix[15] - matrix[14]);
  m_cached_geometry_dirty = false;
}

auto Camera::get_distance() const -> float {
  return (m_position - m_target).length();
}

auto Camera::get_pitch_deg() const -> float {
  QVector3D const off = m_position - m_target;
  QVector3D const dir = -off;
  if (dir.lengthSquared() < 1e-6F) {
    return 0.0F;
  }
  float const len_xz = std::sqrt(dir.x() * dir.x() + dir.z() * dir.z());
  float const pitch_rad = std::atan2(dir.y(), len_xz);
  return qRadiansToDegrees(pitch_rad);
}

void Camera::update_vectors() {
  QVector3D const f = (m_target - m_position);
  orthonormalize(f, m_front, m_right, m_up);
  invalidate_cached_geometry();
}

void Camera::apply_soft_boundaries(bool is_panning) {
  invalidate_cached_geometry();
  if (!qIsFinite(m_position.y())) {
    return;
  }

  if (m_position.y() < m_ground_y + m_min_height) {
    m_position.setY(m_ground_y + m_min_height);
  }

  if (m_rts_constraints) {
    clamp_target_to_map();
    enforce_pitch_limits();
    clamp_eye_above_terrain();
    return;
  }

  if (!m_map_bounds.valid()) {
    return;
  }

  const float tile = m_map_bounds.tile_size;
  const float half_w = (static_cast<float>(m_map_bounds.width) * 0.5F) - 0.5F;
  const float half_h = (static_cast<float>(m_map_bounds.height) * 0.5F) - 0.5F;

  if (half_w < 0.0F || half_h < 0.0F) {
    return;
  }

  const float map_min_x = -half_w * tile;
  const float map_max_x = half_w * tile;
  const float map_min_z = -half_h * tile;
  const float map_max_z = half_h * tile;

  float const camera_height = m_position.y() - m_ground_y;
  float const pitch_deg = get_pitch_deg();

  float const map_width = map_max_x - map_min_x;
  float const map_depth = map_max_z - map_min_z;
  float const base_margin_x =
      map_width * std::lerp(k_min_margin_percent,
                            k_max_margin_percent,
                            std::min(camera_height / k_reference_height, 1.0F));
  float const base_margin_z =
      map_depth * std::lerp(k_min_margin_percent,
                            k_max_margin_percent,
                            std::min(camera_height / k_reference_height, 1.0F));

  float const margin_x =
      calculate_dynamic_margin(base_margin_x, camera_height, pitch_deg);
  float const margin_z =
      calculate_dynamic_margin(base_margin_z, camera_height, pitch_deg);

  float const ext_min_x = map_min_x - margin_x;
  float const ext_max_x = map_max_x + margin_x;
  float const ext_min_z = map_min_z - margin_z;
  float const ext_max_z = map_max_z + margin_z;

  QVector3D const target_to_pos = m_position - m_target;
  float const target_to_pos_dist = target_to_pos.length();

  QVector3D position_adjustment(0, 0, 0);
  QVector3D target_adjustment(0, 0, 0);

  if (m_position.x() < ext_min_x) {
    position_adjustment.setX(ext_min_x - m_position.x());
  } else if (m_position.x() > ext_max_x) {
    position_adjustment.setX(ext_max_x - m_position.x());
  }

  if (m_position.z() < ext_min_z) {
    position_adjustment.setZ(ext_min_z - m_position.z());
  } else if (m_position.z() > ext_max_z) {
    position_adjustment.setZ(ext_max_z - m_position.z());
  }

  if (m_target.x() < map_min_x) {
    target_adjustment.setX(map_min_x - m_target.x());
  } else if (m_target.x() > map_max_x) {
    target_adjustment.setX(map_max_x - m_target.x());
  }

  if (m_target.z() < map_min_z) {
    target_adjustment.setZ(map_min_z - m_target.z());
  } else if (m_target.z() > map_max_z) {
    target_adjustment.setZ(map_max_z - m_target.z());
  }

  if (is_panning) {

    if ((position_adjustment.x() > 0 && m_last_position.x() < m_position.x()) ||
        (position_adjustment.x() < 0 && m_last_position.x() > m_position.x())) {
      position_adjustment.setX(0);
    }

    if ((position_adjustment.z() > 0 && m_last_position.z() < m_position.z()) ||
        (position_adjustment.z() < 0 && m_last_position.z() > m_position.z())) {
      position_adjustment.setZ(0);
    }
  }

  if (!position_adjustment.isNull()) {

    QVector3D const shift =
        position_adjustment *
        (is_panning ? k_boundary_panning_smoothness : k_boundary_smoothness);
    m_position += shift;
    m_target += QVector3D(shift.x(), 0.0F, shift.z());
  }

  if (!target_adjustment.isNull()) {
    float const target_smoothness =
        is_panning ? k_boundary_panning_smoothness : k_boundary_smoothness;
    m_target += target_adjustment * target_smoothness;

    if (target_to_pos_dist > k_tiny) {
      QVector3D const dir = target_to_pos.normalized();
      m_position = m_target + dir * target_to_pos_dist;
    }
  }

  m_last_position = m_position;

  enforce_pitch_limits();
}

void Camera::enforce_pitch_limits() {
  QVector3D const offset = m_position - m_target;
  float const radius = offset.length();
  if (radius < k_tiny) {
    return;
  }

  float yaw_deg = 0.0F;
  float pitch_deg = 0.0F;
  compute_yaw_pitch_from_offset(offset, yaw_deg, pitch_deg);
  float const clamped =
      qBound(m_pitch_min_deg, pitch_deg, pitch_max_for_distance(radius));
  if (std::abs(clamped - pitch_deg) < 1e-4F) {
    return;
  }

  float const yaw_rad = qDegreesToRadians(yaw_deg);
  float const pitch_rad = qDegreesToRadians(clamped);
  QVector3D const dir(std::sin(yaw_rad) * std::cos(pitch_rad),
                      std::sin(pitch_rad),
                      std::cos(yaw_rad) * std::cos(pitch_rad));
  QVector3D const forward = safe_normalize(dir, m_front);
  m_position = m_target - forward * radius;
  m_last_position = m_position;
  invalidate_cached_geometry();
  orthonormalize((m_target - m_position), m_front, m_right, m_up);
}

void Camera::clamp_above_ground() {
  if (!qIsFinite(m_position.y())) {
    return;
  }

  if (m_position.y() < m_ground_y + m_min_height) {
    m_position.setY(m_ground_y + m_min_height);
    invalidate_cached_geometry();
  }
}

void Camera::compute_yaw_pitch_from_offset(const QVector3D& off,
                                           float& yaw_deg,
                                           float& pitch_deg) {
  QVector3D const dir = -off;
  if (dir.lengthSquared() < 1e-6F) {
    yaw_deg = 0.F;
    pitch_deg = 0.F;
    return;
  }
  float const yaw = qRadiansToDegrees(std::atan2(dir.x(), dir.z()));
  float const len_xz = std::sqrt(dir.x() * dir.x() + dir.z() * dir.z());
  float const pitch = qRadiansToDegrees(std::atan2(dir.y(), len_xz));
  yaw_deg = yaw;
  pitch_deg = pitch;
}

auto Frustum::shows(const QVector3D& center, float radius) const -> bool {
  const float safe_radius = std::max(radius, 0.0F);
  return std::ranges::all_of(planes, [&](const Plane& plane) {
    return QVector3D::dotProduct(center, plane.normal) + plane.distance >= -safe_radius;
  });
}

auto Camera::get_frustum() const -> Frustum {
  const std::lock_guard<CacheLock> guard(m_cache_mutex);
  rebuild_cached_geometry();
  return m_cached_frustum;
}

auto Camera::is_in_frustum(const QVector3D& center, float radius) const -> bool {
  return get_frustum().shows(center, radius);
}

} // namespace Render::GL
