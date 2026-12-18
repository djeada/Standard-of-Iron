#include <array>
#include <cmath>
#include <gtest/gtest.h>

#include "render/creature/wildlife/wildlife_gait.h"
#include "render/creature/wildlife/wildlife_rig.h"
#include "render/creature/wildlife/wolf_spec.h"

namespace {

using Render::Wildlife::RigPose;
using Render::Wildlife::WolfDrive;
using Render::Wildlife::WolfGait;

constexpr std::size_t k_bone_count = 18U;

[[nodiscard]] auto
bone_lengths(const RigPose& pose) -> std::array<float, k_bone_count> {
  std::array<float, k_bone_count> lengths{};
  std::size_t next = 0;
  lengths[next++] = (pose.poll - pose.withers).length();
  lengths[next++] = (pose.muzzle - pose.poll).length();
  lengths[next++] = (pose.ear_tip_l - pose.ear_base_l).length();
  lengths[next++] = (pose.ear_tip_r - pose.ear_base_r).length();
  lengths[next++] = (pose.tail_mid - pose.tail_base).length();
  lengths[next++] = (pose.tail_tip - pose.tail_mid).length();
  for (const auto& leg : pose.legs) {
    lengths[next++] = (leg.knee - leg.shoulder).length();
    lengths[next++] = (leg.foot - leg.knee).length();
    lengths[next++] = (leg.toe - leg.foot).length();
  }
  return lengths;
}

[[nodiscard]] auto rest_pose() -> RigPose {
  WolfDrive drive;
  return Render::Wildlife::wolf_pose(drive);
}

constexpr float k_tolerance = 0.02F;

void expect_rig_holds(const WolfDrive& drive, const char* what) {
  const auto rest = bone_lengths(rest_pose());
  const auto live = bone_lengths(Render::Wildlife::wolf_pose(drive));
  static constexpr std::array<const char*, k_bone_count> k_names{"neck (withers->poll)",
                                                                 "head (poll->muzzle)",
                                                                 "left ear",
                                                                 "right ear",
                                                                 "tail base",
                                                                 "tail tip",
                                                                 "leg 0 upper",
                                                                 "leg 0 lower",
                                                                 "leg 0 paw",
                                                                 "leg 1 upper",
                                                                 "leg 1 lower",
                                                                 "leg 1 paw",
                                                                 "leg 2 upper",
                                                                 "leg 2 lower",
                                                                 "leg 2 paw",
                                                                 "leg 3 upper",
                                                                 "leg 3 lower",
                                                                 "leg 3 paw"};
  for (std::size_t i = 0; i < rest.size(); ++i) {
    if (rest[i] < 1.0e-4F) {
      continue;
    }
    const float ratio = live[i] / rest[i];
    EXPECT_NEAR(ratio, 1.0F, k_tolerance)
        << what << ": " << k_names[i] << " is " << ratio << "x its rest length";
  }
}

} // namespace

TEST(WolfRigIntegrityTest, BonesHoldThroughTheRunCycle) {
  for (int step = 0; step <= 32; ++step) {
    WolfDrive drive;
    drive.stride_phase = static_cast<float>(step) / 32.0F;
    drive.speed_ratio = 1.0F;
    drive.gait = WolfGait::Run;
    expect_rig_holds(drive, "full-speed run");
  }
}

TEST(WolfRigIntegrityTest, EarsFollowTheStrideAndReturnToTheirStartingPose) {
  WolfDrive drive;
  drive.gait = WolfGait::Run;
  drive.speed_ratio = 1.0F;
  auto ear = [&](float phase) {
    drive.stride_phase = phase;
    auto const pose = Render::Wildlife::wolf_pose(drive);
    return pose.ear_tip_l - pose.ear_base_l;
  };
  auto const start = ear(0.0F);
  auto const middle = ear(0.25F);
  auto const end = ear(1.0F);
  EXPECT_NEAR(start.length(), middle.length(), 1.e-5F);
  EXPECT_GT((start - middle).length(), 0.005F);
  EXPECT_LT((start - end).length(), 1.e-5F);
}

TEST(WolfRigIntegrityTest, BonesHoldWhileLungingWithOpenJaw) {
  for (int step = 0; step <= 16; ++step) {
    WolfDrive drive;
    drive.stride_phase = static_cast<float>(step) / 16.0F;
    drive.lunge = 1.0F;
    drive.jaw_open = 1.0F;
    expect_rig_holds(drive, "lunge");
  }
}

TEST(WolfRigIntegrityTest, BonesHoldThroughTheDeathCollapse) {
  for (int step = 0; step <= 40; ++step) {
    WolfDrive drive;
    drive.collapse = static_cast<float>(step) / 40.0F;
    drive.stride_phase = 0.37F;
    drive.speed_ratio = 0.6F;
    expect_rig_holds(drive, "death collapse");
  }
}

TEST(WolfRigIntegrityTest, BonesHoldAcrossCollapseAndStride) {
  for (int collapse = 0; collapse <= 20; ++collapse) {
    for (int step = 0; step <= 12; ++step) {
      WolfDrive drive;
      drive.collapse = static_cast<float>(collapse) / 20.0F;
      drive.stride_phase = static_cast<float>(step) / 12.0F;
      drive.speed_ratio = 0.8F;
      expect_rig_holds(drive, "collapse while running");
    }
  }
}

TEST(WolfRigIntegrityTest, SwingMeetsStanceWithoutAStopOrVelocitySnap) {
  using namespace Render::Wildlife;
  auto const rest = make_leg_rest({0.0F, 0.8F, 0.0F},
                                  {0.0F, 0.4F, 0.3F},
                                  {0.0F, 0.05F, 0.0F},
                                  {0.0F, 0.0F, 0.0F},
                                  0.0F);
  GaitPlan const plan{0.2F, 0.62F, 0.06F, 0.0F};
  auto toe = [&](float phase) {
    LegJoints leg;
    solve_leg(rest, plan, phase, 1.0F, leg);
    return leg.toe;
  };
  constexpr float step = 0.0001F;
  for (float boundary : {0.0F, plan.stance_duty}) {
    auto const incoming = (toe(boundary) - toe(boundary - step)) / step;
    auto const outgoing = (toe(boundary + step) - toe(boundary)) / step;
    EXPECT_LT((incoming - outgoing).length(), 0.01F);
    EXPECT_LT(incoming.z(), -0.2F);
    EXPECT_NEAR(toe(boundary).y(), 0.0F, 1.0e-5F);
  }
}
