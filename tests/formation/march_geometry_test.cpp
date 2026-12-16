#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <optional>
#include <set>
#include <vector>

#include "formation/march_geometry.h"
#include "util/planar_math.h"

namespace {

using namespace Game::Formation::March;

constexpr float k_speed = 2.0F;
constexpr float k_tick = 1.0F / 30.0F;

// Two ranks of four companies, three metres apart.
auto block() -> std::vector<QVector3D> {
  std::vector<QVector3D> offsets;
  for (int rank = 0; rank < 2; ++rank) {
    for (int file = 0; file < 4; ++file) {
      offsets.emplace_back(static_cast<float>(file) * 3.0F - 4.5F,
                           0.0F,
                           1.5F - static_cast<float>(rank) * 3.0F);
    }
  }
  return offsets;
}

auto standing_in(const Frame& frame,
                 const std::vector<QVector3D>& offsets) -> std::vector<QVector3D> {
  std::vector<QVector3D> troops;
  for (const auto& offset : offsets) {
    troops.push_back(frame.place(offset));
  }
  return troops;
}

auto distance(const QVector3D& a, const QVector3D& b) -> float {
  return std::hypot(a.x() - b.x(), a.z() - b.z());
}

struct Journey {
  float seconds{0.0F};
  float closest{std::numeric_limits<float>::max()};
  std::vector<QVector3D> troops;
  Course course;
};

// Plays the march out with troops that walk straight for their places.
auto march(std::vector<QVector3D> troops,
           const std::vector<QVector3D>& offsets,
           const Muster& mustered,
           Course course) -> Journey {
  constexpr float k_lead = 1.0F;
  Journey journey;
  course.frame = mustered.frame;
  for (int tick = 0; tick < 30 * 120; ++tick) {
    Motion const way = route_ahead(course.frame.anchor, course.route);
    Readiness ready{.slowest = k_speed,
                    .turn_left = Game::Systems::signed_yaw_delta(course.frame.facing,
                                                                 course.goal_facing)};
    for (std::size_t i = 0; i < troops.size(); ++i) {
      auto const& offset = offsets[mustered.place_of[i]];
      auto const place = waiting_place(
          course.frame.place(offset), troops[i], way.heading, waiting_room(course));
      ready.worst_lag = std::max(ready.worst_lag, distance(place, troops[i]));
      ready.seconds_per_radian =
          std::max(ready.seconds_per_radian, offset.length() / k_speed);
    }
    if (way.remaining < 0.05F && std::abs(ready.turn_left) < 0.2F &&
        ready.worst_lag < 0.2F) {
      break;
    }
    Motion const motion = with_pace(way, ready);
    Course const ahead = after(course, motion, k_lead);
    float const room = waiting_room(ahead);
    for (std::size_t i = 0; i < troops.size(); ++i) {
      QVector3D const target =
          waiting_place(ahead.frame.place(offsets[mustered.place_of[i]]),
                        troops[i],
                        motion.heading,
                        room);
      QVector3D const step = target - troops[i];
      float const pace = std::min(k_speed, step.length() / k_lead);
      troops[i] += step.normalized() * pace * k_tick;
    }
    for (std::size_t i = 0; i < troops.size(); ++i) {
      for (std::size_t j = i + 1; j < troops.size(); ++j) {
        journey.closest = std::min(journey.closest, distance(troops[i], troops[j]));
      }
    }
    course = after(course, motion, k_tick);
    journey.seconds += k_tick;
  }
  journey.troops = std::move(troops);
  journey.course = std::move(course);
  return journey;
}

auto is_permutation_of_places(const std::vector<std::size_t>& places) -> bool {
  std::set<std::size_t> const seen(places.begin(), places.end());
  return seen.size() == places.size() && *seen.rbegin() == places.size() - 1U;
}

} // namespace

TEST(MarchGeometryTest, AFormedArmyMovingAheadKeepsEveryTroopInItsPlace) {
  auto const offsets = block();
  Frame const now{QVector3D(3.0F, 0.0F, 4.0F), 0.0F};
  auto const mustered = muster({.troops = standing_in(now, offsets),
                                .offsets = offsets,
                                .kinds = std::vector<std::uint64_t>(offsets.size(), 1U),
                                .goal_facing = 0.0F,
                                .facing_now = 0.0F});

  EXPECT_LT(distance(mustered.frame.anchor, now.anchor), 0.01F);
  EXPECT_FLOAT_EQ(mustered.frame.facing, 0.0F);
  for (std::size_t i = 0; i < offsets.size(); ++i) {
    EXPECT_EQ(mustered.place_of[i], i) << "troop " << i << " was moved for nothing";
  }
}

TEST(MarchGeometryTest, TurningAboutFacesTheRanksRoundInsteadOfWheelingTheArmy) {
  auto const offsets = block();
  Frame const now{QVector3D(), 0.0F};
  auto const mustered = muster({.troops = standing_in(now, offsets),
                                .offsets = offsets,
                                .kinds = std::vector<std::uint64_t>(offsets.size(), 1U),
                                .goal_facing = 180.0F,
                                .facing_now = 0.0F});

  EXPECT_NEAR(std::abs(Game::Systems::signed_yaw_delta(mustered.frame.facing, 180.0F)),
              0.0F,
              0.01F);
  auto const troops = standing_in(now, offsets);
  for (std::size_t i = 0; i < troops.size(); ++i) {
    EXPECT_LT(distance(troops[i], mustered.frame.place(offsets[mustered.place_of[i]])),
              0.05F)
        << "troop " << i << " has to cross the army to turn it about";
  }
}

