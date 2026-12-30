#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <string>
#include <vector>

#include "animation/bpat/bpat_format.h"
#include "animation/bpat/bpat_registry.h"
#include "render/geom/packed_pose.h"
#include "tests/render/test_asset_paths.h"
#include "tests/render/unpacked_bone.h"

namespace {

using Render::GL::k_bone_texels;
using Render::GL::pack_pose;
using Render::GL::PoseTexel;
using TestPose::unpacked;

auto packed(const std::vector<QMatrix4x4>& bones) -> std::vector<PoseTexel> {
  std::vector<PoseTexel> texels(bones.size() * k_bone_texels);
  pack_pose(bones, texels.data());
  return texels;
}

// How far the far end of a limb, half a metre from its joint, ends up from where it
// belongs.
auto limb_error(const QMatrix4x4& found, const QMatrix4x4& bone) -> float {
  float worst = 0.0F;
  for (const QVector3D& end : {QVector3D(0.1F, 0.5F, -0.1F),
                               QVector3D(-0.5F, 0.0F, 0.1F),
                               QVector3D(0.0F, -0.1F, 0.5F)}) {
    worst = std::max(worst, (found.map(end) - bone.map(end)).length());
  }
  return worst;
}

} // namespace

TEST(PackedPose, ABoneIsOffByLessThanATenthOfAMillimetre) {
  std::vector<QMatrix4x4> bones;
  for (int i = 0; i < 400; ++i) {
    const auto step = static_cast<float>(i);
    QMatrix4x4 bone;
    bone.translate(0.005F * step - 1.0F, 1.9F - 0.009F * step, -0.4F);
    bone.rotate(step * 37.0F, QVector3D(0.3F, 1.0F, -0.2F * step));
    bones.push_back(bone);
  }
  const auto texels = packed(bones);
  for (std::size_t i = 0; i < bones.size(); ++i) {
    EXPECT_LT(limb_error(unpacked(&texels[i * k_bone_texels]), bones[i]), 1.0e-4F) << i;
  }
}

// Half a turn about an axis leaves nothing of a quaternion but that axis.
TEST(PackedPose, NoTurnIsASpecialCase) {
  std::vector<QMatrix4x4> bones;
  for (const QVector3D& axis : {QVector3D(1.0F, 0.0F, 0.0F),
                                QVector3D(0.0F, 1.0F, 0.0F),
                                QVector3D(0.0F, 0.0F, 1.0F),
                                QVector3D(1.0F, 1.0F, 0.0F),
                                QVector3D(0.0F, -1.0F, 1.0F),
                                QVector3D(1.0F, -1.0F, 1.0F)}) {
    for (const float degrees : {0.0F, 90.0F, 179.9F, 180.0F, 180.1F, 270.0F, 360.0F}) {
      QMatrix4x4 bone;
      bone.rotate(degrees, axis);
      bones.push_back(bone);
    }
  }
  const auto texels = packed(bones);
  for (std::size_t i = 0; i < bones.size(); ++i) {
    EXPECT_LT(limb_error(unpacked(&texels[i * k_bone_texels]), bones[i]), 1.0e-4F) << i;
  }
}

TEST(PackedPose, AMoveMayBeAsLongAsTheLargestCreatureNeeds) {
  std::vector<QMatrix4x4> bones(3U);
  bones[0].translate(-Render::GL::k_longest_move, 3.0F, 0.0F);
  bones[1].translate(0.0F, 0.0F, 0.001F);
  const auto texels = packed(bones);
  const auto move = [&](std::size_t bone) {
    return unpacked(&texels[bone * k_bone_texels]).column(3).toVector3D();
  };
  EXPECT_LT((move(0U) - QVector3D(-Render::GL::k_longest_move, 3.0F, 0.0F)).length(),
            2.0e-3F);
  // Short moves keep their own measure, whatever the other bones do.
  EXPECT_LT((move(1U) - QVector3D(0.0F, 0.0F, 0.001F)).length(), 1.0e-6F);
  EXPECT_LT(move(2U).length(), 1.0e-6F);
  EXPECT_EQ(texels[1][0], 0U) << "the most negative number is the smallest share";
}

// The form has no room for a bone that gets longer, so no animation may have one.
TEST(PackedPose, EveryReadyMadeAnimationSurvivesIt) {
  using Render::Creature::Bpat::BpatRegistry;
  const auto root = TestAssets::find_creature_assets_dir("humanoid.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found in CWD";
  }
  auto& registry = BpatRegistry::instance();
  for (std::uint32_t species = 0; species < Render::Creature::Bpat::k_species_count;
       ++species) {
    const std::string name(BpatRegistry::asset_name(species));
    SCOPED_TRACE(name);
    ASSERT_TRUE(registry.load_species(species, root + "/" + name));
    const auto bones = registry.blob(species)->palette_matrices();
    ASSERT_FALSE(bones.empty());
    float worst = 0.0F;
    std::array<PoseTexel, k_bone_texels> texels{};
    for (const QMatrix4x4& bone : bones) {
      pack_pose({&bone, 1U}, texels.data());
      worst = std::max(worst, limb_error(unpacked(texels.data()), bone));
    }
    EXPECT_LT(worst, 2.0e-4F);
  }
}
