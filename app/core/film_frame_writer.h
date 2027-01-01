#pragma once

#include <QImage>
#include <QSemaphore>
#include <QString>
#include <QThread>
#include <QThreadPool>

#include <algorithm>
#include <atomic>
#include <utility>

namespace App::Core {

// PNG compression can take longer than drawing a frame. Keep the work on a
// private pool so waiting for the last frame never waits on unrelated game jobs.
class FilmFrameWriter {
public:
  FilmFrameWriter() {
    m_pool.setMaxThreadCount(std::clamp(QThread::idealThreadCount() / 2, 3, 8));
  }

  void enqueue(QString path, QImage frame) {
    m_capacity.acquire();
    m_pool.start([this, path = std::move(path), frame = std::move(frame)] {
      QSemaphoreReleaser const release(m_capacity);
      if (!frame.save(path, "PNG", k_png_quality)) {
        m_failed.store(true);
      }
    });
  }

  [[nodiscard]] auto failed() const -> bool { return m_failed.load(); }

  // An empty queue may still have PNGs being encoded. Check every result
  // before reporting success or writing the manifest.
  [[nodiscard]] auto finish() -> bool {
    m_pool.waitForDone();
    return !failed();
  }

private:
  static constexpr int k_png_quality = 85;
  // Bound queued and running saves together at the previous 3 + 6 frames.
  QSemaphore m_capacity{9};
  std::atomic<bool> m_failed{false};
  // Destroyed first so every task finishes before the two members it uses.
  QThreadPool m_pool;
};

} // namespace App::Core
