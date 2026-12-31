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

TEST(BpatRegistry, AttackSwordClipExistsAndDiffersFromIdle) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));

  auto const* blob = reg.blob(k_species_humanoid);
  ASSERT_NE(blob, nullptr);

  constexpr std::uint16_t k_attack_sword_a_clip =
      Render::Creature::k_humanoid_attack_sword_a_clip;
  ASSERT_GT(blob->clip_count(), static_cast<std::uint32_t>(k_attack_sword_a_clip))
      << "humanoid.bpat is missing attack_sword_a (re-run bpat_baker)";

  auto const attack_clip = blob->clip(k_attack_sword_a_clip);
  ASSERT_GT(attack_clip.frame_count, 0U);
  EXPECT_FALSE(attack_clip.loops) << "attack_sword_a must be a non-looping clip";

  std::uint32_t const mid_frame = attack_clip.frame_count / 2U;
  std::array<QMatrix4x4, 64> attack_palette{};
  auto const n = reg.sample_palette(k_species_humanoid,
                                    k_attack_sword_a_clip,
                                    mid_frame,
                                    std::span<QMatrix4x4>(attack_palette));
  ASSERT_GT(n, 0U);

  std::array<QMatrix4x4, 64> idle_palette{};
  reg.sample_palette(k_species_humanoid, 0U, 0U, std::span<QMatrix4x4>(idle_palette));

  bool any_different = false;
  for (std::uint32_t i = 0U; i < n; ++i) {
    if (attack_palette[i] != idle_palette[i]) {
      any_different = true;
      break;
    }
  }
  EXPECT_TRUE(any_different)
      << "attack_sword_a mid-frame palette must differ from idle frame 0";
}

TEST(BpatRegistry, BowShotsKeepTheStringElbowBelowTheWristThroughRelease) {
  using Bone = Render::Humanoid::HumanoidBone;
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked humanoid .bpat asset not found in CWD";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));
  auto const* blob = reg.blob(k_species_humanoid);
  ASSERT_NE(blob, nullptr);

  for (auto const id : {Animation::k_humanoid_attack_bow_clip,
                        Animation::k_humanoid_hold_bow_attack_clip,
                        Animation::k_humanoid_riding_bow_shot_clip,
                        Animation::k_humanoid_rpg_bow_power_clip}) {
    auto const clip = blob->clip(id);
    SCOPED_TRACE(clip.name);
    ASSERT_GT(clip.frame_count, 1U);
    for (std::uint32_t frame = 0; frame < clip.frame_count; ++frame) {
      SCOPED_TRACE(frame);
      std::array<QMatrix4x4, static_cast<std::size_t>(Bone::Count)> palette{};
      ASSERT_EQ(reg.sample_palette(k_species_humanoid, id, frame, palette),
                palette.size());
      auto const joint = [&](Bone bone) {
        return palette[static_cast<std::size_t>(bone)].column(3).toVector3D();
      };
      auto const shoulder = joint(Bone::UpperArmL);
      auto const elbow = joint(Bone::ForearmL);
      auto const wrist = joint(Bone::HandL);
      // Check the whole arc. The old pose peaked just before the anchor
      // and lifted again while the hand was leaving the cheek.
      EXPECT_LT(elbow.y(), wrist.y());
      EXPECT_LT(elbow.y(), shoulder.y() + 0.10F);
      float const phase =
          static_cast<float>(frame) / static_cast<float>(clip.frame_count - 1U);
      if (phase <= Animation::k_bow_anchor_phase) {
        auto const& bow = palette[static_cast<std::size_t>(Bone::HandR)];
        auto const& hand = palette[static_cast<std::size_t>(Bone::HandL)];
        auto const nock = bow.map(QVector3D(Animation::k_bow_arrow_side,
                                            Animation::k_bow_arrow_rest,
                                            -Animation::bow_nock_depth(phase)));
        constexpr auto hook = Animation::k_string_hook;
        EXPECT_LT((hand.map(QVector3D(hook.x, hook.y, hook.z)) - nock).length(), 0.01F);
      }
      if (std::abs(phase - Animation::k_bow_anchor_phase) < 0.04F) {
        EXPECT_LT(elbow.x(), shoulder.x() - 0.04F);
        EXPECT_LT(elbow.z(), wrist.z() - 0.20F);
      }
    }
  }
}

