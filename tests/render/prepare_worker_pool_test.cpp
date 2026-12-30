#include <atomic>
#include <cstddef>
#include <gtest/gtest.h>
#include <numeric>
#include <vector>

#include "render/scene/prepare_worker_pool.h"

namespace {

using Render::PrepareWorkerPool;

} // namespace

TEST(PrepareWorkerPool, EveryPieceOfWorkIsDoneOnceBeforeItReturns) {
  PrepareWorkerPool pool;
  // Often, and with little to do, so that some workers wake up when all is over.
  for (std::size_t round = 0; round < 3000U; ++round) {
    const std::size_t jobs = round % 9U;
    std::vector<int> done(jobs, 0);
    pool.run(jobs, [&](std::size_t job) { ++done[job]; });
    ASSERT_EQ(std::accumulate(done.begin(), done.end(), 0), static_cast<int>(jobs))
        << "round " << round;
  }
}

TEST(PrepareWorkerPool, MoreWorkThanThreadsIsShared) {
  PrepareWorkerPool pool;
  constexpr std::size_t k_jobs = 5000U;
  std::vector<std::atomic<int>> done(k_jobs);
  pool.run(k_jobs, [&](std::size_t job) { done[job].fetch_add(1); });
  for (std::size_t job = 0; job < k_jobs; ++job) {
    ASSERT_EQ(done[job].load(), 1) << job;
  }
}

TEST(PrepareWorkerPool, WorkCanBeStartedNowAndFinishedLater) {
  PrepareWorkerPool pool;
  pool.finish();
  for (std::size_t round = 0; round < 2000U; ++round) {
    const std::size_t jobs = round % 7U;
    std::vector<int> done(jobs, 0);
    std::vector<int> next(3U, 0);
    pool.start(jobs, [&done](std::size_t job) { ++done[job]; });
    // Whoever starts something new gets the old work done first.
    if (round % 2U == 0U) {
      pool.finish();
    }
    pool.start(next.size(), [&next](std::size_t job) { ++next[job]; });
    ASSERT_EQ(done, std::vector<int>(jobs, 1)) << "round " << round;
    pool.finish();
    pool.finish();
    ASSERT_EQ(next, std::vector<int>(next.size(), 1)) << "round " << round;
  }
}

TEST(PrepareWorkerPool, WhatWasStartedIsDoneBeforeThePoolIsGone) {
  constexpr std::size_t k_jobs = 64U;
  std::vector<std::atomic<int>> done(k_jobs);
  for (int round = 0; round < 50; ++round) {
    PrepareWorkerPool pool;
    pool.start(k_jobs, [&done](std::size_t job) { done[job].fetch_add(1); });
  }
  for (std::size_t job = 0; job < k_jobs; ++job) {
    ASSERT_EQ(done[job].load(), 50) << job;
  }
}
