#pragma once

#include <QOpenGLFunctions_3_3_Core>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "render/backend/mesh_buffers.h"
#include "render/geom/detail_build.h"
#include "render/geom/mesh.h"
#include "render/gl/render_constants.h"

namespace Render::GL::BackendPipelines {

struct VertexAttributeLayout {
  GLuint location{0};
  GLint components{3};
  std::size_t offset{0};
  GLenum type{GL_FLOAT};
  // Whole numbers stand for shares of the largest one.
  bool shares{false};
};

inline constexpr std::array<VertexAttributeLayout, 3> k_position_normal_texcoord_layout{
    {
        {static_cast<GLuint>(VertexAttrib::position), ComponentCount::vec3, 0},
        {static_cast<GLuint>(VertexAttrib::normal),
         ComponentCount::vec3,
         sizeof(float) * 3},
        {static_cast<GLuint>(VertexAttrib::tex_coord),
         ComponentCount::vec2,
         sizeof(float) * 6},
    }};

// The corners of a model, as rows of `stride` bytes, and what the shader reads of them.
struct StaticMeshCorners {
  const void* rows{nullptr};
  std::size_t count{0};
  std::size_t stride{0};
  std::span<const VertexAttributeLayout> attributes{};
  // What it reads anew for every instance.
  std::span<const GLuint> instance_locations{};
};

template <typename Row>
[[nodiscard]] auto
corner_rows(std::span<const Row> rows,
            std::span<const VertexAttributeLayout> attributes,
            std::span<const GLuint> instance_locations = {}) -> StaticMeshCorners {
  return {.rows = rows.data(),
          .count = rows.size(),
          .stride = sizeof(Row),
          .attributes = attributes,
          .instance_locations = instance_locations};
}

// Hands over a model whose versions are already made. Indices take two bytes each
// where that is enough.
void upload_static_mesh(QOpenGLFunctions_3_3_Core& gl,
                        StaticMeshBuffers& mesh,
                        const StaticMeshCorners& corners,
                        std::span<const std::uint32_t> indices,
                        const DetailLevels& levels);

// Hands over a mesh with the coarser versions it comes with.
void upload_mesh(QOpenGLFunctions_3_3_Core& gl,
                 StaticMeshBuffers& buffers,
                 const Mesh& mesh,
                 std::span<const GLuint> instance_locations);

// Makes the coarser versions of a model and hands all of them over. Every model that is
// drawn as it was made should come this way. Those that only take shape in their
// shader, such as flames, have a single version and use the one above.
void upload_static_model(QOpenGLFunctions_3_3_Core& gl,
                         StaticMeshBuffers& mesh,
                         const StaticMeshCorners& corners,
                         std::vector<std::uint32_t> indices,
                         const CornerFormat& format);

// Draws one version of the model whose vertex array is bound.
void draw_static_mesh(QOpenGLFunctions_3_3_Core& gl,
                      const StaticMeshBuffers& mesh,
                      const DetailLevel& level,
                      std::size_t instance_count);

auto upload_static_effect_mesh(QOpenGLFunctions_3_3_Core& gl,
                               StaticMeshBuffers& mesh,
                               const char* label,
                               const void* vertex_data,
                               std::size_t vertex_count,
                               std::size_t vertex_stride,
                               std::span<const VertexAttributeLayout> attributes,
                               std::span<const unsigned int> indices) -> bool;

} // namespace Render::GL::BackendPipelines
