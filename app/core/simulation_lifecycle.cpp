#include "app/core/simulation_lifecycle.h"

#include <QDebug>
#include <QString>

#include <algorithm>
#include <chrono>
#include <utility>

#include "app/core/precise_sleep.h"

namespace App::Core {

namespace {

constexpr float k_max_frame_seconds = 0.1F;

} // namespace

SimulationLifecycle::~SimulationLifecycle() {
  stop();
}

void SimulationLifecycle::start(TickBody body, UnlockedStage after_unlock) {
  if (m_thread != nullptr) {
    return;
  }
  m_body = std::move(body);
  m_after_unlock = std::move(after_unlock);
  m_running.store(true, std::memory_order_release);
  m_thread.reset(QThread::create([this]() { run(); }));
  m_thread->setObjectName(QStringLiteral("SoISimulation"));
  m_thread->start();
  qInfo() << "GameEngine: simulation thread started";
}

void SimulationLifecycle::stop() {
  if (m_thread == nullptr) {
    return;
  }
  m_running.store(false, std::memory_order_release);
  m_thread->wait();
  m_thread.reset();
  qInfo() << "GameEngine: simulation thread stopped";
}

auto SimulationLifecycle::lock_frame() -> std::unique_lock<std::recursive_mutex> {
  std::unique_lock<std::recursive_mutex> lock(m_frame_mutex, std::try_to_lock);
  if (lock.owns_lock()) {
    m_stats.uncontended.fetch_add(1, std::memory_order_relaxed);
    return lock;
  }

  const auto started = std::chrono::steady_clock::now();
  m_lock_waiters.fetch_add(1, std::memory_order_release);
  lock.lock();
  {
    const std::lock_guard<std::mutex> handoff(m_handoff_mutex);
    m_lock_waiters.fetch_sub(1, std::memory_order_release);
  }
  m_waiter_came_in.notify_all();
  const auto waited_us =
      static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
                                     std::chrono::steady_clock::now() - started)
                                     .count());
  m_stats.contended.fetch_add(1, std::memory_order_relaxed);
  m_stats.waited_us.fetch_add(waited_us, std::memory_order_relaxed);
  std::uint64_t longest = m_stats.longest_wait_us.load(std::memory_order_relaxed);
  while (waited_us > longest && !m_stats.longest_wait_us.compare_exchange_weak(
                                    longest, waited_us, std::memory_order_relaxed)) {
  }
  return lock;
}

auto SimulationLifecycle::try_lock_frame() -> std::unique_lock<std::recursive_mutex> {
  std::unique_lock<std::recursive_mutex> lock(m_frame_mutex, std::try_to_lock);
  if (lock.owns_lock()) {
    m_stats.uncontended.fetch_add(1, std::memory_order_relaxed);
  } else {
    m_stats.try_lock_skips.fetch_add(1, std::memory_order_relaxed);
  }
  return lock;
}

// A mutex does not queue: the thread that lets go of it and asks again at once gets it
// back before a sleeping one has woken up. When ticks run back to back that kept the
// interface waiting for as long as they did, so the next tick starts only after
// everyone who was waiting has had their turn.
void SimulationLifecycle::let_waiters_in() {
  if (m_lock_waiters.load(std::memory_order_acquire) == 0) {
    return;
  }
  m_stats.simulation_handoffs.fetch_add(1, std::memory_order_relaxed);
  std::unique_lock<std::mutex> handoff(m_handoff_mutex);
  (void)m_waiter_came_in.wait_for(handoff, k_longest_handoff, [this]() {
    return m_lock_waiters.load(std::memory_order_acquire) == 0;
  });
}

void SimulationLifecycle::run() {
  mark_thread_as_interactive();
  auto next_tick = std::chrono::steady_clock::now();
  auto last_tick = next_tick;
  while (m_running.load(std::memory_order_acquire)) {
    sleep_until(next_tick);
    auto const now = std::chrono::steady_clock::now();
    next_tick += k_tick_period;
    if (next_tick < now) {
      next_tick = now + k_tick_period;
    }
    float const dt = std::min(std::chrono::duration<float>(now - last_tick).count(),
                              k_max_frame_seconds);
    last_tick = now;

    {
      const std::lock_guard<std::recursive_mutex> frame_lock(m_frame_mutex);
      if (!m_barrier.try_begin_simulation()) {
        continue;
      }
      auto const tick_start = std::chrono::steady_clock::now();
      m_tick_time = now;
      m_body(dt);
      auto const tick_end = std::chrono::steady_clock::now();
      m_barrier.end_simulation();
      m_tick_us.fetch_add(static_cast<std::uint64_t>(
                              std::chrono::duration_cast<std::chrono::microseconds>(
                                  tick_end - tick_start)
                                  .count()),
                          std::memory_order_acq_rel);
    }

    if (m_after_unlock) {
      m_after_unlock();
    }

    let_waiters_in();
  }
}

} // namespace App::Core
