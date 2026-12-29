#pragma once

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

#include "game/map/bridge_geometry.h"
#include "game/map/river_ribbon.h"
#include "game/map/scatter/ground_utils.h"
#include "game/map/shoreline.h"
#include "game/map/terrain_surface.h"
#include "render/ground/linear_feature_geometry.h"
#include "render/math/render_constants.h"

namespace Render::Ground::linear_feature_detail {

inline auto sample_height_clamped(const Game::Map::TerrainHeightMap& height_map,
                                  float world_x,
                                  float world_z) -> float {
  const auto& heights = height_map.get_height_data();
  const int grid_width = height_map.get_width();
  const int grid_height = height_map.get_height();
  const float tile_size = height_map.get_tile_size();

  if (heights.empty() || grid_width <= 0 || grid_height <= 0) {
    return 0.0F;
  }

  float const half_width = static_cast<float>(grid_width) * 0.5F - 0.5F;
  float const half_height = static_cast<float>(grid_height) * 0.5F - 0.5F;
  float gx = (world_x / tile_size) + half_width;
  float gz = (world_z / tile_size) + half_height;

  return Game::Map::sample_triangulated_height(
      heights.data(), grid_width, grid_height, gx, gz);
}

inline auto
sample_water_surface_height_clamped(const Game::Map::TerrainHeightMap& height_map,
                                    float world_x,
                                    float world_z) -> float {

  const float shoreline_blend = height_map.get_tile_size() * 1.25F;
  for (const auto& lake : height_map.get_lakes()) {
    if (Game::Map::point_in_lake(lake, world_x, world_z, shoreline_blend)) {
      return lake.center.y();
    }
  }
  return sample_height_clamped(height_map, world_x, world_z);
}

inline auto sample_height_envelope(const Game::Map::TerrainHeightMap& height_map,
                                   const QVector3D& center,
                                   const QVector3D& dir,
                                   const QVector3D& perpendicular,
                                   float longitudinal_radius,
                                   float lateral_radius,
                                   float tile_size) -> float {
  float const clamped_longitudinal = std::max(longitudinal_radius, 0.0F);
  float const clamped_lateral = std::max(lateral_radius, 0.0F);

  float const sample_spacing = std::max(tile_size * 0.25F, 0.1F);
  int const longitudinal_samples =
      clamped_longitudinal > 1e-4F
          ? std::max(2,
                     static_cast<int>(
                         std::ceil((clamped_longitudinal * 2.0F) / sample_spacing)) +
                         1)
          : 1;
  int const lateral_samples =
      clamped_lateral > 1e-4F
          ? std::max(
                2,
                static_cast<int>(std::ceil((clamped_lateral * 2.0F) / sample_spacing)) +
                    1)
          : 1;

  float max_height = sample_height_clamped(height_map, center.x(), center.z());
  for (int longitudinal_index = 0; longitudinal_index < longitudinal_samples;
       ++longitudinal_index) {
    float const longitudinal_t = longitudinal_samples > 1
                                     ? static_cast<float>(longitudinal_index) /
                                           static_cast<float>(longitudinal_samples - 1)
                                     : 0.5F;
    float const longitudinal_offset =
        -clamped_longitudinal + longitudinal_t * (clamped_longitudinal * 2.0F);

    for (int lateral_index = 0; lateral_index < lateral_samples; ++lateral_index) {
      float const lateral_t = lateral_samples > 1
                                  ? static_cast<float>(lateral_index) /
                                        static_cast<float>(lateral_samples - 1)
                                  : 0.5F;
      float const lateral_offset =
          -clamped_lateral + lateral_t * (clamped_lateral * 2.0F);

      QVector3D const sample_pos =
          center + dir * longitudinal_offset + perpendicular * lateral_offset;
      max_height =
          std::max(max_height,
                   sample_height_clamped(height_map, sample_pos.x(), sample_pos.z()));
    }
  }
  return max_height;
}

inline auto smoothstep01(float value) -> float {
  float const t = std::clamp(value, 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

inline auto mixf(float a, float b, float t) -> float {
  return a + (b - a) * t;
}

// Close the step where a channel flows into a basin at the same level. Keep
// a small separation between the two meshes even at the crest of a wave.
inline auto channel_mouth_lift(const Game::Map::TerrainHeightMap& map,
                               const QVector3D& point) -> float {
  constexpr float k_lift = 0.075F;
  const float tile = map.get_tile_size();
  float lift = 0.0F;
  for (const auto& lake : map.get_lakes()) {
    if (lake.calm && std::abs(lake.center.y() - point.y()) < 0.001F) {
      const Game::Map::Waters water{{}, {&lake, 1}, {}, tile};
      const float reach = Game::Map::water_reach(water, point.x(), point.z());
      lift = std::max(lift, k_lift * smoothstep(-4.0F * tile, 0.0F, reach));
    }
  }
  return lift;
}

// Lake UVs carry shelter from waves and distance from the bank. Only blend
// across a shared rim. A pond across dry ground must keep its own shallows.
inline void blend_lake_joins(const Game::Map::Lake& lake,
                             std::span<const Game::Map::Lake> lakes,
                             float tile_size,
                             int segments,
                             std::span<Render::GL::Vertex> vertices) {
  const auto rim = vertices.last(static_cast<std::size_t>(segments));
  const float shelf = Game::Map::lake_shallows_reach(lake);
  // A sea triangle can span several metres. Start the transition a sample
  // early so its interpolation cannot cut across the mouth.
  const float spacing = std::numbers::pi_v<float> * std::max(lake.width, lake.depth) /
                        static_cast<float>(segments);
  const float blend = std::min(spacing, 0.30F * shelf);
  for (const auto& other : lakes) {
    const auto submerged = [&](const auto& vertex) {
      return Game::Map::point_in_lake(
          other, vertex.position[0], vertex.position[2], tile_size * 0.70F);
    };
    if (other.center == lake.center || !std::ranges::any_of(rim, submerged)) {
      continue;
    }
    const Game::Map::Waters water{{}, {&other, 1}, {}, tile_size};
    for (auto& vertex : vertices) {
      auto& [shelter, depth] = vertex.tex_coord;
      if (depth >= 0.5F && (!lake.calm || other.calm)) {
        continue;
      }
      const float reach =
          Game::Map::water_reach(water, vertex.position[0], vertex.position[2]);
      const float joined = smoothstep(-0.35F * shelf - blend, tile_size - blend, reach);
      depth = std::max(depth, 0.5F * joined);
      if (lake.calm && !other.calm) {
        shelter = std::min(shelter, 1.0F - smoothstep(0.0F, 8.0F * tile_size, reach));
      }
    }
  }
}

} // namespace Render::Ground::linear_feature_detail
