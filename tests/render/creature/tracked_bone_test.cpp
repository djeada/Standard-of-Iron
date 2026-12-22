#include <QVector3D>

#include <gtest/gtest.h>

#include "render/creature/pipeline/tracked_bone.h"

namespace {

using namespace Render::Creature::Pipeline;

constexpr std::uint32_t k_caster = 41U;
constexpr std::uint16_t k_hand = 9U;

TEST(TrackedBone, IsKnownOnceItHasBeenAskedForAndDrawn) {
  EXPECT_FALSE(watched_bone(k_caster).has_value());

  EXPECT_FALSE(tracked_bone(k_caster, k_hand).has_value());
  EXPECT_EQ(watched_bone(k_caster), k_hand);

  place_tracked_bone(k_caster, QVector3D(1.0F, 2.0F, 3.0F));
  EXPECT_EQ(tracked_bone(k_caster, k_hand), QVector3D(1.0F, 2.0F, 3.0F));
  forget_unwatched_bones();
  forget_unwatched_bones();
}

TEST(TrackedBone, IsForgottenWhenNobodyAsksForIt) {
  (void)tracked_bone(k_caster, k_hand);
  forget_unwatched_bones();
  EXPECT_TRUE(watched_bone(k_caster).has_value()) << "asked for in this frame";
  forget_unwatched_bones();
  EXPECT_FALSE(watched_bone(k_caster).has_value());

  place_tracked_bone(k_caster, QVector3D(1.0F, 2.0F, 3.0F));
  EXPECT_FALSE(watched_bone(k_caster).has_value()) << "drawing alone tracks nothing";
}

} // namespace