TEST(BpatRegistry, UnarmedClipsBakeGuardDistinctStrikesAndBalancedRecovery) {
  using Render::Humanoid::HumanoidBone;

  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked humanoid .bpat asset not found in CWD";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));
  auto const* blob = reg.blob(k_species_humanoid);
  ASSERT_NE(blob, nullptr);

  constexpr std::array<std::uint16_t, 3> k_clips{{
      Animation::k_humanoid_unarmed_jab_clip,
      Animation::k_humanoid_unarmed_cross_clip,
      Animation::k_humanoid_unarmed_hook_clip,
  }};
  constexpr std::array<std::string_view, 3> k_names{{
      "unarmed_jab",
      "unarmed_cross",
      "unarmed_hook",
  }};

  auto sample = [&](std::uint16_t clip_id, std::uint32_t frame) {
    std::array<QMatrix4x4, 64> palette{};
    EXPECT_EQ(reg.sample_palette(
                  k_species_humanoid, clip_id, frame, std::span<QMatrix4x4>(palette)),
              static_cast<std::uint32_t>(HumanoidBone::Count));
    return palette;
  };
  auto delta = [](const QMatrix4x4& a, const QMatrix4x4& b) {
    float result = 0.0F;
    for (int i = 0; i < 16; ++i) {
      result = std::max(result, std::abs(a.constData()[i] - b.constData()[i]));
    }
    return result;
  };
  auto position = [](const auto& palette, HumanoidBone bone) {
    return palette[static_cast<std::size_t>(bone)].column(3).toVector3D();
  };

  constexpr std::array<HumanoidBone, 3> k_stepping_feet{
      {HumanoidBone::FootL, HumanoidBone::FootR, HumanoidBone::FootL}};
  constexpr std::array<HumanoidBone, 3> k_planted_feet{
      {HumanoidBone::FootR, HumanoidBone::FootL, HumanoidBone::FootR}};

  std::array<std::array<QMatrix4x4, 64>, 3> contacts{};
  for (std::size_t i = 0; i < k_clips.size(); ++i) {
    auto const clip = blob->clip(k_clips[i]);
    ASSERT_GE(clip.frame_count, 28U);
    EXPECT_EQ(clip.name, k_names[i]);
    EXPECT_FALSE(clip.loops);
    EXPECT_NEAR(clip.marker_contact, 0.50F, 0.0001F);

    auto const guard = sample(k_clips[i], 0U);
    auto const contact_frame = static_cast<std::uint32_t>(
        std::lround((clip.frame_count - 1U) * clip.marker_contact));
    contacts[i] = sample(k_clips[i], contact_frame);
    auto const recovered = sample(k_clips[i], clip.frame_count - 1U);
    for (std::size_t bone = 0; bone < static_cast<std::size_t>(HumanoidBone::Count);
         ++bone) {
      EXPECT_LT(delta(guard[bone], recovered[bone]), 1.0e-4F)
          << k_names[i] << " recovery discontinuity at bone " << bone;
    }

    EXPECT_GT(delta(guard[static_cast<std::size_t>(HumanoidBone::Pelvis)],
                    contacts[i][static_cast<std::size_t>(HumanoidBone::Pelvis)]),
              0.01F)
        << k_names[i] << " lacks hip drive";
    auto const stepping = static_cast<std::size_t>(k_stepping_feet[i]);
    auto const planted = static_cast<std::size_t>(k_planted_feet[i]);
    EXPECT_GT(delta(guard[stepping], contacts[i][stepping]), 0.01F)
        << k_names[i] << " lacks its step";
    EXPECT_LT(delta(guard[planted], contacts[i][planted]), 1.0e-4F)
        << k_names[i] << " slides its supporting foot";
  }

  QVector3D const jab_l = position(contacts[0], HumanoidBone::HandL);
  QVector3D const jab_r = position(contacts[0], HumanoidBone::HandR);
  QVector3D const cross_l = position(contacts[1], HumanoidBone::HandL);
  QVector3D const cross_r = position(contacts[1], HumanoidBone::HandR);
  QVector3D const hook_l = position(contacts[2], HumanoidBone::HandL);
  EXPECT_GT(jab_l.z(), jab_r.z() + 0.25F);
  EXPECT_GT(cross_r.z(), cross_l.z() + 0.25F);
  EXPECT_GT(hook_l.x(), jab_l.x() + 0.10F);
  EXPECT_LT(hook_l.z(), jab_l.z() - 0.08F);
}

