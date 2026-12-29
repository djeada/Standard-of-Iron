#include <algorithm>
#include <cmath>
#include <cstddef>
#include <gtest/gtest.h>
#include <optional>
#include <random>
#include <ranges>
#include <vector>

#include "game/util/box_field.h"
#include "game/util/box_walk.h"
#include "game/util/turned_box.h"

namespace {

using Game::Systems::box_facing;
using Game::Systems::BoxField;
using Game::Systems::clear_place;
using Game::Systems::deepest_overlap;
using Game::Systems::first_blockage;
using Game::Systems::joined_end_to_end;
using Game::Systems::planar_length;
using Game::Systems::PlanarPoint;
using Game::Systems::side_step;
using Game::Systems::TurnedBox;
using Game::Systems::way_round;

constexpr float k_berth = 0.25F;

auto anywhere = [](PlanarPoint) {
  return true;
};

auto same_ground(const TurnedBox& one, const TurnedBox& other) -> bool {
  for (float const across : {-1.0F, 1.0F}) {
    for (float const along : {-1.0F, 1.0F}) {
      auto const corner =
          one.world({.x = one.half_x * across, .z = one.half_z * along});
      if (std::abs(other.distance_to(corner)) > 1.0e-3F) {
        return false;
      }
    }
  }
  return std::abs(one.half_x * one.half_z - other.half_x * other.half_z) < 1.0e-3F;
}

} // namespace

TEST(TurnedBox, KnowsTheGroundItCoversHoweverItIsTurned) {
  for (float const yaw : {0.0F, 30.0F, 90.0F, 200.0F}) {
    auto const box = box_facing({.x = 3.0F, .z = -2.0F}, yaw, 0.5F, 2.0F);
    auto const ahead = box.world({.x = 0.0F, .z = 2.5F});
    auto const heading = Game::Systems::direction_from_yaw_degrees(yaw);
    EXPECT_NEAR(ahead.x, 3.0F + heading.x * 2.5F, 1.0e-4F) << "facing " << yaw;
    EXPECT_NEAR(ahead.z, -2.0F + heading.z * 2.5F, 1.0e-4F) << "facing " << yaw;
    EXPECT_NEAR(box.distance_to(ahead), 0.5F, 1.0e-4F) << "facing " << yaw;
    EXPECT_FALSE(box.holds(ahead)) << "facing " << yaw;
    EXPECT_TRUE(box.holds(ahead, 0.6F)) << "facing " << yaw;
    EXPECT_NEAR(box.distance_to({.x = 3.0F, .z = -2.0F}), -0.5F, 1.0e-4F)
        << "facing " << yaw << ": in the middle he is as deep as it is narrow";
  }
}

TEST(BoxField, AWallOfManyPiecesIsOneBox) {
  for (float const yaw : {0.0F, 37.0F, 90.0F, 135.0F}) {
    auto const run = box_facing({.x = 10.0F, .z = 4.0F}, yaw, 0.6F, 6.0F);
    std::vector<TurnedBox> pieces;
    for (int piece : {4, 0, 5, 2, 1, 3}) {
      auto const middle =
          run.world({.x = 0.0F, .z = -5.0F + 2.0F * static_cast<float>(piece)});
      // Every other piece was laid from the other end.
      pieces.push_back(
          box_facing(middle, yaw + (piece % 2 == 0 ? 180.0F : 0.0F), 0.6F, 1.0F));
    }
    // One that stands apart, and one across the end of the wall.
    auto const apart = box_facing(run.world({.x = 0.0F, .z = 9.0F}), yaw, 0.6F, 1.0F);
    auto const across = box_facing(run.world({.x = 0.0F, .z = -7.0F}), yaw, 2.0F, 1.0F);
    pieces.push_back(apart);
    pieces.push_back(across);

    auto const joined = joined_end_to_end(pieces);
    ASSERT_EQ(joined.size(), 3U) << "facing " << yaw;
    for (auto const& expected : {run, apart, across}) {
      EXPECT_TRUE(std::ranges::any_of(
          joined, [&](const TurnedBox& box) { return same_ground(expected, box); }))
          << "facing " << yaw;
    }
  }
}

