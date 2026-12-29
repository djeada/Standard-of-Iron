#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <ranges>

#include "game/map/terrain.h"
#include "render/geom/mesh.h"
#include "render/ground/linear_feature_geometry.h"

namespace {

auto interpolate_triangle_height_at(const Render::GL::Vertex& a,
                                    const Render::GL::Vertex& b,
                                    const Render::GL::Vertex& c,
                                    float x,
                                    float z) -> std::optional<float> {
  float const ax = a.position[0];
  float const az = a.position[2];
  float const bx = b.position[0];
  float const bz = b.position[2];
  float const cx = c.position[0];
  float const cz = c.position[2];

  float const denom = (bz - cz) * (ax - cx) + (cx - bx) * (az - cz);
  if (std::abs(denom) < 1e-6F) {
    return std::nullopt;
  }

  float const w0 = ((bz - cz) * (x - cx) + (cx - bx) * (z - cz)) / denom;
  float const w1 = ((cz - az) * (x - cx) + (ax - cx) * (z - cz)) / denom;
  float const w2 = 1.0F - w0 - w1;
  constexpr float k_epsilon = 1e-4F;
  if (w0 < -k_epsilon || w1 < -k_epsilon || w2 < -k_epsilon) {
    return std::nullopt;
  }

  return w0 * a.position[1] + w1 * b.position[1] + w2 * c.position[1];
}

TEST(LinearFeatureGeometryTest, BuildsRoadRibbonMeshWithConfiguredYOffset) {
  Render::Ground::LinearFeatureRibbonSettings settings;
  settings.sample_step = 0.5F;
  settings.min_length_steps = 8;
  settings.edge_noise_frequencies = {1.5F, 4.0F, 0.0F};
  settings.edge_noise_weights = {0.6F, 0.4F, 0.0F};
  settings.width_variation_scale = 0.15F;
  settings.meander_length_scale = 0.1F;
  settings.y_offset = Game::Map::k_road_surface_y_offset;

  auto mesh = Render::Ground::build_linear_ribbon_mesh(
      {QVector3D(-2.0F, 0.0F, 0.0F), QVector3D(2.0F, 0.0F, 0.0F), 2.0F},
      1.0F,
      settings);

  ASSERT_NE(mesh, nullptr);
  EXPECT_FALSE(mesh->get_vertices().empty());
  EXPECT_FALSE(mesh->get_indices().empty());
  EXPECT_FLOAT_EQ(mesh->get_vertices().front().position[1],
                  Game::Map::k_road_surface_y_offset);
}

TEST(LinearFeatureGeometryTest, BuildsRoadRibbonMeshAlongTerrainHeightMap) {
  std::vector<float> const heights = {
      0.0F, 1.0F, 2.0F, 3.0F, 4.0F, 0.0F, 1.0F, 2.0F, 3.0F, 4.0F, 0.0F, 1.0F, 2.0F,
      3.0F, 4.0F, 0.0F, 1.0F, 2.0F, 3.0F, 4.0F, 0.0F, 1.0F, 2.0F, 3.0F, 4.0F};
  std::vector<Game::Map::TerrainType> const terrain_types(heights.size(),
                                                          Game::Map::TerrainType::Flat);
  Game::Map::TerrainHeightMap height_map(5, 5, 1.0F);
  height_map.restore_from_data(heights, terrain_types, {}, {});

  Render::Ground::LinearFeatureRibbonSettings settings;
  settings.sample_step = 1.0F;
  settings.min_length_steps = 2;
  settings.y_offset = Game::Map::k_road_surface_y_offset;
  settings.height_map = &height_map;

  auto mesh = Render::Ground::build_linear_ribbon_mesh(
      {QVector3D(-2.0F, 0.0F, 0.0F), QVector3D(2.0F, 0.0F, 0.0F), 2.0F},
      1.0F,
      settings);

  ASSERT_NE(mesh, nullptr);
  ASSERT_GE(mesh->get_vertices().size(), 4U);
  EXPECT_FLOAT_EQ(
      mesh->get_vertices().front().position[1],
      Game::Map::road_surface_world_y(height_map.get_height_at(-2.0F, 0.0F)));
  EXPECT_FLOAT_EQ(
      mesh->get_vertices().back().position[1],
      Game::Map::road_surface_world_y(height_map.get_height_at(2.0F, 0.0F)));
}

TEST(LinearFeatureGeometryTest, BuildsRoadRibbonMeshAboveCrossSlopeTerrain) {
  std::vector<float> const heights = {
      0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F, 1.0F, 1.0F, 1.0F, 1.0F, 2.0F, 2.0F, 2.0F,
      2.0F, 2.0F, 3.0F, 3.0F, 3.0F, 3.0F, 3.0F, 4.0F, 4.0F, 4.0F, 4.0F, 4.0F};
  std::vector<Game::Map::TerrainType> const terrain_types(heights.size(),
                                                          Game::Map::TerrainType::Flat);
  Game::Map::TerrainHeightMap height_map(5, 5, 1.0F);
  height_map.restore_from_data(heights, terrain_types, {}, {});

  Render::Ground::LinearFeatureRibbonSettings settings;
  settings.sample_step = 1.0F;
  settings.min_length_steps = 2;
  settings.y_offset = Game::Map::k_road_surface_y_offset;
  settings.height_map = &height_map;

  auto mesh = Render::Ground::build_linear_ribbon_mesh(
      {QVector3D(-2.0F, 0.0F, 0.0F), QVector3D(2.0F, 0.0F, 0.0F), 2.0F},
      1.0F,
      settings);

  ASSERT_NE(mesh, nullptr);
  ASSERT_GE(mesh->get_vertices().size(), 4U);
  EXPECT_FLOAT_EQ(
      mesh->get_vertices()[0].position[1],
      Game::Map::road_surface_world_y(height_map.get_height_at(-2.0F, -1.0F)));
  EXPECT_FLOAT_EQ(
      mesh->get_vertices()[1].position[1],
      Game::Map::road_surface_world_y(height_map.get_height_at(-2.0F, 1.0F)));
}

TEST(LinearFeatureGeometryTest, SamplesRoadInteriorAboveLocalizedTerrainHump) {
  std::vector<float> const heights = {
      0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.1F, 0.2F, 0.1F, 0.0F, 0.0F, 0.2F, 1.0F,
      0.2F, 0.0F, 0.0F, 0.1F, 0.2F, 0.1F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F};
  std::vector<Game::Map::TerrainType> const terrain_types(heights.size(),
                                                          Game::Map::TerrainType::Flat);
  Game::Map::TerrainHeightMap height_map(5, 5, 1.0F);
  height_map.restore_from_data(heights, terrain_types, {}, {});

  Render::Ground::LinearFeatureRibbonSettings settings;
  settings.sample_step = 1.0F;
  settings.min_length_steps = 2;
  settings.cross_section_segments = 4;
  settings.y_offset = Game::Map::k_road_surface_y_offset;
  settings.sample_terrain_envelope = true;
  settings.height_map = &height_map;

  auto mesh = Render::Ground::build_linear_ribbon_mesh(
      {QVector3D(-2.0F, 0.0F, 0.0F), QVector3D(2.0F, 0.0F, 0.0F), 2.0F},
      1.0F,
      settings);

  ASSERT_NE(mesh, nullptr);
  auto const& vertices = mesh->get_vertices();
  auto const& indices = mesh->get_indices();
  ASSERT_FALSE(vertices.empty());
  ASSERT_FALSE(indices.empty());

  for (float world_x = -1.75F; world_x <= 1.75F; world_x += 0.25F) {
    for (float world_z = -0.90F; world_z <= 0.90F; world_z += 0.15F) {
      std::optional<float> road_height;
      for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
        auto const maybe_height =
            interpolate_triangle_height_at(vertices[indices[i]],
                                           vertices[indices[i + 1]],
                                           vertices[indices[i + 2]],
                                           world_x,
                                           world_z);
        if (maybe_height.has_value()) {
          if (!road_height.has_value() || *maybe_height > *road_height) {
            road_height = *maybe_height;
          }
        }
      }

      ASSERT_TRUE(road_height.has_value());
      EXPECT_GE(
          *road_height + 1e-4F,
          Game::Map::road_surface_world_y(height_map.get_height_at(world_x, world_z)));
    }
  }
}

