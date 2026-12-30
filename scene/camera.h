#pragma once

#include <QMatrix4x4>
#include <QPointF>
#include <QVector3D>

#include <array>
#include <functional>
#include <mutex>
#include <utility>

namespace Render::GL {

namespace CameraDefaults {
inline constexpr float k_default_rts_distance = 10.0F;
inline constexpr float k_default_rts_angle = 45.0F;
inline constexpr float k_default_rts_yaw = 45.0F;
inline constexpr float k_default_fov = 45.0F;
inline constexpr float k_default_aspect_ratio = 16.0F / 9.0F;
inline constexpr float k_default_far_plane = 200.0F;
inline constexpr float k_default_ortho_size = 10.0F;
inline constexpr float k_default_pitch_min = -85.0F;
inline constexpr float k_default_pitch_max = -5.0F;
inline constexpr float k_min_rts_distance = 4.0F;
inline constexpr float k_max_rts_distance = 85.0F;

inline constexpr float k_rts_pitch_max_near = -32.0F;
inline constexpr float k_rts_pitch_max_far = -52.0F;

inline constexpr float k_rts_max_distance_diagonal_ratio = 0.55F;
inline constexpr float k_rts_min_max_distance = 30.0F;

inline constexpr float k_rts_terrain_clearance = 2.5F;
} // namespace CameraDefaults

class ScreenProjector {
public:
  ScreenProjector(const QMatrix4x4& view_projection, qreal screen_w, qreal screen_h)
      : m_view_projection(view_projection)
      , m_screen_w(screen_w)
      , m_screen_h(screen_h) {}

  auto project(const QVector3D& world, QPointF& out_screen) const -> bool;

private:
  QMatrix4x4 m_view_projection;
  qreal m_screen_w;
  qreal m_screen_h;
};

// The six edges of what a camera sees, facing inwards. A plain value, so whoever tests
// many things in one frame, on any thread, takes one copy and asks that.
struct Frustum {
  struct Plane {
    QVector3D normal;
    float distance{0.0F};
  };

  std::array<Plane, 6> planes{};

  [[nodiscard]] auto shows(const QVector3D& center, float radius) const -> bool;
};

class Camera {
  friend void solve_constraints(Render::GL::Camera* self, bool allow_target_shift);

public:
  Camera();

  struct MapBounds {
    float tile_size = 0.0F;
    int width = 0;
    int height = 0;

    [[nodiscard]] auto valid() const noexcept -> bool {
      return tile_size > 0.0F && width > 0 && height > 0;
    }
  };

  void set_map_bounds(const MapBounds& bounds) { m_map_bounds = bounds; }
  void clear_map_bounds() { m_map_bounds = {}; }

  void set_rts_constraints(bool enabled) { m_rts_constraints = enabled; }

  void set_pitch_band(float min_deg, float max_deg) {
    m_pitch_min_deg = min_deg;
    m_pitch_max_deg = max_deg;
  }
  [[nodiscard]] auto rts_constraints_enabled() const noexcept -> bool {
    return m_rts_constraints;
  }
  using GroundHeightSampler = std::function<float(float, float)>;

  void set_ground_height_sampler(GroundHeightSampler sampler) {
    m_ground_height_sampler = std::move(sampler);
  }
  [[nodiscard]] auto max_distance() const -> float;
  [[nodiscard]] auto pitch_max_for_distance(float distance) const -> float;

  [[nodiscard]] auto top_of_screen_ground_point(QVector3D& out_world) const -> bool;
  [[nodiscard]] auto map_bounds() const noexcept -> const MapBounds& {
    return m_map_bounds;
  }

  void set_position(const QVector3D& position);
  void set_target(const QVector3D& target);
  void set_up(const QVector3D& up);
  void look_at(const QVector3D& position, const QVector3D& target, const QVector3D& up);

  // Puts the camera where a pose that already obeyed the map's limits says it stands.
  // look_at() applies those limits again, which needs the terrain under the eye.
  void place(const QVector3D& position, const QVector3D& target);

  void set_perspective(float fov, float aspect, float near_plane, float far_plane);
  void set_aspect(float aspect);
  void set_orthographic(float left,
                        float right,
                        float bottom,
                        float top,
                        float near_plane,
                        float far_plane);

