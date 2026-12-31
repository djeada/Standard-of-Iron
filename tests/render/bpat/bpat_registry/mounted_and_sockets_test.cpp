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
#include "render/creature/horse/horse_motion.h"
#include "render/creature/humanoid/asset/humanoid_manifest.h"
#include "render/creature/humanoid/runtime/mounted_swordsman_pose.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/humanoid_clip_ids.h"
#include "render/equipment/weapons/sword_renderer.h"
#include "tests/render/test_asset_paths.h"

using namespace Render::Creature::Bpat;

TEST(BpatRegistry, SwordHumanoidRidingChargeKeepsShieldHandMountedRelative) {
  using Render::Humanoid::HumanoidBone;

  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }

  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));

  std::array<QMatrix4x4, 64> palette{};
  auto const n = reg.sample_palette(k_species_humanoid_sword,
                                    Render::Creature::k_humanoid_riding_charge_clip,
                                    0U,
                                    std::span<QMatrix4x4>(palette));
  auto const hand_index = static_cast<std::size_t>(HumanoidBone::HandL);
  ASSERT_GT(n, hand_index);
  QVector3D const hand_l = palette[hand_index].column(3).toVector3D();

  auto horse_profile = Render::GL::make_horse_profile(0U, {}, {});
  auto mount = Render::GL::compute_mount_frame(horse_profile);
  Render::GL::tune_mounted_swordsman_frame(horse_profile.dims, mount);
  QVector3D const expected = mount.seat_position + mount.seat_forward * 0.05F +
                             mount.seat_right * -0.16F + mount.seat_up * 0.22F;

  EXPECT_NEAR(hand_l.x(), expected.x(), 0.12F);
  EXPECT_NEAR(hand_l.y(), expected.y(), 0.12F);
  EXPECT_NEAR(hand_l.z(), expected.z(), 0.12F);
}

TEST(BpatRegistry, RidingClipsKeepTheBootsOutsideTheHorseAndBendBothLegs) {
  using Render::GL::HumanProportions;
  using Render::Humanoid::HumanoidBone;
  const auto root = TestAssets::find_creature_assets_dir("humanoid_sword.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));
  const auto* rig = reg.blob(k_species_humanoid_sword);
  ASSERT_NE(rig, nullptr);
  const auto mount =
      Render::GL::compute_mount_frame(Render::GL::make_horse_profile(0U, {}, {}));
  const float half_span =
      (mount.stirrup_attach_right - mount.stirrup_attach_left).length() * 0.5F;
  int checked = 0;
  for (std::uint32_t i = 0; i < rig->clip_count(); ++i) {
    const auto clip = rig->clip(i);
    if (!clip.name.starts_with("riding_")) {
      continue;
    }
    bool const handstand = i == Animation::k_humanoid_riding_handstand_clip ||
                           i == Animation::k_humanoid_riding_handstand_bow_clip;
    ++checked;
    for (std::uint32_t frame = 0; frame < clip.frame_count; ++frame) {
      SCOPED_TRACE(::testing::Message() << clip.name << " frame " << frame);
      const auto index = clip.frame_offset + frame;
      const auto local =
          rig->bone_global_matrix(index, static_cast<std::uint32_t>(HumanoidBone::Root))
              .inverted();
      const auto point = [&](HumanoidBone bone) {
        return local.map(
            rig->bone_global_matrix(index, static_cast<std::uint32_t>(bone))
                .column(3)
                .toVector3D());
      };
      for (const bool left : {true, false}) {
        const auto hip = point(left ? HumanoidBone::HipL : HumanoidBone::HipR);
        const auto knee = point(left ? HumanoidBone::KneeL : HumanoidBone::KneeR);
        const auto foot = point(left ? HumanoidBone::FootL : HumanoidBone::FootR);
        const float side = left ? -1.0F : 1.0F;
        // A handstand takes the legs over the saddle. The rider must
        // clear the flanks on both the way up and the way back down.
        if (!handstand || foot.y() < 0.0F) {
          EXPECT_GT(side * foot.x(), half_span);
        }
        if (!handstand || knee.y() < 0.0F) {
          EXPECT_GT(side * knee.x(), half_span);
        }
        if (!handstand) {
          EXPECT_GT(knee.z(), foot.z());
          EXPECT_GT(hip.y() - knee.y(), 0.24F);
          EXPECT_GT(knee.y() - foot.y(), 0.35F);
        } else if (frame == clip.frame_count / 2U) {
          EXPECT_GT(foot.y(), knee.y());
          EXPECT_GT(knee.y(), hip.y());
        }
        EXPECT_NEAR((knee - hip).length(), HumanProportions::UPPER_LEG_LEN, 0.001F);
        EXPECT_NEAR((foot - knee).length(), HumanProportions::LOWER_LEG_LEN, 0.001F);
      }
    }
  }
  EXPECT_GE(checked, 9);
}

TEST(BpatRegistry, SwordHumanoidRidingSwordStrikeDropsHandBelowChamber) {
  using Render::Humanoid::HumanoidBone;

  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }

  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));

  std::array<QMatrix4x4, 64> chamber_palette{};
  std::array<QMatrix4x4, 64> strike_palette{};
  auto const bone_count =
      reg.sample_palette(k_species_humanoid_sword,
                         Render::Creature::k_humanoid_riding_sword_strike_clip,
                         8U,
                         std::span<QMatrix4x4>(chamber_palette));
  ASSERT_GT(bone_count, 0U);
  ASSERT_EQ(reg.sample_palette(k_species_humanoid_sword,
                               Render::Creature::k_humanoid_riding_sword_strike_clip,
                               22U,
                               std::span<QMatrix4x4>(strike_palette)),
            bone_count);

  auto const hand_index = static_cast<std::size_t>(HumanoidBone::HandR);
  auto const shoulder_index = static_cast<std::size_t>(HumanoidBone::ShoulderR);
  ASSERT_GT(bone_count, shoulder_index);

  QVector3D const chamber_hand = chamber_palette[hand_index].column(3).toVector3D();
  QVector3D const strike_hand = strike_palette[hand_index].column(3).toVector3D();
  QVector3D const chamber_shoulder =
      chamber_palette[shoulder_index].column(3).toVector3D();
  QVector3D const strike_shoulder =
      strike_palette[shoulder_index].column(3).toVector3D();

  EXPECT_GT(strike_hand.x(), chamber_hand.x() + 0.08F);
  EXPECT_LT(strike_hand.y(), chamber_hand.y());
  EXPECT_LT(strike_shoulder.y(), chamber_shoulder.y());
  EXPECT_GT(strike_hand.z(), chamber_hand.z());
}