TEST(LinearFeatureGeometryTest, BuildsRiverRibbonMeshWithMeanderSupport) {
  Render::Ground::LinearFeatureRibbonSettings settings;
  settings.sample_step = 0.5F;
  settings.min_length_steps = 8;
  settings.edge_noise_frequencies = {2.0F, 5.0F, 10.0F};
  settings.edge_noise_weights = {0.5F, 0.3F, 0.2F};
  settings.width_variation_scale = 0.35F;
  settings.meander_frequency = 3.0F;
  settings.meander_length_scale = 0.1F;
  settings.meander_amplitude = 0.3F;

  auto mesh = Render::Ground::build_linear_ribbon_mesh(
      {QVector3D(0.0F, 0.0F, -2.0F), QVector3D(0.0F, 0.0F, 2.0F), 3.0F},
      1.0F,
      settings);

  ASSERT_NE(mesh, nullptr);
  EXPECT_GT(mesh->get_vertices().size(), 8U);
  EXPECT_GT(mesh->get_indices().size(), 6U);
  EXPECT_FLOAT_EQ(mesh->get_vertices().front().position[1], 0.0F);
}

TEST(LinearFeatureGeometryTest, RiverProfileIgnoresTerrainHumps) {
  std::vector<float> const heights(25U, 20.0F);
  std::vector<Game::Map::TerrainType> const terrain_types(
      heights.size(), Game::Map::TerrainType::Mountain);
  Game::Map::TerrainHeightMap height_map(5, 5, 1.0F);
  height_map.restore_from_data(heights, terrain_types, {}, {});

  Render::Ground::LinearFeatureRibbonSettings settings =
      Render::Ground::make_river_ribbon_settings();
  settings.sample_step = 1.0F;
  settings.min_length_steps = 2;
  settings.cross_section_segments = 4;
  settings.height_map = &height_map;
  settings.use_segment_elevation_profile = true;
  settings.y_offset = 0.02F;

  auto mesh = Render::Ground::build_linear_ribbon_mesh(
      {QVector3D(-2.0F, 1.0F, 0.0F), QVector3D(2.0F, 3.0F, 0.0F), 2.0F},
      1.0F,
      settings);

  ASSERT_NE(mesh, nullptr);
  auto const& vertices = mesh->get_vertices();
  const std::size_t vertices_per_row =
      static_cast<std::size_t>(settings.cross_section_segments + 1);
  ASSERT_GE(vertices.size(), vertices_per_row * 2U);

  for (std::size_t index = 0; index < vertices_per_row; ++index) {
    EXPECT_NEAR(vertices[index].position[1], 1.02F, 0.0001F);
    EXPECT_NEAR(vertices[vertices.size() - vertices_per_row + index].position[1],
                3.02F,
                0.0001F);
  }
  for (std::size_t row = 0; row < vertices.size() / vertices_per_row; ++row) {
    const float row_height = vertices[row * vertices_per_row].position[1];
    for (std::size_t column = 1; column < vertices_per_row; ++column) {
      EXPECT_NEAR(
          vertices[row * vertices_per_row + column].position[1], row_height, 0.0001F);
    }
  }
}

