#pragma once

#include <QOpenGLFunctions_3_3_Core>

#include <vector>

#include "render/geom/detail_levels.h"
#include "render/gl/gl_handle.h"

namespace Render::GL::BackendPipelines {

// A model on the graphics card, with all its versions in one index buffer.
struct StaticMeshBuffers {
  VertexArrayHandle vao;
  BufferHandle vertex_buffer;
  BufferHandle index_buffer;
  GLsizei vertex_count{0};
  // Of the finest version.
  GLsizei index_count{0};
  GLenum index_type{GL_UNSIGNED_SHORT};
  DetailLevels levels;
  // Where the shader reads what it is told anew for every instance.
  std::vector<GLuint> instance_locations;
  // How far from the origin the furthest corner is.
  float reach{0.0F};

  [[nodiscard]] auto drawable() const -> bool { return vao.valid() && index_count > 0; }

  void reset() { *this = StaticMeshBuffers{}; }
};

} // namespace Render::GL::BackendPipelines
