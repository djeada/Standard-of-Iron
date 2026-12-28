#pragma once

#include <cstddef>

#include "render/backend/mesh_buffers.h"
#include "render/backend/pipeline_draw_context.h"
#include "render/backend/pipeline_interface.h"
#include "render/frame/draw_queue.h"
#include "render/gl/shader.h"

namespace Render::GL {
class ShaderCache;

namespace BackendPipelines {

class DarkPortalPipeline final : public IPipeline {
public:
  explicit DarkPortalPipeline(GL::ShaderCache* shader_cache)
      : m_shader_cache(shader_cache) {}
  ~DarkPortalPipeline() override { shutdown(); }

  auto initialize() -> bool override;
  void shutdown() override;
  void cache_uniforms() override;
  [[nodiscard]] auto is_initialized() const -> bool override;

  void draw_portals(const PreparedBatch& prepared, PipelineDrawContext& context);

private:
  GL::ShaderCache* m_shader_cache = nullptr;
  GL::Shader* m_shader = nullptr;
  StaticMeshBuffers m_card;

  struct Uniforms {
    GL::Shader::UniformHandle view_proj{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle sill{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle along{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle half_width{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle camera_pos{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle openness{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle time{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle seed{GL::Shader::InvalidUniform};
  };
  Uniforms m_uniforms;
};

} // namespace BackendPipelines
} // namespace Render::GL
