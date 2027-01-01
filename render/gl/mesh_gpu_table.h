#pragma once

#include <QOpenGLFunctions_3_3_Core>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include "render/geom/gpu_lifetime.h"
#include "render/geom/visible_pieces.h"
#include "render/gl/buffer.h"

namespace Render::GL {

class Mesh;

// Which of the pieces of a mesh to draw first: the near ones, so that nothing is
// painted behind them, or the ones listed first, where a mesh is seen through.
enum class PieceOrder {
  NearFirst,
  AsListed
};

class MeshGpuTable : protected QOpenGLFunctions_3_3_Core {
public:
  MeshGpuTable();
  ~MeshGpuTable() override;

  MeshGpuTable(const MeshGpuTable&) = delete;
  auto operator=(const MeshGpuTable&) -> MeshGpuTable& = delete;
  MeshGpuTable(MeshGpuTable&&) = delete;
  auto operator=(MeshGpuTable&&) -> MeshGpuTable& = delete;

  auto bind(const Mesh& mesh) -> bool;
  void unbind();

  // `level` says which version of the mesh to draw.
  void
  draw_bound(const Mesh& mesh, std::size_t instance_count = 1, std::size_t level = 0);
  void draw(const Mesh& mesh, std::size_t level = 0);

  // Returns false if the pieces could not be submitted to the GPU.
  auto draw(const Mesh& mesh, const VisiblePieces& pieces) -> bool;
  void draw_in_view(const Mesh& mesh, const ViewVolume& view, PieceOrder order);

  [[nodiscard]] auto claim_instance_layout(const Mesh& mesh) -> bool;

  auto prewarm(const Mesh& mesh) -> bool;

  void collect_retired();

  [[nodiscard]] auto size() const noexcept -> std::size_t { return m_entries.size(); }

private:
  struct Entry {
    std::weak_ptr<const void> lifetime;
    std::unique_ptr<VertexArray> vao;
    std::unique_ptr<Buffer> vbo;
    std::unique_ptr<Buffer> ebo;
    GLenum index_type{GL_UNSIGNED_INT};
    bool instance_layout_ready = false;
  };

  auto upload(const Mesh& mesh, Entry& entry) -> bool;
  auto prepare(const Mesh& mesh, const char* caller_name) -> Entry*;

  std::unordered_map<std::uint64_t, Entry> m_entries;

  std::uint64_t m_last_id = 0;
  Entry* m_last = nullptr;
  GpuRetirementWatch m_retirements;
  VisiblePieces m_in_view;
  std::vector<const void*> m_offsets;
  bool m_functions_ready = false;
};

} // namespace Render::GL