TEST(LinearFeatureGeometryTest, BuildsBridgeMeshFromSharedHelper) {
  Game::Map::Bridge bridge;
  bridge.start = QVector3D(-2.0F, 0.5F, 0.0F);
  bridge.end = QVector3D(2.0F, 0.5F, 0.0F);
  bridge.width = 2.0F;
  bridge.height = 0.6F;

  Game::Map::TerrainHeightMap ground(64, 64, 1.0F);
  ground.build_from_features({});
  auto mesh = Render::Ground::build_bridge_mesh(bridge, 1.0F, ground);

  ASSERT_NE(mesh, nullptr);
  EXPECT_FALSE(mesh->get_vertices().empty());
  EXPECT_FALSE(mesh->get_indices().empty());

  float min_x = std::numeric_limits<float>::max();
  float max_x = std::numeric_limits<float>::lowest();
  for (const auto& vertex : mesh->get_vertices()) {
    min_x = std::min(min_x, vertex.position[0]);
    max_x = std::max(max_x, vertex.position[0]);
  }

  float start_width = 0.0F;
  bool found_start_band = false;
  float start_max_y = std::numeric_limits<float>::lowest();
  float start_deck_min_y = std::numeric_limits<float>::max();
  float mid_max_y = std::numeric_limits<float>::lowest();
  bool found_mid_band = false;
  int visible_mid_parapet_top_vertices = 0;
  auto update_band_width =
      [&](float center_x, float half_band, float& width_out, bool& found) {
        float min_z = std::numeric_limits<float>::max();
        float max_z = std::numeric_limits<float>::lowest();
        for (const auto& vertex : mesh->get_vertices()) {
          if (std::abs(vertex.position[0] - center_x) > half_band) {
            continue;
          }
          min_z = std::min(min_z, vertex.position[2]);
          max_z = std::max(max_z, vertex.position[2]);
          found = true;
        }
        if (found) {
          width_out = max_z - min_z;
        }
      };

  update_band_width(min_x, 0.03F, start_width, found_start_band);
  for (const auto& vertex : mesh->get_vertices()) {
    if (std::abs(vertex.position[0] - bridge.start.x()) <= 0.03F) {
      start_max_y = std::max(start_max_y, vertex.position[1]);
      if (vertex.normal[1] > 0.99F) {
        start_deck_min_y = std::min(start_deck_min_y, vertex.position[1]);
      }
      found_start_band = true;
    }
    if (std::abs(vertex.position[0]) <= 0.15F) {
      mid_max_y = std::max(mid_max_y, vertex.position[1]);
      if (vertex.normal[1] > 0.99F &&
          std::abs(vertex.position[2]) > bridge.width * 0.40F &&
          vertex.position[1] > Game::Map::bridge_deck_world_y(bridge, 0.5F) + 0.08F) {
        ++visible_mid_parapet_top_vertices;
      }
      found_mid_band = true;
    }
  }

  const float drawn_width = std::max(bridge.width, Game::Map::k_min_bridge_width);
  const float abutment = Game::Map::bridge_abutment_reach(drawn_width);
  const float landing = Game::Map::bridge_visual_landing_run(drawn_width);

  EXPECT_NEAR(min_x, bridge.start.x() - landing, 0.0001F);
  EXPECT_NEAR(max_x, bridge.end.x() + landing, 0.0001F);
  EXPECT_GE(landing, abutment);
  ASSERT_TRUE(found_start_band);
  ASSERT_TRUE(found_mid_band);
  EXPECT_GT(start_width, bridge.width * 0.95F);
  EXPECT_GT(mid_max_y, start_max_y + 0.05F);
  EXPECT_GT(visible_mid_parapet_top_vertices, 0);

  float lowest_deck_y = std::numeric_limits<float>::max();
  for (const auto& vertex : mesh->get_vertices()) {
    if (vertex.normal[1] > 0.99F) {
      lowest_deck_y = std::min(lowest_deck_y, vertex.position[1]);
    }
  }
  const float ground_y = ground.get_base_height_at(bridge.start.x() - landing, 0.0F);
  EXPECT_LE(lowest_deck_y - ground_y, 0.2F)
      << "the deck's lowest point is " << (lowest_deck_y - ground_y)
      << " m above the ground it lands on, which renders as a step";
}

