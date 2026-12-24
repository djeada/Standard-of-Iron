#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <future>
#include <thread>
#include <vector>

namespace Render {

// Does work(0) up to work(count - 1) on all processors at once and returns when all of
// it is done. For the tools that make assets: the game has its own workers.
template <typename Work>
void in_parallel(std::size_t count, const Work& work) {
  std::atomic<std::size_t> next{0};
  const auto take_turns = [&] {
    for (std::size_t i = next++; i < count; i = next++) {
      work(i);
    }
  };
  const std::size_t processors = std::max(std::thread::hardware_concurrency(), 1U);
  std::vector<std::future<void>> helpers;
  for (std::size_t i = 1; i < std::min(processors, count); ++i) {
    helpers.push_back(std::async(std::launch::async, take_turns));
  }
  take_turns();
  for (std::future<void>& helper : helpers) {
    helper.get();
  }
}

} // namespace Render
