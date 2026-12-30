#pragma once

#include <QObject>
#include <QVariantMap>
#include <QVector3D>

#include <atomic>
#include <mutex>

#include "app/core/frame_snapshot.h"

namespace App::Core {
struct ClientContext;
class ClientHost;
} // namespace App::Core

namespace App::ViewModels {

class CameraViewModel : public QObject {
  Q_OBJECT

  Q_PROPERTY(float distance READ distance NOTIFY distance_changed)
  Q_PROPERTY(bool following_selection READ following_selection NOTIFY
                 following_selection_changed)

public:
  CameraViewModel(const App::Core::ClientContext& context,
                  App::Core::ClientHost& host,
                  QObject* parent = nullptr);

  Q_INVOKABLE void move(float dx, float dz);

  // A direction held down, by key or by the pointer resting on the screen's edge. It is
  // a state and not a stream of moves: the simulation pans for as long as it stands, at
  // its own steady rate, so a busy interface neither slows the view nor makes it
  // stutter. Zero lets go.
  Q_INVOKABLE void hold_key_pan(float dx, float dz);
  Q_INVOKABLE void hold_edge_pan(float dx, float dz);
  Q_INVOKABLE void elevate(float dy);
  Q_INVOKABLE void zoom(float delta);

  Q_INVOKABLE void zoom_at_screen(float delta, float sx, float sy);

  Q_INVOKABLE void drag_pan_begin(float sx, float sy);
  Q_INVOKABLE void drag_pan_update(float sx, float sy);
  Q_INVOKABLE void drag_pan_end();

  Q_INVOKABLE void orbit_drag_begin(float sx, float sy);
  Q_INVOKABLE void orbit_drag_update(float sx, float sy);
  Q_INVOKABLE void orbit_drag_end();
  Q_INVOKABLE void yaw(float degrees);
  Q_INVOKABLE void orbit(float yaw_deg, float pitch_deg);
  Q_INVOKABLE void tilt(int direction, bool shift);
  Q_INVOKABLE void reset();
  Q_INVOKABLE void look_at_world(float x, float z);
  Q_INVOKABLE bool center_on_selection();
  Q_INVOKABLE bool center_on_unit(qulonglong unit_id);
  Q_INVOKABLE void follow_selection(bool enable);
  Q_INVOKABLE void set_follow_lerp(float alpha);

  Q_INVOKABLE [[nodiscard]] QVariantMap project_world(float x, float y, float z) const;
  // Two counters for whoever writes over the picture. The first goes up when the field
  // is seen from another place, the second with every state of the world that is shown.
  Q_INVOKABLE [[nodiscard]] int shown_view() const;
  Q_INVOKABLE [[nodiscard]] int shown_world() const { return m_published.load(); }

  // Applies what the player is holding, once per simulation tick.
  void steer();
  void publish_frame();

  // A pose the player could never reach, for --film: no pitch band, no zoom
  // limit and no map edge. The rules come back with the next match.
  void hold_film_pose(const QVector3D& eye, const QVector3D& look, float fov_degrees);

  [[nodiscard]] auto distance() const -> float;
  [[nodiscard]] auto world_target() const -> QVector3D;
  [[nodiscard]] auto following_selection() const -> bool {
    return m_following_selection;
  }

  void update_follow();
  void set_following_selection(bool enable);

signals:
  void distance_changed();
  void following_selection_changed();

  void moved();

private:
  using Clock = App::Core::MotionTrack::Clock;

  struct HeldPan {
    float dx = 0.0F;
    float dz = 0.0F;
    Clock::time_point renewed;
  };

  void hold(HeldPan& pan, float dx, float dz);
  void apply_pending_move();
  [[nodiscard]] auto shown_view_projection(
      const App::Core::Published<App::Core::CameraProjection>::Snapshot& projection)
      const -> const QMatrix4x4&;

  App::Core::Published<App::Core::CameraProjection> m_projection;
  std::atomic<int> m_published{0};
  // The interface thread's own copy of the matrix it is placing labels with.
  mutable App::Core::Published<App::Core::CameraProjection>::Snapshot
      m_shown_projection;
  mutable Clock::time_point m_shown_at;
  mutable QMatrix4x4 m_shown_view_projection;
  mutable int m_shown_view = 0;

  std::mutex m_pending_move_mutex;
  float m_pending_move_x = 0.0F;
  float m_pending_move_z = 0.0F;
  HeldPan m_key_pan;
  HeldPan m_edge_pan;

  const App::Core::ClientContext& m_context;
  App::Core::ClientHost& m_host;
  bool m_following_selection = false;

  [[nodiscard]] auto
  ground_under_screen(float sx, float sy, QVector3D& out) const -> bool;
  bool m_drag_pan_active = false;
  bool m_drag_pan_ground_valid = false;
  float m_drag_pan_last_x = 0.0F;
  float m_drag_pan_last_y = 0.0F;
  QVector3D m_drag_pan_anchor;
  bool m_orbit_drag_active = false;
  float m_orbit_drag_last_x = 0.0F;
  float m_orbit_drag_last_y = 0.0F;
};

} // namespace App::ViewModels