TEST(BpatRegistry, HumanoidAttackClipsBakeDenseFramesAndOrderedMarkers) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }

  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));

  auto const* default_blob = reg.blob(k_species_humanoid);
  auto const* sword_blob = reg.blob(k_species_humanoid_sword);
  ASSERT_NE(default_blob, nullptr);
  ASSERT_NE(sword_blob, nullptr);

  auto const assert_dense_ordered_attack = [](auto const& clip, const char* name) {
    EXPECT_GE(clip.frame_count, 32U) << name;
    EXPECT_GE(clip.marker_anticipation_start, 0.0F) << name;
    EXPECT_GT(clip.marker_weapon_release, clip.marker_anticipation_start) << name;
    EXPECT_GE(clip.marker_contact, clip.marker_weapon_release) << name;
    EXPECT_GT(clip.marker_recover_unlocked, clip.marker_contact) << name;
    EXPECT_GT(clip.marker_exit_safe, clip.marker_recover_unlocked) << name;
    EXPECT_LT(clip.marker_exit_safe, 1.0F) << name;
  };

  auto const default_sword =
      default_blob->clip(Render::Creature::k_humanoid_attack_sword_a_clip);
  auto const sword_ready_sword =
      sword_blob->clip(Render::Creature::k_humanoid_attack_sword_a_clip);
  auto const spear_clip =
      default_blob->clip(Render::Creature::k_humanoid_attack_spear_a_clip);
  auto const bow_clip =
      default_blob->clip(Render::Creature::k_humanoid_attack_bow_clip);

  assert_dense_ordered_attack(default_sword, "default attack_sword_a");
  assert_dense_ordered_attack(sword_ready_sword, "sword-ready attack_sword_a");
  assert_dense_ordered_attack(spear_clip, "attack_spear_a");
  assert_dense_ordered_attack(bow_clip, "attack_bow");

  EXPECT_GT(sword_ready_sword.marker_weapon_release,
            default_sword.marker_weapon_release);
  EXPECT_GT(sword_ready_sword.marker_recover_unlocked,
            default_sword.marker_recover_unlocked);
}

TEST(BpatRegistry, HumanoidAttackMarkersMatchAnimationManifest) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }

  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_spear, root + "/humanoid_spear.bpat"));
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_skeleton, root + "/humanoid_skeleton.bpat"));

  auto const assert_markers_equal = [&reg](std::uint32_t species_id,
                                           std::uint16_t clip_id,
                                           Animation::HumanoidClipProfile profile) {
    auto const* blob = reg.blob(species_id);
    ASSERT_NE(blob, nullptr);
    auto const clip = blob->clip(clip_id);
    auto const markers = Animation::authored_humanoid_clip_markers(clip_id, profile);
    EXPECT_FLOAT_EQ(clip.marker_anticipation_start, markers.anticipation_start);
    EXPECT_FLOAT_EQ(clip.marker_weapon_release, markers.weapon_release);
    EXPECT_FLOAT_EQ(clip.marker_contact, markers.contact);
    EXPECT_FLOAT_EQ(clip.marker_recover_unlocked, markers.recover_unlocked);
    EXPECT_FLOAT_EQ(clip.marker_exit_safe, markers.exit_safe);
  };

  assert_markers_equal(k_species_humanoid,
                       Animation::k_humanoid_attack_sword_a_clip,
                       Animation::HumanoidClipProfile::Default);
  assert_markers_equal(k_species_humanoid_sword,
                       Animation::k_humanoid_attack_sword_a_clip,
                       Animation::HumanoidClipProfile::SwordReady);
  assert_markers_equal(k_species_humanoid_spear,
                       Animation::k_humanoid_attack_spear_a_clip,
                       Animation::HumanoidClipProfile::SpearReady);
  assert_markers_equal(k_species_humanoid_skeleton,
                       Animation::k_humanoid_attack_sword_a_clip,
                       Animation::HumanoidClipProfile::Skeleton);
  assert_markers_equal(k_species_humanoid_sword,
                       Animation::k_humanoid_riding_sword_strike_clip,
                       Animation::HumanoidClipProfile::SwordReady);
}

