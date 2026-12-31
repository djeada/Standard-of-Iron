#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>

#include "app/commander/commander_finale.h"

using App::Core::CommanderFinale;

namespace {

const QVector3D k_ground(10.0F, 2.0F, -4.0F);

const QVector3D k_eye(10.9F, 4.4F, -7.3F);
const QVector3D k_target(9.6F, 2.9F, 1.6F);

auto planar_distance(const QVector3D& a, const QVector3D& b) -> float {
  return std::hypot(a.x() - b.x(), a.z() - b.z());
}

} // namespace

TEST(CommanderFinale, NothingRunsUntilItIsBegun) {
  CommanderFinale finale;
  EXPECT_FALSE(finale.active());
  EXPECT_FALSE(finale.expired());
  finale.advance(10.0F);
  EXPECT_FALSE(finale.active());
  EXPECT_FALSE(finale.take_hand_back());
}

TEST(CommanderFinale, ADeathHoldsTheImpactThenReturnsToFullSpeed) {
  CommanderFinale finale;
  EXPECT_FLOAT_EQ(finale.time_scale(), 1.0F);
  finale.begin(CommanderFinale::Kind::Fallen, k_ground, 1.0F, k_eye, k_target);
  float last = finale.time_scale();
  EXPECT_LT(last, CommanderFinale::k_time_scale);
  for (int step = 0; step < 61; ++step) {
    finale.advance(CommanderFinale::k_duration_seconds / 60.0F);
    EXPECT_GE(finale.time_scale(), last - 1.0e-5F);
    EXPECT_LE(finale.time_scale(), 1.0F);
    last = finale.time_scale();
  }
  EXPECT_FLOAT_EQ(last, 1.0F);
  finale.begin(CommanderFinale::Kind::Victory, k_ground, 1.0F, k_eye, k_target);
  EXPECT_FLOAT_EQ(finale.time_scale(), CommanderFinale::k_time_scale);
  finale.end();
  EXPECT_FLOAT_EQ(finale.time_scale(), 1.0F);
}

TEST(CommanderFinale, TheTakeOverStartsFromThePlayersOwnView) {
  CommanderFinale finale;
  finale.begin(CommanderFinale::Kind::Fallen, k_ground, 1.0F, k_eye, k_target);
  auto const pose = finale.pose();
  EXPECT_LT((pose.eye - k_eye).length(), 1.0e-3F)
      << "the first frame of the beat must be the frame the player was looking at";
  EXPECT_LT((pose.target - k_target).length(), 1.0e-3F);
}

TEST(CommanderFinale, TheLensDrawsBackRisesAndSettlesOnTheCommander) {
  CommanderFinale finale;
  finale.begin(CommanderFinale::Kind::Fallen, k_ground, 1.0F, k_eye, k_target);
  float const start_radius = planar_distance(k_eye, k_ground);
  finale.advance(CommanderFinale::k_duration_seconds);
  auto const pose = finale.pose();

  EXPECT_GT(planar_distance(pose.eye, k_ground), start_radius * 1.3F);
  EXPECT_GT(pose.eye.y(), k_eye.y() + 1.0F);
  EXPECT_LT(planar_distance(pose.target, k_ground), 0.05F)
      << "the last frame looks at the man, not at where the player was aiming";
  EXPECT_LT(pose.target.y(), k_ground.y() + 0.8F)
      << "a fallen commander lies on the ground; the lens looks down at him";
}

TEST(CommanderFinale, AStandingCommanderIsFramedAtChestHeight) {
  CommanderFinale finale;
  finale.begin(CommanderFinale::Kind::Victory, k_ground, 1.0F, k_eye, k_target);
  finale.advance(CommanderFinale::k_duration_seconds);
  EXPECT_GT(finale.pose().target.y(), k_ground.y() + 1.0F);
}

