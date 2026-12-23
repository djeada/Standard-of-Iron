#pragma once

#include <QOpenGLFunctions_3_3_Core>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "render/gl/gl_handle.h"

namespace Render::GL {

[[nodiscard]] constexpr auto bytes_per_index(GLenum type) noexcept -> std::size_t {
  return type == GL_UNSIGNED_SHORT ? sizeof(std::uint16_t) : sizeof(std::uint32_t);
}

class Buffer : protected QOpenGLFunctions_3_3_Core {
public:
  enum class Type {
    Vertex,
    Index
  };

  enum class Usage {
    Static,
    Dynamic,
    Stream
  };

  Buffer(Type type);
  ~Buffer() override;

  void bind();
  void unbind();

  void set_data(const void* data, size_t size, Usage usage = Usage::Static);

  template <typename T>
  void set_data(const std::vector<T>& data, Usage usage = Usage::Static) {
    set_data(data.data(), data.size() * sizeof(T), usage);
  }

  // Which corners the triangles of a model join. Each takes two bytes where that is
  // enough. Returns the type to draw them with.
  auto set_indices(std::span<const std::uint32_t> indices) -> GLenum;

  void reserve(size_t size, Usage usage = Usage::Dynamic);

  void update_sub_data(const void* data, size_t size);

  template <typename T>
  void update_sub_data(const std::vector<T>& data) {
    update_sub_data(data.data(), data.size() * sizeof(T));
  }

  [[nodiscard]] auto size_bytes() const -> std::size_t { return m_size_bytes; }

  [[nodiscard]] auto id() const -> GLuint { return m_buffer.id(); }

private:
  BufferHandle m_buffer;
  std::size_t m_size_bytes = 0;
  Type m_type;
  [[nodiscard]] auto get_gl_type() const -> GLenum;
  [[nodiscard]] static auto get_gl_usage(Usage usage) -> GLenum;
};

class VertexArray : protected QOpenGLFunctions_3_3_Core {
public:
  VertexArray();
  ~VertexArray() override;

  void bind();
  void unbind();

  void set_index_buffer(Buffer& buffer);
  [[nodiscard]] auto id() const -> GLuint { return m_vao.id(); }
  [[nodiscard]] auto share_group() const -> GlShareGroup { return m_vao.share_group(); }

private:
  VertexArrayHandle m_vao;
};

} // namespace Render::GL
