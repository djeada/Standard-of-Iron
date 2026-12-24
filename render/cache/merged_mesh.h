#pragma once

#include <QVector3D>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "render/geom/detail_levels.h"

namespace Render::GL {

struct RenderArchetypeDraw;

// A corner as the graphics card reads it (see packed_corner.h).
struct MergedBuildingVertex {
  std::array<float, 3> position{};
  std::uint32_t normal{0};
  std::array<float, 2> tex_coord{};
  std::uint32_t color{0};
  // Which of the building's own colors it takes, or -1, and what it is made of: in
  // sight, out of sight, and before its color was looked at.
  std::array<std::int8_t, 4> material{};
};
static_assert(sizeof(MergedBuildingVertex) == 32U);

struct MergedBuildingMesh {
  std::uint64_t id = 0;
  // What its pack calls it.
  std::string name;
  // Empty as long as they lie in their pack (see StaticMeshLibrary).
  std::vector<MergedBuildingVertex> vertices;
  std::vector<std::uint32_t> indices;
  DetailLevels levels;
  // The parts of it that move or are drawn in another way.
  std::vector<const RenderArchetypeDraw*> dynamic_draws;
  // The box around it, and the ball around the same point.
  QVector3D bounds_center;
  QVector3D bounds_half_size;
  float bounds_radius = 0.0F;

  [[nodiscard]] auto empty() const noexcept -> bool {
    return levels.count() == 0U || levels[0].index_count == 0U;
  }
};

// Finds the box and the ball around the corners.
void measure_extent(MergedBuildingMesh& mesh);

// A number no other model has had.
[[nodiscard]] auto next_merged_mesh_id() -> std::uint64_t;

} // namespace Render::GL