TEST(LinearFeatureGeometryTest, BridgeDetailsPreserveClearanceAndFaceOutward) {
  Game::Map::TerrainHeightMap ground(128, 128, 1.0F);
  ground.build_from_features({});
  const std::vector<Game::Map::Bridge> bridges{
      {{-2.0F, 0.5F, 0.0F}, {2.0F, 0.5F, 0.0F}, 8.0F, 0.6F},
      {{-12.0F, 0.3F, -8.0F}, {12.0F, 1.1F, 8.0F}, 8.0F, 1.2F},
      {{0.0F, 1.0F, 24.0F}, {0.0F, 0.2F, -24.0F}, 12.0F, 1.6F},
  };
  for (const auto& bridge : bridges) {
    SCOPED_TRACE(bridge.width);
    auto mesh = Render::Ground::build_bridge_mesh(bridge, 1.0F, ground);
    ASSERT_NE(mesh, nullptr);
    const auto& vertices = mesh->get_vertices();
    const auto& indices = mesh->get_indices();
    QVector3D direction = bridge.end - bridge.start;
    direction.setY(0.0F);
    const float length = direction.length();
    direction.normalize();
    const QVector3D sideways(-direction.z(), 0.0F, direction.x());
    const float landing = Game::Map::bridge_visual_landing_run(bridge.width);
    const float clear_half_width = Game::Map::bridge_walkable_half_width(bridge.width);
    int dressed_vertices = 0;
    for (const auto& vertex : vertices) {
      const QVector3D position(
          vertex.position[0], vertex.position[1], vertex.position[2]);
      const QVector3D normal(vertex.normal[0], vertex.normal[1], vertex.normal[2]);
      for (const float value : vertex.position) {
        ASSERT_TRUE(std::isfinite(value));
      }
      EXPECT_NEAR(normal.length(), 1.0F, 0.001F);
      const float distance = QVector3D::dotProduct(position - bridge.start, direction);
      EXPECT_GE(distance, -landing - 0.001F);
      EXPECT_LE(distance, length + landing + 0.001F);
      if (vertex.tex_coord[0] < 0.0F) {
        ++dressed_vertices;
        EXPECT_GT(std::abs(QVector3D::dotProduct(position - bridge.start, sideways)),
                  clear_half_width)
            << "coping and buttresses must stay outside the traversable deck";
      }
    }
    EXPECT_GT(dressed_vertices, 0);
    ASSERT_EQ(indices.size() % 3, 0U);
    for (std::size_t index = 0; index < indices.size(); index += 3) {
      ASSERT_LT(indices[index], vertices.size());
      ASSERT_LT(indices[index + 1], vertices.size());
      ASSERT_LT(indices[index + 2], vertices.size());
      const auto& a = vertices[indices[index]];
      const auto& b = vertices[indices[index + 1]];
      const auto& c = vertices[indices[index + 2]];
      const QVector3D pa(a.position[0], a.position[1], a.position[2]);
      const QVector3D pb(b.position[0], b.position[1], b.position[2]);
      const QVector3D pc(c.position[0], c.position[1], c.position[2]);
      const QVector3D face = QVector3D::crossProduct(pb - pa, pc - pa);
      if (face.lengthSquared() > 0.00000001F) {
        const QVector3D normal(a.normal[0], a.normal[1], a.normal[2]);
        EXPECT_GT(QVector3D::dotProduct(face.normalized(), normal), 0.0F)
            << "triangle " << index / 3 << " is culled from its visible side";
      }
    }
  }
}

