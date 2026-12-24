#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <vector>

#include "render/geom/packed_corner.h"
#include "render/geom/props/carved_corner.h"
#include "render/geom/rigged_corner.h"
#include "render/geom/rigged_mesh.h"

namespace {

using Render::GL::pack_color;
using Render::GL::pack_direction;
using Render::GL::packed_weights;
using Render::GL::unpack_color;
using Render::GL::unpack_direction;

TEST(PackedCorner, ADirectionTurnsByLessThanATenthOfADegree) {
  for (int step = 0; step < 2000; ++step) {
    const float height = (static_cast<float>(step) / 999.5F) - 1.0F;
    const float turn = static_cast<float>(step) * 2.39996F;
    const float across = std::sqrt(std::max(0.0F, 1.0F - (height * height)));
    const QVector3D direction(across * std::cos(turn), height, across * std::sin(turn));
    const QVector3D back = unpack_direction(pack_direction(direction * 3.0F));
    EXPECT_LT((back - direction).length(), 0.0018F) << step;
  }
  EXPECT_EQ(unpack_direction(pack_direction({0.0F, -1.0F, 0.0F})),
            QVector3D(0.0F, -1.0F, 0.0F));
}

TEST(PackedCorner, AColorKeepsMoreStepsThanAScreenHas) {
  for (int step = 0; step <= 255; ++step) {
    const float value = static_cast<float>(step) / 255.0F;
    const QVector3D back = unpack_color(pack_color({value, value * 0.5F, 0.0F}));
    EXPECT_NEAR(back.x(), value, 0.5F / 255.0F);
    EXPECT_NEAR(back.y(), value * 0.5F, 0.5F / 255.0F);
    EXPECT_EQ(back.z(), 0.0F);
  }
  EXPECT_NEAR(unpack_color(pack_color({1.8F, 0.0F, 0.0F})).x(), 1.8F, 0.005F)
      << "what glows is brighter than white";
}

TEST(PackedCorner, ACarvedNormalStillNamesItsMaterialAndHowOpenItIs) {
  const QVector3D up(0.0F, 1.0F, 0.0F);
  for (std::int8_t material = 0; material < 12; ++material) {
    for (const float openness : {0.0F, 0.5F, 1.0F}) {
      const auto mark = Render::GL::carved_mark(
          Render::GL::carved_normal(up, {.material = material, .openness = openness}));
      EXPECT_EQ(mark.material, material);
      EXPECT_NEAR(mark.openness, openness, 1.0e-4F);
    }
  }
}

TEST(PackedCorner, TheBonesOfACornerShareAllOfIt) {
  for (int first = 0; first <= 20; ++first) {
    for (int second = 0; first + second <= 20; ++second) {
      for (int third = 0; first + second + third <= 20; ++third) {
        const int fourth = 20 - first - second - third;
        const std::array<float, 4> weights{static_cast<float>(first) / 20.0F,
                                           static_cast<float>(second) / 20.0F,
                                           static_cast<float>(third) / 20.0F,
                                           static_cast<float>(fourth) / 20.0F};
        const auto packed = packed_weights(weights);
        const int rest = 255 - packed[0] - packed[1] - packed[2];
        EXPECT_NEAR(static_cast<float>(rest) / 255.0F, weights[3], 0.5F / 255.0F);
        for (std::size_t bone = 0; bone < packed.size(); ++bone) {
          EXPECT_NEAR(
              static_cast<float>(packed[bone]), weights[bone] * 255.0F, 1.0F + 1.0e-3F);
          EXPECT_EQ(packed[bone] == 0U, weights[bone] == 0.0F);
        }
        EXPECT_EQ(rest == 0, fourth == 0)
            << "a bone that does not pull is not looked up";
      }
    }
  }
}

TEST(PackedCorner, ASoldiersCornerKeepsWhatTheShaderReads) {
  Render::GL::RiggedVertex vertex;
  vertex.position_bone_local = {0.1F, 1.7F, -0.3F};
  vertex.normal_bone_local = {0.0F, 0.0F, 1.0F};
  vertex.tex_coord = {-16.0F, 70.5F};
  vertex.bone_indices = {4U, 7U, 0U, 0U};
  vertex.bone_weights = {0.25F, 0.75F, 0.0F, 0.0F};
  vertex.color_role = 221U;
  const auto corners = Render::GL::packed_corners({vertex});
  ASSERT_EQ(corners.size(), 1U);
  EXPECT_EQ(corners[0].position, vertex.position_bone_local);
  EXPECT_EQ(corners[0].tex_coord, vertex.tex_coord);
  EXPECT_EQ(corners[0].bones, vertex.bone_indices);
  EXPECT_EQ(corners[0].weights, (std::array<std::uint8_t, 3>{64U, 191U, 0U}));
  EXPECT_EQ(corners[0].color_role, 221U);
  EXPECT_GT(unpack_direction(corners[0].normal).z(), 0.9999F);
}

} // namespace