TEST(CommanderFinale, ASmallerManGetsTheSamePictureFromCloser) {
  constexpr float k_scale = 0.62F;
  CommanderFinale tall;
  CommanderFinale small;
  tall.begin(CommanderFinale::Kind::Victory, k_ground, 1.0F, k_eye, k_target);
  small.begin(CommanderFinale::Kind::Victory,
              k_ground,
              k_scale,
              k_ground + ((k_eye - k_ground) * k_scale),
              k_ground + ((k_target - k_ground) * k_scale));
  for (float const seconds : {0.0F, 1.0F, 2.4F}) {
    tall.advance(seconds);
    small.advance(seconds);
    EXPECT_LT((small.pose().eye - k_ground - ((tall.pose().eye - k_ground) * k_scale))
                  .length(),
              1.0e-3F);
    EXPECT_LT(
        (small.pose().target - k_ground - ((tall.pose().target - k_ground) * k_scale))
            .length(),
        1.0e-3F);
  }
}

TEST(CommanderFinale, TheTurnIsContinuousAtAnyFrameRate) {
  for (float const frame_rate : {24.0F, 60.0F, 165.0F}) {
    CommanderFinale finale;
    finale.begin(CommanderFinale::Kind::Fallen, k_ground, 1.0F, k_eye, k_target);
    float const dt = 1.0F / frame_rate;
    QVector3D previous = finale.pose().eye;
    float fastest = 0.0F;
    while (!finale.expired()) {
      finale.advance(dt);
      QVector3D const eye = finale.pose().eye;
      fastest = std::max(fastest, (eye - previous).length() / dt);
      previous = eye;
    }
    EXPECT_LT(fastest, 4.5F) << "the lens moved at " << fastest << " m/s at "
                             << frame_rate << " fps; that reads as a cut";
  }
}

TEST(CommanderFinale, TheSameElapsedTimeGivesTheSamePoseHoweverItWasStepped) {
  CommanderFinale coarse;
  CommanderFinale fine;
  coarse.begin(CommanderFinale::Kind::Victory, k_ground, 1.0F, k_eye, k_target);
  fine.begin(CommanderFinale::Kind::Victory, k_ground, 1.0F, k_eye, k_target);
  coarse.advance(1.5F);
  for (int step = 0; step < 150; ++step) {
    fine.advance(0.01F);
  }
  EXPECT_LT((coarse.pose().eye - fine.pose().eye).length(), 1.0e-2F);
}

TEST(CommanderFinale, ItHandsBackExactlyOnceAndOnlyWhenItHasRunItsCourse) {
  CommanderFinale finale;
  finale.begin(CommanderFinale::Kind::Defeat, k_ground, 1.0F, k_eye, k_target);
  finale.advance(CommanderFinale::k_duration_seconds * 0.5F);
  EXPECT_FALSE(finale.take_hand_back());
  finale.advance(CommanderFinale::k_duration_seconds);
  EXPECT_TRUE(finale.expired());
  EXPECT_TRUE(finale.take_hand_back());
  EXPECT_FALSE(finale.take_hand_back())
      << "a second hand-back would leave commander mode twice";
  EXPECT_TRUE(finale.active()) << "it stays up until the view model ends it";
  finale.end();
  EXPECT_FALSE(finale.active());
}

TEST(CommanderFinale, ALensStraightAboveTheCommanderStillGetsAnOrbit) {
  CommanderFinale finale;
  finale.begin(CommanderFinale::Kind::Fallen,
               k_ground,
               1.0F,
               k_ground + QVector3D(0.0F, 6.0F, 0.0F),
               k_ground);
  finale.advance(CommanderFinale::k_duration_seconds);
  auto const pose = finale.pose();
  EXPECT_TRUE(std::isfinite(pose.eye.x()) && std::isfinite(pose.eye.z()));
  EXPECT_GT(planar_distance(pose.eye, k_ground), 2.0F)
      << "a view looking straight down has to open out, not spin on the spot";
}

using App::Core::CommanderEntryDive;
using App::Core::CommanderEntryShot;

