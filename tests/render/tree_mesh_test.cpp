#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <ranges>
#include <string>
#include <vector>

#include "game/map/map_definition.h"
#include "render/geom/props/foliage_builder.h"
#include "render/geom/props/plant_mesh.h"
#include "render/geom/props/tree_mesh.h"

namespace {
using namespace Render::GL::BackendPipelines;
using Game::Map::WorldProp;

struct Species {
  std::string name;
  FoliageMesh mesh;
  // A wood holds hundreds of them, and all are drawn again for their shadows.
  std::size_t most_triangles;
};

auto trees() -> std::vector<Species> {
  return {{"pine", build_pine_tree_mesh(), 3400U},
          {"cypress", build_cypress_tree_mesh(), 1600U},
          {"olive", build_olive_tree_mesh(), 4500U},
          {"palm", build_palm_tree_mesh(), 1400U}};
}

auto undergrowth() -> std::vector<Species> {
  return {{"shrub", build_plant_mesh(PlantKind::Shrub), 460U},
          {"acanthus", build_plant_mesh(PlantKind::Acanthus), 260U},
          {"fern", build_plant_mesh(PlantKind::Fern), 260U},
          {"reeds", build_plant_mesh(PlantKind::Reeds), 200U}};
}

auto everything_that_grows() -> std::vector<Species> {
  auto all = trees();
  for (auto& plant : undergrowth()) {
    all.push_back(std::move(plant));
  }
  return all;
}

auto is_leaf(const FoliageVertex& vertex) -> bool {
  return vertex.open >= 0.0F;
}

TEST(FoliageMesh, EveryPlantIsSoundAndStaysWithinItsBudget) {
  for (const auto& [name, mesh, most_triangles] : everything_that_grows()) {
    SCOPED_TRACE(name);
    ASSERT_FALSE(mesh.vertices.empty());
    ASSERT_EQ(mesh.indices.size() % 3U, 0U);
    EXPECT_LE(mesh.indices.size() / 3U, most_triangles);
    // Its corners are numbered with 16 bits.
    EXPECT_LT(mesh.vertices.size(), 65536U);
    for (const auto& v : mesh.vertices) {
      ASSERT_TRUE(std::isfinite(v.position.lengthSquared()));
      ASSERT_NEAR(v.normal.length(), 1.0F, 0.001F);
    }
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3U) {
      ASSERT_LT(std::max({mesh.indices[i], mesh.indices[i + 1U], mesh.indices[i + 2U]}),
                mesh.vertices.size());
      const auto& a = mesh.vertices[mesh.indices[i]];
      const auto& b = mesh.vertices[mesh.indices[i + 1U]];
      const auto& c = mesh.vertices[mesh.indices[i + 2U]];
      const auto face =
          QVector3D::crossProduct(b.position - a.position, c.position - a.position);
      ASSERT_GT(face.lengthSquared(), 1.0e-14F) << "degenerate triangle " << i / 3U;
      EXPECT_GE(QVector3D::dotProduct(face, a.normal + b.normal + c.normal), 0.0F)
          << "triangle " << i / 3U << " faces away from the light on it";
    }
  }
}

// The fraction of `spray` runs across a leaf and its whole part is the leaf's number.
// The kind of leaf is added to `open`. Neither survives being mixed within a triangle.
TEST(FoliageMesh, NoTriangleMixesTwoSpraysOrTwoKindsOfLeaf) {
  for (const auto& [name, mesh, most_triangles] : everything_that_grows()) {
    SCOPED_TRACE(name);
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3U) {
      const auto& a = mesh.vertices[mesh.indices[i]];
      for (const std::size_t other : {i + 1U, i + 2U}) {
        const auto& b = mesh.vertices[mesh.indices[other]];
        ASSERT_EQ(is_leaf(a), is_leaf(b));
        if (is_leaf(a)) {
          ASSERT_EQ(std::floor(a.spray), std::floor(b.spray));
          ASSERT_EQ(std::floor(a.open / k_dry), std::floor(b.open / k_dry));
        }
      }
    }
  }
}

