#include <algorithm>
#include <cmath>
#include <cstddef>
#include <gtest/gtest.h>
#include <limits>
#include <vector>

#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "render/frame/world_view.h"
#include "render/ground/map_boundary_fog_renderer.h"

using Render::GL::MapBoundaryFogRenderer;

namespace {

auto triangle_count(const MapBoundaryFogRenderer& renderer) -> std::size_t {
  return renderer.mesh() == nullptr ? 0U : renderer.mesh()->get_indices().size() / 3U;
}

auto height_span(const MapBoundaryFogRenderer& renderer) -> float {
  float low = std::numeric_limits<float>::max();
  float high = std::numeric_limits<float>::lowest();
  for (const auto& vertex : renderer.mesh()->get_vertices()) {
    low = std::min(low, vertex.position[1]);
    high = std::max(high, vertex.position[1]);
  }
  return high - low;
}

auto heights_of(const MapBoundaryFogRenderer& renderer) -> std::vector<float> {
  std::vector<float> heights;
  for (const auto& vertex : renderer.mesh()->get_vertices()) {
    heights.push_back(vertex.position[1]);
  }
  return heights;
}

struct TerrainServiceScopeReset {
  ~TerrainServiceScopeReset() { Game::Map::TerrainService::instance().clear(); }
};

void restore_flat_terrain(
    int width, int height, float tile_size, std::uint32_t seed, float frequency) {
  std::vector<float> heights(static_cast<std::size_t>(width * height), 0.0F);
  std::vector<Game::Map::TerrainType> terrain_types(heights.size(),
                                                    Game::Map::TerrainType::Flat);
  Game::Map::BiomeSettings biome;
  biome.seed = seed;
  biome.height_noise_frequency = frequency;
  Game::Map::TerrainService::instance().restore_from_serialized(
      width, height, tile_size, heights, terrain_types, {}, {}, {}, biome);
}

TEST(MapBoundaryFogRendererTest, DefaultConstructedHasNoTriangles) {
  MapBoundaryFogRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  EXPECT_EQ(triangle_count(renderer), 0U);
}

TEST(MapBoundaryFogRendererTest, ConfigureWithZeroWidthProducesNoTriangles) {
  MapBoundaryFogRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(0, 50, 1.0F);
  EXPECT_EQ(triangle_count(renderer), 0U);
}

TEST(MapBoundaryFogRendererTest, ConfigureWithZeroHeightProducesNoTriangles) {
  MapBoundaryFogRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(50, 0, 1.0F);
  EXPECT_EQ(triangle_count(renderer), 0U);
}

TEST(MapBoundaryFogRendererTest, ConfigureWithNegativeDimsProducesNoTriangles) {
  MapBoundaryFogRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(-1, 50, 1.0F);
  EXPECT_EQ(triangle_count(renderer), 0U);
  renderer.configure(50, -1, 1.0F);
  EXPECT_EQ(triangle_count(renderer), 0U);
}

TEST(MapBoundaryFogRendererTest, ConfigureWithValidDimsProducesTriangles) {
  MapBoundaryFogRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(20, 20, 1.0F);
  EXPECT_GT(triangle_count(renderer), 0U);
  EXPECT_GT(height_span(renderer), 8.0F);
}

TEST(MapBoundaryFogRendererTest, SurroundsTheMapAndLeavesItOut) {
  MapBoundaryFogRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(60, 40, 1.0F);
  ASSERT_NE(renderer.mesh(), nullptr);

  const auto& vertices = renderer.mesh()->get_vertices();
  const auto& indices = renderer.mesh()->get_indices();
  double area = 0.0;
  float reach_x = 0.0F;
  float reach_z = 0.0F;
  for (std::size_t i = 0; i < indices.size(); i += 3U) {
    const auto& a = vertices[indices[i]].position;
    const auto& b = vertices[indices[i + 1U]].position;
    const auto& c = vertices[indices[i + 2U]].position;
    const double faces_up =
        (double{b[2]} - a[2]) * (c[0] - a[0]) - (double{b[0]} - a[0]) * (c[2] - a[2]);
    ASSERT_GT(faces_up, 0.0) << "a triangle of the horizon faces down";
    area += faces_up * 0.5;
    const float x = (a[0] + b[0] + c[0]) / 3.0F;
    const float z = (a[2] + b[2] + c[2]) / 3.0F;
    ASSERT_FALSE(std::abs(x) < 28.0F && std::abs(z) < 18.0F)
        << "the horizon covers the map at " << x << ", " << z;
    for (const auto* const corner : {&a, &b, &c}) {
      reach_x = std::max(reach_x, std::abs((*corner)[0]));
      reach_z = std::max(reach_z, std::abs((*corner)[2]));
    }
  }
  // One step of the grid lies under the border of the map.
  const double whole = 4.0 * reach_x * reach_z;
  const double map = 59.0 * 39.0;
  EXPECT_LT(area, whole - map + 2.0 * (59.0 + 39.0));
  EXPECT_GT(area, whole - map);
}

TEST(MapBoundaryFogRendererTest, IsCutIntoPiecesSoThatOnlyTheVisibleOnesAreDrawn) {
  MapBoundaryFogRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(200, 200, 1.0F);
  ASSERT_NE(renderer.mesh(), nullptr);
  EXPECT_GE(renderer.mesh()->pieces().size(), 30U);
}

TEST(MapBoundaryFogRendererTest, ReconfigureWithSmallerMapReducesTriangles) {
  MapBoundaryFogRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(50, 50, 1.0F);
  const std::size_t large_count = triangle_count(renderer);

  renderer.configure(10, 10, 1.0F);
  const std::size_t small_count = triangle_count(renderer);

  EXPECT_LT(small_count, large_count);
}

TEST(MapBoundaryFogRendererTest, ReconfigureToZeroClearsTriangles) {
  MapBoundaryFogRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(50, 50, 1.0F);
  ASSERT_GT(triangle_count(renderer), 0U);

  renderer.configure(0, 50, 1.0F);
  EXPECT_EQ(triangle_count(renderer), 0U);
}

TEST(MapBoundaryFogRendererTest, LargeMapTriangleCountIsWithinBudget) {
  MapBoundaryFogRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(200, 200, 1.0F);
  constexpr std::size_t k_max_budget = 100000U;
  EXPECT_LE(triangle_count(renderer), k_max_budget);
}

TEST(MapBoundaryFogRendererTest, TheBackdropStaysBelowOpenWaterPastTheMapEdge) {
  TerrainServiceScopeReset reset;
  constexpr int side = 61;
  constexpr float level = -0.6F;
  Game::Map::Lake sea;
  sea.center = {80.0F, level, 0.0F};
  sea.width = 160.0F;
  sea.depth = 300.0F;
  sea.elevation_mode = Game::Map::WaterElevationMode::Authored;
  const std::vector<float> heights(side * side, 0.0F);
  const std::vector<Game::Map::TerrainType> types(side * side,
                                                  Game::Map::TerrainType::Flat);
  Game::Map::TerrainService::instance().restore_from_serialized(
      side, side, 1.0F, heights, types, {}, {}, {}, {}, {}, {}, {sea});
  MapBoundaryFogRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(side, side, 1.0F);
  ASSERT_NE(renderer.mesh(), nullptr);

  bool wet = false;
  bool dry = false;
  for (const auto& vertex : renderer.mesh()->get_vertices()) {
    const auto& p = vertex.position;
    if (p[0] >= 30.0F && Game::Map::point_in_lake(sea, p[0], p[2])) {
      wet = true;
      EXPECT_LE(p[1], level - Game::Map::k_lake_bed_depth);
    }
    dry |= p[0] < -30.0F && p[1] > 1.0F;
  }
  EXPECT_TRUE(wet);
  EXPECT_TRUE(dry);
}

TEST(MapBoundaryFogRendererTest, MountainGeometryTracksBiomeSeed) {
  TerrainServiceScopeReset reset;
  restore_flat_terrain(20, 20, 1.0F, 1337U, 0.07F);

  MapBoundaryFogRenderer first;
  first.set_world_view(Render::WorldView::of(Game::Session::SessionContext::active()));
  first.configure(20, 20, 1.0F);
  const auto first_heights = heights_of(first);

  restore_flat_terrain(20, 20, 1.0F, 7331U, 0.07F);

  MapBoundaryFogRenderer second;
  second.set_world_view(Render::WorldView::of(Game::Session::SessionContext::active()));
  second.configure(20, 20, 1.0F);
  EXPECT_NE(first_heights, heights_of(second));
}

TEST(MapBoundaryFogRendererTest, MountainGeometryTracksBiomeFrequency) {
  TerrainServiceScopeReset reset;
  restore_flat_terrain(20, 20, 1.0F, 1337U, 0.03F);

  MapBoundaryFogRenderer sparse;
  sparse.set_world_view(Render::WorldView::of(Game::Session::SessionContext::active()));
  sparse.configure(20, 20, 1.0F);
  const auto sparse_heights = heights_of(sparse);

  restore_flat_terrain(20, 20, 1.0F, 1337U, 0.14F);

  MapBoundaryFogRenderer dense;
  dense.set_world_view(Render::WorldView::of(Game::Session::SessionContext::active()));
  dense.configure(20, 20, 1.0F);
  EXPECT_NE(sparse_heights, heights_of(dense));
}

TEST(MapBoundaryFogRendererTest, MountainsScaleWithTileSize) {
  MapBoundaryFogRenderer small_tiles;
  small_tiles.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  small_tiles.configure(40, 40, 1.0F);

  MapBoundaryFogRenderer large_tiles;
  large_tiles.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  large_tiles.configure(40, 40, 2.0F);

  EXPECT_GT(height_span(large_tiles), height_span(small_tiles) * 1.65F);
}

TEST(MapBoundaryFogRendererTest, Tiny1x1MapDoesNotCrash) {
  MapBoundaryFogRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(1, 1, 1.0F);
}

TEST(MapBoundaryFogRendererTest, SatisfiesIRenderPassInterface) {
  MapBoundaryFogRenderer concrete;
  concrete.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  Render::GL::IDrawSource* pass = static_cast<Render::GL::IDrawSource*>(&concrete);
  EXPECT_NE(pass, nullptr);
}

} // namespace
