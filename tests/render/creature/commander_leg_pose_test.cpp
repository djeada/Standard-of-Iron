#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <span>
#include <string>
#include <vector>

#include "animation/bpat/bpat_reader.h"
#include "animation/rig/humanoid_proportions.h"
#include "render/creature/bake/creature_bake_recipe.h"
#include "render/creature/humanoid/asset/humanoid_manifest.h"
#include "render/creature/humanoid/schema/blend_profile.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/schema/creature_runtime_manifest.h"

namespace {

using Render::Humanoid::BakeProfile;
using Render::Humanoid::HumanoidBone;

auto origin(const std::vector<QMatrix4x4>& palette, HumanoidBone bone) -> QVector3D {
  return palette[static_cast<std::size_t>(bone)].column(3).toVector3D();
}

struct LegOffset {
  float behind{0.0F};
  float sideways{0.0F};
};

auto leg_offset(const std::vector<QMatrix4x4>& palette, bool left) -> LegOffset {

  QVector3D const right(1.0F, 0.0F, 0.0F);
  QVector3D const forward(0.0F, 0.0F, 1.0F);
  QVector3D const hip = origin(palette, left ? HumanoidBone::HipL : HumanoidBone::HipR);
  QVector3D const knee =
      origin(palette, left ? HumanoidBone::KneeL : HumanoidBone::KneeR);
  QVector3D const foot =
      origin(palette, left ? HumanoidBone::FootL : HumanoidBone::FootR);
  QVector3D const line = foot - hip;
  float const t = std::clamp(QVector3D::dotProduct(knee - hip, line) /
                                 std::max(1.0e-6F, line.lengthSquared()),
                             0.0F,
                             1.0F);
  QVector3D const off = knee - (hip + line * t);
  return {.behind = -QVector3D::dotProduct(off, forward),
          .sideways = std::abs(QVector3D::dotProduct(off, right))};
}

// Undo a clip's baked whole-body turn so a check reads in the body's own frame:
// rpg_sword_spin pirouettes the whole palette, which would otherwise make a knee
// bent over the toes or a shield raised at the threat look turned away.
void unturn_body(const Render::Creature::BakeClipDescriptor& clip,
                 std::uint32_t frame,
                 std::vector<QMatrix4x4>& palette) {
  float const phase =
      (!clip.loops && clip.frame_count > 1U)
          ? static_cast<float>(frame) / static_cast<float>(clip.frame_count - 1U)
          : static_cast<float>(frame) / static_cast<float>(clip.frame_count);
  float const degrees = Render::Humanoid::baked_body_turn_degrees(clip.name, phase);
  if (degrees == 0.0F) {
    return;
  }
  QMatrix4x4 undo;
  undo.rotate(-degrees, 0.0F, 1.0F, 0.0F);
  for (auto& bone : palette) {
    bone = undo * bone;
  }
}

} // namespace

TEST(HumanoidLegPose, HeldPosesKeepBothSegmentsConnectedToTheRigHips) {
  using HP = Render::GL::HumanProportions;
  for (auto const profile : Render::Humanoid::humanoid_bake_profiles()) {
    auto const& recipe = Render::Humanoid::humanoid_bake_recipe(profile);
    for (std::size_t c = 0; c < recipe.clips.size(); ++c) {
      auto const& clip = recipe.clips[c];
      if (!clip.name.starts_with("hold")) {
        continue;
      }
      SCOPED_TRACE(std::string(clip.name));
      SCOPED_TRACE(static_cast<int>(profile));
      for (std::uint32_t f = 0; f < clip.frame_count; ++f) {
        SCOPED_TRACE(f);
        std::vector<QMatrix4x4> palette;
        recipe.bake_clip_frame(c, f, palette, nullptr);
        ASSERT_GE(palette.size(), Render::Humanoid::k_bone_count);
        for (bool const left : {true, false}) {
          auto const hip =
              origin(palette, left ? HumanoidBone::HipL : HumanoidBone::HipR);
          auto const knee =
              origin(palette, left ? HumanoidBone::KneeL : HumanoidBone::KneeR);
          auto const foot =
              origin(palette, left ? HumanoidBone::FootL : HumanoidBone::FootR);
          EXPECT_NEAR(
              (knee - hip).length(), HP::UPPER_LEG_LEN, HP::UPPER_LEG_LEN * 0.031F);
          EXPECT_NEAR(
              (foot - knee).length(), HP::LOWER_LEG_LEN, HP::LOWER_LEG_LEN * 0.031F);
        }
      }
    }
  }
}

TEST(CommanderLegPose, LungesBendTheKneesForwardOverTheToes) {
  constexpr float k_max_behind = 0.03F;
  constexpr float k_max_sideways = 0.16F;
  for (auto const profile : {BakeProfile::SwordReady, BakeProfile::SpearReady}) {
    auto const& recipe = Render::Humanoid::humanoid_bake_recipe(profile);
    ASSERT_TRUE(recipe.complete());
    for (std::size_t c = 0; c < recipe.clips.size(); ++c) {
      auto const& clip = recipe.clips[c];
      if (!clip.name.starts_with("rpg_sword_") &&
          !clip.name.starts_with("rpg_spear_")) {
        continue;
      }
      SCOPED_TRACE(std::string(clip.name));
      float worst_behind = 0.0F;
      float worst_sideways = 0.0F;
      for (std::uint32_t f = 0; f < clip.frame_count; ++f) {

        std::vector<QMatrix4x4> palette;
        recipe.bake_clip_frame(c, f, palette, nullptr);
        ASSERT_GE(palette.size(), Render::Humanoid::k_bone_count);
        unturn_body(clip, f, palette);
        for (bool const left : {true, false}) {
          auto const leg = leg_offset(palette, left);
          worst_behind = std::max(worst_behind, leg.behind);
          worst_sideways = std::max(worst_sideways, leg.sideways);
        }
      }
      EXPECT_LE(worst_behind, k_max_behind) << "a knee bends backwards";
      EXPECT_LE(worst_sideways, k_max_sideways) << "a knee splays out sideways";
    }
  }
}

