#include "render/ground/riverbank_renderer.h"

#include <QDebug>
#include <QVector2D>
#include <QVector3D>
#include <qglobal.h>
#include <qmatrix4x4.h>
#include <qvectornd.h>

#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

#include "game/map/visibility_service.h"
#include "map/biome_settings.h"
#include "map/terrain.h"
#include "render/frame/draw_resources.h"
#include "render/frame/frame_submitter.h"
#include "render/geom/mesh.h"
#include "render/ground/linear_feature_geometry.h"

namespace Render::GL {

void ShorelineRenderer::for_each_mesh(const MeshVisitor& visit) const {
  for (const auto* const mesh : {m_river_banks.get(), m_lake_shores.get()}) {
    if (mesh != nullptr) {
      visit(*mesh);
    }
  }
}

ShorelineRenderer::ShorelineRenderer() = default;
ShorelineRenderer::~ShorelineRenderer() = default;

void ShorelineRenderer::configure(
    const std::vector<Game::Map::RiverSegment>& river_segments,
    const std::vector<Game::Map::Lake>& lakes,
    const Game::Map::TerrainHeightMap& height_map,
    const Game::Map::BiomeSettings& biome_settings) {
  m_river_segments = river_segments;
  m_lakes = lakes;
  m_tile_size = height_map.get_tile_size();
  m_biome_settings = biome_settings;
  build_meshes(height_map);
}

void ShorelineRenderer::build_meshes(const Game::Map::TerrainHeightMap& height_map) {
  std::vector<std::unique_ptr<Mesh>> banks;
  for (std::size_t segment = 0; segment < m_river_segments.size(); ++segment) {
    banks.push_back(
        Ground::build_riverbank_mesh(m_river_segments, segment, height_map).mesh);
  }
  m_river_banks = join_as_pieces(banks);

  std::vector<std::unique_ptr<Mesh>> shores;
  for (const auto& lake : m_lakes) {
    shores.push_back(Ground::build_lake_shore_mesh(lake, height_map).mesh);
  }
  m_lake_shores = join_as_pieces(shores);
}

void ShorelineRenderer::submit(FrameSubmitter& renderer,
                               const DrawResources* resources) {
  Q_UNUSED(resources);
  if (m_river_banks == nullptr && m_lake_shores == nullptr) {
    return;
  }

  const bool use_visibility = renderer.static_world_visibility_filter_enabled();
  const auto* visibility_snapshot =
      use_visibility ? renderer.submission_visibility().snapshot() : nullptr;
  TerrainSurfaceCmd::VisibilityResources visibility_resources;
  if (visibility_snapshot != nullptr) {
    visibility_resources = renderer.visibility_mask();
    visibility_resources.explored_alpha = m_explored_dim_factor;
  }

  const auto surface = Game::Map::make_surface_profile(m_biome_settings);
  const auto climate = Game::Map::make_climate_profile(m_biome_settings);
  TerrainFeatureCmd cmd;
  cmd.kind = LinearFeatureKind::Shoreline;
  cmd.color = surface.grass_primary;
  cmd.biome_grass_secondary = surface.grass_secondary;
  cmd.biome_grass_dry = surface.grass_dry;
  cmd.biome_soil_color = surface.soil_color;
  cmd.biome_rock_low = surface.rock_low;
  cmd.biome_rock_high = surface.rock_high;
  cmd.biome_snow_color = climate.snow_color;
  cmd.biome_moisture = climate.moisture_level;
  cmd.biome_rock_exposure = climate.rock_exposure;
  cmd.biome_snow_coverage = climate.snow_coverage;
  cmd.biome_ground_type = static_cast<int>(m_biome_settings.ground_type);
  cmd.ambient_boost = surface.terrain_ambient_boost * 0.95F;
  cmd.alpha = 1.0F;
  cmd.visibility = visibility_resources;
  for (const auto& [mesh, water] :
       {std::pair(m_river_banks.get(), WaterSurfaceKind::River),
        std::pair(m_lake_shores.get(), WaterSurfaceKind::Lake)}) {
    if (mesh != nullptr) {
      cmd.mesh = mesh;
      cmd.water_kind = water;
      renderer.terrain_feature(cmd);
    }
  }
}

} // namespace Render::GL
