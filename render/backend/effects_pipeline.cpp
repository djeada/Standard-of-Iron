#include "render/backend/effects_pipeline.h"

#include <QDebug>
#include <qglobal.h>

#include "render/geom/mesh.h"
#include "render/gl/shader_cache.h"

namespace Render::GL::BackendPipelines {

namespace {
const QVector3D k_grid_line_color(0.22F, 0.25F, 0.22F);
} // namespace

auto EffectsPipeline::initialize() -> bool {
  if (m_shader_cache == nullptr) {
    qWarning() << "EffectsPipeline::initialize: null ShaderCache";
    return false;
  }

  m_grid_shader = m_shader_cache->get("grid");

  if (m_grid_shader == nullptr) {
    qWarning() << "EffectsPipeline: Failed to load grid shader";
  }

  cache_uniforms();

  return is_initialized();
}

void EffectsPipeline::shutdown() {
  m_grid_shader = nullptr;
}

auto EffectsPipeline::is_initialized() const -> bool {
  return m_grid_shader != nullptr;
}

void EffectsPipeline::draw_grid(const GridCmd& grid,
                                Mesh* ground,
                                PipelineDrawContext& context) {
  if (m_grid_shader == nullptr) {
    return;
  }

  if (context.state.bound_shader != m_grid_shader) {
    m_grid_shader->use();
    context.state.bound_shader = m_grid_shader;
  }

  m_grid_shader->set_uniform(m_grid_uniforms.mvp, grid.mvp);
  m_grid_shader->set_uniform(m_grid_uniforms.model, grid.model);
  m_grid_shader->set_uniform(m_grid_uniforms.grid_color, grid.color);
  m_grid_shader->set_uniform(m_grid_uniforms.line_color, k_grid_line_color);
  m_grid_shader->set_uniform(m_grid_uniforms.cell_size, grid.cell_size);
  m_grid_shader->set_uniform(m_grid_uniforms.thickness, grid.thickness);

  if (ground != nullptr) {
    context.meshes.draw(*ground);
  }
}

void EffectsPipeline::cache_uniforms() {
  if (m_grid_shader == nullptr) {
    return;
  }

  m_grid_uniforms.mvp = m_grid_shader->optional_uniform_handle("u_mvp");
  m_grid_uniforms.model = m_grid_shader->uniform_handle("u_model");
  m_grid_uniforms.grid_color = m_grid_shader->uniform_handle("u_grid_color");
  m_grid_uniforms.line_color = m_grid_shader->uniform_handle("u_line_color");
  m_grid_uniforms.cell_size = m_grid_shader->uniform_handle("u_cell_size");
  m_grid_uniforms.thickness = m_grid_shader->uniform_handle("u_thickness");
}

} // namespace Render::GL::BackendPipelines
