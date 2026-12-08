#include <gtest/gtest.h>

#include "animation/rig/issue_weapons.h"
#include "animation/rig/mounted_seat.h"
#include "render/creature/horse/dimensions.h"
#include "render/creature/horse/horse_motion.h"
#include "render/creature/humanoid/runtime/mounted_swordsman_pose.h"
#include "render/equipment/weapons/spear_renderer.h"

namespace {

constexpr float k_tolerance = 1.0e-4F;

}

TEST(MountedSeatFrame, FrozenGameplayValuesMatchTheRig) {
  auto profile = Render::GL::make_horse_profile(0U, {}, {});
  auto mount = Render::GL::compute_mount_frame(profile);
  Render::GL::tune_mounted_swordsman_frame(profile.dims, mount);

  using namespace Animation::Rig::MountedSeat;

  EXPECT_NEAR(mount.seat_position.x(), position.x(), k_tolerance);
  EXPECT_NEAR(mount.seat_position.y(), position.y(), k_tolerance);
  EXPECT_NEAR(mount.seat_position.z(), position.z(), k_tolerance);

  EXPECT_NEAR(mount.seat_forward.x(), forward.x(), k_tolerance);
  EXPECT_NEAR(mount.seat_forward.y(), forward.y(), k_tolerance);
  EXPECT_NEAR(mount.seat_forward.z(), forward.z(), k_tolerance);

  EXPECT_NEAR(mount.seat_right.x(), right.x(), k_tolerance);
  EXPECT_NEAR(mount.seat_right.y(), right.y(), k_tolerance);
  EXPECT_NEAR(mount.seat_right.z(), right.z(), k_tolerance);

  EXPECT_NEAR(mount.seat_up.x(), up.x(), k_tolerance);
  EXPECT_NEAR(mount.seat_up.y(), up.y(), k_tolerance);
  EXPECT_NEAR(mount.seat_up.z(), up.z(), k_tolerance);
}

TEST(MountedSeatFrame, FrozenSpearReachMatchesTheRenderConfig) {
  Render::GL::SpearRenderConfig const config{};

  EXPECT_NEAR(config.spear_length,
              Animation::Rig::IssueWeapon::spear_shaft_length,
              k_tolerance);
  EXPECT_NEAR(config.spearhead_length,
              Animation::Rig::IssueWeapon::spear_head_length,
              k_tolerance);
  EXPECT_NEAR(config.spear_length + config.spearhead_length,
              Animation::Rig::IssueWeapon::spear_length,
              k_tolerance);
}
