#include "render/gl/buffer.h"

#include <QDebug>
#include <QOpenGLContext>
#include <qopenglext.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

#include "render/gl/gl_lifetime.h"
#include "render/gl/gl_resource_tracking.h"
#include "render/gl/platform_gl.h"
#include "render/profiling/asset_counters.h"

namespace Render::GL {

Buffer::Buffer(Type type)
    : m_type(type) {
}

Buffer::~Buffer() = default;

void Buffer::bind() {
  if (!m_buffer) {
    initializeOpenGLFunctions();
    m_buffer = BufferHandle::create();
  }
  glBindBuffer(get_gl_type(), m_buffer.id());
}

void Buffer::unbind() {
  glBindBuffer(get_gl_type(), 0);
}

void Buffer::set_data(const void* data, size_t size, Usage usage) {
  bind();
  glBufferData(get_gl_type(), static_cast<GLsizeiptr>(size), data, get_gl_usage(usage));
  note_buffer_storage(size, data != nullptr);
  m_size_bytes = size;
}

auto Buffer::set_indices(std::span<const std::uint32_t> indices) -> GLenum {
  const bool fits =
      std::all_of(indices.begin(), indices.end(), [](std::uint32_t index) {
        return index <= std::numeric_limits<std::uint16_t>::max();
      });
  if (!fits) {
    set_data(indices.data(), indices.size_bytes());
    return GL_UNSIGNED_INT;
  }
  std::vector<std::uint16_t> narrow;
  narrow.reserve(indices.size());
  for (const std::uint32_t index : indices) {
    narrow.push_back(static_cast<std::uint16_t>(index));
  }
  set_data(narrow);
  return GL_UNSIGNED_SHORT;
}

void Buffer::reserve(size_t size, Usage usage) {
  if (m_size_bytes >= size && m_buffer) {
    return;
  }
  set_data(nullptr, size, usage);
}

void Buffer::update_sub_data(const void* data, size_t size) {
  if (size == 0) {
    return;
  }
  if (size > m_size_bytes || !m_buffer) {
    set_data(data, size, Usage::Dynamic);
    return;
  }
  bind();
  glBufferSubData(get_gl_type(), 0, static_cast<GLsizeiptr>(size), data);
  note_buffer_transfer(size);
}

auto Buffer::get_gl_type() const -> GLenum {
  switch (m_type) {
  case Type::Vertex:
    return GL_ARRAY_BUFFER;
  case Type::Index:
    return GL_ELEMENT_ARRAY_BUFFER;
  }
  return GL_ARRAY_BUFFER;
}

auto Buffer::get_gl_usage(Usage usage) -> GLenum {
  switch (usage) {
  case Usage::Static:
    return GL_STATIC_DRAW;
  case Usage::Dynamic:
    return GL_DYNAMIC_DRAW;
  case Usage::Stream:
    return GL_STREAM_DRAW;
  }
  return GL_STATIC_DRAW;
}

VertexArray::VertexArray() = default;

VertexArray::~VertexArray() = default;

void VertexArray::bind() {
  if (!m_vao) {
    initializeOpenGLFunctions();
#ifndef NDEBUG
    while (glGetError() != GL_NO_ERROR) {
    }
#endif
    m_vao = VertexArrayHandle::create();
#ifndef NDEBUG
    GLenum gen_err = glGetError();
    if (gen_err != GL_NO_ERROR) {
      qWarning() << "VertexArray creation error" << gen_err;
    }
#endif
  }

#ifndef NDEBUG
  while (glGetError() != GL_NO_ERROR) {
  }
#endif

  glBindVertexArray(m_vao.id());
#ifndef NDEBUG
  GLenum bind_err = glGetError();
  if (bind_err != GL_NO_ERROR) {
    qWarning() << "VertexArray glBindVertexArray error" << bind_err << "vao"
               << m_vao.id();
  }
#endif
}

void VertexArray::unbind() {
  glBindVertexArray(0);
}

void VertexArray::set_index_buffer(Buffer& buffer) {
  bind();
  buffer.bind();
}

} // namespace Render::GL
