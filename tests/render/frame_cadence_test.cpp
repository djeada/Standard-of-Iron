#include <gtest/gtest.h>

#include "render/frame/frame_cadence.h"

namespace {

using Render::FrameCadence;
using namespace std::chrono_literals;

constexpr FrameCadence::Clock::time_point k_start{10s};

// Draws `frames` frames that each take `work` and wake `oversleep` late whenever they
// had to wait, and returns how long that took.
auto run_frames(FrameCadence& cadence,
                int frames,
                FrameCadence::Clock::duration work,
                FrameCadence::Clock::duration oversleep)
    -> FrameCadence::Clock::duration {
  auto now = k_start;
  for (int frame = 0; frame < frames; ++frame) {
    const auto start = cadence.next_start(now);
    EXPECT_GE(start, now);
    now = start + (start > now ? oversleep : 0ms) + work;
  }
  return now - k_start;
}

TEST(FrameCadenceTest, AnActiveWindowWithoutALimitNeverWaits) {
  FrameCadence cadence;
  EXPECT_EQ(cadence.next_start(k_start), k_start);
  EXPECT_EQ(cadence.next_start(k_start + 1ms), k_start + 1ms);
}

TEST(FrameCadenceTest, ABackgroundWindowIsHeldToThirtyFramesPerSecond) {
  FrameCadence cadence;
  cadence.set_window_active(false);
  EXPECT_EQ(cadence.next_start(k_start), k_start);
  EXPECT_EQ(cadence.next_start(k_start + 3ms),
            k_start + FrameCadence::k_background_frame_interval);
}

TEST(FrameCadenceTest, TheLimitIsMetWhateverAFrameCostsAndHoweverLateTheSleepWakes) {
  for (const auto work : {1ms, 5ms, 12ms}) {
    for (const auto oversleep : {0ms, 1ms, 3ms}) {
      FrameCadence cadence;
      cadence.set_frame_rate_limit(60);
      const auto took = run_frames(cadence, 600, work, oversleep);
      const double fps = 600.0 / std::chrono::duration<double>(took).count();
      EXPECT_NEAR(fps, 60.0, 0.5) << "work " << work.count() << " ms, wakes "
                                  << oversleep.count() << " ms late";
    }
  }
}

TEST(FrameCadenceTest, ASlowMachineIsNeverHeldBack) {
  FrameCadence cadence;
  cadence.set_frame_rate_limit(60);
  const auto took = run_frames(cadence, 100, 25ms, 0ms);
  EXPECT_EQ(took, 2500ms);
}

TEST(FrameCadenceTest, AStallIsNotPaidBackWithARushOfFrames) {
  FrameCadence cadence;
  cadence.set_frame_rate_limit(100);
  (void)cadence.next_start(k_start);
  const auto after_stall = k_start + 500ms;
  EXPECT_EQ(cadence.next_start(after_stall), after_stall);
  EXPECT_EQ(cadence.next_start(after_stall + 1ms), after_stall + 10ms);
}

} // namespace
