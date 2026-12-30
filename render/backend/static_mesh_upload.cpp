#include "render/backend/static_mesh_upload.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>

#include "render/backend/gl_error_check.h"
#include "render/gl/draw_tally.h"
#include "render/gl/gl_resource_tracking.h"
#include "render/gl/mesh_upload_check.h"

namespace Render::GL::BackendPipelines {

namespace {

auto reach_of(const StaticMeshCorners& corners) -> float {
  float reach_squared = 0.0F;
  for (const VertexAttributeLayout& attribute : corners.attributes) {
    if (attribute.location != VertexAttrib::position) {
      continue;
    }
    const auto* const rows = static_cast<const std::byte*>(corners.rows);
    for (std::size_t corner = 0; corner < corners.count; ++corner) {
      std::array<float, 3> at{};
      std::memcpy(
          at.data(), rows + (corner * corners.stride) + attribute.offset, sizeof(at));
      reach_squared =
          std::max(reach_squared, (at[0] * at[0]) + (at[1] * at[1]) + (at[2] * at[2]));
    }
  }
  return std::sqrt(reach_squared);
}

} // namespace

void upload_static_mesh(QOpenGLFunctions_3_3_Core& gl,
                        StaticMeshBuffers& mesh,
                        const StaticMeshCorners& corners,
                        std::span<const std::uint32_t> indices,
                        const DetailLevels& levels) {
  take_mesh_upload_errors(gl, "before");
  mesh.vao = VertexArrayHandle::create();
  gl.glBindVertexArray(mesh.vao.id());

  mesh.vertex_buffer = BufferHandle::create();
  gl.glBindBuffer(GL_ARRAY_BUFFER, mesh.vertex_buffer.id());
  const std::size_t corner_bytes = corners.count * corners.stride;
  gl.glBufferData(GL_ARRAY_BUFFER,
                  static_cast<GLsizeiptr>(corner_bytes),
                  corners.rows,
                  GL_STATIC_DRAW);
  note_buffer_storage(corner_bytes, corners.rows != nullptr);
  mesh.vertex_count = static_cast<GLsizei>(corners.count);
  for (const auto& attribute : corners.attributes) {
    gl.glEnableVertexAttribArray(attribute.location);
    gl.glVertexAttribPointer(attribute.location,
                             attribute.components,
                             attribute.type,
                             attribute.shares ? GL_TRUE : GL_FALSE,
                             static_cast<GLsizei>(corners.stride),
                             reinterpret_cast<void*>(attribute.offset));
  }

  mesh.index_buffer = BufferHandle::create();
  gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.index_buffer.id());
  const auto send = [&](const auto& list) {
    const std::size_t bytes = list.size() * sizeof(list[0]);
    gl.glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                    static_cast<GLsizeiptr>(bytes),
                    list.data(),
                    GL_STATIC_DRAW);
    note_buffer_storage(bytes, true);
  };
  constexpr std::size_t k_most_short = std::numeric_limits<std::uint16_t>::max();
  if (corners.count <= k_most_short) {
    mesh.index_type = GL_UNSIGNED_SHORT;
    send(std::vector<std::uint16_t>(indices.begin(), indices.end()));
  } else {
    mesh.index_type = GL_UNSIGNED_INT;
    send(indices);
  }
  mesh.levels = levels;
  mesh.reach = reach_of(corners);
  mesh.index_count = static_cast<GLsizei>(levels[0].index_count);

  mesh.instance_locations.assign(corners.instance_locations.begin(),
                                 corners.instance_locations.end());
  for (const GLuint location : mesh.instance_locations) {
    gl.glEnableVertexAttribArray(location);
    gl.glVertexAttribDivisor(location, 1);
  }

  gl.glBindVertexArray(0);
  gl.glBindBuffer(GL_ARRAY_BUFFER, 0);
  // The index binding belongs to the VAO. Leave it attached.
  if (take_mesh_upload_errors(gl, "during") || !mesh.vao || !mesh.vertex_buffer ||
      !mesh.index_buffer) {
    mesh.reset();
  }
}

void upload_mesh(QOpenGLFunctions_3_3_Core& gl,
                 StaticMeshBuffers& buffers,
                 const Mesh& mesh,
                 std::span<const GLuint> instance_locations) {
  const CoarserMeshes& coarser = mesh.coarser();
  std::vector<Vertex> vertices = mesh.get_vertices();
  vertices.insert(vertices.end(), coarser.vertices.begin(), coarser.vertices.end());
  std::vector<std::uint32_t> indices = mesh.get_indices();
  indices.insert(indices.end(), coarser.indices.begin(), coarser.indices.end());
  upload_static_mesh(gl,
                     buffers,
                     corner_rows(std::span<const Vertex>(vertices),
                                 k_position_normal_texcoord_layout,
                                 instance_locations),
                     indices,
                     mesh.levels());
}

