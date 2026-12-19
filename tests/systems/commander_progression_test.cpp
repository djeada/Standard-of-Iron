#include <gtest/gtest.h>
#include <limits>

#include "game/core/commander_progression.h"

namespace Game::Commander {
namespace {

TEST(CommanderProgression, OnePointPerLevelAndNoSkippingPrerequisites) {
  Progression training;
  EXPECT_EQ(training.level(), 1);
  training.earn(39);
  EXPECT_EQ(training.points(), 0);
  EXPECT_FALSE(training.learn("blade"));
  training.earn(1);
  EXPECT_EQ(training.level(), 2);
  EXPECT_EQ(training.level_xp(), 0);
  EXPECT_EQ(training.level_cost(), 60);
  EXPECT_FALSE(training.learn("unknown"));
  EXPECT_FALSE(training.learn("precision"));
  ASSERT_TRUE(training.learn("archery"));
  EXPECT_FALSE(training.learn("guard"));
  training.earn(60);
  EXPECT_FALSE(training.learn("archery"));
  EXPECT_FLOAT_EQ(training.bow_spread(2.0F), 2.0F);
  EXPECT_TRUE(training.learn("precision"));
  EXPECT_FLOAT_EQ(training.bow_spread(2.0F), 1.3F);
  EXPECT_EQ(training.points(), 0);
}

TEST(CommanderProgression, LargeRewardsAndInvalidSaveValuesStayWithinTheTree) {
  Progression training;
  training.restore(-1, 63);
  EXPECT_EQ(training.experience(), 0);
  EXPECT_EQ(training.learned_mask(), 0);
  training.restore(40, 63);
  EXPECT_EQ(training.points(), 0);
  EXPECT_TRUE(training.knows(Skill::Blade));
  EXPECT_FALSE(training.knows(Skill::Guard));
  training.restore(100, 8);
  EXPECT_FALSE(training.knows(Skill::Riposte));
  EXPECT_EQ(training.points(), 2);
  training.earn(std::numeric_limits<int>::max());
  EXPECT_EQ(training.level(), 7);
  EXPECT_EQ(training.level_cost(), 0);
  EXPECT_EQ(training.points(), 6);
  for (const auto& technique : k_techniques) {
    EXPECT_TRUE(training.learn(technique.id));
  }
  EXPECT_EQ(training.points(), 0);
  training.earn(-10);
  EXPECT_EQ(training.experience(), 540);
  Progression loaded;
  loaded.restore(training.experience(), training.learned_mask());
  EXPECT_EQ(loaded.learned_mask(), 63);
  EXPECT_EQ(loaded.points(), 0);
}

} // namespace
} // namespace Game::Commander