TEST(BpatRegistry, SwordHumanoidRidingSwordStrikeRotatesGripIntoCut) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }

  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));
  auto const* blob = reg.blob(k_species_humanoid_sword);
  ASSERT_NE(blob, nullptr);

  std::uint32_t hand_socket_index = blob->socket_count();
  for (std::uint32_t i = 0U; i < blob->socket_count(); ++i) {
    if (blob->socket(i).name == "hand_r") {
      hand_socket_index = i;
      break;
    }
  }
  ASSERT_LT(hand_socket_index, blob->socket_count());

  QMatrix4x4 chamber_hand;
  QMatrix4x4 strike_hand;
  ASSERT_TRUE(reg.sample_socket(k_species_humanoid_sword,
                                Render::Creature::k_humanoid_riding_sword_strike_clip,
                                8U,
                                hand_socket_index,
                                chamber_hand));
  ASSERT_TRUE(reg.sample_socket(k_species_humanoid_sword,
                                Render::Creature::k_humanoid_riding_sword_strike_clip,
                                22U,
                                hand_socket_index,
                                strike_hand));

  QVector3D const chamber_up = chamber_hand.column(1).toVector3D().normalized();
  QVector3D const strike_up = strike_hand.column(1).toVector3D().normalized();

  EXPECT_LT(strike_up.y(), chamber_up.y() - 0.12F);
  EXPECT_GT(strike_up.z(), chamber_up.z() + 0.30F);
}

