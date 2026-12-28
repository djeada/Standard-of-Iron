#include "render/backend/dark_portal_pipeline.h"

#include <QDebug>
#include <QVector3D>

#include <array>
#include <variant>
#include <vector>

#include "render/backend/state_scopes.h"
#include "render/backend/static_mesh_upload.h"
#include "render/gl/draw_tally.h"
#include "render/gl/render_state.h"
#include "render/gl/shader_cache.h"
#include "scene/camera.h"

namespace Render::GL::BackendPipelines {

namespace {

// Wide and high enough for the flames round the arch, in half-widths of the gate.
constexpr float k_card_half_width = 1.75F;
constexpr float k_card_foot = -0.06F;
constexpr float k_card_head = 2.95F;

constexpr std::array<VertexAttributeLayout, 1> k_corner_layout{
    {{static_cast<GLuint>(VertexAttrib::position), ComponentCount::vec3, 0}}};

} // namespace

auto DarkPortalPipeline::initialize() -> bool {
  m_shader = m_shader_cache != nullptr ? m_shader_cache->get("dark_portal") : nullptr;
  if (m_shader == nullptr) {
    qWarning() << "DarkPortalPipeline: no dark_portal shader";
    return false;
  }
  cache_uniforms();
  initializeOpenGLFunctions();
  m_card.reset();
  constexpr std::array<std::array<float, 3>, 4> k_corners{
      {{-k_card_half_width, k_card_foot, 0.0F},
       {k_card_half_width, k_card_foot, 0.0F},
       {k_card_half_width, k_card_head, 0.0F},
       {-k_card_half_width, k_card_head, 0.0F}}};
  return upload_static_effect_mesh(*this,
                                   m_card,
                                   "DarkPortalPipeline card",
                                   k_corners.data(),
                                   k_corners.size(),
                                   sizeof(k_corners[0]),
                                   k_corner_layout,
                                   std::vector<unsigned int>{0, 1, 2, 0, 2, 3});
}

void DarkPortalPipeline::shutdown() {
  m_card.reset();
  m_shader = nullptr;
}

void DarkPortalPipeline::cache_uniforms() {
  if (m_shader == nullptr) {
    return;
  }
  m_uniforms.view_proj = m_shader->uniform_handle("u_view_proj");
  m_uniforms.sill = m_shader->uniform_handle("u_sill");
  m_uniforms.along = m_shader->uniform_handle("u_along");
  m_uniforms.half_width = m_shader->uniform_handle("u_half_width");
  m_uniforms.camera_pos = m_shader->uniform_handle("u_camera_pos");
  m_uniforms.openness = m_shader->uniform_handle("u_openness");
  m_uniforms.time = m_shader->uniform_handle("u_time");
  m_uniforms.seed = m_shader->uniform_handle("u_seed");
}

auto DarkPortalPipeline::is_initialized() const -> bool {
  return m_shader != nullptr && m_card.vao.valid();
}

void DarkPortalPipeline::draw_portals(const PreparedBatch& prepared,
                                      PipelineDrawContext& context) {
  if (!is_initialized()) {
    return;
  }
  CullFaceScope const cull(false);
  DepthTestScope const depth_test(true);
  DepthMaskScope const depth_mask(false);
  BlendScope const blend(true);
  render_state().set_blend_func(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

  m_shader->use();
  m_shader->set_uniform(m_uniforms.view_proj, context.frame.view_proj);
  m_shader->set_uniform(m_uniforms.camera_pos, context.frame.camera->get_position());
  glBindVertexArray(m_card.vao.id());
  for (std::size_t idx = prepared.start; idx < prepared.end(); ++idx) {
    const auto& portal = std::get<EffectBatchCmdIndex>(context.queue.get_sorted(idx));
    m_shader->set_uniform(m_uniforms.sill, portal.position);
    m_shader->set_uniform(m_uniforms.along, portal.direction);
    m_shader->set_uniform(m_uniforms.half_width, portal.radius);
    m_shader->set_uniform(m_uniforms.openness, portal.progress);
    m_shader->set_uniform(m_uniforms.time, portal.time);
    m_shader->set_uniform(m_uniforms.seed, portal.seed);
    glDrawElements(GL_TRIANGLES, m_card.index_count, GL_UNSIGNED_INT, nullptr);
    tally_draw(static_cast<std::size_t>(m_card.index_count));
  }
  glBindVertexArray(0);
  context.state.bound_shader = nullptr;
}

} // namespace Render::GL::BackendPipelines