  void move_forward(float distance);
  void move_right(float distance);
  void move_up(float distance);
  void zoom(float delta);

  void zoom_distance(float delta);
  void zoom_distance(float delta, float min_distance, float max_distance);
  void rotate(float yaw, float pitch);

  void pan(float right_dist, float forward_dist);

  void pan_eased(float right_dist, float forward_dist);
  void zoom_distance_eased(float delta);

  void zoom_distance_eased(float delta, float min_distance, float max_distance);

  void set_zoom_anchor(float nx, float ny);

  void cancel_eased_motion();
  [[nodiscard]] auto has_pending_motion() const -> bool {
    return m_orbit_pending || m_pan_request_pending ||
           m_pan_velocity.lengthSquared() > 0.0F || m_zoom_goal_pending;
  }

  void translate(const QVector3D& delta);

  void rotate_immediate(float yaw_deg, float pitch_deg);

  void elevate(float dy);
  void yaw(float degrees);
  void orbit(float yaw_deg, float pitch_deg);

  void update(float dt);
  void settle_on_ground();
  auto screen_to_ground(qreal sx,
                        qreal sy,
                        qreal screen_w,
                        qreal screen_h,
                        QVector3D& out_world) const -> bool;
  auto screen_to_world_ray(qreal sx,
                           qreal sy,
                           qreal screen_w,
                           qreal screen_h,
                           QVector3D& out_origin,
                           QVector3D& out_direction) const -> bool;
  auto world_to_screen(const QVector3D& world,
                       qreal screen_w,
                       qreal screen_h,
                       QPointF& out_screen) const -> bool;
  [[nodiscard]] auto screen_projector(qreal screen_w,
                                      qreal screen_h) const -> ScreenProjector;

  void set_follow_enabled(bool enable) { m_follow_enabled = enable; }
  [[nodiscard]] auto is_follow_enabled() const -> bool { return m_follow_enabled; }
  void set_follow_lerp(float alpha) { m_follow_lerp = alpha; }
  void set_follow_offset(const QVector3D& off) { m_follow_offset = off; }
  void capture_follow_offset() { m_follow_offset = m_position - m_target; }
  void update_follow(const QVector3D& target_center);

  void set_rts_view(const QVector3D& center,
                    float distance = CameraDefaults::k_default_rts_distance,
                    float angle = CameraDefaults::k_default_rts_angle,
                    float yaw_deg = CameraDefaults::k_default_rts_yaw);
  void set_top_down_view(const QVector3D& center,
                         float distance = CameraDefaults::k_default_rts_distance);
  void apply_soft_boundaries(bool is_panning = false);

  void enforce_pitch_limits();

  [[nodiscard]] auto get_view_matrix() const -> QMatrix4x4;
  [[nodiscard]] auto get_projection_matrix() const -> QMatrix4x4;
  [[nodiscard]] auto get_view_projection_matrix() const -> QMatrix4x4;

  [[nodiscard]] auto get_target() const -> const QVector3D& { return m_target; }
  [[nodiscard]] auto get_up_vector() const -> const QVector3D& { return m_up; }
  [[nodiscard]] auto get_right_vector() const -> const QVector3D& { return m_right; }
  [[nodiscard]] auto get_forward_vector() const -> const QVector3D& { return m_front; }
  [[nodiscard]] auto get_position() const -> const QVector3D& { return m_position; }
  [[nodiscard]] auto get_distance() const -> float;
  [[nodiscard]] auto get_pitch_deg() const -> float;
  [[nodiscard]] auto get_pitch_min_deg() const -> float { return m_pitch_min_deg; }
  [[nodiscard]] auto get_pitch_max_deg() const -> float {
    return pitch_max_for_distance(get_distance());
  }
  [[nodiscard]] auto get_fov() const -> float { return m_fov; }
  [[nodiscard]] auto get_aspect() const -> float { return m_aspect; }
  [[nodiscard]] auto get_near() const -> float { return m_near_plane; }
  [[nodiscard]] auto get_far() const -> float { return m_far_plane; }