TEST(BpatRegistry, SwordHumanoidBakesDedicatedGripSocket) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }

  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));
  auto const* blob = reg.blob(k_species_humanoid_sword);
  ASSERT_NE(blob, nullptr);

  std::uint32_t hand_socket_index = blob->socket_count();
  std::uint32_t grip_socket_index = blob->socket_count();
  for (std::uint32_t i = 0U; i < blob->socket_count(); ++i) {
    if (blob->socket(i).name == "hand_r") {
      hand_socket_index = i;
    } else if (blob->socket(i).name == "grip_r") {
      grip_socket_index = i;
    }
  }
  ASSERT_LT(hand_socket_index, blob->socket_count());
  ASSERT_LT(grip_socket_index, blob->socket_count());
  EXPECT_NE(hand_socket_index, grip_socket_index);

  QMatrix4x4 grip;
  ASSERT_TRUE(reg.sample_socket(k_species_humanoid_sword,
                                Render::Creature::k_humanoid_rpg_sword_slash_left_clip,
                                18U,
                                grip_socket_index,
                                grip));

  QVector3D const grip_origin = grip.column(3).toVector3D();
  QVector3D const grip_up = grip.column(1).toVector3D();
  EXPECT_GT(grip_origin.lengthSquared(), 0.01F);
  EXPECT_GT(grip_up.lengthSquared(), 0.80F);
}

TEST(BpatRegistry, SwordHumanoidBakesBladeEndpointSockets) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }

  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));
  auto const* blob = reg.blob(k_species_humanoid_sword);
  ASSERT_NE(blob, nullptr);

  std::uint32_t base_socket_index = blob->socket_count();
  std::uint32_t tip_socket_index = blob->socket_count();
  for (std::uint32_t i = 0U; i < blob->socket_count(); ++i) {
    if (blob->socket(i).name == "sword_blade_base_r") {
      base_socket_index = i;
    } else if (blob->socket(i).name == "sword_blade_tip_r") {
      tip_socket_index = i;
    }
  }
  ASSERT_LT(base_socket_index, blob->socket_count());
  ASSERT_LT(tip_socket_index, blob->socket_count());

  QMatrix4x4 base;
  QMatrix4x4 tip;
  ASSERT_TRUE(reg.sample_socket(k_species_humanoid_sword,
                                Render::Creature::k_humanoid_rpg_sword_slash_left_clip,
                                18U,
                                base_socket_index,
                                base));
  ASSERT_TRUE(reg.sample_socket(k_species_humanoid_sword,
                                Render::Creature::k_humanoid_rpg_sword_slash_left_clip,
                                18U,
                                tip_socket_index,
                                tip));

  float const blade_length =
      (tip.column(3).toVector3D() - base.column(3).toVector3D()).length();
  EXPECT_NEAR(blade_length, 0.84F, 0.04F);
}

TEST(BpatRegistry, SpearHumanoidBakesShaftEndpointSockets) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }

  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_spear, root + "/humanoid_spear.bpat"));
  auto const* blob = reg.blob(k_species_humanoid_spear);
  ASSERT_NE(blob, nullptr);

  std::uint32_t shaft_base_index = blob->socket_count();
  std::uint32_t shaft_tip_index = blob->socket_count();
  std::uint32_t head_tip_index = blob->socket_count();
  for (std::uint32_t i = 0U; i < blob->socket_count(); ++i) {
    if (blob->socket(i).name == "spear_shaft_base_r") {
      shaft_base_index = i;
    } else if (blob->socket(i).name == "spear_shaft_tip_r") {
      shaft_tip_index = i;
    } else if (blob->socket(i).name == "spear_head_tip_r") {
      head_tip_index = i;
    }
  }
  ASSERT_LT(shaft_base_index, blob->socket_count());
  ASSERT_LT(shaft_tip_index, blob->socket_count());
  ASSERT_LT(head_tip_index, blob->socket_count());

  QMatrix4x4 shaft_base;
  QMatrix4x4 shaft_tip;
  QMatrix4x4 head_tip;
  ASSERT_TRUE(reg.sample_socket(k_species_humanoid_spear,
                                Animation::k_humanoid_attack_spear_a_clip,
                                16U,
                                shaft_base_index,
                                shaft_base));
  ASSERT_TRUE(reg.sample_socket(k_species_humanoid_spear,
                                Animation::k_humanoid_attack_spear_a_clip,
                                16U,
                                shaft_tip_index,
                                shaft_tip));
  ASSERT_TRUE(reg.sample_socket(k_species_humanoid_spear,
                                Animation::k_humanoid_attack_spear_a_clip,
                                16U,
                                head_tip_index,
                                head_tip));

  float const shaft_length =
      (shaft_tip.column(3).toVector3D() - shaft_base.column(3).toVector3D()).length();
  float const full_length =
      (head_tip.column(3).toVector3D() - shaft_base.column(3).toVector3D()).length();
  EXPECT_NEAR(shaft_length, 1.48F, 0.06F);
  EXPECT_NEAR(full_length, 1.66F, 0.06F);
}
