#include <QMatrix4x4>
#include <QQuaternion>

#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <string>
#include <vector>

#include "animation/bpat/bpat_format.h"
#include "animation/bpat/bpat_registry.h"
#include "animation/clip_manifest.h"
#include "animation/rig/mounted_seat.h"
#include "render/creature/humanoid/asset/humanoid_manifest.h"
#include "render/creature/humanoid/schema/blend_profile.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/humanoid_clip_ids.h"
#include "tests/render/test_asset_paths.h"

using namespace Render::Creature::Bpat;

TEST(RidingClip, HumanoidBpatHasAtLeast16Clips) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));
  auto const* blob = reg.blob(k_species_humanoid);
  ASSERT_NE(blob, nullptr);
  EXPECT_GT(
      blob->clip_count(),
      static_cast<std::uint32_t>(Render::Creature::k_humanoid_riding_sword_strike_clip))
      << "humanoid.bpat must contain the mounted sword strike clip (re-run bpat_baker)";
}

TEST(RidingClip, RidingIdleClipDiffersFromInfantryIdle) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));
  auto const* blob = reg.blob(k_species_humanoid);
  ASSERT_NE(blob, nullptr);
  ASSERT_GT(blob->clip_count(),
            static_cast<std::uint32_t>(Render::Creature::k_humanoid_riding_idle_clip));

  constexpr std::uint16_t k_riding_idle_clip =
      Render::Creature::k_humanoid_riding_idle_clip;
  constexpr std::uint16_t k_idle_clip = Render::Creature::k_humanoid_idle_clip;

  std::array<QMatrix4x4, 64> riding_palette{};
  auto const n = reg.sample_palette(k_species_humanoid,
                                    k_riding_idle_clip,
                                    0U,
                                    std::span<QMatrix4x4>(riding_palette));
  ASSERT_GT(n, 0U);

  std::array<QMatrix4x4, 64> idle_palette{};
  reg.sample_palette(
      k_species_humanoid, k_idle_clip, 0U, std::span<QMatrix4x4>(idle_palette));

  bool any_different = false;
  for (std::uint32_t i = 0U; i < n; ++i) {
    if (riding_palette[i] != idle_palette[i]) {
      any_different = true;
      break;
    }
  }
  EXPECT_TRUE(any_different) << "riding_idle clip must differ from infantry idle clip";
}

TEST(RidingClip, TricksStartAndEndSeatedAndKeepTheirSupportOnTheHorse) {
  using Render::Humanoid::BakeProfile;
  using Bone = Render::Humanoid::HumanoidBone;
  namespace Seat = Animation::Rig::MountedSeat;

  for (auto profile :
       {BakeProfile::SwordReady, BakeProfile::SpearReady, BakeProfile::Default}) {
    auto const& recipe = Render::Humanoid::humanoid_bake_recipe(profile);
    bool const bow = profile == BakeProfile::Default;
    auto const rest_clip = bow ? Animation::k_humanoid_riding_idle_bow_clip
                               : Animation::k_humanoid_riding_idle_clip;
    std::vector<QMatrix4x4> rest;
    std::vector<QMatrix4x4> rest_sockets;
    recipe.bake_clip_frame(rest_clip, 0U, rest, &rest_sockets);
    auto const origin = [](auto const& palette, Bone bone) {
      return palette[static_cast<std::size_t>(bone)].column(3).toVector3D();
    };
    auto const seat = origin(rest, Bone::Root);
    for (bool const handstand : {false, true}) {
      auto const action = handstand ? Animation::HumanoidAmbientIdle::RidingHandstand
                                    : Animation::HumanoidAmbientIdle::RidingBalance;
      auto const id = Animation::humanoid_ambient_clip(action, rest_clip);
      ASSERT_LT(id, recipe.clips.size());
      auto const& clip = recipe.clips[id];
      SCOPED_TRACE(std::string(clip.name));
      EXPECT_FALSE(clip.loops);
      EXPECT_FALSE(clip.supplies_ground_contact);
      for (std::uint32_t frame = 0U; frame < clip.frame_count; ++frame) {
        SCOPED_TRACE(frame);
        std::vector<QMatrix4x4> bones;
        std::vector<QMatrix4x4> sockets;
        recipe.bake_clip_frame(id, frame, bones, &sockets);
        if (frame == 0U || frame + 1U == clip.frame_count) {
          EXPECT_EQ(bones, rest);
          EXPECT_EQ(sockets, rest_sockets);
        }
        EXPECT_EQ(origin(bones, Bone::Root), seat);
        ASSERT_EQ(sockets.size(), recipe.sockets.size());
        for (std::size_t i = 0; i < sockets.size(); ++i) {
          auto const& socket = recipe.sockets[i];
          if (socket.name == "grip_l" || socket.name == "grip_r") {
            EXPECT_EQ(sockets[i].column(3), bones[socket.anchor_bone].column(3));
          }
        }
        if (frame >= clip.frame_count / 4U && frame <= 3U * clip.frame_count / 4U) {
          auto const grip = origin(bones, Bone::HandL) - seat;
          EXPECT_LT((grip - (Seat::rein_grip - Seat::position)).length(), 1.0e-4F);
        }
        if (!handstand) {
          for (auto foot : {Bone::FootL, Bone::FootR}) {
            EXPECT_EQ(origin(bones, foot), origin(rest, foot));
          }
        }
        if (frame == clip.frame_count / 2U) {
          auto const hips = origin(bones, Bone::Pelvis);
          if (handstand) {
            EXPECT_LT(origin(bones, Bone::Head).y(), hips.y());
            EXPECT_GT(origin(bones, Bone::FootL).y(), hips.y() + 0.7F);
            EXPECT_GT(origin(bones, Bone::FootR).y(), hips.y() + 0.7F);
          } else {
            EXPECT_GT(hips.y(), seat.y() + 0.05F);
          }
        }
      }
    }
  }
}

