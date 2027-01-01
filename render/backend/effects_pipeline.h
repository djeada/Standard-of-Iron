#pragma once

#include "render/backend/pipeline_draw_context.h"
#include "render/backend/pipeline_interface.h"
#include "render/frame/draw_commands.h"
#include "render/gl/shader.h"

namespace Render::GL {
class ShaderCache;
class Mesh;

namespace BackendPipelines {

class EffectsPipeline final : public IPipeline {
public:
  explicit EffectsPipeline(GL::ShaderCache* shader_cache)
      : m_shader_cache(shader_cache) {}
  ~EffectsPipeline() override { shutdown(); }

  auto initialize() -> bool override;
  void shutdown() override;
  void cache_uniforms() override;
  [[nodiscard]] auto is_initialized() const -> bool override;

  void draw_grid(const GridCmd& grid, Mesh* ground, PipelineDrawContext& context);

private:
  struct GridUniforms {
    GL::Shader::UniformHandle mvp{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle model{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle grid_color{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle line_color{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle cell_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle thickness{GL::Shader::InvalidUniform};
  };

  GL::ShaderCache* m_shader_cache = nullptr;

  GL::Shader* m_grid_shader = nullptr;

  GridUniforms m_grid_uniforms;
};

} // namespace BackendPipelines
} // namespace Render::GL