TEST(BpatRegistry, HumanoidRpgSwordClipsExistAsAuthoredNonLoopingClips) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }

  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));
  auto const* blob = reg.blob(k_species_humanoid_sword);
  ASSERT_NE(blob, nullptr);
  ASSERT_GE(blob->clip_count(),
            static_cast<std::uint32_t>(Animation::k_humanoid_clip_count));

  constexpr std::array<Animation::SwordAttackAnimation, 5> k_rpg_sword_anims{{
      Animation::SwordAttackAnimation::RpgSlashLeft,
      Animation::SwordAttackAnimation::RpgSlashRight,
      Animation::SwordAttackAnimation::RpgOverhead,
      Animation::SwordAttackAnimation::RpgThrust,
      Animation::SwordAttackAnimation::RpgFinisher,
  }};

  for (auto const anim : k_rpg_sword_anims) {
    auto const clip_id = Animation::humanoid_sword_attack_clip(anim);
    ASSERT_LT(clip_id, blob->clip_count());
    auto const clip = blob->clip(clip_id);
    EXPECT_EQ(clip.name, Animation::humanoid_sword_attack_name(anim));
    EXPECT_FALSE(clip.loops) << clip.name;
    EXPECT_GT(clip.frame_count, 30U) << clip.name;
    EXPECT_FLOAT_EQ(clip.marker_contact,
                    Animation::authored_humanoid_clip_markers(
                        clip_id, Animation::HumanoidClipProfile::SwordReady)
                        .contact)
        << clip.name;
  }
}