TEST(HumanoidLegPose, SlopingFloorClearsTheWholeSoleWithoutMovingTheOtherLeg) {
  using HP = Render::GL::HumanProportions;
  using Pose = Render::Creature::Bpat::LocalBonePose;
  std::array<Pose, Render::Humanoid::k_bone_count> pose{};
  auto joint = [&](HumanoidBone bone) -> Pose& {
    return pose[static_cast<std::size_t>(bone)];
  };
  joint(HumanoidBone::Root).translation =
      {0.0F, HP::UPPER_LEG_LEN + HP::LOWER_LEG_LEN + HP::FOOT_Y_OFFSET_DEFAULT, 0.0F};
  joint(HumanoidBone::HipL).translation = {-0.1F, 0.0F, 0.0F};
  joint(HumanoidBone::HipR).translation = {0.1F, 0.0F, 0.0F};
  for (auto knee : {HumanoidBone::KneeL, HumanoidBone::KneeR}) {
    joint(knee).translation = {0.0F, -HP::UPPER_LEG_LEN, 0.0F};
  }
  for (auto foot : {HumanoidBone::FootL, HumanoidBone::FootR}) {
    joint(foot).translation = {0.0F, -HP::LOWER_LEG_LEN, 0.0F};
  }

  QVector4D const floor(-0.45F, 1.0F, -0.15F, 0.0F);
  auto const root = joint(HumanoidBone::Root).matrix();
  Render::Humanoid::fit_feet_to_floor(pose, floor);
  EXPECT_EQ(root, joint(HumanoidBone::Root).matrix());
  EXPECT_TRUE(joint(HumanoidBone::HipL).rotation.isIdentity());
  EXPECT_TRUE(joint(HumanoidBone::KneeL).rotation.isIdentity());
  auto const hip = root * joint(HumanoidBone::HipR).matrix();
  auto const knee = hip * joint(HumanoidBone::KneeR).matrix();
  auto const foot = knee * joint(HumanoidBone::FootR).matrix();
  EXPECT_NEAR((knee.column(3) - hip.column(3)).length(), HP::UPPER_LEG_LEN, 1.0e-5F);
  EXPECT_NEAR((foot.column(3) - knee.column(3)).length(), HP::LOWER_LEG_LEN, 1.0e-5F);
  float closest = 1.0F;
  for (int i = 0; i < 128; ++i) {
    float const angle = static_cast<float>(i) * 6.2831853F / 128.0F;
    auto const point = foot * QVector4D(HP::SOLE_HALF_WIDTH * std::cos(angle),
                                        -HP::FOOT_Y_OFFSET_DEFAULT,
                                        HP::SOLE_CENTER_Z +
                                            HP::SOLE_HALF_LENGTH * std::sin(angle),
                                        1.0F);
    closest = std::min(closest, QVector4D::dotProduct(floor, point));
  }
  EXPECT_NEAR(closest, 0.0F, 1.0e-4F);
}

TEST(HumanoidLegPose, DownhillContactUsesKneeBendAndLeavesTheSwingAlone) {
  using HP = Render::GL::HumanProportions;
  using Pose = Render::Creature::Bpat::LocalBonePose;
  for (float lift : {0.0F, 0.08F}) {
    std::array<Pose, Render::Humanoid::k_bone_count> pose{};
    auto joint = [&](HumanoidBone bone) -> Pose& {
      return pose[static_cast<std::size_t>(bone)];
    };
    float const upper = std::sqrt(HP::UPPER_LEG_LEN * HP::UPPER_LEG_LEN - 0.04F);
    float const lower = std::sqrt(HP::LOWER_LEG_LEN * HP::LOWER_LEG_LEN - 0.04F);
    joint(HumanoidBone::Root).translation =
        {0.0F, upper + lower + HP::FOOT_Y_OFFSET_DEFAULT + lift, 0.0F};
    joint(HumanoidBone::HipL).translation = {-0.12F, 0.0F, 0.0F};
    joint(HumanoidBone::HipR).translation = {0.12F, 0.0F, 0.0F};
    for (auto knee : {HumanoidBone::KneeL, HumanoidBone::KneeR}) {
      joint(knee).translation = {0.0F, -upper, 0.2F};
    }
    for (auto ankle : {HumanoidBone::FootL, HumanoidBone::FootR}) {
      joint(ankle).translation = {0.0F, -lower, -0.2F};
    }

    Render::Humanoid::fit_feet_to_floor(pose, {-0.4F, 1.0F, 0.0F, 0.0F});
    auto const foot = joint(HumanoidBone::Root).matrix() *
                      joint(HumanoidBone::HipL).matrix() *
                      joint(HumanoidBone::KneeL).matrix() *
                      joint(HumanoidBone::FootL).matrix();
    auto const sole = foot.map(
        {HP::SOLE_HALF_WIDTH, -HP::FOOT_Y_OFFSET_DEFAULT, HP::SOLE_CENTER_Z});
    EXPECT_NEAR(sole.x(), -0.12F + HP::SOLE_HALF_WIDTH, 1.0e-5F);
    EXPECT_NEAR(sole.y(), lift > 0.0F ? lift : 0.4F * sole.x(), 1.0e-5F);
  }
}
