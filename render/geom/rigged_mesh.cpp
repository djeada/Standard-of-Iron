#include "render/geom/rigged_mesh.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <utility>

#include "render/geom/gpu_lifetime.h"
#include "render/profiling/asset_counters.h"

namespace Render::GL {

auto RiggedMesh::next_id() noexcept -> std::uint64_t {
  static std::atomic<std::uint64_t> counter{1};
  return counter.fetch_add(1, std::memory_order_relaxed);
}

RiggedMesh::RiggedMesh(std::vector<RiggedVertex> vertices,
                       std::vector<std::uint32_t> indices,
                       const DetailLevels& levels)
    : m_vertices(std::move(vertices))
    , m_indices(std::move(indices))
    , m_levels(levels.count() > 0U
                   ? levels
                   : DetailLevels(static_cast<std::uint32_t>(m_indices.size())))
    , m_lifetime(make_gpu_lifetime(GpuLifetimeKind::RiggedMesh)) {
  Render::Profiling::count_asset(
      Render::Profiling::AssetCounter::RiggedMeshConstructed);
  Render::Profiling::count_asset(Render::Profiling::AssetCounter::RiggedMeshVertexBytes,
                                 (m_vertices.size() * sizeof(RiggedVertex)) +
                                     (m_indices.size() * sizeof(std::uint32_t)));
  float reach_squared = 0.0F;
  for (const RiggedVertex& vertex : m_vertices) {
    const auto& [x, y, z] = vertex.position_bone_local;
    reach_squared = std::max(reach_squared, (x * x) + (y * y) + (z * z));
  }
  m_reach = std::sqrt(reach_squared);
}

RiggedMesh::~RiggedMesh() = default;

} // namespace Render::GL