TEST(BoxField, FindsWhatStandsNearAndNothingElse) {
  std::mt19937 dice(20261224U);
  std::uniform_real_distribution<float> place(-60.0F, 60.0F);
  std::uniform_real_distribution<float> size(0.1F, 6.0F);
  std::uniform_real_distribution<float> turn(0.0F, 360.0F);
  std::vector<TurnedBox> boxes;
  for (int i = 0; i < 400; ++i) {
    boxes.push_back(box_facing(
        {.x = place(dice), .z = place(dice)}, turn(dice), size(dice), size(dice)));
  }
  BoxField field;
  std::vector<TurnedBox> near;
  field.gather_near({}, 10.0F, near);
  EXPECT_TRUE(near.empty()) << "nothing stands on empty ground";

  field.build(boxes, 8.0F);
  for (int look = 0; look < 200; ++look) {
    PlanarPoint const at{.x = place(dice) * 1.3F, .z = place(dice) * 1.3F};
    float const reach = size(dice) * 2.0F;
    std::vector<std::size_t> expected;
    for (std::size_t i = 0; i < boxes.size(); ++i) {
      if (boxes[i].distance_to(at) < reach) {
        expected.push_back(i);
      }
    }
    near.clear();
    field.gather_near(at, reach, near);
    ASSERT_EQ(near.size(), expected.size());
    for (std::size_t i = 0; i < near.size(); ++i) {
      EXPECT_FLOAT_EQ(near[i].center_x, boxes[expected[i]].center_x)
          << "each once, in the order they were given";
    }
    std::size_t looks = 0;
    field.for_each_near(at, reach, [&looks](std::size_t) { ++looks; });
    EXPECT_EQ(looks, expected.size()) << "a long box is met in one of its cells only";
  }
  // Two stones a day's march apart do not cost a map full of cells.
  field.build(
      {{.half_x = 1.0F, .half_z = 1.0F},
       {.center_x = 2.0e6F, .center_z = 2.0e6F, .half_x = 1.0F, .half_z = 1.0F}},
      8.0F);
  near.clear();
  field.gather_near({.x = 2.0e6F, .z = 2.0e6F}, 5.0F, near);
  EXPECT_EQ(near.size(), 1U);
}

TEST(BoxWalk, AManWithoutRoomIsSentToTheNearestPlaceThatHasIt) {
  auto const two_boxes = [](float apart) {
    return std::vector<TurnedBox>{
        box_facing({.x = 0.0F, .z = 0.0F}, 25.0F, 0.5F, 1.5F),
        box_facing({.x = apart, .z = 0.0F}, 25.0F, 0.5F, 1.5F)};
  };
  PlanarPoint const his_slot{.x = 0.6F, .z = 0.2F};
  auto const wide = two_boxes(1.8F);
  EXPECT_FALSE(clear_place(wide, {.x = 6.0F, .z = 0.0F}, k_berth).has_value());
  auto const between = clear_place(wide, his_slot, k_berth);
  ASSERT_TRUE(between.has_value());
  EXPECT_LE(deepest_overlap(wide, *between, k_berth), 1.0e-3F);
  EXPECT_LT(planar_length(*between - his_slot), 1.0F);

  auto const narrow = two_boxes(1.6F);
  auto const squeezed = clear_place(narrow, his_slot, k_berth);
  ASSERT_TRUE(squeezed.has_value());
  EXPECT_LT(deepest_overlap(narrow, *squeezed, k_berth), 0.1F);
  EXPECT_LT(planar_length(clear_place(narrow, *squeezed, k_berth).value_or(*squeezed) -
                          *squeezed),
            1.0e-3F)
      << "where there is no room for him he is not thrown to and fro";
}

