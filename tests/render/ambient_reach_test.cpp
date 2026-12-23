#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>

#include "render/entity/ambient_reach.h"

namespace {

using Render::GL::AmbientReach;

constexpr int k_capacity = 48;
constexpr float k_frame = 1.0F / 60.0F;

auto squared(float distance) -> float {
  return distance * distance;
}

// A street of buildings two metres apart, each with four people, asked from the far
// end first so that nothing depends on the order they are drawn in.
auto drawn_in_a_street(AmbientReach& reach, float nearest) -> int {
  reach.begin_frame(k_capacity, k_frame);
  int drawn = 0;
  for (int house = 49; house >= 0; --house) {
    const float distance = nearest + (2.0F * static_cast<float>(house));
    drawn += reach.share(squared(distance), 4) > 0.0F ? 4 : 0;
  }
  return drawn;
}

TEST(AmbientReach, SettlesInsideItsCapacityWithTheNearestDrawn) {
  AmbientReach reach;
  int drawn = 0;
  for (int frame = 0; frame < 600; ++frame) {
    drawn = drawn_in_a_street(reach, 3.0F);
  }
  EXPECT_LE(drawn, k_capacity);
  EXPECT_GE(drawn, k_capacity / 2);

  reach.begin_frame(k_capacity, k_frame);
  EXPECT_EQ(reach.share(squared(100.0F), 4), 0.0F);
  EXPECT_EQ(reach.share(squared(3.0F), 4), 1.0F);
}

TEST(AmbientReach, NobodyBlinksWhenACrowdComesIntoView) {
  AmbientReach reach;
  const float watched = 30.0F;
  float before = 1.0F;
  for (int frame = 0; frame < 400; ++frame) {
    reach.begin_frame(k_capacity, k_frame);
    const float now = reach.share(squared(watched), 1);
    EXPECT_LE(std::abs(now - before), 0.15F) << "frame " << frame;
    before = now;
    for (int body = 0; frame >= 100 && frame < 250 && body < 100; ++body) {
      (void)reach.share(squared(10.0F), 1);
    }
  }
  EXPECT_EQ(before, 1.0F) << "they come back once the crowd has gone";
}

TEST(AmbientReach, NothingIsDrawnWithoutCapacity) {
  AmbientReach reach;
  reach.begin_frame(0, k_frame);
  EXPECT_EQ(reach.share(1.0F, 1), 0.0F);
}

} // namespace
