#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "terrain_build_internal.h"
#include "terrain_hill_stamp.h"

namespace Game::Map::terrain_build {

namespace {

constexpr float k_hill_fallback_entrance_margin_cells = 2.0F;
constexpr float k_entrance_cluster_distance_cells = 5.0F;
constexpr float k_hill_outline_overreach = 1.18F;
constexpr float k_crown_rim_start = 0.85F;

// A hill is a wall only where it has visibly lifted the ground. Its toe runs
// out for many metres at a few centimetres of rise; labelling that Hill turned
// open meadow between two hills into an invisible wall, so a single building
// could seal a pass the player could plainly see across.
constexpr float k_hill_min_rise_metres = 0.5F;

auto resolve_footprint(const GridLayers& layers,
                       const TerrainFeature& feature,
                       bool campaign_scale) -> FootprintCells {
  const HillShapePoint center = layers.to_grid(feature.center_x, feature.center_z);
  return hill_footprint_cells({.width = feature.width,
                               .depth = feature.depth,
                               .radius = feature.radius,
                               .rotation_deg = feature.rotation_deg,
                               .tile_size = layers.tile_size,
                               .grid_center_x = center.x,
                               .grid_center_z = center.z,
                               .campaign_scale = campaign_scale,
                               .shaped = feature.shape != HillShape::Blob});
}

auto resolve_shape(const GridLayers& layers,
                   const TerrainFeature& feature,
                   const FootprintCells& footprint,
                   const FeatureFrame& frame,
                   const HillCrownProfile& crown) -> HillShapeGeometry {
  HillShapeAuthoring authoring;
  authoring.shape = feature.shape;
  authoring.thickness = feature.thickness;
  authoring.sweep_degrees = feature.sweep_degrees;
  authoring.sweep_start_degrees = feature.sweep_start_degrees;
  authoring.taper = feature.taper;
  authoring.has_sweep = feature.has_sweep;
  authoring.has_sweep_start = feature.has_sweep_start;
  authoring.local_points.reserve(feature.shape_points.size());
  for (const auto& point : feature.shape_points) {
    const HillShapePoint grid = layers.to_grid(point.x(), point.z());
    authoring.local_points.push_back(frame.to_local(grid.x, grid.z));
  }

  HillShapeParams params = hill_shape_params(footprint, authoring, layers.tile_size);
  const float reference = std::min(footprint.half_width, footprint.half_depth);
  params.mask_center_x = frame.center.x;
  params.mask_center_z = frame.center.z;
  params.mask_inset_cells =
      std::max(reference - hill_crown_extent_cells(crown, reference), 1.0F);
  params.mask_cells.reserve(feature.mask_cells.size());
  for (const auto& cell : feature.mask_cells) {
    const HillShapePoint grid = layers.to_grid(cell.x(), cell.z());
    params.mask_cells.push_back({int(std::lround(grid.x)), int(std::lround(grid.z))});
  }
  return build_hill_shape(params);
}

auto resolve_landform(const GridLayers& layers,
                      const TerrainFeature& feature,
                      const FootprintCells& footprint,
                      const FeatureFrame& frame,
                      bool campaign_scale) -> Landform::HillConfig {
  const HillCrownProfile crown = hill_crown_profile(footprint,
                                                    feature.height,
                                                    layers.tile_size,
                                                    campaign_scale,
                                                    feature.crown,
                                                    feature.exact_height);
  HillShapeGeometry shape = resolve_shape(layers, feature, footprint, frame, crown);
  const bool shaped = shape.is_shaped();
  const float crown_extent_x = shaped ? shape.half_thickness : footprint.half_width;
  const float crown_extent_z = shaped ? shape.half_thickness : footprint.half_depth;
  return {
      .outer_radius_x = footprint.half_width,
      .outer_radius_z = footprint.half_depth,
      .crown_radius_x = hill_crown_extent_cells(crown, crown_extent_x),
      .crown_radius_z = hill_crown_extent_cells(crown, crown_extent_z),
      .height = crown.height,
      .phase = frame.center.x * 0.083F + frame.center.z * 0.127F + crown.height * 0.31F,
      .seed = 0x6A09E667U ^ static_cast<std::uint32_t>(std::abs(
                                frame.center.x * 29.0F + frame.center.z * 43.0F)),
      .rounded_crown = campaign_scale,
      .shape = std::move(shape),
  };
}

} // namespace

HillStamp::HillStamp(BuildContext& ctx, const TerrainFeature& feature)
    : m_ctx(ctx)
    , m_layers(ctx.layers)
    , m_feature(feature)
    , m_campaign_scale(is_campaign_landform_scale(m_layers.width, m_layers.height))
    , m_footprint(resolve_footprint(m_layers, feature, m_campaign_scale))
    , m_frame(FeatureFrame::at(
          m_layers.to_grid(feature.center_x, feature.center_z),
          feature.shape == HillShape::Mask ? 0.0F : m_footprint.rotation_deg))
    , m_landform(
          resolve_landform(m_layers, feature, m_footprint, m_frame, m_campaign_scale))
    , m_ground_before_hill(m_layers.heights)
    , m_footing(m_layers.cell_count(), HillFooting::Slope) {
}

auto HillStamp::distances_at(HillShapePoint grid) const -> Landform::HillDistances {
  return Landform::hill_distances(m_frame.to_local(grid.x, grid.z), m_landform);
}

auto HillStamp::footing_bounds() const -> CellBounds {
  const HillShapeGeometry& shape = m_landform.shape;
  const float extent = shape.is_shaped()
                           ? std::max(shape.bound_half_x, shape.bound_half_z)
                           : std::max(m_footprint.half_width, m_footprint.half_depth);
  const float reach = extent * k_hill_outline_overreach + 1.0F;
  return m_layers.cells_around(m_frame.center, reach, reach);
}

auto HillStamp::entrance_outside_hill(HillShapePoint from,
                                      HillShapePoint direction,
                                      float start_reach) const -> HillShapePoint {
  const auto point_at = [&](float reach) -> HillShapePoint {
    return {from.x + direction.x * reach, from.z + direction.z * reach};
  };
  const float limit =
      std::max(m_footprint.half_width, m_footprint.half_depth) * 1.5F + 8.0F;
  float reach = start_reach;
  while (reach < limit &&
         Landform::hill_distances(point_at(reach), m_landform).outer <= 1.0F) {
    reach += 1.0F;
  }
  return m_frame.to_grid(point_at(reach + k_hill_fallback_entrance_margin_cells));
}

auto HillStamp::resolve_entrances() const -> std::vector<HillShapePoint> {
  std::vector<HillShapePoint> entrances;
  for (const QVector3D& authored : m_feature.entrances) {
    entrances.push_back(m_layers.to_grid(authored.x(), authored.z()));
  }
  if (!entrances.empty()) {
    return entrances;
  }

  const HillShapeGeometry& shape = m_landform.shape;
  if (shape.is_spine()) {
    const auto pose = hill_shape_pose_at(shape, 0.5F);
    return {entrance_outside_hill(
        pose.position, {pose.tangent.z, -pose.tangent.x}, shape.half_thickness)};
  }
  const float start =
      shape.is_mask() ? shape.bound_half_x : m_footprint.half_width * 0.98F;
  return {entrance_outside_hill({0.0F, 0.0F}, {-1.0F, 0.0F}, start)};
}

auto HillStamp::cluster_entrances(const std::vector<HillShapePoint>& entrances)
    -> std::vector<EntranceCluster> {
  const auto distance = [](HillShapePoint a, HillShapePoint b) {
    return std::hypot(a.x - b.x, a.z - b.z);
  };
  std::vector<EntranceCluster> clusters;
  for (const HillShapePoint& entrance : entrances) {
    const auto cluster = std::find_if(
        clusters.begin(), clusters.end(), [&](const EntranceCluster& candidate) {
          return distance(entrance, candidate.center) <=
                 k_entrance_cluster_distance_cells;
        });
    if (cluster == clusters.end()) {
      clusters.push_back({.center = entrance, .radius = 0.0F, .samples = 1});
      continue;
    }
    const HillShapePoint previous = cluster->center;
    cluster->samples += 1;
    const float weight = 1.0F / float(cluster->samples);
    cluster->center.x += (entrance.x - previous.x) * weight;
    cluster->center.z += (entrance.z - previous.z) * weight;
    cluster->radius = std::max(cluster->radius + distance(cluster->center, previous),
                               distance(entrance, cluster->center));
  }
  return clusters;
}

void HillStamp::raise_body() {
  footing_bounds().for_each([&](int x, int z) {
    const HillShapePoint local = m_frame.to_local(float(x), float(z));
    const Landform::HillDistances distances =
        Landform::hill_distances(local, m_landform);
    if (distances.outer > 1.0F) {
      return;
    }
    const int idx = m_layers.index_at(x, z);
    const float rise =
        m_landform.height * Landform::hill_elevation(local, distances, m_landform);
    const float surface = m_ctx.base_heights[idx] + rise;
    if (surface > m_layers.heights[idx]) {
      m_layers.heights[idx] = surface;
      if (rise >= k_hill_min_rise_metres) {
        m_layers.types[idx] = TerrainType::Hill;
      }
      const float strength =
          0.50F + 0.18F * (1.0F - rise / std::max(m_landform.height, 0.001F));
      m_ctx.erosion_strength[idx] = std::max(m_ctx.erosion_strength[idx], strength);
    }
    if (distances.crown <= 1.0F && m_layers.types[idx] == TerrainType::Hill) {
      m_footing[idx] = HillFooting::Crown;
      m_ctx.erosion_protected[idx] = 1;
    }
  });
}

// The crown stops short of its drop, so nobody is posted half over the edge.
void HillStamp::close_crown_rim() {
  const auto touches_open_ground = [&](int x, int z, const auto& steps) {
    return std::any_of(steps.begin(), steps.end(), [&](const CellStep& step) {
      const int nx = x + step.x;
      const int nz = z + step.z;
      return !m_layers.in_bounds(nx, nz) ||
             m_layers.types[m_layers.index_at(nx, nz)] != TerrainType::Hill;
    });
  };
  footing_bounds().for_each([&](int x, int z) {
    const int idx = m_layers.index_at(x, z);
    if (m_footing[idx] != HillFooting::Crown ||
        m_layers.types[idx] != TerrainType::Hill) {
      return;
    }
    if (touches_open_ground(x, z, k_edge_neighbours) ||
        (touches_open_ground(x, z, k_corner_neighbours) &&
         distances_at({float(x), float(z)}).crown > k_crown_rim_start)) {
      m_footing[idx] = HillFooting::Slope;
    }
  });
}

void HillStamp::flood_walkable_from_entrances() {
  std::vector<bool> visited(m_layers.cell_count(), false);
  std::vector<int> queue;
  const auto visit = [&](int idx) {
    if (visited[idx] || m_footing[idx] == HillFooting::Slope) {
      return;
    }
    visited[idx] = true;
    m_layers.hill_walkable[idx] = true;
    queue.push_back(idx);
  };
  std::for_each(m_entrance_cells.begin(), m_entrance_cells.end(), visit);
  while (!queue.empty()) {
    const int x = queue.back() % m_layers.width;
    const int z = queue.back() / m_layers.width;
    queue.pop_back();
    for (const CellStep& step : k_edge_neighbours) {
      if (m_layers.in_bounds(x + step.x, z + step.z)) {
        visit(m_layers.index_at(x + step.x, z + step.z));
      }
    }
  }
}

void HillStamp::run() {
  raise_body();
  for (const EntranceCluster& entrance : cluster_entrances(resolve_entrances())) {
    carve_entrance(entrance);
  }
  close_crown_rim();
  flood_walkable_from_entrances();
}

void stamp_hill(BuildContext& ctx, const TerrainFeature& feature) {
  HillStamp(ctx, feature).run();
}

} // namespace Game::Map::terrain_build