TEST(BpatRegistry, HumanoidRpgSwordClipsHaveDistinctAuthoredSilhouettes) {
  using Render::Humanoid::HumanoidBone;

  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }

  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));
  auto const* blob = reg.blob(k_species_humanoid_sword);
  ASSERT_NE(blob, nullptr);

  auto frame_for_marker = [&](Animation::SwordAttackAnimation anim, float marker) {
    auto const clip_id = Animation::humanoid_sword_attack_clip(anim);
    auto const clip = blob->clip(clip_id);
    return static_cast<std::uint32_t>(
        marker * static_cast<float>(clip.frame_count - 1U) + 0.5F);
  };

  auto sample_hand = [&](Animation::SwordAttackAnimation anim, std::uint32_t frame) {
    std::array<QMatrix4x4, 64> palette{};
    auto const clip_id = Animation::humanoid_sword_attack_clip(anim);
    auto const n = reg.sample_palette(
        k_species_humanoid_sword, clip_id, frame, std::span<QMatrix4x4>(palette));
    auto const hand_index = static_cast<std::size_t>(HumanoidBone::HandR);
    EXPECT_GT(n, hand_index);
    return palette[hand_index].column(3).toVector3D();
  };

  auto const slash_left_markers = Animation::authored_humanoid_clip_markers(
      Animation::humanoid_sword_attack_clip(
          Animation::SwordAttackAnimation::RpgSlashLeft),
      Animation::HumanoidClipProfile::SwordReady);
  auto const slash_right_markers = Animation::authored_humanoid_clip_markers(
      Animation::humanoid_sword_attack_clip(
          Animation::SwordAttackAnimation::RpgSlashRight),
      Animation::HumanoidClipProfile::SwordReady);
  auto const overhead_markers = Animation::authored_humanoid_clip_markers(
      Animation::humanoid_sword_attack_clip(
          Animation::SwordAttackAnimation::RpgOverhead),
      Animation::HumanoidClipProfile::SwordReady);
  auto const thrust_markers = Animation::authored_humanoid_clip_markers(
      Animation::humanoid_sword_attack_clip(Animation::SwordAttackAnimation::RpgThrust),
      Animation::HumanoidClipProfile::SwordReady);
  auto const finisher_markers = Animation::authored_humanoid_clip_markers(
      Animation::humanoid_sword_attack_clip(
          Animation::SwordAttackAnimation::RpgFinisher),
      Animation::HumanoidClipProfile::SwordReady);

  QVector3D const slash_left_contact =
      sample_hand(Animation::SwordAttackAnimation::RpgSlashLeft,
                  frame_for_marker(Animation::SwordAttackAnimation::RpgSlashLeft,
                                   slash_left_markers.contact));
  QVector3D const slash_right_contact =
      sample_hand(Animation::SwordAttackAnimation::RpgSlashRight,
                  frame_for_marker(Animation::SwordAttackAnimation::RpgSlashRight,
                                   slash_right_markers.contact));
  QVector3D const overhead_release =
      sample_hand(Animation::SwordAttackAnimation::RpgOverhead,
                  frame_for_marker(Animation::SwordAttackAnimation::RpgOverhead,
                                   overhead_markers.weapon_release));
  QVector3D const thrust_contact =
      sample_hand(Animation::SwordAttackAnimation::RpgThrust,
                  frame_for_marker(Animation::SwordAttackAnimation::RpgThrust,
                                   thrust_markers.contact));
  QVector3D const finisher_release =
      sample_hand(Animation::SwordAttackAnimation::RpgFinisher,
                  frame_for_marker(Animation::SwordAttackAnimation::RpgFinisher,
                                   finisher_markers.weapon_release));
  QVector3D const finisher_contact =
      sample_hand(Animation::SwordAttackAnimation::RpgFinisher,
                  frame_for_marker(Animation::SwordAttackAnimation::RpgFinisher,
                                   finisher_markers.contact));

  EXPECT_LT(slash_left_contact.x(), slash_right_contact.x() - 0.35F);
  EXPECT_GT(thrust_contact.z(), slash_left_contact.z() + 0.18F);
  EXPECT_GT(thrust_contact.z(), slash_right_contact.z() + 0.18F);
  EXPECT_GT(overhead_release.y(), slash_left_contact.y() + 0.20F);
  EXPECT_GT(finisher_release.y(), overhead_release.y() + 0.025F);
  EXPECT_LT(finisher_contact.y(), overhead_release.y() - 0.55F);
}

