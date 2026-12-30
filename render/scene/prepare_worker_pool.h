#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace Render {

// Shares the work of one frame among a few threads and the one that asks for it.
class PrepareWorkerPool {
public:
  using Job = std::function<void(std::size_t)>;

  PrepareWorkerPool();
  ~PrepareWorkerPool();

  PrepareWorkerPool(const PrepareWorkerPool&) = delete;
  auto operator=(const PrepareWorkerPool&) -> PrepareWorkerPool& = delete;

  [[nodiscard]] auto worker_count() const noexcept -> std::size_t {
    return m_workers.size();
  }

  // Calls job(0) to job(job_count - 1), in any order, and returns when all are done.
  void run(std::size_t job_count, Job job);

  // The same in two steps. The workers begin at once, so whoever asked can do something
  // else before finish(), which helps with what is left and waits for the rest.
  void start(std::size_t job_count, Job job);
  void finish();

private:
  void worker_loop();
  void take_turns();

  std::vector<std::thread> m_workers;
  std::mutex m_mutex;
  std::condition_variable m_start;
  std::condition_variable m_done;
  Job m_job;
  std::size_t m_job_count{0};
  // From start() to finish(). Only then may a worker begin.
  bool m_open{false};
  std::atomic<std::size_t> m_next{0};
  std::size_t m_generation{0};
  std::size_t m_busy_workers{0};
  bool m_stop{false};
};

} // namespace Render
