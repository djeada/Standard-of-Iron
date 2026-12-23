#include "render/ground/road_renderer.h"

#include <QVector2D>
#include <QVector3D>
#include <qglobal.h>
#include <qmatrix4x4.h>
#include <qvectornd.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

#include "game/map/scatter/ground_utils.h"
#include "game/map/terrain.h"
#include "game/map/terrain_service.h"
#include "game/map/visibility_service.h"
#include "render/frame/draw_commands.h"
#include "render/frame/draw_resources.h"
#include "render/frame/frame_submitter.h"
#include "render/geom/mesh.h"
#include "render/ground/road_network_geometry.h"

namespace Render::GL {

void RoadRenderer::for_each_mesh(const MeshVisitor& visit) const {
  for (const Roads& roads : m_roads) {
    visit(*roads.mesh);
  }
}

namespace {

auto road_color_for_style(const QString& style) -> QVector3D {
  if (style == QStringLiteral("rough")) {
    return {0.47F, 0.41F, 0.31F};
  }
  if (style == QStringLiteral("stone") || style == QStringLiteral("paved")) {
    return {0.50F, 0.49F, 0.46F};
  }

  if (style == QStringLiteral("flagstone")) {
    return {0.76F, 0.72F, 0.63F};
  }
  return {0.52F, 0.44F, 0.30F};
}

auto road_surface_for_style(const QString& style) -> RoadSurfaceKind {
  if (style == QStringLiteral("rough")) {
    return RoadSurfaceKind::RoughTrack;
  }
  if (style == QStringLiteral("stone") || style == QStringLiteral("paved") ||
      style == QStringLiteral("flagstone")) {
    return RoadSurfaceKind::Paved;
  }
  return RoadSurfaceKind::PackedEarth;
}

} // namespace

RoadRenderer::RoadRenderer() = default;
RoadRenderer::~RoadRenderer() = default;

void RoadRenderer::configure(const std::vector<Game::Map::RoadSegment>& road_segments,
                             const Game::Map::TerrainHeightMap& height_map) {
  m_road_segments = road_segments;
  m_height_map = &height_map;
  m_tile_size = height_map.get_tile_size();
  build_meshes();
}

void RoadRenderer::build_meshes() {
  m_roads.clear();

  if (m_road_segments.empty() || m_height_map == nullptr) {
    return;
  }

  Ground::RoadNetworkSettings settings;
  settings.height_map = m_height_map;
  settings.bridges = &m_height_map->get_bridges();
  settings.tile_size = m_tile_size;
  settings.y_offset = Game::Map::k_road_surface_y_offset;

  auto surfaces = Ground::build_road_network_surfaces(m_road_segments, settings);
  // Junctions are painted over the roads that meet in them, so they come after all of
  // those.
  const auto group_of = [](const Ground::RoadNetworkSurface& surface) {
    return std::pair(surface.junction, surface.style.trimmed().toLower());
  };
  std::stable_sort(
      surfaces.begin(), surfaces.end(), [&group_of](const auto& a, const auto& b) {
        return group_of(a) < group_of(b);
      });
  for (auto first = surfaces.begin(); first != surfaces.end();) {
    const auto group = group_of(*first);
    std::vector<std::unique_ptr<Mesh>> parts;
    auto next = first;
    for (; next != surfaces.end() && group_of(*next) == group; ++next) {
      parts.push_back(std::move(next->mesh));
    }
    if (auto mesh = join_as_pieces(parts); mesh != nullptr) {
      m_roads.push_back({.mesh = std::move(mesh),
                         .color = road_color_for_style(group.second),
                         .surface = road_surface_for_style(group.second)});
    }
    first = next;
  }
}

void RoadRenderer::submit(FrameSubmitter& renderer, const DrawResources* resources) {
  Q_UNUSED(resources);

  if (m_roads.empty()) {
    return;
  }

  const auto* vis_snapshot = renderer.static_world_visibility_filter_enabled()
                                 ? renderer.submission_visibility().snapshot()
                                 : nullptr;

  TerrainSurfaceCmd::VisibilityResources vis_res;
  if (vis_snapshot != nullptr) {
    vis_res = renderer.visibility_mask();
  }

  TerrainFeatureCmd road;
  road.kind = LinearFeatureKind::Road;
  if (const auto* terrain = renderer.world_view().terrain(); terrain != nullptr) {
    const auto climate = Game::Map::make_climate_profile(terrain->biome_settings());
    const auto& biome = terrain->biome_settings();
    road.biome_grass_secondary = biome.grass_secondary;
    road.biome_soil_color = biome.soil_color;
    road.biome_ground_type = static_cast<int>(biome.ground_type);
    road.biome_snow_coverage = std::clamp(climate.snow_coverage, 0.0F, 1.0F);
    road.biome_snow_color = climate.snow_color;
  }

  road.alpha = 0.995F;
  road.visibility = vis_res;
  for (const Roads& roads : m_roads) {
    TerrainFeatureCmd cmd = road;
    cmd.mesh = roads.mesh.get();
    cmd.color = roads.color;
    cmd.road_surface_kind = roads.surface;
    renderer.terrain_feature(cmd);
  }
}

} // namespace Render::GL
