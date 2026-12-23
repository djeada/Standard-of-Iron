#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include "render/backend/pipeline_draw_context.h"
#include "render/backend/pipeline_interface.h"
#include "render/frame/primitive_batch.h"
#include "render/gl/shader_cache.h"

namespace Render::GL::BackendPipelines {

class MeshInstancingPipeline;

class PrimitiveBatchPipeline : public IPipeline {
public:
  explicit PrimitiveBatchPipeline(GL::ShaderCache* shader_cache);
  ~PrimitiveBatchPipeline() override;

  auto initialize() -> bool override;
  void shutdown() override;
  void cache_uniforms() override;
  [[nodiscard]] auto is_initialized() const -> bool override { return m_initialized; }

  void draw_batch(const PrimitiveBatchCmd& batch,
                  MeshInstancingPipeline& instancing,
                  PipelineDrawContext& context);

private:
  struct Uniforms {
    GL::Shader::UniformHandle view_proj{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle light_dir{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle ambient_strength{GL::Shader::InvalidUniform};
  };

  Uniforms m_uniforms;

  GL::ShaderCache* m_shader_cache;
  bool m_initialized{false};

  GL::Shader* m_shader{nullptr};
};

} // namespace Render::GL::BackendPipelines
