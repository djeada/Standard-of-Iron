#include "app/core/precise_sleep.h"

#include <thread>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
#elif defined(__APPLE__)
#include <pthread.h>
#endif

namespace App::Core {

#if defined(_WIN32)

namespace {

class HighResolutionTimer {
public:
  HighResolutionTimer()
      : m_handle(CreateWaitableTimerExW(nullptr,
                                        nullptr,
                                        CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                        TIMER_ALL_ACCESS)) {}
  ~HighResolutionTimer() {
    if (m_handle != nullptr) {
      CloseHandle(m_handle);
    }
  }
  HighResolutionTimer(const HighResolutionTimer&) = delete;
  HighResolutionTimer(HighResolutionTimer&&) = delete;
  auto operator=(const HighResolutionTimer&) -> HighResolutionTimer& = delete;
  auto operator=(HighResolutionTimer&&) -> HighResolutionTimer& = delete;

  auto wait(std::chrono::nanoseconds duration) -> bool {
    if (m_handle == nullptr) {
      return false;
    }
    constexpr long long k_nanoseconds_per_unit = 100;
    LARGE_INTEGER due;
    due.QuadPart = -(duration.count() / k_nanoseconds_per_unit);
    if (due.QuadPart == 0) {
      return true;
    }
    return SetWaitableTimer(m_handle, &due, 0, nullptr, nullptr, FALSE) != 0 &&
           WaitForSingleObject(m_handle, INFINITE) == WAIT_OBJECT_0;
  }

private:
  HANDLE m_handle;
};

} // namespace

void sleep_until(std::chrono::steady_clock::time_point deadline) {
  thread_local HighResolutionTimer timer;
  const auto remaining = deadline - std::chrono::steady_clock::now();
  if (remaining <= std::chrono::steady_clock::duration::zero()) {
    return;
  }
  if (!timer.wait(std::chrono::duration_cast<std::chrono::nanoseconds>(remaining))) {
    std::this_thread::sleep_until(deadline);
  }
}

#else

void sleep_until(std::chrono::steady_clock::time_point deadline) {
  std::this_thread::sleep_until(deadline);
}

#endif

void mark_thread_as_interactive() {
#if defined(__APPLE__)
  (void)pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
}

} // namespace App::Core
