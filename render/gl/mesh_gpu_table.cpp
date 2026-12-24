#include "render/gl/mesh_gpu_table.h"

#include <QDebug>

#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <sstream>
#include <vector>

#include "render/geom/mesh.h"
#include "render/gl/draw_tally.h"
#include "render/gl/gl_lifetime.h"
#include "render/gl/platform_gl.h"
#include "render/gl/vertex_attrib_layout.h"
#include "render/profiling/gl_creation_trace.h"

namespace Render::GL {

namespace {

// What of a vertex the graphics card gets to see.
struct Corner {
  std::array<float, 3> position;
  std::array<float, 3> normal;
  std::array<float, 2> tex_coord;
};

auto corners_of(const Mesh& mesh) -> std::vector<Corner> {
  std::vector<Corner> corners;
  corners.reserve(mesh.get_vertices().size() + mesh.coarser().vertices.size());
  for (const auto* const vertices : {&mesh.get_vertices(), &mesh.coarser().vertices}) {
    for (const Vertex& vertex : *vertices) {
      corners.push_back({vertex.position, vertex.normal, vertex.tex_coord});
    }
  }
  return corners;
}

// Where in the index buffer of a mesh this index is.
auto offset_of(std::uint32_t index, GLenum index_type) -> const void* {
  return reinterpret_cast<const void*>(std::size_t{index} *
                                       bytes_per_index(index_type));
}

} // namespace

MeshGpuTable::MeshGpuTable() = default;

MeshGpuTable::~MeshGpuTable() = default;

auto MeshGpuTable::upload(const Mesh& mesh, Entry& entry) -> bool {
  if (!gl_objects_can_be_released()) {
    qWarning() << "MeshGpuTable: upload requested without a current GL context; "
                  "skipping VAO/VBO creation";
    return false;
  }
  initializeOpenGLFunctions();
  const auto& vertices = mesh.get_vertices();
  const auto& indices = mesh.get_indices();
  bool reported_stale = false;
  for (GLenum stale = glGetError(); stale != GL_NO_ERROR; stale = glGetError()) {
    if (!reported_stale) {
      reported_stale = true;
      qWarning() << "MeshGpuTable: upload inherited GL error" << stale
                 << "from an earlier call";
    }
  }
  if (Render::Profiling::gl_creation_trace_enabled()) {
    std::ostringstream fingerprint;
    fingerprint << "vertices=" << vertices.size() << " indices=" << indices.size()
                << " radius=" << mesh.bounds_radius();
    Render::Profiling::record_mesh_upload(fingerprint.str());
  }
  entry.instance_layout_ready = false;
  entry.lifetime = mesh.lifetime();
  entry.vao = std::make_unique<VertexArray>();
  entry.vbo = std::make_unique<Buffer>(Buffer::Type::Vertex);
  entry.ebo = std::make_unique<Buffer>(Buffer::Type::Index);

  entry.vao->bind();
  entry.vbo->set_data(corners_of(mesh));
  if (const auto& coarser = mesh.coarser().indices; coarser.empty()) {
    entry.index_type = entry.ebo->set_indices(indices);
  } else {
    std::vector<unsigned int> all = indices;
    all.insert(all.end(), coarser.begin(), coarser.end());
    entry.index_type = entry.ebo->set_indices(all);
  }

  constexpr GLsizei k_stride = sizeof(Corner);
  apply_vertex_attrib_layout(
      {{0, 3, GL_FLOAT, GL_FALSE, k_stride, offsetof(Corner, position)},
       {1, 3, GL_FLOAT, GL_FALSE, k_stride, offsetof(Corner, normal)},
       {2, 2, GL_FLOAT, GL_FALSE, k_stride, offsetof(Corner, tex_coord)}});
  entry.vao->set_index_buffer(*entry.ebo);

  entry.vao->unbind();

  GLenum const err = glGetError();
  if (err != GL_NO_ERROR) {
    qWarning() << "MeshGpuTable: upload GL error" << err;
  }
  return true;
}

auto MeshGpuTable::prepare(const Mesh& mesh, const char* caller_name) -> Entry* {
  if (m_last == nullptr || m_last_id != mesh.id()) {
    m_last = &m_entries[mesh.id()];
    m_last_id = mesh.id();
  }
  Entry& entry = *m_last;
  if (entry.vao && entry.vao->id() != 0U) {
    const GlShareGroup owner = entry.vao->share_group();
    const GlShareGroup current = current_gl_share_group();
    if (owner != k_unknown_share_group && current != k_unknown_share_group &&
        owner != current) {
      entry.vao.reset();
      entry.vbo.reset();
      entry.ebo.reset();
    }
  }
  if (!entry.vao) {
    (void)upload(mesh, entry);
  }
  if (!entry.vao) {
    m_entries.erase(mesh.id());
    m_last = nullptr;
    qWarning() << caller_name << "has no vertex array; skipping draw" << "indices"
               << mesh.get_indices().size() << "context"
               << (gl_objects_can_be_released() ? "current" : "absent");
    return nullptr;
  }
  entry.vao->bind();
  if (!m_functions_ready) {
    initializeOpenGLFunctions();
    m_functions_ready = true;
  }

#ifndef NDEBUG
  GLenum const pre_err = glGetError();
  if (pre_err != GL_NO_ERROR) {
    qWarning() << caller_name << "pre-draw GL error" << pre_err << "vao"
               << entry.vao->id() << "indices" << mesh.get_indices().size();
  }
#endif
  return &entry;
}

auto MeshGpuTable::bind(const Mesh& mesh) -> bool {
  return prepare(mesh, "MeshGpuTable::bind") != nullptr;
}

void MeshGpuTable::unbind() {
  // Only a mesh that was bound needs unbinding, and binding one readied the
  // driver functions.
  if (m_functions_ready) {
    glBindVertexArray(0);
  }
}

void MeshGpuTable::draw_bound(const Mesh& mesh,
                              std::size_t instance_count,
                              std::size_t level) {
  if (m_last == nullptr || m_last_id != mesh.id()) {
    qWarning() << "MeshGpuTable::draw_bound: another mesh is bound";
    return;
  }
  const DetailLevel& version = mesh.levels()[level];
  const auto index_count = static_cast<GLsizei>(version.index_count);
  const GLenum index_type = m_last->index_type;
  const auto* const first = offset_of(version.first_index, index_type);
  if (instance_count == 1U) {
    glDrawElements(GL_TRIANGLES, index_count, index_type, first);
  } else {
    glDrawElementsInstanced(GL_TRIANGLES,
                            index_count,
                            index_type,
                            first,
                            static_cast<GLsizei>(instance_count));
  }
  tally_draw(version.index_count, instance_count);
#ifndef NDEBUG
  GLenum const err = glGetError();
  if (err != GL_NO_ERROR) {
    qWarning() << "MeshGpuTable::draw_bound GL error" << err << "indices"
               << mesh.get_indices().size() << "instances" << instance_count;
  }
#endif
}

void MeshGpuTable::draw(const Mesh& mesh, std::size_t level) {
  if (prepare(mesh, "MeshGpuTable::draw") == nullptr) {
    return;
  }
  draw_bound(mesh, 1U, level);
  glBindVertexArray(0);
}

void MeshGpuTable::draw(const Mesh& mesh, const VisiblePieces& pieces) {
  if (pieces.empty()) {
    return;
  }
  const Entry* const entry = prepare(mesh, "MeshGpuTable::draw");
  if (entry == nullptr) {
    return;
  }
  m_offsets.clear();
  for (const std::uint32_t first : pieces.firsts()) {
    m_offsets.push_back(offset_of(first, entry->index_type));
  }
  glMultiDrawElements(GL_TRIANGLES,
                      pieces.counts().data(),
                      entry->index_type,
                      m_offsets.data(),
                      static_cast<GLsizei>(pieces.stretches()));
  tally_draw(pieces.index_count(), 1U);
  glBindVertexArray(0);
}

void MeshGpuTable::draw_in_view(const Mesh& mesh,
                                const ViewVolume& view,
                                PieceOrder order) {
  if (order == PieceOrder::NearFirst) {
    m_in_view.find_near_first(mesh, view);
  } else {
    m_in_view.find(mesh, [&view](const MeshPiece& piece) {
      return view.shows(piece.low, piece.high);
    });
  }
  draw(mesh, m_in_view);
}

auto MeshGpuTable::claim_instance_layout(const Mesh& mesh) -> bool {
  const auto it = m_entries.find(mesh.id());
  if (it == m_entries.end()) {
    return false;
  }
  return !std::exchange(it->second.instance_layout_ready, true);
}

auto MeshGpuTable::prewarm(const Mesh& mesh) -> bool {
  if (prepare(mesh, "MeshGpuTable::prewarm") == nullptr) {
    return false;
  }
  glBindVertexArray(0);
  return true;
}

void MeshGpuTable::collect_retired() {
  m_last = nullptr;
  if (!m_retirements.sweep_due(GpuLifetimeKind::Mesh)) {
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
