#include <gtest/gtest.h>

#include "tools/arena/arena_presentation_clock.h"

TEST(ArenaPresentationClockTest, NominalCadenceDoesNotDriftAndResetsBetweenRuns) {
  for (int const fps : {30, 60, 72, 100, 120, 144, 165}) {
    SCOPED_TRACE(fps);
    Arena::Batch::PresentationClock schedule(fps);
    Game::Session::SimulationClock simulation;
    for (int frame = 1; frame <= fps * 60; ++frame) {
      auto const sample = schedule.advance();
      ASSERT_EQ(sample.through_tick, static_cast<std::uint64_t>(frame * 60 / fps));
      ASSERT_GE(sample.residual_seconds, 0.0);
      ASSERT_LT(sample.residual_seconds, simulation.tick_seconds());
      simulation.queue_through(sample.through_tick, 60);
      while (simulation.consume_tick()) {
      }
    }
    EXPECT_EQ(simulation.tick(), 3600U);
    EXPECT_EQ(simulation.dropped_ticks(), 0U);
    schedule.reset();
    EXPECT_DOUBLE_EQ(schedule.advance().seconds, 1.0 / fps);
  }
}

TEST(ArenaPresentationClockTest, HitchesReplaceOneSampleWithoutDiscardingTicks) {
  for (int const fps : {30, 60, 72, 100, 120, 144, 165}) {
    SCOPED_TRACE(fps);
    Arena::Batch::PresentationClock schedule(fps);
    EXPECT_EQ(schedule.advance(33.0F).through_tick, 1U);
    EXPECT_EQ(schedule.advance(50.0F).through_tick, 4U);
    auto sample = schedule.advance(100.0F);
    EXPECT_EQ(sample.through_tick, 10U);
    EXPECT_NEAR(sample.residual_seconds, 0.183 - 10.0 / 60.0, 1e-12);
    for (int frame = 0; frame < fps; ++frame) {
      sample = schedule.advance();
    }
    EXPECT_DOUBLE_EQ(sample.seconds, 1.183);
    EXPECT_EQ(sample.through_tick, 70U);
  }
}
