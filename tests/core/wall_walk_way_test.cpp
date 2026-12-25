#include <algorithm>
#include <gtest/gtest.h>
#include <vector>

#include "game/core/wall_walk_geometry.h"
#include "game/core/wall_walk_way.h"
#include "game/util/planar_math.h"

namespace WW = Game::Systems::WallWalk;
using Game::Systems::PlanarPoint;

namespace {

// Four metres over the ground, up a stair of four, and six along a walk.
auto up_and_along() -> WW::Way {
  PlanarPoint const out{.x = 0.0F, .z = -1.0F};
  return WW::Way(
      std::vector<WW::WaySpot>{{.x = 0.0F, .y = 0.0F, .z = 0.0F},
                               {.x = 4.0F, .y = 0.0F, .z = 0.0F},
                               {.x = 7.0F, .y = 4.0F, .z = 0.0F},
                               {.x = 8.0F, .y = 4.0F, .z = 0.0F, .look = out},
                               {.x = 13.0F, .y = 4.0F, .z = 0.0F, .look = out}});
}

} // namespace

TEST(WallWalkWayTest, ItTellsWhereAManIsThatHasComeSoFar) {
  auto const way = up_and_along();
  EXPECT_FLOAT_EQ(way.length(), 15.0F);
  EXPECT_FLOAT_EQ(way.walk().from, 10.0F);
  EXPECT_FLOAT_EQ(way.walk().to, 15.0F);

  auto const on_the_stair = way.at(6.5F);
  EXPECT_FLOAT_EQ(on_the_stair.spot.x, 5.5F);
  EXPECT_FLOAT_EQ(on_the_stair.spot.y, 2.0F);
  EXPECT_TRUE(on_the_stair.leg.is_steep());
  EXPECT_TRUE(way.at(12.0F).leg.is_level());
  EXPECT_FLOAT_EQ(way.at(99.0F).spot.x, 13.0F) << "nobody goes further than its end";
}

TEST(WallWalkWayTest, ItFindsHowFarSomebodyHasComeFromWhereHeIs) {
  auto const way = up_and_along();
  auto const beside = way.nearest({.x = 5.5F, .y = 2.0F, .z = 0.4F});
  EXPECT_NEAR(beside.along, 6.5F, 1.0e-4F);
  EXPECT_NEAR(beside.off, 0.4F, 1.0e-4F);
  // Under the walk he is far from it, however near it looks from above.
  EXPECT_GT(way.nearest({.x = 10.0F}).off, 2.0F);
  // Up on the boards he goes to the walk, not through the air to a step.
  auto const beyond = way.nearest({.x = 6.0F, .y = 4.0F}, way.walk());
  EXPECT_FLOAT_EQ(beyond.along, 10.0F);
  EXPECT_FLOAT_EQ(beyond.off, 2.0F);
}

TEST(WallWalkWayTest, WhatNobodyNeedsAnyMoreIsTakenAwayAtEitherEnd) {
  auto way = up_and_along();
  way.keep(way.walk().from, 12.0F);
  EXPECT_FLOAT_EQ(way.length(), 2.0F);
  EXPECT_FLOAT_EQ(way.walk().from, 0.0F);
  EXPECT_FLOAT_EQ(way.spots().front().x, 8.0F);
  EXPECT_FLOAT_EQ(way.spots().back().x, 10.0F);

  auto const as_it_was = way.spots();
  way.keep(0.0F, way.length());
  EXPECT_EQ(way.spots(), as_it_was);
}

TEST(WallWalkWayTest, AStairIsTakenByWhoeverIsOnIt) {
  std::vector<PlanarPoint> const taken{{.x = 3.0F, .z = 1.0F}};
  EXPECT_GT(WW::wait_at({.x = 3.1F, .z = 1.0F}, taken), 0.0F);
  EXPECT_FLOAT_EQ(WW::wait_at({.x = 8.0F, .z = 1.0F}, taken), 0.0F);
}

TEST(WallWalkGeometryTest, AnOrderOntoAWallCoversTheWalkButNotTheFieldOutside) {
  WW::Inward const inward{.x = 0, .z = 1};
  EXPECT_TRUE(WW::is_wall_walk_order({}, inward, {.x = 0.9F, .z = WW::k_deck_lane}));
  EXPECT_TRUE(WW::is_wall_walk_order({}, inward, {.x = -0.3F, .z = 0.1F}));
  EXPECT_FALSE(WW::is_wall_walk_order({}, inward, {.x = 0.0F, .z = -1.2F}));
  EXPECT_FALSE(WW::is_wall_walk_order({}, inward, {.x = 0.0F, .z = 2.0F}));
  EXPECT_FALSE(WW::is_wall_walk_order({}, inward, {.x = 1.6F, .z = WW::k_deck_lane}));
}
