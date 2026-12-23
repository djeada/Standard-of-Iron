#pragma once

#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>

#include <cstddef>
#include <initializer_list>
#include <span>

#include "render/gl/frame_stream.h"
#include "render/gl/platform_gl.h"

namespace Render::GL {

struct VertexAttribSpec {
  GLuint index;
  GLint size;
  GLenum type;
  GLboolean normalized;
  GLsizei stride;
  std::size_t offset;
  GLuint divisor{0};
  bool has_divisor{false};
};

inline void apply_vertex_attrib_layout(std::initializer_list<VertexAttribSpec> specs) {
  auto* gl = QOpenGLContext::currentContext()->extraFunctions();
  for (const VertexAttribSpec& spec : specs) {
    gl->glEnableVertexAttribArray(spec.index);
    gl->glVertexAttribPointer(spec.index,
                              spec.size,
                              spec.type,
                              spec.normalized,
                              spec.stride,
                              reinterpret_cast<void*>(spec.offset));
    if (spec.has_divisor) {
      gl->glVertexAttribDivisor(spec.index, spec.divisor);
    }
  }
}

// What every instance brings along: a run of floats, somewhere within the instance.
struct InstanceAttrib {
  GLuint index;
  GLint floats;
  std::size_t offset;
};

// Points the bound vertex array at instances that lie one after the other.
inline void point_instance_attribs(FrameStream::Place instances,
                                   std::size_t stride,
                                   std::span<const InstanceAttrib> attribs) {
  auto* gl = QOpenGLContext::currentContext()->extraFunctions();
  gl->glBindBuffer(GL_ARRAY_BUFFER, instances.buffer);
  for (const InstanceAttrib& attrib : attribs) {
    gl->glEnableVertexAttribArray(attrib.index);
    gl->glVertexAttribPointer(
        attrib.index,
        attrib.floats,
        GL_FLOAT,
        GL_FALSE,
        static_cast<GLsizei>(stride),
        reinterpret_cast<const void*>(instances.offset + attrib.offset));
    gl->glVertexAttribDivisor(attrib.index, 1);
  }
  gl->glBindBuffer(GL_ARRAY_BUFFER, 0);
}

inline void point_instance_attribs(FrameStream::Place instances,
                                   std::size_t stride,
                                   std::initializer_list<InstanceAttrib> attribs) {
  point_instance_attribs(
      instances,
      stride,
      std::span<const InstanceAttrib>(attribs.begin(), attribs.size()));
}

} // namespace Render::GL
