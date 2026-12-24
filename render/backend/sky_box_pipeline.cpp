#include "render/backend/sky_box_pipeline.h"

#include <QOpenGLContext>
#include <QString>
#include <QVector4D>

#include <algorithm>
#include <array>
#include <cstdint>

#include "render/backend/state_scopes.h"
#include "render/gl/draw_tally.h"
#include "render/gl/gl_resource_tracking.h"
#include "render/gl/render_state.h"
#include "render/gl/shader_cache.h"

namespace Render::GL::BackendPipelines {

namespace {

constexpr std::array<float, 24> k_cube_corners{
    -1.0F, -1.0F, -1.0F, 1.0F, -1.0F, -1.0F, 1.0F, 1.0F, -1.0F, -1.0F, 1.0F, -1.0F,
    -1.0F, -1.0F, 1.0F,  1.0F, -1.0F, 1.0F,  1.0F, 1.0F, 1.0F,  -1.0F, 1.0F, 1.0F};

constexpr std::array<std::uint16_t, 36> k_cube_indices{
    4, 5, 6, 4, 6, 7, 1, 0, 3, 1, 3, 2, 0, 4, 7, 0, 7, 3,
    5, 1, 2, 5, 2, 6, 3, 7, 6, 3, 6, 2, 0, 1, 5, 0, 5, 4};

constexpr GLint k_position_components = 3;
constexpr GLsizei k_position_stride = k_position_components * sizeof(float);

} // namespace

SkyBoxPipeline::SkyBoxPipeline(ShaderCache* shader_cache)
    : m_shader_cache(shader_cache) {
}

SkyBoxPipeline::~SkyBoxPipeline() {
  shutdown();
}

auto SkyBoxPipeline::initialize() -> bool {
  initializeOpenGLFunctions();

  if (m_shader_cache == nullptr) {
    return false;
  }
  m_shader = m_shader_cache->get(QStringLiteral("sky_box"));
  if (m_shader == nullptr) {
    return false;
  }
  if (!build_cube()) {
    return false;
  }
  cache_uniforms();
  m_initialized = true;
  return true;
}

void SkyBoxPipeline::shutdown() {
  release_cube();
  m_initialized = false;
}

void SkyBoxPipeline::cache_uniforms() {
  if (m_shader == nullptr) {
    return;
  }
  m_uniforms.view_proj = m_shader->optional_uniform_handle("u_sky_box_view_proj");
  m_uniforms.blend = m_shader->optional_uniform_handle("u_sky_box_blend");
  m_uniforms.time = m_shader->optional_uniform_handle("u_sky_box_time");
}

auto SkyBoxPipeline::build_cube() -> bool {
  release_cube();

  m_vao = VertexArrayHandle::create();
  m_vertex_buffer = BufferHandle::create();
  m_index_buffer = BufferHandle::create();
  if (!m_vao || !m_vertex_buffer || !m_index_buffer) {
    release_cube();
    return false;
  }

  glBindVertexArray(m_vao.id());
  glBindBuffer(GL_ARRAY_BUFFER, m_vertex_buffer.id());
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(k_cube_corners.size() * sizeof(float)),
               k_cube_corners.data(),
               GL_STATIC_DRAW);
  note_buffer_storage(static_cast<std::size_t>(k_cube_corners.size() * sizeof(float)),
                      k_cube_corners.data() != nullptr);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_index_buffer.id());
  glBufferData(GL_ELEMENT_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(k_cube_indices.size() * sizeof(std::uint16_t)),
               k_cube_indices.data(),
               GL_STATIC_DRAW);
  note_buffer_storage(
      static_cast<std::size_t>(k_cube_indices.size() * sizeof(std::uint16_t)),
      k_cube_indices.data() != nullptr);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(
      0, k_position_components, GL_FLOAT, GL_FALSE, k_position_stride, nullptr);
  glBindVertexArray(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
  return true;
}

void SkyBoxPipeline::release_cube() {
  m_index_buffer.reset();
  m_vertex_buffer.reset();
  m_vao.reset();
}

auto SkyBoxPipeline::camera_rotation_only(const QMatrix4x4& view) -> QMatrix4x4 {
  QMatrix4x4 rotation = view;
  rotation.setColumn(3, QVector4D(0.0F, 0.0F, 0.0F, 1.0F));
  return rotation;
}

void SkyBoxPipeline::draw(const QMatrix4x4& view,
                          const QMatrix4x4& projection,
                          float time,
                          float blend) {
  const float alpha = std::clamp(blend, 0.0F, 1.0F);
  if (!m_initialized || m_shader == nullptr || alpha <= 0.0F) {
    return;
  }

  DepthTestScope const depth_test(true);
  DepthFuncScope const where_nothing_is(GL_LEQUAL);
  DepthMaskScope const depth_mask(false);
  CullFaceScope const cull(false);
  BlendScope const blend_state(true);
  render_state().set_blend_func(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  m_shader->use();
  m_shader->set_uniform(m_uniforms.view_proj, projection * camera_rotation_only(view));
  m_shader->set_uniform(m_uniforms.blend, alpha);
  m_shader->set_uniform(m_uniforms.time, time);

  glBindVertexArray(m_vao.id());
  glDrawElements(GL_TRIANGLES,
                 static_cast<GLsizei>(k_cube_indices.size()),
                 GL_UNSIGNED_SHORT,
                 nullptr);
  tally_draw(k_cube_indices.size());
  glBindVertexArray(0);
}

} // namespace Render::GL::BackendPipelines
