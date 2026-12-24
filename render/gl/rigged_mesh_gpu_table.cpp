#include "render/gl/rigged_mesh_gpu_table.h"

#include <QDebug>

#include "render/geom/rigged_corner.h"
#include "render/geom/rigged_mesh.h"
#include "render/gl/gl_lifetime.h"

namespace Render::GL {

RiggedMeshGpuTable::RiggedMeshGpuTable() = default;
RiggedMeshGpuTable::~RiggedMeshGpuTable() = default;

auto RiggedMeshGpuTable::entry_for(const RiggedMesh& mesh) -> Entry* {
  if (m_last != nullptr && m_last_id == mesh.id()) {
    return m_last;
  }
  if (auto it = m_entries.find(mesh.id()); it != m_entries.end()) {
    m_last_id = mesh.id();
    m_last = &it->second;
    return m_last;
  }
  if (!gl_objects_can_be_released()) {
    qWarning() << "RiggedMeshGpuTable: no current GL context; skipping VAO/VBO "
                  "creation";
    return nullptr;
  }
  if (!m_gpu_ready) {
    m_gpu.initialize();
    m_gpu_ready = true;
  }
  if (const auto stale = m_gpu.drain_gl_errors(); stale != 0U) {
    qWarning() << "RiggedMeshGpuTable: inherited GL error" << stale
               << "from an earlier call";
  }

  Entry entry;
  entry.lifetime = mesh.lifetime();
  entry.vao = std::make_unique<VertexArray>();
  entry.vbo = std::make_unique<Buffer>(Buffer::Type::Vertex);
  entry.ebo = std::make_unique<Buffer>(Buffer::Type::Index);

  entry.vao->bind();
  entry.vbo->set_data(packed_corners(mesh.get_vertices()));
  entry.index_type = entry.ebo->set_indices(mesh.get_indices());
  m_gpu.configure_vertex_attributes();
  entry.vao->unbind();

  if (const auto err = m_gpu.current_gl_error(); err != 0U) {
    qWarning() << "RiggedMeshGpuTable: upload GL error" << err;
  }
  m_last_id = mesh.id();
  m_last = &m_entries.emplace(mesh.id(), std::move(entry)).first->second;
  return m_last;
}

auto RiggedMeshGpuTable::ensure(const RiggedMesh& mesh) -> bool {
  const Entry* entry = entry_for(mesh);
  return entry != nullptr && entry->vbo != nullptr && entry->ebo != nullptr;
}

auto RiggedMeshGpuTable::bind(const RiggedMesh& mesh) -> std::optional<GLenum> {
  Entry* entry = entry_for(mesh);
  if (entry == nullptr || !gl_objects_can_be_released()) {
    return std::nullopt;
  }
  entry->vao->bind();
  return entry->index_type;
}

void RiggedMeshGpuTable::collect_retired() {
  m_last = nullptr;
  if (!m_retirements.sweep_due(GpuLifetimeKind::RiggedMesh)) {
    return;
  }
  for (auto it = m_entries.begin(); it != m_entries.end();) {
    if (it->second.lifetime.expired()) {
      it = m_entries.erase(it);
    } else {
      ++it;
    }
  }
}

} // namespace Render::GL
