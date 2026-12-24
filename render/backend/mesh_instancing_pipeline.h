#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <unordered_map>
#include <vector>

#include "render/backend/instance_levels.h"
#include "render/backend/mesh_buffers.h"
#include "render/backend/pipeline_interface.h"
#include "render/frame/primitive_batch.h"
#include "render/geom/detail_view.h"
#include "render/gl/frame_stream.h"

namespace Render::GL {
class Mesh;
class MeshGpuTable;
struct MergedBuildingMesh;
} // namespace Render::GL

namespace Render::GL::BackendPipelines {

using Render::GL::MergedBuildingMesh;

class MeshInstancingPipeline final : public IPipeline {
public:
  explicit MeshInstancingPipeline(FrameStream& stream);
  ~MeshInstancingPipeline() override;

  auto initialize() -> bool override;
  void shutdown() override;
  void cache_uniforms() override;
  [[nodiscard]] auto is_initialized() const -> bool override;

  void begin_frame();

  void accumulate(const QMatrix4x4& model, const QVector3D& color, float alpha);

  void begin_batch(Mesh* mesh);

  // Each instance is drawn in the coarsest version of the mesh good enough for
  // `detail`. See-through ones have to keep their order.
  void flush(MeshGpuTable& meshes, const DetailView& detail, bool keep_order = false);

  void draw(MeshGpuTable& meshes,
            const Mesh& mesh,
            std::span<const PrimitiveInstanceGpu> instances,
            const DetailView& detail,
            bool keep_order = false);

  auto ensure_merged_uploaded(const MergedBuildingMesh& mesh) -> bool {
    return m_initialized && merged(mesh).drawable();
  }

  // `instances` is where the first BuildingInstanceGpu to draw lies. The caller's face
  // culling holds for the closed shapes of the model; the open ones are drawn from
  // both sides.
  void draw_merged(const MergedBuildingMesh& mesh,
                   FrameStream::Place instances,
                   std::size_t instance_count,
                   const DetailLevel& level);

private:
  auto bind_mesh(MeshGpuTable& meshes, const Mesh& mesh) -> bool;
  // Reads `vec4_count` vectors per instance, into the attributes from
  // k_first_instance_loc on.
  void point_instance_attributes(FrameStream::Place instances, unsigned int vec4_count);
  auto merged(const MergedBuildingMesh& mesh) -> const StaticMeshBuffers&;

  FrameStream& m_stream;
  bool m_initialized{false};

  Mesh* m_current_mesh{nullptr};
  std::vector<PrimitiveInstanceGpu> m_instances;
  InstanceLevels<PrimitiveInstanceGpu> m_levels;

  std::unordered_map<std::uint64_t, StaticMeshBuffers> m_merged;
};

} // namespace Render::GL::BackendPipelines
