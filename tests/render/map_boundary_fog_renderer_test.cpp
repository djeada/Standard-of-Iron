#include <algorithm>
#include <cstddef>
#include <gtest/gtest.h>
#include <vector>

#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "render/frame/world_view.h"
#include "render/ground/map_boundary_fog_renderer.h"

using Render::GL::MapBoundaryFogRenderer;

namespace {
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
  EXPECT_EQ(renderer.mountain_triangle_count(), 0U);
}

TEST(MapBoundaryFogRendererTest, ConfigureWithZeroWidthProducesNoTriangles) {
  MapBoundaryFogRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(0, 50, 1.0F);
  EXPECT_EQ(renderer.mountain_triangle_count(), 0U);
}

TEST(MapBoundaryFogRendererTest, ConfigureWithZeroHeightProducesNoTriangles) {
  MapBoundaryFogRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(50, 0, 1.0F);
  EXPECT_EQ(renderer.mountain_triangle_count(), 0U);
}

TEST(MapBoundaryFogRendererTest, ConfigureWithNegativeDimsProducesNoTriangles) {
  MapBoundaryFogRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(-1, 50, 1.0F);
  EXPECT_EQ(renderer.mountain_triangle_count(), 0U);
  renderer.configure(50, -1, 1.0F);
  EXPECT_EQ(renderer.mountain_triangle_count(), 0U);
}

TEST(MapBoundaryFogRendererTest, ConfigureWithValidDimsProducesTriangles) {
  MapBoundaryFogRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(20, 20, 1.0F);
  EXPECT_GT(renderer.mountain_triangle_count(), 0U);
  EXPECT_GT(renderer.mountain_height_span(), 8.0F);
  EXPECT_NE(renderer.mountain_geometry_signature(), 0U);
}

TEST(MapBoundaryFogRendererTest, TileSizeDoesNotAffectTriangleCount) {
  MapBoundaryFogRenderer r1;
  r1.set_world_view(Render::WorldView::of(Game::Session::SessionContext::active()));
  MapBoundaryFogRenderer r2;
  r2.set_world_view(Render::WorldView::of(Game::Session::SessionContext::active()));
  r1.configure(30, 30, 1.0F);
  r2.configure(30, 30, 2.5F);
  EXPECT_EQ(r1.mountain_triangle_count(), r2.mountain_triangle_count());
}

TEST(MapBoundaryFogRendererTest, ReconfigureWithSmallerMapReducesTriangles) {
  MapBoundaryFogRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(50, 50, 1.0F);
  const std::size_t large_count = renderer.mountain_triangle_count();

  renderer.configure(10, 10, 1.0F);
  const std::size_t small_count = renderer.mountain_triangle_count();

  EXPECT_LT(small_count, large_count);
}

TEST(MapBoundaryFogRendererTest, ReconfigureToZeroClearsTriangles) {
  MapBoundaryFogRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(50, 50, 1.0F);
  ASSERT_GT(renderer.mountain_triangle_count(), 0U);

  renderer.configure(0, 50, 1.0F);
  EXPECT_EQ(renderer.mountain_triangle_count(), 0U);
}

TEST(MapBoundaryFogRendererTest, LargeMapTriangleCountIsWithinBudget) {
  MapBoundaryFogRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(200, 200, 1.0F);
  constexpr std::size_t k_max_budget = 100000U;
  EXPECT_LE(renderer.mountain_triangle_count(), k_max_budget);
}

TEST(MapBoundaryFogRendererTest, MountainGeometryTracksBiomeSeed) {
  TerrainServiceScopeReset reset;
  restore_flat_terrain(20, 20, 1.0F, 1337U, 0.07F);

  MapBoundaryFogRenderer first;
  first.set_world_view(Render::WorldView::of(Game::Session::SessionContext::active()));
  first.configure(20, 20, 1.0F);
  const auto first_signature = first.mountain_geometry_signature();

  restore_flat_terrain(20, 20, 1.0F, 7331U, 0.07F);

  MapBoundaryFogRenderer second;
  second.set_world_view(Render::WorldView::of(Game::Session::SessionContext::active()));
  second.configure(20, 20, 1.0F);
  EXPECT_NE(first_signature, second.mountain_geometry_signature());
}

TEST(MapBoundaryFogRendererTest, MountainGeometryTracksBiomeFrequency) {
  TerrainServiceScopeReset reset;
  restore_flat_terrain(20, 20, 1.0F, 1337U, 0.03F);

  MapBoundaryFogRenderer sparse;
  sparse.set_world_view(Render::WorldView::of(Game::Session::SessionContext::active()));
  sparse.configure(20, 20, 1.0F);
  const auto sparse_signature = sparse.mountain_geometry_signature();

  restore_flat_terrain(20, 20, 1.0F, 1337U, 0.14F);

  MapBoundaryFogRenderer dense;
  dense.set_world_view(Render::WorldView::of(Game::Session::SessionContext::active()));
  dense.configure(20, 20, 1.0F);
  EXPECT_NE(sparse_signature, dense.mountain_geometry_signature());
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

  EXPECT_GT(large_tiles.mountain_height_span(),
            small_tiles.mountain_height_span() * 1.65F);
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
