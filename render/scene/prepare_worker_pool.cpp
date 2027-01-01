#include "render/scene/prepare_worker_pool.h"

#include <algorithm>
#include <utility>

namespace Render {

namespace {

// The simulation, the interface, the sound and the driver need threads as well.
auto fitting_worker_count() -> std::size_t {
  constexpr std::size_t k_fewest = 3U;
  constexpr std::size_t k_most = 7U;
  std::size_t const hardware = std::max(std::thread::hardware_concurrency(), 1U);
  return std::min(hardware - 1U, std::clamp(hardware / 3U, k_fewest, k_most));
}

} // namespace

PrepareWorkerPool::PrepareWorkerPool() {
  std::size_t const workers = fitting_worker_count();
  m_workers.reserve(workers);
  for (std::size_t i = 0; i < workers; ++i) {
    m_workers.emplace_back([this] { worker_loop(); });
  }
}

PrepareWorkerPool::~PrepareWorkerPool() {
  finish();
  {
    std::lock_guard const lock(m_mutex);
    m_stop = true;
  }
  m_start.notify_all();
  for (auto& worker : m_workers) {
    worker.join();
  }
}

void PrepareWorkerPool::take_turns() {
  for (;;) {
    std::size_t const index = m_next.fetch_add(1, std::memory_order_relaxed);
    if (index >= m_job_count) {
      return;
    }
    m_job(index);
  }
}

void PrepareWorkerPool::worker_loop() {
  std::size_t seen_generation = 0;
  std::unique_lock lock(m_mutex);
  for (;;) {
    m_start.wait(lock,
                 [&] { return m_stop || (m_open && m_generation != seen_generation); });
    if (m_stop) {
      return;
    }
    seen_generation = m_generation;
    // Neither the job nor its size changes while somebody is busy with it.
    ++m_busy_workers;
    lock.unlock();
    take_turns();
    lock.lock();
    if (--m_busy_workers == 0U) {
      m_done.notify_one();
    }
  }
}

void PrepareWorkerPool::run(std::size_t job_count, Job job) {
  start(job_count, std::move(job));
  finish();
}

void PrepareWorkerPool::start(std::size_t job_count, Job job) {
  finish();
  if (job_count == 0U) {
    return;
  }
  {
    std::lock_guard const lock(m_mutex);
    m_job = std::move(job);
    m_job_count = job_count;
    m_next.store(0, std::memory_order_relaxed);
    m_open = true;
    ++m_generation;
  }
  m_start.notify_all();
}

void PrepareWorkerPool::finish() {
  if (!m_open) {
    return;
  }
  take_turns();
  // Every piece has been taken. A worker that wakes up only now has missed it, and
  // nobody has to wait for that one.
  std::unique_lock lock(m_mutex);
  m_open = false;
  m_done.wait(lock, [&] { return m_busy_workers == 0U; });
}

} // namespace Render