TEST(LinearFeatureGeometryTest, BuildsSharedCapsForRiverJunctionsAndEndpoints) {
  const std::vector<Render::Ground::LinearFeatureRibbonSegment> segments{
      {{-4.0F, 0.0F, 0.0F}, {0.0F, 0.0F, 0.0F}, 2.0F},
      {{0.0F, 0.0F, 0.0F}, {3.0F, 0.0F, 3.0F}, 2.4F},
  };
  const auto settings = Render::Ground::make_river_ribbon_settings();

  auto junctions =
      Render::Ground::build_linear_feature_junction_meshes(segments, 1.0F, settings);

  ASSERT_EQ(junctions.size(), 3U);
  const auto shared =
      std::find_if(junctions.begin(), junctions.end(), [](const auto& item) {
        return std::abs(item.center.x()) < 0.001F && std::abs(item.center.z()) < 0.001F;
      });
  ASSERT_NE(shared, junctions.end());
  ASSERT_NE(shared->mesh, nullptr);
  EXPECT_GT(shared->mesh->get_vertices().size(), 16U);
  EXPECT_FALSE(shared->mesh->get_indices().empty());
}

TEST(LinearFeatureGeometryTest, RiverJunctionCapsSitBelowTheRibbonSurface) {
  std::vector<float> const heights(25U, 2.0F);
  std::vector<Game::Map::TerrainType> const terrain_types(heights.size(),
                                                          Game::Map::TerrainType::Flat);
  Game::Map::TerrainHeightMap height_map(5, 5, 1.0F);
  height_map.restore_from_data(heights, terrain_types, {}, {});

  const std::vector<Render::Ground::LinearFeatureRibbonSegment> segments{
      {{-1.5F, 0.0F, 0.0F}, {0.0F, 0.0F, 0.0F}, 0.8F},
      {{0.0F, 0.0F, 0.0F}, {1.5F, 0.0F, 1.0F}, 0.8F},
  };
  auto settings = Render::Ground::make_river_ribbon_settings();
  settings.height_map = &height_map;
  ASSERT_GT(settings.junction_sink, 0.0F);

  auto junctions =
      Render::Ground::build_linear_feature_junction_meshes(segments, 1.0F, settings);
  ASSERT_FALSE(junctions.empty());
  for (const auto& junction : junctions) {
    ASSERT_NE(junction.mesh, nullptr);
    for (const auto& vertex : junction.mesh->get_vertices()) {
      EXPECT_FLOAT_EQ(vertex.position[1],
                      2.0F + settings.y_offset - settings.junction_sink);
    }
  }
}

TEST(LinearFeatureGeometryTest, PlacesRoadJunctionCapsOnTerrain) {
  std::vector<float> const heights(25U, 2.0F);
  std::vector<Game::Map::TerrainType> const terrain_types(heights.size(),
                                                          Game::Map::TerrainType::Flat);
  Game::Map::TerrainHeightMap height_map(5, 5, 1.0F);
  height_map.restore_from_data(heights, terrain_types, {}, {});

  const std::vector<Render::Ground::LinearFeatureRibbonSegment> segments{
      {{-1.5F, 0.0F, 0.0F}, {0.0F, 0.0F, 0.0F}, 0.8F},
      {{0.0F, 0.0F, 0.0F}, {1.5F, 0.0F, 1.0F}, 0.8F},
  };
  Render::Ground::LinearFeatureRibbonSettings settings;
  settings.height_map = &height_map;
  settings.y_offset = Game::Map::k_road_surface_y_offset;
  settings.junction_uses_center_uv = true;

  auto junctions =
      Render::Ground::build_linear_feature_junction_meshes(segments, 1.0F, settings);

  ASSERT_FALSE(junctions.empty());
  const auto shared =
      std::find_if(junctions.begin(), junctions.end(), [](const auto& item) {
        return std::abs(item.center.x()) < 0.001F && std::abs(item.center.z()) < 0.001F;
      });
  ASSERT_NE(shared, junctions.end());
  ASSERT_NE(shared->mesh, nullptr);
  for (const auto& vertex : shared->mesh->get_vertices()) {
    EXPECT_FLOAT_EQ(vertex.position[1], Game::Map::road_surface_world_y(2.0F));
    EXPECT_FLOAT_EQ(vertex.tex_coord[0], 0.5F);
  }
}

