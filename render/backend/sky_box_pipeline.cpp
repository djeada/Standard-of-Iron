#include "render/backend/sky_box_pipeline.h"

#include <QOpenGLContext>
#include <QString>
#include <QVector2D>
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
  m_cloud_shader = m_shader_cache->get(QStringLiteral("sky_box_clouds"));
  if (m_shader == nullptr || m_cloud_shader == nullptr) {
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
  m_cloud_target.reset();
  m_clouds.reset();
  m_cloud_size = {};
  release_cube();
  m_initialized = false;
}

void SkyBoxPipeline::cache_uniforms() {
  if (m_shader == nullptr || m_cloud_shader == nullptr) {
    return;
  }
  m_uniforms.view_proj = m_shader->optional_uniform_handle("u_sky_box_view_proj");
  m_uniforms.blend = m_shader->optional_uniform_handle("u_sky_box_blend");
  m_uniforms.time = m_shader->optional_uniform_handle("u_sky_box_time");
  m_uniforms.clouds = m_shader->uniform_handle("u_clouds");
  m_uniforms.pixel = m_shader->uniform_handle("u_pixel");
  m_cloud_uniforms.view_proj = m_cloud_shader->uniform_handle("u_sky_box_view_proj");
  m_cloud_uniforms.time = m_cloud_shader->uniform_handle("u_sky_box_time");
  m_cloud_uniforms.depth = m_cloud_shader->uniform_handle("u_depth");
  m_cloud_uniforms.pixels = m_cloud_shader->uniform_handle("u_pixels");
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

void SkyBoxPipeline::size_clouds(QSize size) {
  if (m_cloud_target && m_cloud_size == size) {
    return;
  }
  m_cloud_size = size;
  m_clouds = TextureHandle::create();
  glBindTexture(GL_TEXTURE_2D, m_clouds.id());
  glTexImage2D(GL_TEXTURE_2D,
               0,
               GL_RGBA16F,
               size.width(),
               size.height(),
               0,
               GL_RGBA,
               GL_FLOAT,
               nullptr);
  note_texture_storage(texture_transfer_bytes(static_cast<std::size_t>(size.width()),
                                              static_cast<std::size_t>(size.height()),
                                              8U),
                       false);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  if (!m_cloud_target) {
    m_cloud_target = FramebufferHandle::create();
  }
  render_state().bind_framebuffer(m_cloud_target.id());
  glFramebufferTexture2D(
      GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_clouds.id(), 0);
}

void SkyBoxPipeline::paint_clouds(const QMatrix4x4& view_proj,
                                  const Picture& picture,
                                  float time) {
  const GLuint framebuffer = render_state().framebuffer();
  const RenderState::Viewport viewport = render_state().viewport();
  size_clouds({std::max(picture.size.width() / k_cloud_divisor, 1),
               std::max(picture.size.height() / k_cloud_divisor, 1)});

  render_state().bind_framebuffer(m_cloud_target.id());
  render_state().set_viewport(0, 0, m_cloud_size.width(), m_cloud_size.height());
  {
    DepthTestScope const depth_test(false);
    BlendScope const blend(false);
    m_cloud_shader->use();
    m_cloud_shader->set_uniform(m_cloud_uniforms.view_proj, view_proj);
    m_cloud_shader->set_uniform(m_cloud_uniforms.time, time);
    m_cloud_shader->set_uniform(m_cloud_uniforms.depth, 0);
    m_cloud_shader->set_uniform(
        m_cloud_uniforms.pixels,
        QVector2D(static_cast<float>(picture.size.width()) /
                      static_cast<float>(m_cloud_size.width()),
                  static_cast<float>(picture.size.height()) /
                      static_cast<float>(m_cloud_size.height())));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, picture.depth);
    draw_cube();
    glBindTexture(GL_TEXTURE_2D, 0);
  }
  render_state().bind_framebuffer(framebuffer);
  render_state().set_viewport(viewport);
}

void SkyBoxPipeline::draw_cube() {
  glBindVertexArray(m_vao.id());
  glDrawElements(GL_TRIANGLES,
                 static_cast<GLsizei>(k_cube_indices.size()),
                 GL_UNSIGNED_SHORT,
                 nullptr);
  tally_draw(k_cube_indices.size());
  glBindVertexArray(0);
}

void SkyBoxPipeline::draw(const QMatrix4x4& view,
                          const QMatrix4x4& projection,
                          const Picture& picture,
                          float time,
                          float blend) {
  const float alpha = std::clamp(blend, 0.0F, 1.0F);
  if (!m_initialized || picture.size.isEmpty() || alpha <= 0.0F) {
    return;
  }

  const QMatrix4x4 view_proj = projection * camera_rotation_only(view);
  CullFaceScope const cull(false);
  paint_clouds(view_proj, picture, time);

  DepthTestScope const depth_test(true);
  DepthFuncScope const where_nothing_is(GL_LEQUAL);
  DepthMaskScope const depth_mask(false);
  BlendScope const blend_state(true);
  render_state().set_blend_func(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  m_shader->use();
  m_shader->set_uniform(m_uniforms.view_proj, view_proj);
  m_shader->set_uniform(m_uniforms.blend, alpha);
  m_shader->set_uniform(m_uniforms.time, time);
  m_shader->set_uniform(m_uniforms.clouds, 0);
  m_shader->set_uniform(m_uniforms.pixel,
                        QVector2D(1.0F / static_cast<float>(picture.size.width()),
                                  1.0F / static_cast<float>(picture.size.height())));
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, m_clouds.id());
  draw_cube();
  glBindTexture(GL_TEXTURE_2D, 0);
}

} // namespace Render::GL::BackendPipelines
