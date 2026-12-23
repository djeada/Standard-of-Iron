#pragma once

#include <QVector3D>

#include <memory>
#include <vector>

#include "game/map/terrain.h"
#include "render/geom/mesh.h"

namespace Render::Ground {

struct TerrainMeshInput {
  int width = 0;
  int height = 0;
  float tile_size = 1.0F;
  const std::vector<float>& heights;
  const std::vector<Game::Map::TerrainType>& terrain_types;
  const std::vector<bool>& hill_entrances;
};

// Makes the ground of a map: one mesh, in pieces of `k_piece_cells` cells a side.
class TerrainMeshBuilder {
public:
  static constexpr int k_piece_cells = 32;

  explicit TerrainMeshBuilder(const TerrainMeshInput& input);

  // The ground drawn from every cell of the map, less the triangles nobody can tell are
  // gone. Null for a map without any ground.
  [[nodiscard]] auto build() const -> std::unique_ptr<Render::GL::Mesh>;

private:
  class Ground;

  [[nodiscard]] auto compute_hill_entry_weights() const -> std::vector<float>;
  [[nodiscard]] auto compute_feature_foot_weights() const -> std::vector<float>;
  void smooth_terrain_normals(const std::vector<QVector3D>& face_normals,
                              std::vector<QVector3D>& normals,
                              float min_height,
                              float height_range) const;

  int m_width;
  int m_height;
  float m_tile_size;
  const std::vector<float>& m_height_data;
  const std::vector<Game::Map::TerrainType>& m_terrain_types;
  const std::vector<bool>& m_hill_entrances;
};

} // namespace Render::Ground
