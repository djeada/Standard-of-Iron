#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <vector>

#include "forest_outline.h"
#include "terrain.h"
#include "terrain_build_internal.h"
#include "terrain_erosion.h"
#include "terrain_footprint.h"
#include "terrain_landform.h"
#include "terrain_noise.h"

namespace Game::Map {

namespace terrain_build {

namespace {

constexpr float k_campaign_mountain_height_scale = 1.90F;
// Gravel fanning out at a mountain's foot is ground to walk on, not a wall.
constexpr float k_mountain_min_rise_metres = 0.30F;
constexpr float k_mountain_direction_jitter_deg = 16.0F;
constexpr std::uint32_t k_mountain_direction_seed = 0x5A17U;
constexpr float k_plateau_default_taper = 0.20F;

auto make_build_context(GridLayers layers,
                        const std::vector<TerrainFeature>& features) -> BuildContext {
  const std::size_t cells = layers.cell_count();
  std::fill(layers.types.begin(), layers.types.end(), TerrainType::Flat);
  std::fill(layers.hill_entrances.begin(), layers.hill_entrances.end(), false);
  std::fill(layers.hill_walkable.begin(), layers.hill_walkable.end(), false);
  layers.fields.assign(cells, 0);
  layers.entrance_centerlines.clear();
  return {layers,
          features,
          layers.heights,
          std::vector<float>(cells, 0.0F),
          std::vector<std::uint8_t>(cells, 0)};
}

void stamp_feature(BuildContext& ctx, const TerrainFeature& feature) {
  switch (feature.type) {
  case TerrainType::Mountain:
    stamp_mountain(ctx, feature);
    break;
  case TerrainType::Hill:
    stamp_hill(ctx, feature);
    break;
  case TerrainType::Forest:
    stamp_forest(ctx, feature);
    break;
  case TerrainType::River:
    stamp_river(ctx, feature);
    break;
  default:
    stamp_flat_plateau(ctx, feature);
    break;
  }
}

struct HalfExtents {
  float x;
  float z;
};

auto half_extents_cells(const TerrainFeature& feature, float tile_size) -> HalfExtents {
  const float radius = std::max(feature.radius / tile_size, 1.0F);
  return {feature.width > 0.0F ? feature.width * 0.5F / tile_size : radius,
          feature.depth > 0.0F ? feature.depth * 0.5F / tile_size : radius};
}

// Mountains given only a radius line up with their nearest neighbour, so a
// scatter of them reads as one range.
auto range_direction_degrees(const BuildContext& ctx,
                             const TerrainFeature& feature,
                             HillShapePoint center) -> float {
  const float jitter =
      (hash_to_unit_float(hash_noise_coords(int(std::round(center.x)),
                                            int(std::round(center.z)),
                                            k_mountain_direction_seed)) -
       0.5F) *
      k_mountain_direction_jitter_deg;
  float nearest_distance_sq = std::numeric_limits<float>::max();
  float nearest_angle = 0.0F;
  for (const auto& candidate : ctx.features) {
    if (&candidate == &feature || candidate.type != TerrainType::Mountain) {
      continue;
    }
    const float dx = candidate.center_x - feature.center_x;
    const float dz = candidate.center_z - feature.center_z;
    const float distance_sq = dx * dx + dz * dz;
    if (distance_sq < nearest_distance_sq) {
      nearest_distance_sq = distance_sq;
      nearest_angle = std::atan2(dz, dx) * 180.0F / std::numbers::pi_v<float>;
    }
  }
  return nearest_angle + jitter;
}

// Ground laid over a hill buries its ramps and crown along with it.
void bury_hill_footing(BuildContext& ctx, int idx) {
  ctx.layers.hill_entrances[idx] = false;
  ctx.layers.hill_walkable[idx] = false;
  ctx.erosion_protected[idx] = 0;
}

} // namespace

auto GridLayers::cells_between(HillShapePoint a,
                               HillShapePoint b,
                               float reach_x,
                               float reach_z) const -> CellBounds {
  return {.min_x = std::max(0, int(std::floor(std::min(a.x, b.x) - reach_x))),
          .max_x = std::min(width - 1, int(std::ceil(std::max(a.x, b.x) + reach_x))),
          .min_z = std::max(0, int(std::floor(std::min(a.z, b.z) - reach_z))),
          .max_z = std::min(height - 1, int(std::ceil(std::max(a.z, b.z) + reach_z)))};
}

auto FeatureFrame::at(HillShapePoint center, float rotation_deg) -> FeatureFrame {
  const float angle = rotation_deg * std::numbers::pi_v<float> / 180.0F;
  return {center, std::cos(angle), std::sin(angle)};
}

void stamp_mountain(BuildContext& ctx, const TerrainFeature& feature) {
  GridLayers& layers = ctx.layers;
  const HillShapePoint center = layers.to_grid(feature.center_x, feature.center_z);
  const FootprintCells footprint =
      mountain_footprint_cells({.width = feature.width,
                                .depth = feature.depth,
                                .radius = feature.radius,
                                .rotation_deg = feature.rotation_deg,
                                .tile_size = layers.tile_size});
  const bool has_authored_extents = feature.width > 0.0F && feature.depth > 0.0F;
  const FeatureFrame frame = FeatureFrame::at(
      center,
      feature.rotation_deg + (has_authored_extents
                                  ? 0.0F
                                  : range_direction_degrees(ctx, feature, center)));

  const float summit_height =
      feature.height * (is_campaign_landform_scale(layers.width, layers.height)
                            ? k_campaign_mountain_height_scale
                            : 1.0F);
  const Landform::MountainConfig config{
      .ridge_radius = footprint.half_width,
      .slope_radius = footprint.half_depth,
      .height_cells = summit_height / layers.tile_size,
      .phase = center.x * 0.071F + center.z * 0.113F + summit_height * 0.19F,
      .seed = 0xA17E35D9U ^
              static_cast<std::uint32_t>(std::abs(center.x * 31.0F + center.z * 17.0F)),
  };

  const float reach = std::max(footprint.half_width, footprint.half_depth) + 2.0F;
  layers.cells_around(center, reach, reach).for_each([&](int x, int z) {
    const float rise = summit_height * Landform::sample_mountain(
                                           frame.to_local(float(x), float(z)), config);
    const int idx = layers.index_at(x, z);
    const float surface = ctx.base_heights[idx] + rise;
    if (surface <= layers.heights[idx]) {
      return;
    }
    layers.heights[idx] = surface;
    if (rise >= k_mountain_min_rise_metres) {
      layers.types[idx] = TerrainType::Mountain;
      bury_hill_footing(ctx, idx);
    }
    ctx.erosion_strength[idx] = std::max(ctx.erosion_strength[idx], 1.0F);
  });
}

void stamp_river(BuildContext& ctx, const TerrainFeature& feature) {
  GridLayers& layers = ctx.layers;
  const HillShapePoint center = layers.to_grid(feature.center_x, feature.center_z);
  const HalfExtents half = half_extents_cells(feature, layers.tile_size);
  layers.cells_around(center, half.x + 1.0F, half.z + 1.0F).for_each([&](int x, int z) {
    if (std::hypot((float(x) - center.x) / half.x, (float(z) - center.z) / half.z) >
        1.0F) {
      return;
    }
    const int idx = layers.index_at(x, z);
    layers.heights[idx] = 0.0F;
    layers.types[idx] = TerrainType::River;
  });
}

void stamp_forest(BuildContext& ctx, const TerrainFeature& feature) {
  GridLayers& layers = ctx.layers;
  const HillShapePoint center = layers.to_grid(feature.center_x, feature.center_z);
  const HalfExtents half = half_extents_cells(feature, layers.tile_size);
  const bool lobed = feature.outline_seed >= 0.0F;
  const float reach = lobed ? k_forest_outline_reach : 1.0F;
  layers.cells_around(center, half.x * reach + 1.0F, half.z * reach + 1.0F)
      .for_each([&](int x, int z) {
        const float dx = float(x) - center.x;
        const float dz = float(z) - center.z;
        const float edge =
            lobed ? forest_outline_scale(feature.outline_seed, dx, dz) : 1.0F;
        const int idx = layers.index_at(x, z);
        if (std::hypot(dx / half.x, dz / half.z) <= edge &&
            layers.types[idx] == TerrainType::Flat && layers.fields[idx] == 0) {
          layers.types[idx] = TerrainType::Forest;
        }
      });
}

void stamp_flat_plateau(BuildContext& ctx, const TerrainFeature& feature) {
  GridLayers& layers = ctx.layers;
  const HillShapePoint center = layers.to_grid(feature.center_x, feature.center_z);
  const HalfExtents half = half_extents_cells(feature, layers.tile_size);
  const FeatureFrame frame = FeatureFrame::at(center, feature.rotation_deg);
  const float taper = feature.taper > 0.0F ? std::clamp(feature.taper, 0.01F, 1.0F)
                                           : k_plateau_default_taper;

  const float reach = std::max(half.x, half.z) + 1.0F;
  layers.cells_around(center, reach, reach).for_each([&](int x, int z) {
    const HillShapePoint local = frame.to_local(float(x), float(z));
    const float distance = std::hypot(local.x / half.x, local.z / half.z);
    if (distance > 1.0F) {
      return;
    }
    const int idx = layers.index_at(x, z);
    const float feather = std::clamp((1.0F - distance) / taper, 0.0F, 1.0F);
    const float blend = feather * feather * (3.0F - 2.0F * feather);
    float& ground = layers.heights[idx];
    ground = feature.raise_only ? std::max(ground, feature.height * blend)
                                : ground * (1.0F - blend) + feature.height * blend;
    if (blend >= 0.5F) {
      layers.types[idx] = TerrainType::Flat;
      bury_hill_footing(ctx, idx);
      ctx.erosion_strength[idx] = 0.0F;
      ctx.erosion_protected[idx] = 1;
    }
    if (feature.fields && feather >= 1.0F) {
      layers.fields[idx] = 1;
    }
  });
}

void settle_erosion(BuildContext& ctx) {
  GridLayers& layers = ctx.layers;
  for (std::size_t idx = 0; idx < layers.cell_count(); ++idx) {
    if (layers.hill_walkable[idx]) {
      ctx.erosion_protected[idx] = 1;
    }
    if (layers.types[idx] != TerrainType::Flat) {
      layers.fields[idx] = 0;
    }
  }
  if (is_campaign_landform_scale(layers.width, layers.height)) {
    Erosion::settle({.heights = layers.heights,
                     .strength = ctx.erosion_strength,
                     .protected_cells = ctx.erosion_protected,
                     .width = layers.width,
                     .height = layers.height,
                     .tile_size = layers.tile_size});
  }
}

} // namespace terrain_build

void TerrainHeightMap::build_from_features(
    const std::vector<TerrainFeature>& features) {
  terrain_build::BuildContext ctx =
      terrain_build::make_build_context({m_width,
                                         m_height,
                                         m_tile_size,
                                         m_heights,
                                         m_terrain_types,
                                         m_hill_entrances,
                                         m_hill_walkable,
                                         m_fields,
                                         m_hill_entrance_centerlines},
                                        features);
  for (const auto& feature : features) {
    terrain_build::stamp_feature(ctx, feature);
  }
  terrain_build::settle_erosion(ctx);
  m_has_hill_entrances =
      std::find(m_hill_entrances.begin(), m_hill_entrances.end(), true) !=
      m_hill_entrances.end();
}

} // namespace Game::Map
