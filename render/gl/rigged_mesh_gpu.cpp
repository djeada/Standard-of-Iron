#include "render/gl/rigged_mesh_gpu.h"

#include <QOpenGLContext>

#include <cstddef>
#include <utility>

#include "render/geom/rigged_corner.h"
#include "render/gl/platform_gl.h"

namespace Render::GL {

void RiggedMeshGpu::initialize() {
  initializeOpenGLFunctions();
}

auto RiggedMeshGpu::drain_gl_errors() -> unsigned int {
  unsigned int first = GL_NO_ERROR;
  for (GLenum stale = glGetError(); stale != GL_NO_ERROR; stale = glGetError()) {
    if (first == GL_NO_ERROR) {
      first = stale;
    }
  }
  return first;
}

auto RiggedMeshGpu::current_gl_error() -> unsigned int {
  return glGetError();
}

void RiggedMeshGpu::configure_vertex_attributes() {
  constexpr GLsizei k_stride = sizeof(RiggedCorner);
  const auto at = [](std::size_t offset) {
    return reinterpret_cast<const void*>(offset);
  };
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(
      0, 3, GL_FLOAT, GL_FALSE, k_stride, at(offsetof(RiggedCorner, position)));
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1,
                        4,
                        GL_INT_2_10_10_10_REV,
                        GL_TRUE,
                        k_stride,
                        at(offsetof(RiggedCorner, normal)));
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(
      2, 2, GL_FLOAT, GL_FALSE, k_stride, at(offsetof(RiggedCorner, tex_coord)));
  glEnableVertexAttribArray(3);
  glVertexAttribIPointer(
      3, 4, GL_UNSIGNED_BYTE, k_stride, at(offsetof(RiggedCorner, bones)));
  // The weights, and behind them the color role.
  glEnableVertexAttribArray(4);
  glVertexAttribIPointer(
      4, 4, GL_UNSIGNED_BYTE, k_stride, at(offsetof(RiggedCorner, weights)));
  glEnableVertexAttribArray(k_creature_attribute);
  glVertexAttribDivisor(k_creature_attribute, 1);
}

} // namespace Render::GL
