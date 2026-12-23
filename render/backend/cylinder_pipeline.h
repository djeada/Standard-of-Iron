#pragma once

#include <QVector3D>

#include <memory>
#include <vector>

#include "render/backend/instance_levels.h"
#include "render/backend/mesh_buffers.h"
#include "render/backend/pipeline_interface.h"
#include "render/gl/frame_stream.h"
#include "render/gl/shader_cache.h"

namespace Render::GL {
struct PipelineDrawContext;
struct PreparedBatch;
} // namespace Render::GL

namespace Render::GL::BackendPipelines {

class CylinderPipeline : public IPipeline {
public:
  explicit CylinderPipeline(GL::ShaderCache* shader_cache);
  ~CylinderPipeline() override;

  auto initialize() -> bool override;
  void shutdown() override;
  void cache_uniforms() override;
  [[nodiscard]] auto is_initialized() const -> bool override { return m_initialized; }

  void draw(const PreparedBatch& prepared, PipelineDrawContext& context);

  [[nodiscard]] auto cylinder_shader() const -> GL::Shader* {
    return m_cylinder_shader;
  }
  [[nodiscard]] auto fog_shader() const -> GL::Shader* { return m_fog_shader; }

  struct CylinderUniforms {
    GL::Shader::UniformHandle view_proj{GL::Shader::InvalidUniform};
  };

  struct FogUniforms {
    GL::Shader::UniformHandle view_proj{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle time{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle mask_tex{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle mask_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle mask_tile_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_mask{GL::Shader::InvalidUniform};
  };

  struct CylinderInstanceGpu {
    QVector3D start;
    float radius{0.0F};
    QVector3D end;
    float alpha{1.0F};
    QVector3D color;
    float padding{0.0F};
  };

  struct FogInstanceGpu {
    QVector3D center;
    float size{1.0F};
    QVector3D color;
    float alpha{1.0F};
  };

private:
  void draw_cylinders(PipelineDrawContext& context);
  void draw_fog(FrameStream::Place instances, std::size_t count);

  CylinderUniforms m_cylinder_uniforms;
  FogUniforms m_fog_uniforms;
  std::vector<CylinderInstanceGpu> m_cylinder_scratch;
  InstanceLevels<CylinderInstanceGpu> m_cylinder_levels;
  std::vector<FogInstanceGpu> m_fog_scratch;

  void initialize_cylinder_pipeline();
  void shutdown_cylinder_pipeline();
  void initialize_fog_pipeline();
  void shutdown_fog_pipeline();

  GL::ShaderCache* m_shader_cache;
  bool m_initialized{false};

  GL::Shader* m_cylinder_shader{nullptr};
  StaticMeshBuffers m_cylinder_mesh;

  GL::Shader* m_fog_shader{nullptr};
  StaticMeshBuffers m_fog_mesh;
};

} // namespace Render::GL::BackendPipelines
