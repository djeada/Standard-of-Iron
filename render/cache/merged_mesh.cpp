#include "render/cache/merged_mesh.h"

#include <algorithm>
#include <atomic>

namespace Render::GL {

void measure_extent(MergedBuildingMesh& mesh) {
  if (mesh.vertices.empty()) {
    return;
  }
  const auto place = [](const MergedBuildingVertex& vertex) {
    return QVector3D(vertex.position[0], vertex.position[1], vertex.position[2]);
  };
  QVector3D lo = place(mesh.vertices.front());
  QVector3D hi = lo;
  for (const MergedBuildingVertex& vertex : mesh.vertices) {
    for (int axis = 0; axis < 3; ++axis) {
      lo[axis] = std::min(lo[axis], vertex.position[axis]);
      hi[axis] = std::max(hi[axis], vertex.position[axis]);
    }
  }
  mesh.bounds_center = (lo + hi) * 0.5F;
  mesh.bounds_half_size = (hi - lo) * 0.5F;
  mesh.bounds_radius = 0.0F;
  for (const MergedBuildingVertex& vertex : mesh.vertices) {
    mesh.bounds_radius =
        std::max(mesh.bounds_radius, (place(vertex) - mesh.bounds_center).length());
  }
}

auto next_merged_mesh_id() -> std::uint64_t {
  static std::atomic<std::uint64_t> counter{0};
  return ++counter;
}

} // namespace Render::GL