TEST(MarchGeometryTest, EveryPlaceGoesToATroopOfItsOwnKind) {
  auto const offsets = block();
  std::vector<std::uint64_t> const kinds{1, 1, 1, 1, 2, 2, 2, 2};
  std::vector<QVector3D> troops;
  for (std::size_t i = 0; i < offsets.size(); ++i) {
    troops.emplace_back(static_cast<float>((i * 5U) % 8U) * 4.0F, 0.0F, -20.0F);
  }
  auto const mustered = muster(
      {.troops = troops, .offsets = offsets, .kinds = kinds, .goal_facing = 0.0F});

  ASSERT_TRUE(is_permutation_of_places(mustered.place_of));
  for (std::size_t i = 0; i < kinds.size(); ++i) {
    EXPECT_EQ(kinds[mustered.place_of[i]], kinds[i]);
  }
}

TEST(MarchGeometryTest, AChosenOrderIsKept) {
  auto const offsets = block();
  std::vector<QVector3D> troops(offsets.rbegin(), offsets.rend());
  auto const mustered = muster({.troops = troops,
                                .offsets = offsets,
                                .kinds = std::vector<std::uint64_t>(offsets.size(), 1U),
                                .keep_order = true});
  for (std::size_t i = 0; i < offsets.size(); ++i) {
    EXPECT_EQ(mustered.place_of[i], i);
  }
}

TEST(MarchGeometryTest, AWheelOnTheMarchNeverBringsTroopsTogether) {
  auto const offsets = block();
  Frame const now{QVector3D(), 0.0F};
  auto const troops = standing_in(now, offsets);
  auto const mustered = muster({.troops = troops,
                                .offsets = offsets,
                                .kinds = std::vector<std::uint64_t>(offsets.size(), 1U),
                                .goal_facing = 90.0F,
                                .facing_now = 0.0F});
  QVector3D const goal(40.0F, 0.0F, 0.0F);
  auto const journey =
      march(troops, offsets, mustered, {.route = {goal}, .goal_facing = 90.0F});

  EXPECT_GT(journey.closest, 2.7F) << "companies closed up on one another in the wheel";
  EXPECT_LT(journey.seconds, 40.0F);
  EXPECT_LT(distance(journey.course.frame.anchor, goal), 0.1F);
  for (std::size_t i = 0; i < offsets.size(); ++i) {
    EXPECT_LT(distance(journey.troops[i],
                       journey.course.frame.place(offsets[mustered.place_of[i]])),
              0.25F);
  }
}

TEST(MarchGeometryTest, AnAnchorTurnsEveryCornerOfItsRoute) {
  std::vector<QVector3D> const route{{10.0F, 0.0F, 0.0F}, {10.0F, 0.0F, 10.0F}};
  Course course{.route = route};
  Motion const motion = route_ahead(course.frame.anchor, course.route);
  EXPECT_FLOAT_EQ(motion.remaining, 20.0F);
  EXPECT_FLOAT_EQ(motion.heading.x(), 1.0F);

  course = after(course, {.heading = motion.heading, .speed = 2.0F}, 6.0F);
  ASSERT_EQ(course.route.size(), 1U);
  EXPECT_FLOAT_EQ(course.frame.anchor.x(), 10.0F);
  EXPECT_FLOAT_EQ(course.frame.anchor.z(), 2.0F);

  course = after(course, {.heading = motion.heading, .speed = 2.0F}, 60.0F);
  EXPECT_TRUE(course.route.empty()) << "a finished march has no route left";
  EXPECT_FLOAT_EQ(course.frame.anchor.z(), 10.0F) << "the anchor overshot its goal";
}

TEST(MarchGeometryTest, TheShapeWaitsForTheTroopFurthestBehind) {
  Motion const way{.heading = {0.0F, 0.0F, 1.0F}, .remaining = 50.0F};
  float const closed = with_pace(way, {.slowest = 2.0F, .worst_lag = 1.0F}).speed;
  float const straggling = with_pace(way, {.slowest = 2.0F, .worst_lag = 9.0F}).speed;
  float const scattered = with_pace(way, {.slowest = 2.0F, .worst_lag = 60.0F}).speed;

  EXPECT_LT(closed, 2.0F) << "a troop behind needs speed in hand to close up";
  EXPECT_LT(straggling, closed);
  EXPECT_LT(scattered, straggling);
  EXPECT_GT(scattered, 0.0F) << "an army always gets under way at once";
}

TEST(MarchGeometryTest, ATroopAheadOfItsPlaceWaitsInsteadOfWalkingBack) {
  QVector3D const heading(0.0F, 0.0F, 1.0F);
  QVector3D const place(0.0F, 0.0F, 10.0F);
  auto const waiting = waiting_place(place, {1.0F, 0.0F, 14.0F}, heading, 30.0F);
  EXPECT_FLOAT_EQ(waiting.z(), 14.0F);
  EXPECT_FLOAT_EQ(waiting.x(), 0.0F);

  auto const at_the_end = waiting_place(place, {1.0F, 0.0F, 14.0F}, heading, 0.0F);
  EXPECT_FLOAT_EQ(at_the_end.z(), 10.0F) << "nobody stays ahead of a shape at rest";
}