TEST(RidingClip, RidingChargeClipIsNonLooping) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));
  auto const* blob = reg.blob(k_species_humanoid);
  ASSERT_NE(blob, nullptr);
  ASSERT_GT(
      blob->clip_count(),
      static_cast<std::uint32_t>(Render::Creature::k_humanoid_riding_charge_clip));

  constexpr std::uint16_t k_riding_charge_clip =
      Render::Creature::k_humanoid_riding_charge_clip;
  auto const clip = blob->clip(k_riding_charge_clip);
  EXPECT_FALSE(clip.loops) << "riding_charge must be non-looping";
  EXPECT_GT(clip.frame_count, 0U);
}

TEST(RidingClip, ARiderWithHisArmsFreeHasHisHipsWhereAStandingManHasThem) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid_sword.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));
  auto const* blob = reg.blob(k_species_humanoid_sword);
  ASSERT_NE(blob, nullptr);
  ASSERT_EQ(blob->clip_count(),
            static_cast<std::uint32_t>(Animation::k_humanoid_clip_count));
  struct Astride {
    std::uint16_t clip;
    const char* name;
  };
  constexpr auto k_hips =
      static_cast<std::size_t>(Render::Humanoid::HumanoidBone::Pelvis);
  auto const bind = blob->bind_palette()[k_hips];
  for (auto const& [id, name] :
       {Astride{Animation::k_humanoid_astride_idle_clip, "astride_idle"},
        Astride{Animation::k_humanoid_astride_gallop_clip, "astride_gallop"},
        Astride{Animation::k_humanoid_astride_idle_bow_clip, "astride_idle_bow"},
        Astride{Animation::k_humanoid_astride_gallop_bow_clip, "astride_gallop_bow"}}) {
    auto const clip = blob->clip(id);
    EXPECT_EQ(clip.name, name);
    EXPECT_TRUE(clip.loops) << name;
    for (std::uint32_t frame = 0; frame < clip.frame_count; ++frame) {
      auto const hips =
          (blob->frame_palette_view(clip.frame_offset + frame)[k_hips] * bind)
              .column(3)
              .toVector3D();
      EXPECT_NEAR(hips.x(), 0.0F, 0.01F) << name;
      EXPECT_NEAR(hips.y(), Animation::Rig::MountedSeat::standing_hips_y, 0.01F)
          << name;
      EXPECT_NEAR(hips.z(), 0.0F, 0.01F) << name;
    }
  }
}