TEST(BpatRegistry, HumanoidRpgSwordClipsMoveAttachedSwordIntoDistinctCuts) {
  using Render::Humanoid::HumanoidBone;

  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }

  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));
  auto const* blob = reg.blob(k_species_humanoid_sword);
  ASSERT_NE(blob, nullptr);

  Render::GL::SwordRenderConfig sword_cfg;
  sword_cfg.sword_length = 0.84F;
  auto const sword_attachment = Render::GL::sword_make_static_attachment(sword_cfg, 0U);
  auto const hand_index = static_cast<std::size_t>(HumanoidBone::HandR);
  ASSERT_EQ(sword_attachment.socket_bone_index, hand_index);

  auto frame_for_marker = [&](Animation::SwordAttackAnimation anim, float marker) {
    auto const clip_id = Animation::humanoid_sword_attack_clip(anim);
    auto const clip = blob->clip(clip_id);
    return static_cast<std::uint32_t>(
        marker * static_cast<float>(clip.frame_count - 1U) + 0.5F);
  };

  struct SwordEndpoints {
    QVector3D base;
    QVector3D tip;
  };

  auto sample_sword = [&](Animation::SwordAttackAnimation anim,
                          std::uint32_t frame) -> SwordEndpoints {
    std::array<QMatrix4x4, 64> palette{};
    auto const clip_id = Animation::humanoid_sword_attack_clip(anim);
    auto const n = reg.sample_palette(
        k_species_humanoid_sword, clip_id, frame, std::span<QMatrix4x4>(palette));
    EXPECT_GT(n, hand_index);
    QMatrix4x4 const sword_world = palette[hand_index] * sword_attachment.local_offset;
    return {
        .base = sword_world.column(3).toVector3D(),
        .tip = (sword_world * QVector4D(0.0F, sword_cfg.sword_length, 0.0F, 1.0F))
                   .toVector3D(),
    };
  };

  auto const slash_left_markers = Animation::authored_humanoid_clip_markers(
      Animation::humanoid_sword_attack_clip(
          Animation::SwordAttackAnimation::RpgSlashLeft),
      Animation::HumanoidClipProfile::SwordReady);
  auto const slash_right_markers = Animation::authored_humanoid_clip_markers(
      Animation::humanoid_sword_attack_clip(
          Animation::SwordAttackAnimation::RpgSlashRight),
      Animation::HumanoidClipProfile::SwordReady);
  auto const overhead_markers = Animation::authored_humanoid_clip_markers(
      Animation::humanoid_sword_attack_clip(
          Animation::SwordAttackAnimation::RpgOverhead),
      Animation::HumanoidClipProfile::SwordReady);
  auto const thrust_markers = Animation::authored_humanoid_clip_markers(
      Animation::humanoid_sword_attack_clip(Animation::SwordAttackAnimation::RpgThrust),
      Animation::HumanoidClipProfile::SwordReady);
  auto const finisher_markers = Animation::authored_humanoid_clip_markers(
      Animation::humanoid_sword_attack_clip(
          Animation::SwordAttackAnimation::RpgFinisher),
      Animation::HumanoidClipProfile::SwordReady);

  auto const slash_left_contact =
      sample_sword(Animation::SwordAttackAnimation::RpgSlashLeft,
                   frame_for_marker(Animation::SwordAttackAnimation::RpgSlashLeft,
                                    slash_left_markers.contact));
  auto const slash_right_contact =
      sample_sword(Animation::SwordAttackAnimation::RpgSlashRight,
                   frame_for_marker(Animation::SwordAttackAnimation::RpgSlashRight,
                                    slash_right_markers.contact));
  auto const overhead_release =
      sample_sword(Animation::SwordAttackAnimation::RpgOverhead,
                   frame_for_marker(Animation::SwordAttackAnimation::RpgOverhead,
                                    overhead_markers.weapon_release));
  auto const thrust_contact =
      sample_sword(Animation::SwordAttackAnimation::RpgThrust,
                   frame_for_marker(Animation::SwordAttackAnimation::RpgThrust,
                                    thrust_markers.contact));
  auto const finisher_release =
      sample_sword(Animation::SwordAttackAnimation::RpgFinisher,
                   frame_for_marker(Animation::SwordAttackAnimation::RpgFinisher,
                                    finisher_markers.weapon_release));
  auto const finisher_contact =
      sample_sword(Animation::SwordAttackAnimation::RpgFinisher,
                   frame_for_marker(Animation::SwordAttackAnimation::RpgFinisher,
                                    finisher_markers.contact));

  EXPECT_LT(slash_left_contact.tip.x(), slash_right_contact.tip.x() - 0.35F);
  EXPECT_GT(thrust_contact.tip.z(), slash_left_contact.tip.z() + 0.18F);
  EXPECT_GT(thrust_contact.tip.z(), slash_right_contact.tip.z() + 0.18F);
  EXPECT_GT(overhead_release.tip.y(), slash_left_contact.tip.y() + 0.20F);
  EXPECT_LT(finisher_contact.base.y(), finisher_release.base.y() - 0.55F);

  auto const highest_tip = [&](Animation::SwordAttackAnimation anim) {
    auto const clip_id = Animation::humanoid_sword_attack_clip(anim);
    auto const clip = blob->clip(clip_id);
    float highest = -std::numeric_limits<float>::infinity();
    for (std::uint32_t frame = 0; frame < clip.frame_count; ++frame) {
      highest = std::max(highest, sample_sword(anim, frame).tip.y());
    }
    return highest;
  };
  EXPECT_GT(highest_tip(Animation::SwordAttackAnimation::RpgFinisher),
            highest_tip(Animation::SwordAttackAnimation::RpgOverhead) + 0.025F);
}

