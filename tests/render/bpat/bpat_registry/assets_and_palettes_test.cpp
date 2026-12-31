#include <QCoreApplication>
#include <QMatrix4x4>

#include <algorithm>
#include <array>
#include <gtest/gtest.h>
#include <limits>
#include <string>
#include <vector>

#include "animation/bpat/bpat_format.h"
#include "animation/bpat/bpat_registry.h"
#include "animation/clip_manifest.h"
#include "game/core/component.h"
#include "render/creature/horse/horse_motion.h"
#include "render/creature/humanoid/asset/humanoid_manifest.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/humanoid_clip_ids.h"
#include "render/creature/wildlife/wildlife_rig.h"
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
