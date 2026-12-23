#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

#include "game/map/terrain.h"
#include "render/geom/mesh.h"
#include "render/ground/terrain_mesh_builder.h"
#include "render/ground/terrain_quad_tessellation.h"
#include "render/ground/terrain_vertex_masks.h"

namespace {

using Game::Map::TerrainType;

TEST(TerrainVertexMasksTest, EntryMaskAndLandformSurviveThePackedAttribute) {
  for (float entry : {0.0F, 0.25F, 0.5F, 0.97F, 1.0F}) {
    for (float hill : {0.0F, 0.25F, 0.5F, 1.0F}) {
      for (float mountain : {0.0F, 0.5F, 1.0F}) {
        const float packed =
            Render::Ground::pack_entry_and_landform(entry, hill, mountain);
        const auto unpacked = Render::Ground::unpack_entry_and_landform(packed);
        EXPECT_NEAR(unpacked.entry_mask, entry, 2.0e-3F);
        EXPECT_FLOAT_EQ(unpacked.hill, hill);
        EXPECT_FLOAT_EQ(unpacked.mountain, mountain);
      }
    }
  }
}

TEST(TerrainVertexMasksTest, LandformWeightsFadeAcrossAHillRim) {
  const int size = 8;
  std::vector<TerrainType> types(static_cast<std::size_t>(size * size),
                                 TerrainType::Flat);
  for (int z = 0; z < size; ++z) {
    for (int x = 4; x < size; ++x) {
      types[static_cast<std::size_t>(z * size + x)] = TerrainType::Hill;
    }
  }
  const auto weights = Render::Ground::compute_landform_weights(types, size, size);
  const auto hill_at = [&](int x) {
    return weights.hill[static_cast<std::size_t>(4 * size + x)];
  };
  EXPECT_FLOAT_EQ(hill_at(1), 0.0F);
  EXPECT_FLOAT_EQ(hill_at(6), 1.0F);
  EXPECT_GT(hill_at(4), hill_at(3));
  EXPECT_GT(hill_at(3), 0.0F);
  EXPECT_LT(hill_at(4), 1.0F);
  for (const float mountain : weights.mountain) {
    EXPECT_FLOAT_EQ(mountain, 0.0F);
  }
}

TEST(TerrainVertexMasksTest, QuadTessellationFollowsTheChosenDiagonal) {
  std::vector<unsigned int> falling;
  Render::Ground::append_quad_triangles(falling, 0U, 1U, 2U, 3U, false);
  EXPECT_EQ(falling, (std::vector<unsigned int>{0U, 1U, 2U, 2U, 1U, 3U}));

  std::vector<unsigned int> rising;
  Render::Ground::append_quad_triangles(rising, 0U, 1U, 2U, 3U, true);
  EXPECT_EQ(rising, (std::vector<unsigned int>{0U, 1U, 3U, 0U, 3U, 2U}));

  std::vector<unsigned int> subdivided;
  Render::Ground::append_subdivided_quad_triangles(
      subdivided, {0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U}, true);
  ASSERT_EQ(subdivided.size(), 24U);
  EXPECT_EQ(subdivided[0], 0U);
  EXPECT_EQ(subdivided[2], 4U)
      << "the first sub-quad creases through the centre vertex";
}

auto build_ground(int size,
                  const std::vector<float>& heights,
                  const std::vector<TerrainType>& types)
    -> std::unique_ptr<Render::GL::Mesh> {
  const std::vector<bool> no_entrances;
  return Render::Ground::TerrainMeshBuilder({.width = size,
                                             .height = size,
                                             .tile_size = 1.0F,
                                             .heights = heights,
                                             .terrain_types = types,
                                             .hill_entrances = no_entrances})
      .build();
}

TEST(TerrainMeshBuilderTest, LevelGroundTakesTwoTrianglesForAWholePiece) {
  const int size = 2 * Render::Ground::TerrainMeshBuilder::k_piece_cells + 1;
  const std::vector<float> heights(static_cast<std::size_t>(size * size), 1.5F);
  const std::vector<TerrainType> types(heights.size(), TerrainType::Flat);
  const auto ground = build_ground(size, heights, types);
  ASSERT_NE(ground, nullptr);
  EXPECT_EQ(ground->pieces().size(), 4U);
  EXPECT_EQ(ground->get_indices().size() / 3U, 8U);
}

TEST(TerrainMeshBuilderTest, EveryCellOfTheMapStaysWhereItWas) {
  const int size = 81;
  std::vector<float> heights(static_cast<std::size_t>(size * size), 0.0F);
  std::vector<TerrainType> types(heights.size(), TerrainType::Flat);
  for (int z = 0; z < size; ++z) {
    for (int x = 0; x < size; ++x) {
      const auto at = static_cast<std::size_t>(z * size + x);
      const float from_top =
          std::hypot(static_cast<float>(x) - 40.0F, static_cast<float>(z) - 40.0F);
      heights[at] = std::max(0.0F, 6.0F - from_top * 0.4F);
      types[at] = heights[at] > 0.0F ? TerrainType::Hill : TerrainType::Flat;
    }
  }
  const auto ground = build_ground(size, heights, types);
  ASSERT_NE(ground, nullptr);
  const auto& vertices = ground->get_vertices();
  const auto& indices = ground->get_indices();
  EXPECT_LT(indices.size() / 3U, static_cast<std::size_t>((size - 1) * (size - 1) * 2));

  std::vector<bool> covered(heights.size(), false);
  bool hill_vertex_carries_weight = false;
  for (std::size_t i = 0; i < indices.size(); i += 3U) {
    const auto& a = vertices[indices[i]];
    const auto& b = vertices[indices[i + 1U]];
    const auto& c = vertices[indices[i + 2U]];
    hill_vertex_carries_weight |=
        Render::Ground::unpack_entry_and_landform(a.tex_coord[1]).hill >= 1.0F;
    const float x1 = b.position[0] - a.position[0];
    const float z1 = b.position[2] - a.position[2];
    const float x2 = c.position[0] - a.position[0];
    const float z2 = c.position[2] - a.position[2];
    const float area = z1 * x2 - x1 * z2;
    ASSERT_GT(area, 0.0F) << "a triangle of the ground faces down";
    const auto cells = [](float p, float q, float r) {
      return std::array<int, 2>{static_cast<int>(std::ceil(std::min({p, q, r}))) + 40,
                                static_cast<int>(std::floor(std::max({p, q, r}))) + 40};
    };
    const auto across = cells(a.position[0], b.position[0], c.position[0]);
    const auto down = cells(a.position[2], b.position[2], c.position[2]);
    for (int z = down[0]; z <= down[1]; ++z) {
      for (int x = across[0]; x <= across[1]; ++x) {
        const float dx = static_cast<float>(x - 40) - a.position[0];
        const float dz = static_cast<float>(z - 40) - a.position[2];
        const float s = (dz * x2 - dx * z2) / area;
        const float t = (z1 * dx - x1 * dz) / area;
        if (s < 0.0F || t < 0.0F || s + t > 1.0F) {
          continue;
        }
        const float drawn = a.position[1] + s * (b.position[1] - a.position[1]) +
                            t * (c.position[1] - a.position[1]);
        const auto at = static_cast<std::size_t>(z * size + x);
        ASSERT_NEAR(drawn, heights[at], 0.0025F) << "at cell " << x << ", " << z;
        covered[at] = true;
      }
    }
  }
  EXPECT_TRUE(hill_vertex_carries_weight);
  EXPECT_EQ(std::count(covered.begin(), covered.end(), false), 0)
      << "there are holes in the ground";
}

} // namespace
