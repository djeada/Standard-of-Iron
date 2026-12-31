#include <QMatrix4x4>

#include <algorithm>
#include <array>
#include <gtest/gtest.h>
#include <limits>
#include <string>
#include <vector>

#include "animation/attack_pose_manifest.h"
#include "animation/bpat/bpat_format.h"
#include "animation/bpat/bpat_registry.h"
#include "animation/clip_manifest.h"
#include "game/core/component.h"
#include "render/creature/humanoid/asset/humanoid_manifest.h"
#include "render/creature/humanoid/runtime/mounted_swordsman_pose.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/humanoid_clip_ids.h"
#include "render/equipment/weapons/sword_renderer.h"
#include "tests/render/test_asset_paths.h"

using namespace Render::Creature::Bpat;

TEST(BpatRegistry, HoldClipsBakeKneelingWeaponReadyPoses) {
  using Render::Humanoid::HumanoidBone;

  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));

  auto sample_bone = [&](std::uint32_t species_id,
                         std::uint16_t clip_index,
                         std::uint32_t frame_in_clip,
                         HumanoidBone bone) {
    std::array<QMatrix4x4, 64> palette{};
    auto const n = reg.sample_palette(
        species_id, clip_index, frame_in_clip, std::span<QMatrix4x4>(palette));
    auto const bone_index = static_cast<std::size_t>(bone);
    EXPECT_GT(n, bone_index);
    return palette[bone_index].column(3).toVector3D();
  };

  auto const* default_blob = reg.blob(k_species_humanoid);
  auto const* sword_blob = reg.blob(k_species_humanoid_sword);
  ASSERT_NE(default_blob, nullptr);
  ASSERT_NE(sword_blob, nullptr);

  auto const idle_pelvis = sample_bone(k_species_humanoid,
                                       Render::Creature::k_humanoid_idle_clip,
                                       0U,
                                       HumanoidBone::Pelvis);
  auto const idle_hand_r = sample_bone(k_species_humanoid,
                                       Render::Creature::k_humanoid_idle_clip,
                                       0U,
                                       HumanoidBone::HandR);
  auto const idle_hand_l = sample_bone(k_species_humanoid,
                                       Render::Creature::k_humanoid_idle_clip,
                                       0U,
                                       HumanoidBone::HandL);

  auto const spear_hold_frame =
      default_blob->clip(Render::Creature::k_humanoid_hold_clip).frame_count - 1U;
  auto const bow_hold_frame =
      default_blob->clip(Render::Creature::k_humanoid_hold_bow_clip).frame_count - 1U;
  auto const sword_hold_frame =
      sword_blob->clip(Render::Creature::k_humanoid_hold_clip).frame_count - 1U;

  auto const spear_hold_pelvis = sample_bone(k_species_humanoid,
                                             Render::Creature::k_humanoid_hold_clip,
                                             spear_hold_frame,
                                             HumanoidBone::Pelvis);
  auto const spear_hold_hand_r = sample_bone(k_species_humanoid,
                                             Render::Creature::k_humanoid_hold_clip,
                                             spear_hold_frame,
                                             HumanoidBone::HandR);

  auto const bow_hold_pelvis = sample_bone(k_species_humanoid,
                                           Render::Creature::k_humanoid_hold_bow_clip,
                                           bow_hold_frame,
                                           HumanoidBone::Pelvis);
  auto const bow_hold_hand_l = sample_bone(k_species_humanoid,
                                           Render::Creature::k_humanoid_hold_bow_clip,
                                           bow_hold_frame,
                                           HumanoidBone::HandL);

  auto const sword_idle_pelvis = sample_bone(k_species_humanoid_sword,
                                             Render::Creature::k_humanoid_idle_clip,
                                             0U,
                                             HumanoidBone::Pelvis);
  auto const sword_hold_pelvis = sample_bone(k_species_humanoid_sword,
                                             Render::Creature::k_humanoid_hold_clip,
                                             sword_hold_frame,
                                             HumanoidBone::Pelvis);

  EXPECT_LT(spear_hold_pelvis.y(), idle_pelvis.y());
  EXPECT_LT(bow_hold_pelvis.y(), idle_pelvis.y());
  EXPECT_LT(sword_hold_pelvis.y(), sword_idle_pelvis.y());

  EXPECT_GT((spear_hold_hand_r - idle_hand_r).length(), 0.05F);
  EXPECT_GT((bow_hold_hand_l - idle_hand_l).length(), 0.05F);
}

