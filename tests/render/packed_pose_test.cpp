#include <QMatrix4x4>
#include <QVector3D>

#include <array>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <vector>

#include "render/geom/packed_pose.h"

namespace {

using Render::GL::pack_pose;
using Render::GL::pose_range;
using Render::GL::PoseRange;
using Render::GL::PoseTexel;

// The way creature_data.glsl reads it.
auto unpacked(const PoseTexel* bone, const PoseRange& range) -> QMatrix4x4 {
  QMatrix4x4 result;
  for (int row = 0; row < 3; ++row) {
    for (int column = 0; column < 4; ++column) {
      const auto stored =
          static_cast<float>(bone[row][static_cast<std::size_t>(column)]);
      result(row, column) =
          (stored / 65535.0F * 2.0F - 1.0F) * (column == 3 ? range.moves : range.axes);
    }
  }
  return result;
}

} // namespace

TEST(PackedPose, ABoneIsOffByLessThanATenthOfAMillimetre) {
  std::vector<QMatrix4x4> bones;
  for (int i = 0; i < 40; ++i) {
    const auto step = static_cast<float>(i);
    QMatrix4x4 bone;
    bone.translate(0.05F * step - 1.0F, 1.9F - 0.09F * step, -0.4F);
    bone.rotate(step * 37.0F, QVector3D(0.3F, 1.0F, -0.2F * step));
    bone.scale(1.0F, 0.8F + 0.01F * step, 1.0F);
    bones.push_back(bone);
  }
  const PoseRange range = pose_range(bones);
  std::vector<PoseTexel> packed(bones.size() * Render::GL::k_bone_texels);
  pack_pose(bones, range, packed.data());

  // The far end of a limb, half a metre from its joint.
  const QVector3D hand(0.1F, 0.5F, -0.1F);
  for (std::size_t i = 0; i < bones.size(); ++i) {
    const QMatrix4x4 found =
        unpacked(packed.data() + (i * Render::GL::k_bone_texels), range);
    EXPECT_LT((found.map(hand) - bones[i].map(hand)).length(), 1.0e-4F) << i;
  }
}

TEST(PackedPose, TheLargestNumbersFitWhateverTheirSign) {
  QMatrix4x4 far_left;
  far_left.translate(-7.25F, 0.0F, 0.0F);
  QMatrix4x4 giant;
  giant.scale(3.0F);
  giant.translate(1.0F, 2.0F, 0.5F);
  const std::vector<QMatrix4x4> bones{far_left, giant};
  const PoseRange range = pose_range(bones);
  EXPECT_FLOAT_EQ(range.axes, 3.0F);
  EXPECT_FLOAT_EQ(range.moves, 7.25F);

  std::array<PoseTexel, 2U * Render::GL::k_bone_texels> packed{};
  pack_pose(bones, range, packed.data());
  EXPECT_EQ(packed[0][3], 0U) << "the most negative number is the smallest share";
  EXPECT_EQ(packed[3][0], 65535U);
  EXPECT_NEAR(unpacked(packed.data(), range)(0, 3), -7.25F, 1.0e-5F);
  EXPECT_NEAR(unpacked(packed.data() + 3, range)(1, 3), 6.0F, 2.0e-4F);
}

TEST(PackedPose, NoBonesAndABoneOfNothingAreHarmless) {
  const PoseRange none = pose_range({});
  EXPECT_GT(none.axes, 0.0F);
  EXPECT_GT(none.moves, 0.0F);

  QMatrix4x4 collapsed;
  collapsed.fill(0.0F);
  const PoseRange range = pose_range({&collapsed, 1U});
  std::array<PoseTexel, Render::GL::k_bone_texels> packed{};
  pack_pose({&collapsed, 1U}, range, packed.data());
  EXPECT_LT(unpacked(packed.data(), range).map(QVector3D(1.0F, 1.0F, 1.0F)).length(),
            1.0e-6F);
}