TEST(RidingClip, ARiderTurnsAtTheWaistAndKeepsHisSeat) {
  using Render::Humanoid::HumanoidBone;
  auto const root = TestAssets::find_creature_assets_dir("humanoid_sword.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));
  auto const* blob = reg.blob(k_species_humanoid_sword);
  ASSERT_NE(blob, nullptr);
  auto const clip = blob->clip(Animation::k_humanoid_astride_gallop_clip);
  auto const sampled =
      blob->frame_local_pose_view(clip.frame_offset + (clip.frame_count / 3U));
  std::vector<LocalBonePose> pose(sampled.begin(), sampled.end());
  ASSERT_GE(pose.size(), Render::Humanoid::k_bone_count);

  auto const way_of = [&pose](HumanoidBone bone) {
    QQuaternion way;
    for (auto at = static_cast<std::uint8_t>(bone);
         at != Render::Humanoid::k_invalid_bone;
         at = Render::Humanoid::k_bone_parents[at]) {
      way = pose[at].rotation * way;
    }
    return way;
  };
  auto const agree = [](const QQuaternion& a, const QQuaternion& b) {
    return std::abs(QQuaternion::dotProduct(a.normalized(), b.normalized()));
  };
  auto const chest = way_of(HumanoidBone::Chest);
  std::array const seat{HumanoidBone::Pelvis, HumanoidBone::KneeL, HumanoidBone::KneeR};
  std::vector<QQuaternion> before;
  for (auto const bone : seat) {
    before.push_back(way_of(bone));
  }

  constexpr float k_turn = 60.0F;
  Render::Humanoid::turn_trunk(pose, k_turn);

  EXPECT_GT(agree(way_of(HumanoidBone::Chest),
                  QQuaternion::fromAxisAndAngle(0.0F, 1.0F, 0.0F, k_turn) * chest),
            0.99999F)
      << "his shoulders go all the way round, however he leans in the saddle";
  for (std::size_t i = 0; i < seat.size(); ++i) {
    EXPECT_GT(agree(way_of(seat[i]), before[i]), 0.99999F)
        << "his hips and legs stay with the horse";
  }
}

TEST(RidingClip, RidingSwordStrikeClipIsNonLooping) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));
  auto const* blob = reg.blob(k_species_humanoid);
  ASSERT_NE(blob, nullptr);
  ASSERT_GT(blob->clip_count(),
            static_cast<std::uint32_t>(
                Render::Creature::k_humanoid_riding_sword_strike_clip));

  auto const clip = blob->clip(Render::Creature::k_humanoid_riding_sword_strike_clip);
  EXPECT_FALSE(clip.loops) << "riding_sword_strike must be non-looping";
  EXPECT_GT(clip.frame_count, 0U);
}

TEST(RidingClip, RidingSpearThrustClipIsNonLoopingAndDistinct) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid_spear.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_spear, root + "/humanoid_spear.bpat"));
  auto const* blob = reg.blob(k_species_humanoid_spear);
  ASSERT_NE(blob, nullptr);
  ASSERT_GT(blob->clip_count(),
            static_cast<std::uint32_t>(
                Render::Creature::k_humanoid_riding_spear_thrust_clip));

  auto const spear_clip =
      blob->clip(Render::Creature::k_humanoid_riding_spear_thrust_clip);
  auto const charge_clip = blob->clip(Render::Creature::k_humanoid_riding_charge_clip);
  EXPECT_FALSE(spear_clip.loops);
  EXPECT_EQ(spear_clip.name, "riding_spear_thrust");
  EXPECT_NE(spear_clip.frame_offset, charge_clip.frame_offset);

  std::array<QMatrix4x4, 64> spear_palette{};
  std::array<QMatrix4x4, 64> charge_palette{};
  auto const spear_count =
      reg.sample_palette(k_species_humanoid_spear,
                         Render::Creature::k_humanoid_riding_spear_thrust_clip,
                         spear_clip.frame_count / 2U,
                         std::span<QMatrix4x4>(spear_palette));
  auto const charge_count =
      reg.sample_palette(k_species_humanoid_spear,
                         Render::Creature::k_humanoid_riding_charge_clip,
                         charge_clip.frame_count / 2U,
                         std::span<QMatrix4x4>(charge_palette));
  ASSERT_EQ(spear_count, charge_count);
  bool any_different = false;
  for (std::uint32_t i = 0; i < spear_count; ++i) {
    any_different = any_different || spear_palette[i] != charge_palette[i];
  }
  EXPECT_TRUE(any_different);
}