TEST(CommanderEntryDive, TheDropStartsOnTheArmyViewAndEndsOnTheChaseCamera) {
  const QVector3D army_eye(40.0F, 55.0F, -30.0F);
  const QVector3D army_target(12.0F, 0.0F, 6.0F);
  const CommanderEntryShot chase{.eye = k_eye, .target = k_target, .fov = 60.0F};

  CommanderEntryDive dive;
  EXPECT_LT((dive.blend(chase).eye - chase.eye).length(), 1.0e-4F)
      << "with no dive running the chase camera is shown as it is";

  dive.begin({.eye = army_eye, .target = army_target, .fov = 45.0F});
  ASSERT_TRUE(dive.active());
  EXPECT_LT((dive.blend(chase).eye - army_eye).length(), 1.0e-3F)
      << "the first frame after taking control is the frame the player was on";
  EXPECT_FLOAT_EQ(dive.blend(chase).fov, 45.0F)
      << "a wider lens at once would make the whole army jump away";

  float previous = (dive.blend(chase).eye - chase.eye).length();
  float previous_fov = dive.blend(chase).fov;
  for (int frame = 0; frame < 30 && dive.active(); ++frame) {
    dive.advance(1.0F / 60.0F);
    float const remaining = (dive.blend(chase).eye - chase.eye).length();
    EXPECT_LE(remaining, previous + 1.0e-3F) << "the lens never backs away again";
    previous = remaining;
    float const fov = dive.blend(chase).fov;
    EXPECT_GE(fov, previous_fov);
    EXPECT_LT(fov - previous_fov, 2.0F)
        << "the lens opens during the drop, not at once";
    previous_fov = fov;
  }
  dive.advance(1.0F);
  EXPECT_FALSE(dive.active());
  EXPECT_LT((dive.blend(chase).eye - chase.eye).length(), 1.0e-4F);
  EXPECT_LT((dive.blend(chase).target - chase.target).length(), 1.0e-4F);
  EXPECT_FLOAT_EQ(dive.blend(chase).fov, chase.fov);
}

TEST(CommanderEntryDive, MostOfTheDropIsOverInTheFirstHalf) {
  const QVector3D army_eye(0.0F, 60.0F, 0.0F);
  const CommanderEntryShot chase{.eye = QVector3D(0.0F, 0.0F, 0.0F),
                                 .target = QVector3D(0.0F, 0.0F, 5.0F),
                                 .fov = 60.0F};
  CommanderEntryDive dive;
  dive.begin({.eye = army_eye, .target = QVector3D(0.0F, 0.0F, 0.0F), .fov = 45.0F});
  dive.advance(CommanderEntryDive::k_duration_seconds * 0.5F);
  EXPECT_LT(dive.blend(chase).eye.y(), 60.0F * 0.2F)
      << "the lens must be close to the shoulder while the player is already "
         "steering, not still falling";
}

TEST(CommanderFinale, AfterHisFallTheShotGoesOverToWhatHisEnemiesDo) {
  CommanderFinale finale;
  finale.begin(CommanderFinale::Kind::Fallen, k_ground, 1.0F, k_eye, k_target);
  App::Core::CommanderFinalePose const scene{.eye = {20.0F, 6.0F, 10.0F},
                                             .target = {26.0F, 4.0F, 14.0F}};
  QVector3D last = finale.pose().eye;
  float const step = 1.0F / 60.0F;
  float seconds = 0.0F;
  for (; !finale.expired() && seconds < 60.0F; seconds += step) {
    finale.look_over_to(scene, step);
    finale.advance(step);
    QVector3D const eye = finale.pose().eye;
    EXPECT_LT((eye - last).length(), 0.45F) << "the lens jumped at " << seconds;
    last = eye;
  }
  EXPECT_NEAR(seconds,
              CommanderFinale::k_duration_seconds +
                  CommanderFinale::k_aftermath_seconds,
              0.1F);
  EXPECT_LT((finale.pose().eye - scene.eye).length(), 1.0e-2F);
  EXPECT_LT((finale.pose().target - scene.target).length(), 1.0e-2F);
}
