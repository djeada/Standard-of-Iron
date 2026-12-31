#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QtGlobal>

#include <atomic>
#include <chrono>
#include <functional>
#include <limits>

namespace App::Session {

class LoadingOverlay : public QObject {
  Q_OBJECT
public:
  static constexpr auto k_first_frames_timeout = std::chrono::seconds(60);
  // A software GL driver on a shared CI machine needs minutes for each frame, so
  // the packaged-build self-test gets one limit for the whole mission load.
  static constexpr auto k_release_self_test_timeout = std::chrono::minutes(40);
  explicit LoadingOverlay(
      std::chrono::milliseconds first_frames_timeout = k_first_frames_timeout);

  struct Release {
    bool released = false;
    bool finalize_progress = false;
    bool show_objectives = false;
  };

  using PendingComponents = std::function<QStringList()>;

  void set_first_frames_timeout(std::chrono::milliseconds timeout) {
    m_first_frames_timeout = timeout;
  }

  [[nodiscard]] auto active() const -> bool {
    return m_state.load(std::memory_order_acquire) != 0;
  }
  [[nodiscard]] auto armed_load() const -> quint64 {
    const auto state = m_state.load(std::memory_order_acquire);
    return state == k_preparing ? 0 : state;
  }
  // The world may be drawn as soon as the load is armed. The overlay stays
  // visible while the renderer warms up and presents its first frames.
  [[nodiscard]] auto loading_world() const -> bool {
    return m_state.load(std::memory_order_acquire) == k_preparing;
  }
  [[nodiscard]] auto waiting_for_first_frame() const -> bool {
    return armed_load() != 0;
  }
  [[nodiscard]] auto frames_remaining() const -> int { return m_frames_remaining; }
  [[nodiscard]] auto frame_progress() const -> float;
  [[nodiscard]] auto elapsed_ms() const -> qint64 {
    return m_timer.isValid() ? m_timer.elapsed() : -1;
  }

  [[nodiscard]] auto describe(bool renderer_up, bool gpu_resources_up) const -> QString;

  auto begin() -> quint64;
  [[nodiscard]] auto current_load() const -> quint64 {
    return active() ? m_load_sequence : 0;
  }
  void abort();
  void arm_after_load(bool wait_for_initial_ai = true);
  [[nodiscard]] auto awaits_initial_ai() const -> bool { return m_wait_for_initial_ai; }
  void set_window_minimized(bool minimized);
  void set_show_objectives_after_loading(bool show) { m_show_objectives = show; }

  [[nodiscard]] auto poll(quint64 rendered_load,
                          const PendingComponents& pending_components) -> Release;

signals:
  void first_frames_timed_out();

private:
  // One publication for the render and simulation threads. Zero means idle,
  // k_preparing holds the world, and any other value identifies an armed load.
  static constexpr quint64 k_preparing = std::numeric_limits<quint64>::max();
  std::atomic<quint64> m_state{0};
  quint64 m_load_sequence = 0;
  int m_frames_remaining = 0;
  QElapsedTimer m_timer;
  QElapsedTimer m_visible_timer;
  QTimer m_first_frames_timer;
  std::chrono::milliseconds m_first_frames_timeout;
  std::chrono::milliseconds m_first_frames_remaining{0};
  bool m_window_minimized = false;
  bool m_show_objectives = false;
  bool m_wait_for_initial_ai = false;
};

} // namespace App::Session
