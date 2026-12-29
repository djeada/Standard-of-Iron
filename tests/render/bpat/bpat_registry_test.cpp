#include <QCoreApplication>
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
#include "render/creature/wildlife/wildlife_rig.h"
#include "render/equipment/weapons/sword_renderer.h"
#include "tests/render/test_asset_paths.h"

using namespace Render::Creature::Bpat;

TEST(BpatRegistry, LoadsAllSpecies) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }
  auto& reg = BpatRegistry::instance();
  std::size_t const loaded =
      static_cast<std::size_t>(
          reg.load_species(k_species_humanoid, root + "/humanoid.bpat")) +
      static_cast<std::size_t>(
          reg.load_species(k_species_horse, root + "/horse.bpat")) +
      static_cast<std::size_t>(
          reg.load_species(k_species_elephant, root + "/elephant.bpat")) +
      static_cast<std::size_t>(
          reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat")) +
      static_cast<std::size_t>(
          reg.load_species(k_species_humanoid_spear, root + "/humanoid_spear.bpat")) +
      static_cast<std::size_t>(reg.load_species(k_species_humanoid_skeleton,
                                                root + "/humanoid_skeleton.bpat")) +
      static_cast<std::size_t>(
          reg.load_species(k_species_humanoid_caster, root + "/humanoid_caster.bpat")) +
      static_cast<std::size_t>(reg.load_species(k_species_humanoid_stave_caster,
                                                root + "/humanoid_stave_caster.bpat")) +
      static_cast<std::size_t>(
          reg.load_species(k_species_sheep, root + "/sheep.bpat")) +
      static_cast<std::size_t>(reg.load_species(k_species_wolf, root + "/wolf.bpat")) +
      static_cast<std::size_t>(
          reg.load_species(k_species_monkey, root + "/monkey.bpat"));
  EXPECT_EQ(loaded, k_species_count);
  EXPECT_TRUE(reg.has_species(k_species_humanoid));
  EXPECT_TRUE(reg.has_species(k_species_horse));
  EXPECT_TRUE(reg.has_species(k_species_elephant));
  EXPECT_TRUE(reg.has_species(k_species_humanoid_sword));
  EXPECT_TRUE(reg.has_species(k_species_humanoid_spear));
  EXPECT_TRUE(reg.has_species(k_species_humanoid_skeleton));
  EXPECT_TRUE(reg.has_species(k_species_sheep));
  EXPECT_TRUE(reg.has_species(k_species_wolf));
}

