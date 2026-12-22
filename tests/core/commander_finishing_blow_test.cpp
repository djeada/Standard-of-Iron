#include <gtest/gtest.h>

#include "app/commander/commander_finishing_blow.h"

using App::Core::CommanderFinishingBlow;

namespace {

constexpr float k_frame = 1.0F / 60.0F;

} // namespace

TEST(CommanderFinishingBlow, AnOrdinaryKillLeavesTimeAlone) {
  CommanderFinishingBlow blow;
  blow.watch(4U, false);
  blow.watch(5U, false);
  EXPECT_FALSE(blow.active());
  EXPECT_FLOAT_EQ(blow.time_scale(), 1.0F);
  EXPECT_FLOAT_EQ(blow.presence(), 0.0F);
}

TEST(CommanderFinishingBlow, AHitRecordFromBeforeHeTookTheReinsIsOldNews) {
  CommanderFinishingBlow blow;
  blow.watch(9U, true);
  EXPECT_FALSE(blow.active());
}

TEST(CommanderFinishingBlow, AFelledChampionSlowsTheFieldAndLetsItGoAgain) {
  CommanderFinishingBlow blow;
  blow.watch(1U, false);
  blow.watch(2U, true);
  ASSERT_TRUE(blow.active());
  EXPECT_FLOAT_EQ(blow.time_scale(), CommanderFinishingBlow::k_slowest);
  EXPECT_FLOAT_EQ(blow.presence(), 1.0F);

  float previous_scale = blow.time_scale();
  float previous_presence = blow.presence();
  for (float t = 0.0F; t < CommanderFinishingBlow::k_duration_seconds; t += k_frame) {
    blow.advance(k_frame);
    blow.watch(2U, true);
    EXPECT_GE(blow.time_scale(), previous_scale);
    EXPECT_LE(blow.presence(), previous_presence);
    EXPECT_LT(blow.time_scale() - previous_scale, 0.06F) << "time must not jump";
    previous_scale = blow.time_scale();
    previous_presence = blow.presence();
  }
  blow.advance(k_frame);
  EXPECT_FALSE(blow.active()) << "one kill is one moment";
  EXPECT_FLOAT_EQ(blow.time_scale(), 1.0F);
  EXPECT_FLOAT_EQ(blow.presence(), 0.0F);
}

TEST(CommanderFinishingBlow, LeavingTheFieldEndsIt) {
  CommanderFinishingBlow blow;
  blow.watch(1U, false);
  blow.watch(2U, true);
  blow.reset();
  EXPECT_FLOAT_EQ(blow.time_scale(), 1.0F);
  blow.watch(2U, true);
  EXPECT_FALSE(blow.active());
}