TEST(BoxWalk, SweepsTheBodyAcrossThinTurnedWallsAndRoundTheirCorners) {
  for (float const yaw : {0.0F, 37.0F, 90.0F, 185.0F}) {
    auto const box = box_facing({.x = 5.0F, .z = -2.0F}, yaw, 0.1F, 1.0F);
    auto const open = [&](PlanarPoint from, PlanarPoint to) {
      return Game::Systems::open_disc_share(
          box, box.world(from), box.world(to), 0.5F);
    };
    EXPECT_NEAR(open({-2.0F, 0.0F}, {2.0F, 0.0F}), 0.35F, 1.0e-5F);
    // The corner is 0.3 m ahead and 0.4 m across at first contact.
    EXPECT_NEAR(open({-2.0F, 1.3F}, {2.0F, 1.3F}), 0.375F, 1.0e-5F);
    EXPECT_FLOAT_EQ(open({-0.8F, 1.25F}, {-0.3F, 1.75F}), 1.0F);
    EXPECT_FLOAT_EQ(open({-0.5F, 0.0F}, {-1.0F, 0.0F}), 1.0F);
    EXPECT_FLOAT_EQ(open({-0.5F, 0.0F}, {1.0F, 0.0F}), 0.0F);
    EXPECT_FLOAT_EQ(open({0.6F, -0.5F}, {0.6F, 0.5F}), 1.0F);
  }
}

TEST(BoxWalk, SlidingAlongOneFaceStopsAtTheNext) {
  std::vector<TurnedBox> const walls{
      {.center_x = 1.0F, .half_x = 0.25F, .half_z = 4.0F},
      {.center_z = 2.0F, .half_x = 4.0F, .half_z = 0.25F}};
  auto const step = Game::Systems::slide_disc(walls, {}, {2.0F, 3.0F}, k_berth);
  EXPECT_GE(step.z, 1.49F);
  EXPECT_LE(deepest_overlap(walls, step, k_berth), 1.0e-4F);
}

TEST(BoxWalk, GoesRoundTheFirstBoxInHisWayByACornerHeMayUse) {
  std::vector<TurnedBox> const boxes{
      box_facing({.x = 0.0F, .z = 6.0F}, 0.0F, 2.0F, 0.5F),
      box_facing({.x = 0.0F, .z = 3.0F}, 0.0F, 1.0F, 0.5F)};
  PlanarPoint const from{.x = 0.2F, .z = 0.0F};
  PlanarPoint const to{.x = 0.2F, .z = 9.0F};
  EXPECT_EQ(first_blockage(boxes, from, to).box, &boxes[1]);

  auto const by_the_near_side = way_round(boxes, from, to, k_berth, 0.05F, anywhere);
  ASSERT_TRUE(by_the_near_side.has_value());
  EXPECT_NEAR(by_the_near_side->x, 1.3F, 1.0e-3F);

  auto const by_the_other =
      way_round(boxes, from, to, k_berth, 0.05F, [](PlanarPoint corner) {
        return corner.x < 0.0F;
      });
  ASSERT_TRUE(by_the_other.has_value());
  EXPECT_NEAR(by_the_other->x, -1.3F, 1.0e-3F);

  EXPECT_FALSE(way_round(boxes, from, {.x = 0.2F, .z = 3.0F}, k_berth, 0.05F, anywhere)
                   .has_value())
      << "nobody circles a box because his place lies in it";
  EXPECT_FALSE(way_round(boxes, from, {.x = 5.0F, .z = 0.0F}, k_berth, 0.05F, anywhere)
                   .has_value())
      << "an open way is walked straight";
}

TEST(BoxWalk, AFileLeansAsideBeforeTheBoxAndKeepsItsOrder) {
  std::vector<TurnedBox> const boxes{
      box_facing({.x = 0.0F, .z = 0.0F}, 0.0F, 0.6F, 0.6F)};
  PlanarPoint const heading{.x = 0.0F, .z = 1.5F};
  EXPECT_FLOAT_EQ(
      planar_length(side_step(boxes, {.x = 0.3F, .z = -4.0F}, heading, k_berth, 2.0F)),
      0.0F)
      << "it is still far off";
  float last = -1.0e9F;
  for (float file = -3.0F; file <= 3.0F; file += 0.5F) {
    PlanarPoint const at{.x = file, .z = 0.0F};
    float const beside = at.x + side_step(boxes, at, heading, k_berth, 2.0F).x;
    EXPECT_GT(beside, last) << "file " << file;
    EXPECT_GE(std::abs(beside), 0.6F + k_berth - 1.0e-3F) << "file " << file;
    last = beside;
  }
}