TEST(BpatRegistry, WildlifeBakesArticulatedBiteAndContinuousDeaths) {
  using Animation::StateId;
  auto const wolf_clip = [](StateId state) {
    return Animation::wildlife_clip(Animation::k_wolf_clip_states, state);
  };
  auto const sheep_clip = [](StateId state) {
    return Animation::wildlife_clip(Animation::k_sheep_clip_states, state);
  };
  auto const root = TestAssets::find_creature_assets_dir("wolf.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked wildlife .bpat assets not found in CWD";
  }

  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_wolf, root + "/wolf.bpat"));
  ASSERT_TRUE(reg.load_species(k_species_sheep, root + "/sheep.bpat"));

  auto matrix_delta = [](const QMatrix4x4& a, const QMatrix4x4& b) {
    float worst = 0.0F;
    for (int i = 0; i < 16; ++i) {
      worst = std::max(worst, std::abs(a.constData()[i] - b.constData()[i]));
    }
    return worst;
  };
  auto sample = [&](std::uint32_t species, std::uint16_t clip, std::uint32_t frame) {
    std::array<QMatrix4x4, 64> palette{};
    EXPECT_EQ(reg.sample_palette(species, clip, frame, palette),
              Render::Wildlife::k_bone_count);
    return palette;
  };

  auto const* wolf = reg.blob(k_species_wolf);
  auto const* sheep = reg.blob(k_species_sheep);
  ASSERT_NE(wolf, nullptr);
  ASSERT_NE(sheep, nullptr);
  EXPECT_EQ(wolf->bone_count(), Render::Wildlife::k_bone_count);
  EXPECT_EQ(sheep->bone_count(), Render::Wildlife::k_bone_count);

  auto const bite = wolf->clip(wolf_clip(StateId::AttackMelee));
  ASSERT_GE(bite.frame_count, 12U);
  EXPECT_FALSE(bite.loops);
  EXPECT_FLOAT_EQ(bite.marker_contact,
                  Engine::Core::WildlifeComponent::k_bite_impact_phase);
  ASSERT_GT(wolf->clip_count(), wolf_clip(StateId::WildlifeStartle));
  EXPECT_FALSE(wolf->clip(wolf_clip(StateId::WildlifeStartle)).loops);

  std::uint32_t const jaw_open_frame = bite.frame_count / 6U;
  std::uint32_t const contact_frame = static_cast<std::uint32_t>(std::lround(
      (bite.frame_count - 1U) * Engine::Core::WildlifeComponent::k_bite_impact_phase));
  auto const bite_start = sample(k_species_wolf, wolf_clip(StateId::AttackMelee), 0U);
  auto const jaw_open =
      sample(k_species_wolf, wolf_clip(StateId::AttackMelee), jaw_open_frame);
  auto const contact =
      sample(k_species_wolf, wolf_clip(StateId::AttackMelee), contact_frame);

  auto const jaw = static_cast<std::size_t>(Render::Wildlife::Bone::Jaw);
  EXPECT_GT(matrix_delta(jaw_open[jaw], bite_start[jaw]), 0.05F)
      << "the baked bite must open its articulated jaw during wind-up";
  EXPECT_GT(matrix_delta(jaw_open[jaw], contact[jaw]), 0.05F)
      << "the baked jaw must close again at the contact frame";

  constexpr std::array<Render::Wildlife::Bone, 5> k_full_body_bones{{
      Render::Wildlife::Bone::Body,
      Render::Wildlife::Bone::ShoulderFL,
      Render::Wildlife::Bone::ShoulderFR,
      Render::Wildlife::Bone::Head,
      Render::Wildlife::Bone::TailBase,
  }};
  for (auto const bone : k_full_body_bones) {
    auto const index = static_cast<std::size_t>(bone);
    EXPECT_GT(matrix_delta(contact[index], bite_start[index]), 0.01F)
        << "baked bite leaves bone " << index << " static";
  }

  auto expect_death_ends_at_dead_pose =
      [&](std::uint32_t species, std::uint16_t die_clip, std::uint16_t dead_clip) {
        auto const* blob = reg.blob(species);
        ASSERT_NE(blob, nullptr);
        auto const die = blob->clip(die_clip);
        auto const dead = blob->clip(dead_clip);
        ASSERT_GT(die.frame_count, 1U);
        ASSERT_EQ(dead.frame_count, 1U);
        EXPECT_FALSE(die.loops);

        auto const dying = sample(species, die_clip, die.frame_count / 2U);
        auto const died = sample(species, die_clip, die.frame_count - 1U);
        auto const corpse = sample(species, dead_clip, 0U);
        auto const body = static_cast<std::size_t>(Render::Wildlife::Bone::Body);
        EXPECT_GT(matrix_delta(dying[body], died[body]), 0.01F)
            << "death clip must progressively collapse";
        for (std::size_t bone = 0; bone < Render::Wildlife::k_bone_count; ++bone) {
          EXPECT_LT(matrix_delta(died[bone], corpse[bone]), 1.0e-4F)
              << "die-to-dead pose discontinuity at bone " << bone;
        }
      };

  expect_death_ends_at_dead_pose(
      k_species_wolf, wolf_clip(StateId::Die), wolf_clip(StateId::Dead));
  expect_death_ends_at_dead_pose(
      k_species_sheep, sheep_clip(StateId::Die), sheep_clip(StateId::Dead));
}

TEST(BpatRegistry, LoadAllFindsAssetsWhenLaunchedFromBuildDir) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }

  namespace fs = std::filesystem;
  fs::path const build_dir =
      fs::path(QCoreApplication::applicationDirPath().toStdString()).parent_path();
  if (!fs::exists(build_dir / "bin")) {
    GTEST_SKIP() << "this program does not lie in a build directory";
  }

  fs::path const previous_cwd = fs::current_path();
  fs::current_path(build_dir);
  auto restore_cwd = [&previous_cwd] {
    fs::current_path(previous_cwd);
  };

  auto& reg = BpatRegistry::instance();
  const std::size_t loaded = reg.load_all("assets/creatures");
  restore_cwd();

  EXPECT_EQ(loaded, k_species_count);
  EXPECT_TRUE(reg.has_species(k_species_humanoid));
  EXPECT_TRUE(reg.has_species(k_species_horse));
  EXPECT_TRUE(reg.has_species(k_species_elephant));
  EXPECT_TRUE(reg.has_species(k_species_humanoid_sword));
  EXPECT_TRUE(reg.has_species(k_species_humanoid_spear));
  EXPECT_TRUE(reg.has_species(k_species_humanoid_skeleton));
  EXPECT_TRUE(reg.has_species(k_species_sheep));
  EXPECT_TRUE(reg.has_species(k_species_wolf));
}