TEST(LinearFeatureGeometryTest, BuildsRiverbankMeshWithVisibilitySamples) {
  Game::Map::TerrainHeightMap const height_map(16, 16, 1.0F);
  Game::Map::RiverSegment segment;
  segment.start = QVector3D(-3.0F, 0.0F, 0.0F);
  segment.end = QVector3D(3.0F, 0.0F, 0.0F);
  segment.width = 2.0F;

  auto result = Render::Ground::build_riverbank_mesh(segment, height_map);

  ASSERT_NE(result.mesh, nullptr);
  EXPECT_FALSE(result.mesh->get_vertices().empty());
  EXPECT_FALSE(result.mesh->get_indices().empty());
  EXPECT_FALSE(result.visibility_samples.empty());
  const auto widest_vertex =
      std::max_element(result.mesh->get_vertices().begin(),
                       result.mesh->get_vertices().end(),
                       [](const auto& lhs, const auto& rhs) {
                         return std::abs(lhs.position[2]) < std::abs(rhs.position[2]);
                       });
  ASSERT_NE(widest_vertex, result.mesh->get_vertices().end());

  EXPECT_LT(std::abs(widest_vertex->position[2]), 2.75F);
  ASSERT_GE(result.mesh->get_vertices().size(), 14U);

  EXPECT_LT(result.mesh->get_vertices()[0].position[1], 0.0F);
  EXPECT_LT(result.mesh->get_vertices()[7].position[1], 0.0F);
  EXPECT_NEAR(result.mesh->get_vertices()[6].position[1], 0.002F, 0.001F);
  EXPECT_NEAR(result.mesh->get_vertices()[13].position[1], 0.002F, 0.001F);
  EXPECT_TRUE(std::all_of(result.mesh->get_vertices().begin(),
                          result.mesh->get_vertices().end(),
                          [](const auto& vertex) { return vertex.normal[1] > 0.0F; }));
}

TEST(LinearFeatureGeometryTest, ClipsRiverbanksOutOfTributaryMouths) {
  Game::Map::TerrainHeightMap const height_map(32, 32, 1.0F);
  const Game::Map::RiverSegment main_channel{
      {-6.0F, 0.0F, 0.0F}, {6.0F, 0.0F, 0.0F}, 2.0F};
  const std::vector<Game::Map::RiverSegment> network{
      main_channel,
      {{0.0F, 0.0F, 1.0F}, {0.0F, 0.0F, 6.0F}, 2.0F},
  };

  auto isolated = Render::Ground::build_riverbank_mesh(main_channel, height_map);
  auto joined = Render::Ground::build_riverbank_mesh(network, 0U, height_map);

  ASSERT_NE(isolated.mesh, nullptr);
  ASSERT_NE(joined.mesh, nullptr);
  EXPECT_LT(joined.mesh->get_indices().size(), isolated.mesh->get_indices().size());
}

TEST(LinearFeatureGeometryTest, JoinsRiverbankStripsAtWaypointBends) {
  Game::Map::TerrainHeightMap const height_map(32, 32, 1.0F);
  const std::vector<Game::Map::RiverSegment> network{
      {{-6.0F, 0.0F, 0.0F}, {0.0F, 0.0F, 0.0F}, 2.0F},
      {{0.0F, 0.0F, 0.0F}, {5.5F, 0.0F, 1.5F}, 2.0F},
  };

  auto first = Render::Ground::build_riverbank_mesh(network, 0U, height_map);
  auto second = Render::Ground::build_riverbank_mesh(network, 1U, height_map);

  ASSERT_NE(first.mesh, nullptr);
  ASSERT_NE(second.mesh, nullptr);
  constexpr std::size_t k_bank_row_vertices = 14U;
  ASSERT_GE(first.mesh->get_vertices().size(), k_bank_row_vertices);
  ASSERT_GE(second.mesh->get_vertices().size(), k_bank_row_vertices);
  const std::size_t first_last_row =
      first.mesh->get_vertices().size() - k_bank_row_vertices;
  for (std::size_t ring = 0; ring < k_bank_row_vertices; ++ring) {
    const auto& before = first.mesh->get_vertices()[first_last_row + ring];
    const auto& after = second.mesh->get_vertices()[ring];
    EXPECT_NEAR(before.position[0], after.position[0], 0.001F);
    EXPECT_NEAR(before.position[2], after.position[2], 0.001F);
  }
}

TEST(LinearFeatureGeometryTest, BuildsShorelineFillAtConnectedRiverJunction) {
  Game::Map::TerrainHeightMap const height_map(32, 32, 1.0F);
  const std::vector<Game::Map::RiverSegment> network{
      {{-6.0F, 0.0F, 0.0F}, {0.0F, 0.0F, 0.0F}, 2.0F},
      {{0.0F, 0.0F, 0.0F}, {5.0F, 0.0F, 3.0F}, 2.5F},
  };

  auto junctions = Render::Ground::build_riverbank_junction_meshes(network, height_map);

  ASSERT_EQ(junctions.size(), 1U);
  ASSERT_NE(junctions.front().mesh, nullptr);
  EXPECT_FALSE(junctions.front().mesh->get_indices().empty());
  EXPECT_TRUE(std::all_of(junctions.front().mesh->get_vertices().begin(),
                          junctions.front().mesh->get_vertices().end(),
                          [](const auto& vertex) { return vertex.normal[1] > 0.0F; }));
}

