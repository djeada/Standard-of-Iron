#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <limits>
#include <memory>
#include <set>
#include <vector>

#include "render/cache/static_mesh_pack.h"
#include "render/geom/props/sculpted_props.h"
#include "render/geom/sculpt/mesh.h"

namespace {

using Render::GL::MergedBuildingVertex;
using Render::GL::Sculpt::Material;

class DeadTreeMeshTest : public ::testing::Test {
protected:
  void SetUp() override {
    m_mesh = Render::GL::StaticMeshLibrary::instance().load(
        name_of(Render::GL::SculptedProp::FallenTree));
    ASSERT_NE(m_mesh, nullptr) << "not baked; build bake_creature_assets";
    // The finest version only: the coarser ones have lost the thin ends.
    auto const& finest = m_mesh->levels[0];
    std::set<std::uint32_t> const corners(m_mesh->indices.begin() + finest.first_index,
                                          m_mesh->indices.begin() + finest.first_index +
                                              finest.index_count);
    for (std::uint32_t const corner : corners) {
      m_corners.push_back(m_mesh->vertices[corner]);
    }
  }

  static auto position(const MergedBuildingVertex& vertex) -> QVector3D {
    return {vertex.position[0], vertex.position[1], vertex.position[2]};
  }

  static auto is(const MergedBuildingVertex& vertex, Material material) -> bool {
    return vertex.material.back() == static_cast<int>(material);
  }

  // How thick the bole is there, limbs and roots left out.
  [[nodiscard]] auto girth_near(float x) const -> float {
    float low = std::numeric_limits<float>::max();
    float high = std::numeric_limits<float>::lowest();
    for (auto const& vertex : m_corners) {
      QVector3D const at = position(vertex);
      bool const wood = is(vertex, Material::Bark) || is(vertex, Material::Heartwood);
      if (wood && std::abs(at.x() - x) < 0.09F && at.y() < 0.40F) {
        low = std::min(low, at.z());
        high = std::max(high, at.z());
      }
    }
    return high - low;
  }

  std::shared_ptr<const Render::GL::MergedBuildingMesh> m_mesh;
  std::vector<MergedBuildingVertex> m_corners;
};

TEST_F(DeadTreeMeshTest, StaysAFallenLogWithNoUprightTrunk) {
  QVector3D low(1.0F, 1.0F, 1.0F);
  QVector3D high(-1.0F, -1.0F, -1.0F);
  for (auto const& vertex : m_corners) {
    QVector3D const at = position(vertex);
    for (int axis = 0; axis < 3; ++axis) {
      low[axis] = std::min(low[axis], at[axis]);
      high[axis] = std::max(high[axis], at[axis]);
    }
  }
  EXPECT_LT(high.y(), 0.70F);
  EXPECT_GT(high.x() - low.x(), 2.0F);
  EXPECT_GT(high.x() - low.x(), (high.y() + 0.10F) * 3.0F);
}

TEST_F(DeadTreeMeshTest, TapersFromTheRootsToTheTop) {
  float const foot = girth_near(-0.75F);
  float const middle = girth_near(0.15F);
  float const top = girth_near(0.90F);
  EXPECT_GT(foot, middle);
  EXPECT_GT(middle, top);
  EXPECT_GT(top, 0.10F);
}

TEST_F(DeadTreeMeshTest, LiesWithItsRootsAtOneEndAndItsBareTopAtTheOther) {
  float root_reach = 0.0F;
  float soil_x = 1.0F;
  int bare_top = 0;
  int barked_top = 0;
  for (auto const& vertex : m_corners) {
    QVector3D const at = position(vertex);
    if (at.x() < -0.95F && is(vertex, Material::Bark)) {
      root_reach = std::max(root_reach, at.y());
    }
    if (is(vertex, Material::Earth)) {
      soil_x = std::min(soil_x, at.x());
    }
    if (at.x() > 1.08F) {
      bare_top += is(vertex, Material::Heartwood) ? 1 : 0;
      barked_top += is(vertex, Material::Bark) ? 1 : 0;
    }
  }
  EXPECT_GT(root_reach, 0.45F) << "the roots no longer stand up out of the ground";
  EXPECT_LT(soil_x, -0.95F) << "no soil between the roots";
  EXPECT_GT(bare_top, 20);
  EXPECT_EQ(barked_top, 0) << "the bark is meant to have come off the broken top";
}

} // namespace