TEST(BpatRegistry, SamplePaletteRoundTripsForEachSpecies) {
  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }
  auto& reg = BpatRegistry::instance();
  ASSERT_TRUE(reg.load_species(k_species_humanoid, root + "/humanoid.bpat"));
  ASSERT_TRUE(reg.load_species(k_species_horse, root + "/horse.bpat"));
  ASSERT_TRUE(reg.load_species(k_species_elephant, root + "/elephant.bpat"));
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_sword, root + "/humanoid_sword.bpat"));
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_spear, root + "/humanoid_spear.bpat"));
  ASSERT_TRUE(
      reg.load_species(k_species_humanoid_skeleton, root + "/humanoid_skeleton.bpat"));

  for (auto const species : {k_species_humanoid,
                             k_species_horse,
                             k_species_elephant,
                             k_species_humanoid_sword,
                             k_species_humanoid_spear,
                             k_species_humanoid_skeleton}) {
    auto const* blob = reg.blob(species);
    ASSERT_NE(blob, nullptr) << "species " << species;
    ASSERT_GT(blob->clip_count(), 0U);
    auto const c = blob->clip(0);
    ASSERT_GT(c.frame_count, 0U);
    ASSERT_GT(blob->bone_count(), 0U);

    std::array<QMatrix4x4, 64> palette{};
    auto const n = reg.sample_palette(species, 0U, 0U, std::span<QMatrix4x4>(palette));
    EXPECT_EQ(n, blob->bone_count());

    bool any_non_identity = false;
    for (std::uint32_t i = 0U; i < n; ++i) {
      if (palette[i] != QMatrix4x4{}) {
        any_non_identity = true;
        break;
      }
    }
    EXPECT_TRUE(any_non_identity)
        << "species " << species << " produced all-identity palette";
  }
}

TEST(BpatRegistry, HumanoidWalkClipsAnimateLowerBodyForEveryHumanoidSpecies) {
  using Render::Humanoid::HumanoidBone;

  auto const root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }
  auto& reg = BpatRegistry::instance();

  struct SpeciesFile {
    std::uint32_t id;
    const char* file;
  };
  constexpr std::array<SpeciesFile, 4> k_humanoid_species{{
      {k_species_humanoid, "humanoid.bpat"},
      {k_species_humanoid_sword, "humanoid_sword.bpat"},
      {k_species_humanoid_spear, "humanoid_spear.bpat"},
      {k_species_humanoid_skeleton, "humanoid_skeleton.bpat"},
  }};
  constexpr std::array<HumanoidBone, 7> k_lower_body_bones{{
      HumanoidBone::Pelvis,
      HumanoidBone::HipL,
      HumanoidBone::KneeL,
      HumanoidBone::FootL,
      HumanoidBone::HipR,
      HumanoidBone::KneeR,
      HumanoidBone::FootR,
  }};

  for (auto const species : k_humanoid_species) {
    ASSERT_TRUE(reg.load_species(species.id, root + "/" + species.file))
        << species.file;
    auto const* blob = reg.blob(species.id);
    ASSERT_NE(blob, nullptr) << species.file;
    ASSERT_GT(blob->clip_count(),
              static_cast<std::uint32_t>(Render::Creature::k_humanoid_walk_clip))
        << species.file;

    auto const walk_clip = blob->clip(Render::Creature::k_humanoid_walk_clip);
    ASSERT_GT(walk_clip.frame_count, 1U) << species.file;

    std::array<QMatrix4x4, 64> first_palette{};
    auto const n = reg.sample_palette(species.id,
                                      Render::Creature::k_humanoid_walk_clip,
                                      0U,
                                      std::span<QMatrix4x4>(first_palette));
    ASSERT_GE(n, static_cast<std::uint32_t>(HumanoidBone::Count)) << species.file;

    bool lower_body_moves = false;
    for (std::uint32_t frame = 1U; frame < walk_clip.frame_count; ++frame) {
      std::array<QMatrix4x4, 64> frame_palette{};
      ASSERT_EQ(reg.sample_palette(species.id,
                                   Render::Creature::k_humanoid_walk_clip,
                                   frame,
                                   std::span<QMatrix4x4>(frame_palette)),
                n)
          << species.file << " frame " << frame;
      for (auto const bone : k_lower_body_bones) {
        auto const index = static_cast<std::size_t>(bone);
        if (frame_palette[index] != first_palette[index]) {
          lower_body_moves = true;
          break;
        }
      }
      if (lower_body_moves) {
        break;
      }
    }

    EXPECT_TRUE(lower_body_moves)
        << species.file << " walk clip has static lower-body bones";
  }
}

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