TEST(LinearFeatureGeometryTest, BuildsLakeSurfaceAndShorelineMeshes) {
  Game::Map::TerrainHeightMap const height_map(48, 48, 1.0F);
  const Game::Map::Lake lake{{2.0F, 0.0F, -1.0F}, 16.0F, 10.0F, 23.0F};

  auto water = Render::Ground::build_lake_surface_mesh(lake, 1.0F);
  auto shore = Render::Ground::build_lake_shore_mesh(lake, height_map);

  ASSERT_NE(water, nullptr);
  EXPECT_GT(water->get_vertices().size(), 100U);
  EXPECT_FALSE(water->get_indices().empty());
  ASSERT_NE(shore.mesh, nullptr);
  EXPECT_FALSE(shore.mesh->get_vertices().empty());
  EXPECT_FALSE(shore.mesh->get_indices().empty());
  EXPECT_FALSE(shore.visibility_samples.empty());
}

TEST(LinearFeatureGeometryTest, ALakeHasNoShoreWhereAnotherWaterJoinsIt) {
  const Game::Map::Lake sea{{0.0F, 0.0F, 0.0F}, 30.0F, 24.0F, 0.0F};
  const Game::Map::Lake basin{{0.0F, 0.0F, 12.0F}, 14.0F, 12.0F, 0.0F};
  Game::Map::TerrainHeightMap alone(64, 64, 1.0F);
  alone.add_lakes({sea});
  Game::Map::TerrainHeightMap joined(64, 64, 1.0F);
  joined.add_lakes({sea, basin});

  auto const lies_across_the_mouth = [&](const Game::Map::TerrainHeightMap& map) {
    auto const shore = Render::Ground::build_lake_shore_mesh(sea, map);
    auto const& vertices = shore.mesh->get_vertices();
    return std::ranges::any_of(shore.mesh->get_indices(), [&](unsigned int index) {
      auto const& at = vertices[index].position;
      return std::abs(at[0]) < 2.0F && at[2] > 0.0F;
    });
  };
  EXPECT_TRUE(lies_across_the_mouth(alone));
  EXPECT_FALSE(lies_across_the_mouth(joined));
}

TEST(LinearFeatureGeometryTest, NoBankTriangleProjectsIntoCarthageHarbour) {
  using namespace Game::Map;
  const Lake sea{{700.0F, -0.60F, -20.0F},
                 1000.0F,
                 2400.0F,
                 0.0F,
                 WaterElevationMode::Authored,
                 LakeShape::Natural,
                 false};
  const Lake basin{{187.51F, -0.59F, 196.0F},
                   74.0F,
                   44.0F,
                   0.0F,
                   WaterElevationMode::Authored,
                   LakeShape::Basin,
                   true};
  TerrainHeightMap map(481, 481, 1.0F);
  map.add_lakes({sea, basin});

  // A single wet corner of a long shore triangle used to carry a wedge of
  // dry land out past the lighthouse, even with the whole bed submerged.
  const auto shore = Render::Ground::build_lake_shore_mesh(sea, map);
  const auto& vertices = shore.mesh->get_vertices();
  ASSERT_FALSE(shore.mesh->get_indices().empty());
  for (const auto index : shore.mesh->get_indices()) {
    const auto& at = vertices[index].position;
    EXPECT_FALSE(point_in_lake(basin, at[0], at[2]));
  }

  const auto water =
      Render::Ground::build_lake_surface_mesh(basin, 1.0F, 0.12F, map.get_lakes());
  bool transition = false;
  bool open_sea = false;
  for (const auto& vertex : water->get_vertices()) {
    const float shelter = vertex.tex_coord[0];
    transition |= shelter > 0.0F && shelter < 1.0F;
    if (vertex.position[0] > 223.0F && std::abs(vertex.position[2] - 196.0F) < 3.0F) {
      open_sea = true;
      EXPECT_FLOAT_EQ(shelter, 0.0F);
      EXPECT_FLOAT_EQ(vertex.tex_coord[1], 0.5F);
    }
  }
  EXPECT_TRUE(transition);
  EXPECT_TRUE(open_sea);
  EXPECT_FLOAT_EQ(water->get_vertices().front().tex_coord[0], 1.0F);
}

