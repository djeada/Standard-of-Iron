#pragma once

#include <QVector3D>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "hill_shape.h"
#include "terrain.h"

namespace Game::Map::terrain_build {

struct CellStep {
  int x;
  int z;
};

inline constexpr std::array<CellStep, 4> k_edge_neighbours = {
    {{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
inline constexpr std::array<CellStep, 4> k_corner_neighbours = {
    {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}}};

struct CellBounds {
  int min_x;
  int max_x;
  int min_z;
  int max_z;

  template <typename Visit>
  void for_each(const Visit& visit) const {
    for (int z = min_z; z <= max_z; ++z) {
      for (int x = min_x; x <= max_x; ++x) {
        visit(x, z);
      }
    }
  }
};

struct GridLayers {
  int width;
  int height;
  float tile_size;
  std::vector<float>& heights;
  std::vector<TerrainType>& types;
  std::vector<bool>& hill_entrances;
  std::vector<bool>& hill_walkable;
  std::vector<std::uint8_t>& fields;
  std::vector<HillEntranceCenterline>& entrance_centerlines;

  [[nodiscard]] auto index_at(int x, int z) const -> int { return z * width + x; }
  [[nodiscard]] auto in_bounds(int x, int z) const -> bool {
    return x >= 0 && x < width && z >= 0 && z < height;
  }
  [[nodiscard]] auto cell_count() const -> std::size_t {
    return static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
  }
  [[nodiscard]] auto half_width() const -> float { return width * 0.5F - 0.5F; }
  [[nodiscard]] auto half_height() const -> float { return height * 0.5F - 0.5F; }

  [[nodiscard]] auto to_grid(float world_x, float world_z) const -> HillShapePoint {
    return {world_x / tile_size + half_width(), world_z / tile_size + half_height()};
  }
  [[nodiscard]] auto to_world(HillShapePoint grid) const -> QVector3D {
    return {(grid.x - half_width()) * tile_size,
            0.0F,
            (grid.z - half_height()) * tile_size};
  }

  // Every cell between two grid points, widened by a reach and kept on the map.
  [[nodiscard]] auto cells_between(HillShapePoint a,
                                   HillShapePoint b,
                                   float reach_x,
                                   float reach_z) const -> CellBounds;
  [[nodiscard]] auto cells_around(HillShapePoint center,
                                  float reach_x,
                                  float reach_z) const -> CellBounds {
    return cells_between(center, center, reach_x, reach_z);
  }
};

struct BuildContext {
  GridLayers layers;
  const std::vector<TerrainFeature>& features;
  std::vector<float> base_heights;
  std::vector<float> erosion_strength;
  std::vector<std::uint8_t> erosion_protected;
};

// A feature's own axes on the grid, in cells.
struct FeatureFrame {
  HillShapePoint center;
  float cos_a;
  float sin_a;

  [[nodiscard]] static auto at(HillShapePoint center,
                               float rotation_deg) -> FeatureFrame;

  [[nodiscard]] auto to_local(float grid_x, float grid_z) const -> HillShapePoint {
    const float dx = grid_x - center.x;
    const float dz = grid_z - center.z;
    return {dx * cos_a + dz * sin_a, -dx * sin_a + dz * cos_a};
  }
  [[nodiscard]] auto to_grid(HillShapePoint local) const -> HillShapePoint {
    return {center.x + local.x * cos_a - local.z * sin_a,
            center.z + local.x * sin_a + local.z * cos_a};
  }
};

void stamp_mountain(BuildContext& ctx, const TerrainFeature& feature);
void stamp_hill(BuildContext& ctx, const TerrainFeature& feature);
void stamp_river(BuildContext& ctx, const TerrainFeature& feature);
void stamp_forest(BuildContext& ctx, const TerrainFeature& feature);
void stamp_flat_plateau(BuildContext& ctx, const TerrainFeature& feature);
void settle_erosion(BuildContext& ctx);

} // namespace Game::Map::terrain_build
