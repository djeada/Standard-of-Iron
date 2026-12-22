#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>

#include "render/geom/props/waterbird_mesh.h"

namespace {
using namespace Render::GL;

auto vector(std::array<float, 3> const& a) -> QVector3D {
  return {a[0], a[1], a[2]};
}

TEST(Waterbirds, MovingPartsHaveFiniteNormalsAndOutwardFacesAtBothDistances) {
  for (auto const species : {Waterbird::Gull, Waterbird::Goose}) {
    unsigned full = 0;
    for (bool distant : {false, true}) {
      std::array<bool, static_cast<unsigned>(BirdJoint::Count)> present{};
      unsigned faces = 0;
      float sole = 1.0F;
      for (auto const& part : build_waterbird_mesh(species, distant)) {
        auto const joint = static_cast<unsigned>(part.joint);
        ASSERT_LT(joint, present.size());
        present[joint] = true;
        ASSERT_FALSE(part.vertices.empty());
        ASSERT_FALSE(part.indices.empty());
        ASSERT_EQ(part.indices.size() % 3, 0U);
        for (auto const& v : part.vertices) {
          ASSERT_TRUE(std::isfinite(vector(v.position).lengthSquared()));
          ASSERT_NEAR(vector(v.normal).length(), 1.0F, .001F);
          if (part.joint == BirdJoint::LeftFoot || part.joint == BirdJoint::RightFoot)
            sole = std::min(sole, v.position[1]);
        }
        for (auto const i : part.indices)
          ASSERT_LT(i, part.vertices.size());
        for (std::size_t i = 0; i < part.indices.size(); i += 3) {
          auto const& a = part.vertices[part.indices[i]];
          auto const& b = part.vertices[part.indices[i + 1]];
          auto const& c = part.vertices[part.indices[i + 2]];
          auto const face =
              QVector3D::crossProduct(vector(b.position) - vector(a.position),
                                      vector(c.position) - vector(a.position));
          auto const smooth = vector(a.normal) + vector(b.normal) + vector(c.normal);
          ASSERT_GT(QVector3D::dotProduct(face, smooth), 0.0F);
          ++faces;
        }
      }
      for (auto joint : {BirdJoint::Body, BirdJoint::LeftWing, BirdJoint::RightWing})
        EXPECT_TRUE(present[static_cast<unsigned>(joint)]);
      if (species == Waterbird::Goose) {
        EXPECT_TRUE(
            std::all_of(present.begin(), present.end(), [](bool p) { return p; }));
        EXPECT_NEAR(sole, -.212F, .001F);
      }
      if (!distant) {
        full = faces;
        EXPECT_LT(full, 4000U);
      } else {
        EXPECT_LT(faces, full / 2);
      }
    }
  }
}
} // namespace
