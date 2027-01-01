#pragma once

#include <QMatrix4x4>
#include <QSize>
#include <QtGui/qopengl.h>

#include "render/backend/pipeline_interface.h"
#include "render/gl/gl_handle.h"
#include "render/gl/shader.h"

namespace Render::GL {
class ShaderCache;

namespace BackendPipelines {

// The sky of the commander's view: clouds that sunlight passes through, which are
// worked out step by step along every line of sight. They are soft, so they are painted
// small first and the sky then takes them from there. Looking up, they used to take
// half of a frame.
class SkyBoxPipeline final : public IPipeline {
public:
  explicit SkyBoxPipeline(GL::ShaderCache* shader_cache);
  ~SkyBoxPipeline() override;

  SkyBoxPipeline(const SkyBoxPipeline&) = delete;
  auto operator=(const SkyBoxPipeline&) -> SkyBoxPipeline& = delete;
  SkyBoxPipeline(SkyBoxPipeline&&) = delete;
  auto operator=(SkyBoxPipeline&&) -> SkyBoxPipeline& = delete;

  auto initialize() -> bool override;
  void shutdown() override;
  void cache_uniforms() override;
  [[nodiscard]] auto is_initialized() const -> bool override { return m_initialized; }

  struct Picture {
    QSize size;
    // Of what has been drawn into it so far.
    BorrowedGlName depth{0};
  };

  // Into the target that is bound, only where nothing nearer has been drawn yet.
  void draw(const QMatrix4x4& view,
            const QMatrix4x4& projection,
            const Picture& picture,
            float time,
            float blend);

  [[nodiscard]] static auto camera_rotation_only(const QMatrix4x4& view) -> QMatrix4x4;

private:
  // How many pixels of the picture lie along each side of one pixel of cloud.
  static constexpr int k_cloud_divisor = 3;

  struct Uniforms {
    GL::Shader::UniformHandle view_proj{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle blend{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle time{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle clouds{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle pixel{GL::Shader::InvalidUniform};
  };
  struct CloudUniforms {
    GL::Shader::UniformHandle view_proj{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle time{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle depth{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle pixels{GL::Shader::InvalidUniform};
  };

  auto build_cube() -> bool;
  void release_cube();
  void draw_cube();
  void paint_clouds(const QMatrix4x4& view_proj, const Picture& picture, float time);
  void size_clouds(QSize size);

  GL::ShaderCache* m_shader_cache;
  GL::Shader* m_shader{nullptr};
  GL::Shader* m_cloud_shader{nullptr};
  Uniforms m_uniforms;
  CloudUniforms m_cloud_uniforms;
  FramebufferHandle m_cloud_target;
  TextureHandle m_clouds;
  QSize m_cloud_size;
  VertexArrayHandle m_vao;
  BufferHandle m_vertex_buffer;
  BufferHandle m_index_buffer;
  bool m_initialized{false};
};

} // namespace BackendPipelines
} // namespace Render::GL