void upload_static_model(QOpenGLFunctions_3_3_Core& gl,
                         StaticMeshBuffers& mesh,
                         const StaticMeshCorners& corners,
                         std::vector<std::uint32_t> indices,
                         const CornerFormat& format) {
  std::vector<std::uint32_t> rows(corners.count * format.words);
  std::memcpy(rows.data(), corners.rows, rows.size() * sizeof(rows[0]));
  const DetailLevels levels = add_coarser_versions(format, rows, indices);
  StaticMeshCorners all = corners;
  all.rows = rows.data();
  all.count = rows.size() / format.words;
  upload_static_mesh(gl, mesh, all, indices, levels);
}

void draw_static_mesh(QOpenGLFunctions_3_3_Core& gl,
                      const StaticMeshBuffers& mesh,
                      const DetailLevel& level,
                      std::size_t instance_count) {
  if (level.index_count == 0U || instance_count == 0U) {
    return;
  }
  const std::size_t index_bytes = mesh.index_type == GL_UNSIGNED_SHORT
                                      ? sizeof(std::uint16_t)
                                      : sizeof(std::uint32_t);
  gl.glDrawElementsInstanced(
      GL_TRIANGLES,
      static_cast<GLsizei>(level.index_count),
      mesh.index_type,
      reinterpret_cast<const void*>(std::size_t{level.first_index} * index_bytes),
      static_cast<GLsizei>(instance_count));
  tally_draw(level.index_count, instance_count);
}

auto upload_static_effect_mesh(QOpenGLFunctions_3_3_Core& gl,
                               StaticMeshBuffers& mesh,
                               const char* label,
                               const void* vertex_data,
                               std::size_t vertex_count,
                               std::size_t vertex_stride,
                               std::span<const VertexAttributeLayout> attributes,
                               std::span<const unsigned int> indices) -> bool {
  auto stage_ok = [label](const char* stage) {
    return check_gl_error(label, stage);
  };

  mesh.vao = VertexArrayHandle::create();
  if (!stage_ok("create vertex array") || !mesh.vao) {
    return false;
  }

  gl.glBindVertexArray(mesh.vao.id());
  if (!stage_ok("glBindVertexArray")) {
    mesh.vao.reset();
    return false;
  }

  mesh.vertex_buffer = BufferHandle::create();
  gl.glBindBuffer(GL_ARRAY_BUFFER, mesh.vertex_buffer.id());
  gl.glBufferData(GL_ARRAY_BUFFER,
                  static_cast<GLsizeiptr>(vertex_count * vertex_stride),
                  vertex_data,
                  GL_STATIC_DRAW);
  note_buffer_storage(static_cast<std::size_t>(vertex_count * vertex_stride),
                      vertex_data != nullptr);
  if (!stage_ok("vertex buffer")) {
    mesh.reset();
    return false;
  }
  mesh.vertex_count = static_cast<GLsizei>(vertex_count);

  mesh.index_buffer = BufferHandle::create();
  gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.index_buffer.id());
  gl.glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                  static_cast<GLsizeiptr>(indices.size() * sizeof(unsigned int)),
                  indices.data(),
                  GL_STATIC_DRAW);
  note_buffer_storage(static_cast<std::size_t>(indices.size() * sizeof(unsigned int)),
                      indices.data() != nullptr);
  if (!stage_ok("index buffer")) {
    mesh.reset();
    return false;
  }
  mesh.index_count = static_cast<GLsizei>(indices.size());
  mesh.index_type = GL_UNSIGNED_INT;
  mesh.levels = DetailLevels(static_cast<std::uint32_t>(indices.size()));

  for (const auto& attribute : attributes) {
    gl.glEnableVertexAttribArray(attribute.location);
    gl.glVertexAttribPointer(attribute.location,
                             attribute.components,
                             attribute.type,
                             attribute.shares ? GL_TRUE : GL_FALSE,
                             static_cast<GLsizei>(vertex_stride),
                             reinterpret_cast<void*>(attribute.offset));
  }

  gl.glBindVertexArray(0);

  if (!stage_ok("vertex attributes")) {
    mesh.reset();
    return false;
  }

  return true;
}

} // namespace Render::GL::BackendPipelines