TEST(BpatRegistry, SwordHumanoidIdleDiffersFromDefaultHumanoid) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));

  std::array<QMatrix4x4, 64> default_palette{};
  std::array<QMatrix4x4, 64> sword_palette{};
  auto const n = reg.sample_palette(
      k_species_humanoid, 0U, 0U, std::span<QMatrix4x4>(default_palette));
  ASSERT_GT(n, 0U);
  ASSERT_EQ(reg.sample_palette(
                k_species_humanoid_sword, 0U, 0U, std::span<QMatrix4x4>(sword_palette)),
            n);

  bool any_different = false;
  for (std::uint32_t i = 0U; i < n; ++i) {
    if (default_palette[i] != sword_palette[i]) {
      any_different = true;
      break;
    }
  }
  EXPECT_TRUE(any_different)
      << "humanoid_sword idle must differ from generic humanoid idle";
}

TEST(BpatRegistry, SwordHumanoidAmbientIdleStartsFromShieldReadyIdle) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));

  std::array<QMatrix4x4, 64> idle_palette{};
  auto const n = reg.sample_palette(k_species_humanoid_sword,
                                    Render::Creature::k_humanoid_idle_clip,
                                    0U,
                                    std::span<QMatrix4x4>(idle_palette));
  ASSERT_GT(n, 0U);

  for (auto clip : {Render::Creature::k_humanoid_idle_squat_clip,
                    Render::Creature::k_humanoid_idle_jump_clip,
                    Render::Creature::k_humanoid_idle_weapon_clip,
                    Render::Creature::k_humanoid_idle_weave_clip}) {
    std::array<QMatrix4x4, 64> ambient_palette{};
    ASSERT_EQ(
        reg.sample_palette(
            k_species_humanoid_sword, clip, 0U, std::span<QMatrix4x4>(ambient_palette)),
        n)
        << "clip " << clip;
    for (std::uint32_t bone = 0U; bone < n; ++bone) {
      EXPECT_EQ(ambient_palette[bone], idle_palette[bone])
          << "clip " << clip << " bone " << bone;
    }
  }
}

TEST(BpatRegistry, FootGesturesReturnToTheSameRestPoseAndGrips) {
  using Idle = Animation::HumanoidAmbientIdle;
  using Render::Humanoid::BakeProfile;
  for (auto profile :
       {BakeProfile::Default, BakeProfile::SpearReady, BakeProfile::SwordReady}) {
    auto const& recipe = Render::Humanoid::humanoid_bake_recipe(profile);
    for (auto rest :
         {Animation::k_humanoid_idle_clip, Animation::k_humanoid_idle_bow_rest_clip}) {
      if (rest == Animation::k_humanoid_idle_bow_rest_clip &&
          profile != BakeProfile::Default) {
        continue;
      }
      std::vector<QMatrix4x4> rest_pose;
      std::vector<QMatrix4x4> rest_grips;
      recipe.bake_clip_frame(rest, 0U, rest_pose, &rest_grips);
      for (auto idle : {Idle::SitDown,
                        Idle::Jump,
                        Idle::RaiseWeapon,
                        Idle::ShiftWeight,
                        Idle::Stretch,
                        Idle::TapFoot,
                        Idle::InspectWeapon,
                        Idle::Sneeze}) {
        auto const id = Animation::humanoid_ambient_clip(idle, rest);
        if (rest == Animation::k_humanoid_idle_bow_rest_clip && idle != Idle::TapFoot &&
            idle != Idle::Stretch && idle != Idle::InspectWeapon) {
          EXPECT_EQ(id, rest);
          continue;
        }
        ASSERT_NE(id, rest);
        ASSERT_LT(id, recipe.clips.size());
        auto const& clip = recipe.clips[id];
        SCOPED_TRACE(std::string(clip.name));
        EXPECT_EQ(Animation::humanoid_traversal_move(id),
                  Animation::TraversalMove::None);
        EXPECT_FALSE(clip.loops);
        EXPECT_EQ(clip.supplies_ground_contact, idle != Idle::Jump);
        bool changed = false;
        for (std::uint32_t frame = 0U; frame < clip.frame_count; ++frame) {
          std::vector<QMatrix4x4> pose;
          std::vector<QMatrix4x4> grips;
          recipe.bake_clip_frame(id, frame, pose, &grips);
          if (frame == 0U || frame + 1U == clip.frame_count) {
            EXPECT_EQ(pose, rest_pose);
            EXPECT_EQ(grips, rest_grips);
          }
          changed |= pose != rest_pose;
          ASSERT_EQ(grips.size(), recipe.sockets.size());
          for (std::size_t i = 0; i < grips.size(); ++i) {
            auto const& socket = recipe.sockets[i];
            if (socket.name == "grip_l" || socket.name == "grip_r") {
              EXPECT_EQ(grips[i].column(3), pose[socket.anchor_bone].column(3));
            }
          }
        }
        EXPECT_TRUE(changed);
      }
    }
  }
}

