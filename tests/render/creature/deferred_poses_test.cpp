#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <set>
#include <utility>

#include "render/creature/pipeline/creature_pipeline_internal.h"
#include "render/creature/pipeline/deferred_poses.h"

namespace {

using Render::Creature::Pipeline::DeferredPoses;
using Render::Creature::Pipeline::PoseOwner;
using Render::Creature::Pipeline::creature_pipeline_detail::LayeredPose;

constexpr float k_frame_s = 1.0F / 150.0F;
constexpr float k_far_away = 1.0F;

auto pose_of(const PoseOwner& owner) -> LayeredPose {
  LayeredPose pose{};
  pose.owner = owner;
  return pose;
}

// What a troop is drawn in from frame to frame.
struct Troop {
  DeferredPoses poses;
  float time{0.0F};

  void next_frame(float seconds = k_frame_s) {
    time += seconds;
    poses.begin_frame(time);
  }
  // Whether he got a new pose.
  auto draw(const PoseOwner& who, float longest_s = k_far_away) -> bool {
    if (poses.keep(who, longest_s)) {
      return false;
    }
    (void)poses.add(pose_of(who));
    return true;
  }
};

} // namespace

TEST(DeferredPoses, WhoIsFarAwayGetsANewPoseInEveryOtherFrame) {
  Troop troop;
  constexpr std::uint16_t k_men = 200U;
  std::size_t busiest = 0;
  for (int frame = 0; frame < 6; ++frame) {
    troop.next_frame();
    std::size_t composed = 0;
    for (std::uint16_t man = 0; man < k_men; ++man) {
      composed += troop.draw({.entity_id = 5U, .instance_index = man}) ? 1U : 0U;
    }
    if (frame == 0) {
      EXPECT_EQ(composed, k_men) << "there is nothing to keep yet";
    } else {
      busiest = std::max(busiest, composed);
      EXPECT_GT(composed, 0U);
    }
  }
  EXPECT_LT(busiest, k_men * 2U / 3U) << "every frame has about as much work";
}

TEST(DeferredPoses, AKeptPoseIsTheOneOfTheLastFrame) {
  Troop troop;
  const PoseOwner who{.entity_id = 5U, .instance_index = 3U};
  // It depends on him whose turn comes first.
  for (int frame = 0; frame < 2; ++frame) {
    troop.next_frame();
    const auto drawn = troop.poses.add(pose_of(who));
    troop.next_frame();
    if (const auto kept = troop.poses.keep(who, k_far_away)) {
      EXPECT_EQ(kept->packed, drawn.packed);
      EXPECT_EQ(kept->id, drawn.id);

      troop.next_frame();
      EXPECT_FALSE(troop.poses.keep(who, k_far_away));
      troop.next_frame();
      EXPECT_FALSE(troop.poses.keep(who, k_far_away))
          << "nobody drew him in between, so there is none of the last frame";
      return;
    }
  }
  FAIL() << "his turn never came";
}

TEST(DeferredPoses, UpCloseAndAtFewFramesASecondEverybodyMovesInEveryFrame) {
  Troop troop;
  constexpr float k_unseen_for_s = 0.010F;
  for (int frame = 0; frame < 4; ++frame) {
    troop.next_frame(1.0F / 60.0F);
    for (std::uint16_t man = 0; man < 20U; ++man) {
      EXPECT_TRUE(troop.draw({.entity_id = 5U, .instance_index = man}, k_unseen_for_s));
    }
  }
}

TEST(DeferredPoses, TimeThatRunsBackwardsEndsWhatWasKept) {
  Troop troop;
  troop.time = 50.0F;
  for (const float seconds : {k_frame_s, -40.0F}) {
    troop.next_frame(seconds);
    for (std::uint16_t man = 0; man < 20U; ++man) {
      EXPECT_TRUE(troop.draw({.entity_id = 5U, .instance_index = man}));
    }
  }
}

TEST(DeferredPoses, NobodyIsDrawnInThePoseOfAnother) {
  std::set<std::uint64_t> names;
  for (const std::uint32_t entity : {1U, 2U, 4'000'000'000U}) {
    for (const std::uint16_t man : {std::uint16_t{0U}, std::uint16_t{65535U}}) {
      for (const std::uint8_t species : {std::uint8_t{0U}, std::uint8_t{1U}}) {
        names.insert(
            PoseOwner{.entity_id = entity, .instance_index = man, .species = species}
                .key());
      }
    }
  }
  EXPECT_EQ(names.size(), 12U);

  // Should two of them go by the same name after all, both move in every frame.
  Troop troop;
  const PoseOwner twin{.entity_id = 5U, .instance_index = 3U};
  const PoseOwner nobody{};
  for (int frame = 0; frame < 4; ++frame) {
    troop.next_frame();
    for (const PoseOwner& who : {twin, twin, twin, nobody}) {
      EXPECT_FALSE(troop.poses.keep(who, k_far_away));
      (void)troop.poses.add(pose_of(who));
    }
  }
}

TEST(DeferredPoses, NoTwoPosesShareAnId) {
  Troop troop;
  std::set<std::uint64_t> ids;
  for (int frame = 0; frame < 3; ++frame) {
    troop.next_frame();
    for (std::uint16_t man = 0; man < 10U; ++man) {
      ids.insert(troop.poses.add(pose_of({.entity_id = 5U, .instance_index = man})).id);
    }
  }
  EXPECT_EQ(ids.size(), 30U);
  EXPECT_FALSE(ids.contains(0U));
}