auto area_of_leaves(const FoliageMesh& mesh) -> float {
  float area = 0.0F;
  for (std::size_t i = 0; i < mesh.indices.size(); i += 3U) {
    const auto& a = mesh.vertices[mesh.indices[i]];
    if (is_leaf(a)) {
      area += 0.5F * QVector3D::crossProduct(
                         mesh.vertices[mesh.indices[i + 1U]].position - a.position,
                         mesh.vertices[mesh.indices[i + 2U]].position - a.position)
                         .length();
    }
  }
  return area;
}

TEST(FoliageModel, WholeBoughsCoverAsMuchAsTheirLeavesAndAreFarLighter) {
  for (auto& [name, mesh, most_triangles] : trees()) {
    SCOPED_TRACE(name);
    const FoliageMesh boughs =
        name == "pine"      ? build_pine_tree_mesh(Leafage::WholeBoughs)
        : name == "cypress" ? build_cypress_tree_mesh(Leafage::WholeBoughs)
        : name == "olive"   ? build_olive_tree_mesh(Leafage::WholeBoughs)
                            : build_palm_tree_mesh(Leafage::WholeBoughs);
    EXPECT_NEAR(area_of_leaves(boughs) / area_of_leaves(mesh), 1.0F, 0.20F);
    EXPECT_LT(boughs.indices.size() * 2U, mesh.indices.size());

    const auto model = foliage_model(mesh, boughs);
    const auto& levels = model.levels;
    ASSERT_GE(levels.count(), 2U);
    EXPECT_EQ(levels[levels.count() - 1U].index_count, boughs.indices.size());
    for (std::size_t i = 1; i < levels.count(); ++i) {
      EXPECT_GT(levels[i].error, levels[i - 1U].error);
      EXPECT_LT(levels[i].index_count, levels[i - 1U].index_count);
      EXPECT_LE(levels[i].first_index + levels[i].index_count, model.indices.size());
    }
    EXPECT_LT(std::ranges::max(model.indices), model.vertices.size());
  }
}

TEST(FoliageMesh, TreesStandOnTheGroundAndReachTheHeightTheMapGivesThem) {
  const std::array types{WorldProp::Type::PineTree,
                         WorldProp::Type::CypressTree,
                         WorldProp::Type::OliveTree,
                         WorldProp::Type::PalmTree};
  const auto all = trees();
  ASSERT_EQ(all.size(), types.size());
  for (std::size_t i = 0; i < all.size(); ++i) {
    SCOPED_TRACE(all[i].name);
    float bottom = 10.0F;
    float top = 0.0F;
    std::size_t leaves = 0;
    std::size_t bark = 0;
    for (const auto& v : all[i].mesh.vertices) {
      bottom = std::min(bottom, v.position.y());
      top = std::max(top, v.position.y());
      (is_leaf(v) ? leaves : bark) += 1U;
    }
    EXPECT_LE(bottom, 0.0F);
    EXPECT_GT(bottom, -0.06F);
    const float declared = Game::Map::world_prop_model_height(types[i]);
    EXPECT_GT(top, declared * 0.80F);
    EXPECT_LE(top, declared * 1.10F);
    EXPECT_GT(leaves, 500U);
    EXPECT_GT(bark, 20U);
  }
}

TEST(FoliageMesh, AnOliveKeepsItsLeavesOffTheGroundAndInsideItsFootprint) {
  for (const auto& v : build_olive_tree_mesh().vertices) {
    if (is_leaf(v)) {
      EXPECT_GT(v.position.y(), 0.30F);
    }
    EXPECT_LT(std::hypot(v.position.x(), v.position.z()), 0.80F);
  }
}

TEST(FoliageMesh, TheScaleOfUndergrowthIsItsHeight) {
  for (const auto& [name, mesh, most_triangles] : undergrowth()) {
    SCOPED_TRACE(name);
    float top = 0.0F;
    for (const auto& v : mesh.vertices) {
      top = std::max(top, v.position.y());
    }
    EXPECT_GT(top, 0.80F);
    EXPECT_LT(top, 1.25F);
  }
}
} // namespace
