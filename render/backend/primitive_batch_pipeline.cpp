#include "render/backend/primitive_batch_pipeline.h"

#include "render/backend/mesh_instancing_pipeline.h"
#include "render/geom/mesh.h"
#include "render/geom/primitives.h"

namespace Render::GL::BackendPipelines {

PrimitiveBatchPipeline::PrimitiveBatchPipeline(ShaderCache* shader_cache)
    : m_shader_cache(shader_cache) {
}

PrimitiveBatchPipeline::~PrimitiveBatchPipeline() {
  shutdown();
}

auto PrimitiveBatchPipeline::initialize() -> bool {
  initializeOpenGLFunctions();

  if (m_shader_cache == nullptr) {
    return false;
  }

  m_shader = m_shader_cache->get(QStringLiteral("primitive_instanced"));
  if (m_shader == nullptr) {
    return false;
  }

  cache_uniforms();

  m_initialized = true;
  return true;
}

void PrimitiveBatchPipeline::shutdown() {
  m_initialized = false;
}

void PrimitiveBatchPipeline::cache_uniforms() {
  if (m_shader != nullptr) {
    m_uniforms.view_proj = m_shader->optional_uniform_handle("u_view_proj");
    m_uniforms.light_dir = m_shader->optional_uniform_handle("u_light_dir");
    m_uniforms.ambient_strength =
        m_shader->optional_uniform_handle("u_ambient_strength");
  }
}

void PrimitiveBatchPipeline::draw_batch(const PrimitiveBatchCmd& batch,
                                        MeshInstancingPipeline& instancing,
                                        PipelineDrawContext& context) {
  if (!is_initialized() || m_shader == nullptr || batch.instances.empty()) {
    return;
  }
  const Mesh* const mesh = batch.type == PrimitiveType::Sphere     ? get_unit_sphere()
                           : batch.type == PrimitiveType::Cylinder ? get_unit_cylinder()
                                                                   : get_unit_cone();
  m_shader->use();
  m_shader->set_uniform(m_uniforms.view_proj, context.frame.view_proj);
  m_shader->set_uniform(m_uniforms.light_dir, batch.params.light_direction);
  m_shader->set_uniform(m_uniforms.ambient_strength, batch.params.ambient_strength);
  context.state.bound_shader = m_shader;
  instancing.draw(context.meshes, *mesh, batch.instances, context.frame.detail);
}

} // namespace Render::GL::BackendPipelines