  [[nodiscard]] auto get_frustum() const -> Frustum;
  [[nodiscard]] auto is_in_frustum(const QVector3D& center, float radius) const -> bool;

private:
  class CacheLock {
  public:
    CacheLock() = default;
    CacheLock(const CacheLock&) noexcept {}
    CacheLock(CacheLock&&) noexcept {}
    auto operator=(const CacheLock&) noexcept -> CacheLock& { return *this; }
    auto operator=(CacheLock&&) noexcept -> CacheLock& { return *this; }
    void lock() { m_mutex.lock(); }
    void unlock() { m_mutex.unlock(); }
    auto try_lock() -> bool { return m_mutex.try_lock(); }

  private:
    std::mutex m_mutex;
  };

  QVector3D m_position{0.0F, 0.0F, 0.0F};
  QVector3D m_target{0.0F, 0.0F, -1.0F};
  QVector3D m_up{0.0F, 1.0F, 0.0F};
  QVector3D m_front{0.0F, 0.0F, -1.0F};
  QVector3D m_right{1.0F, 0.0F, 0.0F};
  QVector3D m_last_position;

  bool m_is_perspective = true;
  float m_fov = CameraDefaults::k_default_fov;
  float m_aspect = CameraDefaults::k_default_aspect_ratio;

  float m_near_plane = 1.0F;
  float m_far_plane = CameraDefaults::k_default_far_plane;

  float m_ortho_left = -CameraDefaults::k_default_ortho_size;
  float m_ortho_right = CameraDefaults::k_default_ortho_size;
  float m_ortho_bottom = -CameraDefaults::k_default_ortho_size;
  float m_ortho_top = CameraDefaults::k_default_ortho_size;

  bool m_follow_enabled = false;
  QVector3D m_follow_offset{0, 0, 0};
  float m_follow_lerp = 0.15F;

  float m_ground_y = 0.0F;
  float m_min_height = 0.5F;

  MapBounds m_map_bounds{};

  float m_pitch_min_deg = CameraDefaults::k_default_pitch_min;
  float m_pitch_max_deg = CameraDefaults::k_default_pitch_max;
  bool m_rts_constraints = false;
  GroundHeightSampler m_ground_height_sampler;

  QVector3D m_pan_request{0, 0, 0};
  bool m_pan_request_pending = false;
  QVector3D m_pan_velocity{0, 0, 0};
  bool m_zoom_goal_pending = false;
  float m_zoom_goal_distance = 0.0F;
  bool m_zoom_limits_custom = false;
  float m_zoom_limit_min = 0.0F;
  float m_zoom_limit_max = 0.0F;
  bool m_zoom_anchor_valid = false;
  QVector3D m_zoom_anchor_world{0, 0, 0};
  float m_zoom_anchor_nx = 0.5F;
  float m_zoom_anchor_ny = 0.5F;

  bool m_orbit_pending = false;
  float m_orbit_start_yaw = 0.0F;
  float m_orbit_start_pitch = 0.0F;
  float m_orbit_target_yaw = 0.0F;
  float m_orbit_target_pitch = 0.0F;
  float m_orbit_time = 0.0F;
  float m_orbit_duration = 0.12F;

  mutable CacheLock m_cache_mutex;
  mutable QMatrix4x4 m_cached_view;
  mutable QMatrix4x4 m_cached_projection;
  mutable QMatrix4x4 m_cached_view_projection;
  mutable Frustum m_cached_frustum;
  mutable bool m_cached_geometry_dirty{true};

  void update_vectors();
  void invalidate_cached_geometry() {
    const std::lock_guard<CacheLock> guard(m_cache_mutex);
    m_cached_geometry_dirty = true;
  }

  void rebuild_cached_geometry() const;

  void clamp_above_ground();
  void clamp_target_to_map();
  void integrate_pan(float dt);
  void integrate_zoom(float dt);
  void integrate_orbit(float dt);
  void integrate_ground_follow(float dt);
  void clamp_eye_above_terrain();
  static void
  compute_yaw_pitch_from_offset(const QVector3D& off, float& yaw_deg, float& pitch_deg);
};

} // namespace Render::GL