TEST(BpatRegistry, HumanoidIdleClipBreathesAndLoopsSeamlessly) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));

  auto max_component_delta = [](const std::array<QMatrix4x4, 64>& a,
                                const std::array<QMatrix4x4, 64>& b,
                                std::uint32_t bone_count) {
    float worst = 0.0F;
    for (std::uint32_t bone = 0U; bone < bone_count; ++bone) {
      const float* lhs = a[bone].constData();
      const float* rhs = b[bone].constData();
      for (int i = 0; i < 16; ++i) {
        worst = std::max(worst, std::abs(lhs[i] - rhs[i]));
      }
    }
    return worst;
  };

  auto verify_idle_clip_breathes =
      [&](std::uint32_t species_id, std::uint16_t clip_id, const char* label) {
        auto const* blob = reg.blob(species_id);
        ASSERT_NE(blob, nullptr);
        auto const idle_clip = blob->clip(clip_id);
        ASSERT_GT(idle_clip.frame_count, 2U);

        std::array<QMatrix4x4, 64> first{};
        std::array<QMatrix4x4, 64> previous{};
        std::array<QMatrix4x4, 64> current{};
        auto const bone_count =
            reg.sample_palette(species_id, clip_id, 0U, std::span<QMatrix4x4>(first));
        ASSERT_GT(bone_count, 0U);
        previous = first;

        float range = 0.0F;
        float worst_step = 0.0F;
        for (std::uint32_t frame = 1U; frame < idle_clip.frame_count; ++frame) {
          ASSERT_EQ(reg.sample_palette(
                        species_id, clip_id, frame, std::span<QMatrix4x4>(current)),
                    bone_count);
          range = std::max(range, max_component_delta(first, current, bone_count));
          worst_step =
              std::max(worst_step, max_component_delta(previous, current, bone_count));
          previous = current;
        }

        EXPECT_GT(range, 0.01F) << label << " idle clip is a frozen pose, not a breath";

        float const seam = max_component_delta(previous, first, bone_count);
        EXPECT_LE(seam, worst_step * 2.0F + 1.0e-4F)
            << label << " idle loop jumps at the seam (" << seam << " vs typical step "
            << worst_step << ")";
      };

  verify_idle_clip_breathes(
      k_species_humanoid, Render::Creature::k_humanoid_idle_clip, "humanoid");
  verify_idle_clip_breathes(
      k_species_humanoid, Render::Creature::k_humanoid_riding_idle_clip, "riding");
  verify_idle_clip_breathes(
      k_species_humanoid_sword, Render::Creature::k_humanoid_idle_clip, "sword");
}

TEST(BpatRegistry, HumanoidAmbientIdleClipStillAnimatesAcrossSequence) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));

  auto const* blob = reg.blob(k_species_humanoid_sword);
  ASSERT_NE(blob, nullptr);
  auto const ambient_clip = blob->clip(Render::Creature::k_humanoid_idle_weapon_clip);
  ASSERT_GT(ambient_clip.frame_count, 2U);

  std::array<QMatrix4x4, 64> start_palette{};
  std::array<QMatrix4x4, 64> mid_palette{};
  auto const bone_count =
      reg.sample_palette(k_species_humanoid_sword,
                         Render::Creature::k_humanoid_idle_weapon_clip,
                         0U,
                         std::span<QMatrix4x4>(start_palette));
  ASSERT_GT(bone_count, 0U);
  ASSERT_EQ(reg.sample_palette(k_species_humanoid_sword,
                               Render::Creature::k_humanoid_idle_weapon_clip,
                               ambient_clip.frame_count / 2U,
                               std::span<QMatrix4x4>(mid_palette)),
            bone_count);

  bool any_different = false;
  for (std::uint32_t bone = 0U; bone < bone_count; ++bone) {
    if (start_palette[bone] != mid_palette[bone]) {
      any_different = true;
      break;
    }
  }
  EXPECT_TRUE(any_different)
      << "ambient idle clip should still animate across the sequence";
}