TEST(BpatRegistry, SkeletonHumanoidSwordAttackReachIsShorterThanDefaultHumanoid) {
  using Render::Humanoid::HumanoidBone;

  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_skeleton, root + "/humanoid_skeleton.bpat"));

  std::array<QMatrix4x4, 64> default_palette{};
  std::array<QMatrix4x4, 64> skeleton_palette{};

  constexpr std::uint32_t k_frame = 18U;
  auto const bone_count =
      reg.sample_palette(k_species_humanoid,
                         Render::Creature::k_humanoid_attack_sword_a_clip,
                         k_frame,
                         std::span<QMatrix4x4>(default_palette));
  ASSERT_GT(bone_count, static_cast<std::uint32_t>(HumanoidBone::HandR));
  ASSERT_EQ(reg.sample_palette(k_species_humanoid_skeleton,
                               Render::Creature::k_humanoid_attack_sword_a_clip,
                               k_frame,
                               std::span<QMatrix4x4>(skeleton_palette)),
            bone_count);

  auto const hand_index = static_cast<std::size_t>(HumanoidBone::HandR);
  auto const shoulder_index = static_cast<std::size_t>(HumanoidBone::ShoulderR);
  QVector3D const default_hand = default_palette[hand_index].column(3).toVector3D();
  QVector3D const default_shoulder =
      default_palette[shoulder_index].column(3).toVector3D();
  QVector3D const skeleton_hand = skeleton_palette[hand_index].column(3).toVector3D();
  QVector3D const skeleton_shoulder =
      skeleton_palette[shoulder_index].column(3).toVector3D();

  EXPECT_LT(skeleton_hand.z() - skeleton_shoulder.z(),
            default_hand.z() - default_shoulder.z());
}

TEST(BpatRegistry, SwordHumanoidSwordAttackDiffersFromDefaultHumanoidAttack) {
  using Render::Humanoid::HumanoidBone;

  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));

  auto const* default_blob = reg.blob(k_species_humanoid);
  auto const* sword_blob = reg.blob(k_species_humanoid_sword);
  ASSERT_NE(default_blob, nullptr);
  ASSERT_NE(sword_blob, nullptr);

  constexpr std::uint16_t k_attack_clip =
      Render::Creature::k_humanoid_attack_sword_a_clip;
  ASSERT_GT(default_blob->clip_count(), static_cast<std::uint32_t>(k_attack_clip));
  ASSERT_GT(sword_blob->clip_count(), static_cast<std::uint32_t>(k_attack_clip));

  std::uint32_t const frame = std::min(default_blob->clip(k_attack_clip).frame_count,
                                       sword_blob->clip(k_attack_clip).frame_count) /
                              2U;
  std::array<QMatrix4x4, 64> default_palette{};
  std::array<QMatrix4x4, 64> sword_palette{};
  auto const bone_count = reg.sample_palette(
      k_species_humanoid, k_attack_clip, frame, std::span<QMatrix4x4>(default_palette));
  ASSERT_GT(bone_count, static_cast<std::uint32_t>(HumanoidBone::HandR));
  ASSERT_EQ(reg.sample_palette(k_species_humanoid_sword,
                               k_attack_clip,
                               frame,
                               std::span<QMatrix4x4>(sword_palette)),
            bone_count);

  auto const hand_index = static_cast<std::size_t>(HumanoidBone::HandR);
  auto const shoulder_index = static_cast<std::size_t>(HumanoidBone::ShoulderR);
  QVector3D const default_hand = default_palette[hand_index].column(3).toVector3D();
  QVector3D const default_shoulder =
      default_palette[shoulder_index].column(3).toVector3D();
  QVector3D const sword_hand = sword_palette[hand_index].column(3).toVector3D();
  QVector3D const sword_shoulder = sword_palette[shoulder_index].column(3).toVector3D();

  EXPECT_GT((sword_hand - default_hand).length(), 0.05F);
  EXPECT_GT((sword_shoulder - default_shoulder).length(), 0.05F);
}