TEST(LinearFeatureGeometryTest, CanalBanksStopAtTheBasin) {
  using namespace Game::Map;
  const Lake basin{{16.0F, -0.18F, 0.0F},
                   32.0F,
                   24.0F,
                   0.0F,
                   WaterElevationMode::Authored,
                   LakeShape::Basin,
                   true};
  const RiverSegment canal{{-16.0F, -0.18F, 0.0F},
                           {6.0F, -0.18F, 0.0F},
                           10.0F,
                           WaterElevationMode::Authored,
                           {},
                           true};
  TerrainHeightMap map(81, 81, 1.0F);
  map.add_lakes({basin});
  map.add_river_segments({canal});
  const auto banks = Render::Ground::build_riverbank_mesh(canal, map);
  ASSERT_NE(banks.mesh, nullptr);
  ASSERT_FALSE(banks.mesh->get_indices().empty());
  for (const auto index : banks.mesh->get_indices()) {
    const auto& at = banks.mesh->get_vertices()[index].position;
    EXPECT_FALSE(point_in_lake(basin, at[0], at[2]));
  }

  const auto settings = Render::Ground::make_water_surface_ribbon_settings(map);
  const auto water = Render::Ground::build_linear_ribbon_mesh(
      Render::Ground::ribbon_segment_of(canal), 1.0F, settings);
  const float basin_y = basin.center.y() + 0.12F;
  const float gap = basin_y - water->get_vertices().back().position[1];
  EXPECT_GT(gap, 0.0F);
  EXPECT_LT(gap, 0.03F);
  EXPECT_FLOAT_EQ(water->get_vertices().front().position[1],
                  canal.start.y() + settings.y_offset);
}

TEST(LinearFeatureGeometryTest, SteepQuaysDoNotLeaveSliversOfBeach) {
  using namespace Game::Map;
  const RiverSegment canal{{-16.0F, -0.59F, 0.0F},
                           {16.0F, -0.59F, 0.0F},
                           10.0F,
                           WaterElevationMode::Authored,
                           {},
                           true};
  TerrainHeightMap map(81, 81, 1.0F);
  map.add_river_segments({canal});
  const auto banks = Render::Ground::build_riverbank_mesh(canal, map);
  EXPECT_TRUE(banks.mesh == nullptr);
  EXPECT_TRUE(banks.visibility_samples.empty());
}

auto deep_share(const Render::GL::Mesh& water) -> float {
  std::size_t deep = 0;
  for (const auto& vertex : water.get_vertices()) {
    deep += vertex.tex_coord[1] >= 0.499F ? 1U : 0U;
  }
  return static_cast<float>(deep) / static_cast<float>(water.get_vertices().size());
}

TEST(LinearFeatureGeometryTest, ASeaKeepsItsShallowsToAStripAlongTheShore) {

  const Game::Map::Lake pond{{0.0F, 0.0F, 0.0F}, 40.0F, 30.0F, 0.0F};
  EXPECT_FLOAT_EQ(Game::Map::lake_shallows_reach(pond), 0.0F);
  auto pond_water = Render::Ground::build_lake_surface_mesh(pond, 1.0F);
  ASSERT_NE(pond_water, nullptr);
  EXPECT_LT(deep_share(*pond_water), 0.05F);

  const Game::Map::Lake sea{{0.0F, 0.0F, 400.0F}, 1400.0F, 700.0F, 0.0F};
  const float reach = Game::Map::lake_shallows_reach(sea);
  ASSERT_GT(reach, 0.0F);
  ASSERT_LT(reach, 30.0F);
  auto sea_water = Render::Ground::build_lake_surface_mesh(sea, 1.0F);
  ASSERT_NE(sea_water, nullptr);
  EXPECT_GT(deep_share(*sea_water), 0.7F);
  for (const auto& vertex : sea_water->get_vertices()) {
    if (vertex.tex_coord[1] >= 0.499F) {
      continue;
    }
    EXPECT_TRUE(!Game::Map::point_in_lake(
        sea, vertex.position[0], vertex.position[2], -(reach * 1.15F + 2.0F)))
        << "shallow water " << vertex.position[0] << ", " << vertex.position[2]
        << " lies further out than the reach";
  }
}

TEST(LinearFeatureGeometryTest, ABasinOpeningOnTheSeaShowsNoShoreBetweenThem) {
  const std::vector<Game::Map::Lake> waters{
      Game::Map::Lake{{0.0F, -0.6F, 400.0F},
                      1400.0F,
                      700.0F,
                      0.0F,
                      Game::Map::WaterElevationMode::Authored},
      Game::Map::Lake{{0.0F, -0.59F, 34.0F},
                      66.0F,
                      44.0F,
                      0.0F,
                      Game::Map::WaterElevationMode::Authored,
                      Game::Map::LakeShape::Basin}};
  const auto& sea = waters[0];
  const auto& basin = waters[1];
  auto water = Render::Ground::build_lake_surface_mesh(basin, 1.0F, 0.12F, waters);
  ASSERT_NE(water, nullptr);

  int landward_shore = 0;
  for (const auto& vertex : water->get_vertices()) {
    const bool in_sea =
        Game::Map::point_in_lake(sea, vertex.position[0], vertex.position[2], -1.0F);
    if (in_sea) {
      EXPECT_FLOAT_EQ(vertex.tex_coord[1], 0.5F)
          << "the basin still draws a shoreline out in the sea at "
          << vertex.position[0] << ", " << vertex.position[2];
    } else if (vertex.tex_coord[1] < 0.01F) {
      ++landward_shore;
    }
  }
  EXPECT_GT(landward_shore, 20) << "its quays on the land side still have an edge";
}

} // namespace
