#include "render/backend/post_process_pipeline.h"

#include <QDebug>
#include <QOpenGLContext>
#include <QString>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>

#include <algorithm>
#include <cstddef>
#include <utility>

#include "render/backend/state_scopes.h"
#include "render/gl/draw_tally.h"
#include "render/gl/gl_resource_tracking.h"

namespace Render::GL::BackendPipelines {

namespace {

constexpr unsigned int k_format_rgba16f = 0x881A;
constexpr unsigned int k_format_rgba8 = 0x8058;
constexpr unsigned int k_format_r11g11b10f = 0x8C3A;
constexpr unsigned int k_format_r32f = 0x822E;
constexpr unsigned int k_format_rg16f = 0x822F;

} // namespace

PostProcessPipeline::PostProcessPipeline(ShaderCache* shader_cache)
    : m_shader_cache(shader_cache) {
}

PostProcessPipeline::~PostProcessPipeline() {
  shutdown();
}

auto PostProcessPipeline::initialize() -> bool {
  initializeOpenGLFunctions();

  if (m_shader_cache == nullptr) {
    return false;
  }

  m_bright_shader = m_shader_cache->get(QStringLiteral("post_bright"));
  m_bloom_down_shader = m_shader_cache->get(QStringLiteral("post_bloom_down"));
  m_bloom_up_shader = m_shader_cache->get(QStringLiteral("post_bloom_up"));
  m_distance_shader = m_shader_cache->get(QStringLiteral("post_distance"));
  m_occlusion_shader = m_shader_cache->get(QStringLiteral("post_occlusion"));
  m_occlusion_soften_shader =
      m_shader_cache->get(QStringLiteral("post_occlusion_soften"));
  m_composite_shader = m_shader_cache->get(QStringLiteral("post_composite"));
  m_fxaa_shader = m_shader_cache->get(QStringLiteral("post_fxaa"));
  m_sky_shader = m_shader_cache->get(QStringLiteral("sky"));
  m_godrays_shader = m_shader_cache->get(QStringLiteral("post_godrays"));

  if (m_bright_shader == nullptr || m_bloom_down_shader == nullptr ||
      m_bloom_up_shader == nullptr || m_composite_shader == nullptr ||
      m_fxaa_shader == nullptr) {
    qWarning() << "PostProcessPipeline: post shaders unavailable, scene will render "
                  "without grading";
    return false;
  }

  m_empty_vao = VertexArrayHandle::create();
  m_initialized = true;
  return true;
}

void PostProcessPipeline::shutdown() {
  release_targets();
  m_empty_vao.reset();
  m_initialized = false;
}

void PostProcessPipeline::cache_uniforms() {
}

auto PostProcessPipeline::create_color_target(RenderTarget& target,
                                              int width,
                                              int height,
                                              unsigned int internal_format) -> bool {
  if (!target.fbo) {
    target.fbo = FramebufferHandle::create();
  }
  if (!target.color) {
    target.color = TextureHandle::create();
  }

  glBindTexture(GL_TEXTURE_2D, target.color.id());
  glTexImage2D(GL_TEXTURE_2D,
               0,
               static_cast<GLint>(internal_format),
               width,
               height,
               0,
               internal_format == k_format_r11g11b10f ? GL_RGB : GL_RGBA,
               internal_format == k_format_rgba8 ? GL_UNSIGNED_BYTE : GL_FLOAT,
               nullptr);
  note_texture_storage(
      texture_transfer_bytes(static_cast<std::size_t>(width),
                             static_cast<std::size_t>(height),
                             internal_format == k_format_rgba16f ? 8U : 4U),
      false);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

  render_state().bind_framebuffer(target.fbo.id());
  glFramebufferTexture2D(
      GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target.color.id(), 0);

  target.width = width;
  target.height = height;
  return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

auto PostProcessPipeline::ensure_targets(int width, int height) -> bool {
  if (m_scene.fbo.valid() && m_scene.width == width && m_scene.height == height &&
      attachments_match(m_target_passes, m_passes)) {
    return true;
  }

  qInfo() << "PostProcessPipeline: building" << width << "x" << height
          << "targets; previous" << m_scene.width << "x" << m_scene.height
          << "passes changed" << !attachments_match(m_target_passes, m_passes);

  release_disabled_targets();

  m_scene_is_float = true;
  const bool compact_scene = !m_passes.bloom && !m_passes.godrays && !m_passes.fxaa;
  const bool scene_ready =
      compact_scene && create_color_target(m_scene, width, height, k_format_r11g11b10f);
  if (!scene_ready && compact_scene) {
    release_targets();
  }
  if (!scene_ready && !create_color_target(m_scene, width, height, k_format_rgba16f)) {
    release_targets();
    m_scene_is_float = false;
    if (!create_color_target(m_scene, width, height, k_format_rgba8)) {
      release_targets();
      return false;
    }
  }

  if (!m_scene_depth) {
    m_scene_depth = TextureHandle::create();
  }
  glBindTexture(GL_TEXTURE_2D, m_scene_depth.id());
  glTexImage2D(GL_TEXTURE_2D,
               0,
               GL_DEPTH24_STENCIL8,
               width,
               height,
               0,
               GL_DEPTH_STENCIL,
               GL_UNSIGNED_INT_24_8,
               nullptr);
  note_texture_storage(texture_transfer_bytes(static_cast<std::size_t>(width),
                                              static_cast<std::size_t>(height),
                                              4U),
                       false);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  render_state().bind_framebuffer(m_scene.fbo.id());
  glFramebufferTexture2D(GL_FRAMEBUFFER,
                         GL_DEPTH_STENCIL_ATTACHMENT,
                         GL_TEXTURE_2D,
                         m_scene_depth.id(),
                         0);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    release_targets();
    return false;
  }

  if (m_passes.bloom) {
    const unsigned int bloom_format =
        m_scene_is_float ? k_format_rgba16f : k_format_rgba8;
    int divisor = k_bloom_divisor;
    for (auto& target : m_bloom) {
      if (!create_color_target(target,
                               std::max(width / divisor, 1),
                               std::max(height / divisor, 1),
                               bloom_format)) {
        release_targets();
        return false;
      }
      divisor *= 2;
    }
  }

  if (m_passes.ambient_occlusion) {
    const int small_width = std::max(width / k_occlusion_divisor, 1);
    const int small_height = std::max(height / k_occlusion_divisor, 1);
    if (!create_color_target(m_distance, small_width, small_height, k_format_r32f)) {
      release_targets();
      return false;
    }
    for (auto& target : m_occlusion) {
      if (!create_color_target(target, small_width, small_height, k_format_rg16f)) {
        release_targets();
        return false;
      }
    }
  }

  if (m_passes.fxaa &&
      !create_color_target(m_composite, width, height, k_format_rgba8)) {
    release_targets();
    return false;
  }
  if (m_passes.godrays && !create_color_target(m_rays,
                                               std::max(width / k_godray_divisor, 1),
                                               std::max(height / k_godray_divisor, 1),
                                               k_format_rgba8)) {
    release_targets();
    return false;
  }

  m_target_passes = m_passes;
  return true;
}

void PostProcessPipeline::release_disabled_targets() {
  auto drop = [](RenderTarget& target) {
    target = RenderTarget{};
  };

  if (!m_passes.bloom) {
    for (auto& target : m_bloom) {
      drop(target);
    }
  }
  if (!m_passes.ambient_occlusion) {
    drop(m_distance);
    for (auto& target : m_occlusion) {
      drop(target);
    }
  }
  if (!m_passes.fxaa) {
    drop(m_composite);
  }
  if (!m_passes.godrays) {
    drop(m_rays);
  }
}

void PostProcessPipeline::release_targets() {
  auto drop = [](RenderTarget& target) {
    target = RenderTarget{};
  };

  drop(m_scene);
  drop(m_composite);
  drop(m_rays);
  for (auto& target : m_bloom) {
    drop(target);
  }
  drop(m_distance);
  for (auto& target : m_occlusion) {
    drop(target);
  }
  m_scene_depth.reset();
}

void PostProcessPipeline::set_depth_range(float near_plane, float far_plane) noexcept {
  m_near_plane = near_plane;
  m_far_plane = far_plane;
}

void PostProcessPipeline::set_atmosphere(const QMatrix4x4& view_projection,
                                         const QMatrix4x4& inverse_view_projection,
                                         const QVector3D& camera_position,
                                         float fog_start,
                                         float fog_end,
                                         float time) noexcept {
  m_view_proj = view_projection;
  m_inverse_view_proj = inverse_view_projection;
  m_camera_position = camera_position;
  m_fog_start = fog_start;
  m_fog_end = fog_end;
  m_mist_time = time;
}

void PostProcessPipeline::set_sun_screen(const QVector2D& sun_screen,
                                         float sun_visibility) noexcept {
  m_sun_screen = sun_screen;
  m_sun_visibility = std::clamp(sun_visibility, 0.0F, 1.0F);
}

void PostProcessPipeline::set_mist(std::vector<Render::MistVolume> volumes) {
  if (volumes.size() > static_cast<std::size_t>(Render::k_max_mist_volumes)) {
    volumes.resize(Render::k_max_mist_volumes);
  }
  if (volumes != m_mist_volumes) {
    m_mist_volumes = std::move(volumes);
    m_mist_dirty = true;
  }
}

void PostProcessPipeline::draw_sky() {
  if (!m_initialized || m_sky_shader == nullptr) {
    return;
  }

  DepthTestScope const depth_test(true);
  DepthFuncScope const where_nothing_is(GL_LEQUAL);
  DepthMaskScope const depth_mask(false);
  CullFaceScope const cull(false);

  m_sky_shader->use();
  m_sky_shader->set_uniform("u_inverse_view_proj", m_inverse_view_proj);
  draw_fullscreen();
}

auto PostProcessPipeline::begin_scene(int width, int height) -> bool {
  m_capturing = false;
  if (!m_initialized || m_targets_failed || width <= 0 || height <= 0) {
    return false;
  }

  m_output_fbo = render_state().framebuffer();
  m_output_viewport = render_state().viewport();

  if (!ensure_targets(width, height)) {
    m_targets_failed = true;
    qWarning() << "PostProcessPipeline: could not create a" << width << "x" << height
               << "scene target; falling back to direct rendering";
    render_state().bind_framebuffer(m_output_fbo);
    return false;
  }

  render_state().bind_framebuffer(m_scene.fbo.id());
  render_state().set_viewport(0, 0, width, height);
  m_capturing = true;
  return true;
}

void PostProcessPipeline::draw_fullscreen() {
  glBindVertexArray(m_empty_vao.id());
  glDrawArrays(GL_TRIANGLES, 0, 3);
  tally_draw(3U);
  glBindVertexArray(0);
}

void PostProcessPipeline::draw_into(const RenderTarget& target) {
  render_state().bind_framebuffer(target.fbo.id());
  render_state().set_viewport(0, 0, target.width, target.height);
  draw_fullscreen();
}

void PostProcessPipeline::draw_bloom() {
  const auto take_from = [this](GL::Shader& shader, const RenderTarget& source) {
    shader.set_uniform("u_texel",
                       QVector2D(1.0F / static_cast<float>(source.width),
                                 1.0F / static_cast<float>(source.height)));
    glBindTexture(GL_TEXTURE_2D, source.color.id());
  };

  m_bright_shader->use();
  m_bright_shader->set_uniform("u_scene", 0);
  m_bright_shader->set_uniform("u_threshold", k_bloom_threshold);
  m_bright_shader->set_uniform("u_knee", k_bloom_knee);
  glBindTexture(GL_TEXTURE_2D, m_scene.color.id());
  draw_into(m_bloom.front());

  m_bloom_down_shader->use();
  m_bloom_down_shader->set_uniform("u_source", 0);
  for (std::size_t level = 1; level < m_bloom.size(); ++level) {
    take_from(*m_bloom_down_shader, m_bloom[level - 1]);
    draw_into(m_bloom[level]);
  }

  // On the way back each picture takes a share of the wider glow behind it, so the
  // sum stays as bright as the light that went in.
  BlendScope const share(true);
  render_state().set_blend_func(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  m_bloom_up_shader->use();
  m_bloom_up_shader->set_uniform("u_source", 0);
  m_bloom_up_shader->set_uniform("u_spread", k_bloom_spread);
  for (std::size_t level = m_bloom.size() - 1; level > 0; --level) {
    take_from(*m_bloom_up_shader, m_bloom[level]);
    draw_into(m_bloom[level - 1]);
  }
}

void PostProcessPipeline::describe_depth(GL::Shader& shader) const {
  shader.set_uniform("u_depth", 0);
  shader.set_uniform("u_depth_range", QVector2D(m_near_plane, m_far_plane));
}

// How much of the sky a place sees between the things around it: the shade under a
// colonnade, between houses and at the foot of a wood.
void PostProcessPipeline::draw_occlusion() {
  m_distance_shader->use();
  describe_depth(*m_distance_shader);
  m_distance_shader->set_uniform("u_stride", k_occlusion_divisor);
  glBindTexture(GL_TEXTURE_2D, m_scene_depth.id());
  draw_into(m_distance);

  // Everything one metre into the picture is `forward` plus a share of the other two,
  // which run from -1 to 1. It is measured from the camera, so that nothing is lost far
  // out on a large map.
  const auto way_of = [this](int column) -> QVector3D {
    return m_inverse_view_proj.column(column).toVector3D();
  };
  const QVector3D right = way_of(0) / static_cast<float>(m_scene.width);
  const QVector3D up = way_of(1) / static_cast<float>(m_scene.height);
  QVector3D forward = m_view_proj.row(3).toVector3D();
  QVector3D middle;
  if (forward.isNull()) {
    // A flat view, which need not have the camera in its middle.
    forward = way_of(2).normalized();
    middle = way_of(3) - m_camera_position;
    middle -= forward * QVector3D::dotProduct(middle, forward);
  }
  const float first_right = 1.0F - static_cast<float>(m_scene.width);
  const float first_up = 1.0F - static_cast<float>(m_scene.height);
  constexpr float k_step = 2.0F * static_cast<float>(k_occlusion_divisor);

  m_occlusion_shader->use();
  m_occlusion_shader->set_uniform("u_distance", 0);
  m_occlusion_shader->set_uniform("u_far_plane", m_far_plane);
  m_occlusion_shader->set_uniform("u_corner",
                                  middle + right * first_right + up * first_up);
  m_occlusion_shader->set_uniform("u_right", right * k_step);
  m_occlusion_shader->set_uniform("u_up", up * k_step);
  m_occlusion_shader->set_uniform("u_forward", forward);
  glBindTexture(GL_TEXTURE_2D, m_distance.color.id());
  draw_into(m_occlusion[0]);

  m_occlusion_soften_shader->use();
  m_occlusion_soften_shader->set_uniform("u_light", 0);
  const std::array<QVector2D, 2> steps{
      QVector2D(1.0F / static_cast<float>(m_occlusion[0].width), 0.0F),
      QVector2D(0.0F, 1.0F / static_cast<float>(m_occlusion[0].height))};
  for (std::size_t turn = 0; turn < steps.size(); ++turn) {
    m_occlusion_soften_shader->set_uniform("u_step", steps[turn]);
    glBindTexture(GL_TEXTURE_2D, m_occlusion[turn].color.id());
    draw_into(m_occlusion[1U - turn]);
  }
}

void PostProcessPipeline::resolve_scene() {
  if (!m_capturing) {
    return;
  }
  m_capturing = false;

  DepthTestScope const depth_test(false);
  BlendScope const blend(false);
  CullFaceScope const cull(false);

  glActiveTexture(GL_TEXTURE0);

  if (m_passes.bloom) {
    draw_bloom();
  }

  const bool occlusion_enabled =
      m_passes.ambient_occlusion && m_distance_shader != nullptr &&
      m_occlusion_shader != nullptr && m_occlusion_soften_shader != nullptr &&
      m_occlusion.front().fbo.valid();
  if (occlusion_enabled) {
    draw_occlusion();
  }

  const bool rays_enabled =
      m_passes.godrays && m_godrays_shader != nullptr && m_rays.fbo.valid();
  if (rays_enabled) {
    m_godrays_shader->use();
    describe_depth(*m_godrays_shader);
    m_godrays_shader->set_uniform("u_sun_screen", m_sun_screen);
    m_godrays_shader->set_uniform("u_sun_visibility", m_sun_visibility);
    glBindTexture(GL_TEXTURE_2D, m_scene_depth.id());
    draw_into(m_rays);
  }

  if (m_passes.fxaa) {
    render_state().bind_framebuffer(m_composite.fbo.id());
    render_state().set_viewport(0, 0, m_composite.width, m_composite.height);
  } else {
    render_state().bind_framebuffer(m_output_fbo);
    render_state().set_viewport(m_output_viewport);
  }
  m_composite_shader->use();
  m_composite_shader->set_uniform("u_scene", 0);
  m_composite_shader->set_uniform("u_bloom", 1);
  m_composite_shader->set_uniform("u_bloom_intensity",
                                  m_passes.bloom ? k_bloom_intensity : 0.0F);
  m_composite_shader->set_uniform("u_vignette_strength", k_vignette_strength);
  m_composite_shader->set_uniform("u_depth", 2);
  m_composite_shader->set_uniform("u_rays", 3);
  m_composite_shader->set_uniform("u_godray_strength",
                                  rays_enabled ? k_godray_strength : 0.0F);
  m_composite_shader->set_uniform("u_occlusion", 4);
  m_composite_shader->set_uniform("u_occlusion_strength",
                                  occlusion_enabled ? k_occlusion_strength : 0.0F);
  m_composite_shader->set_uniform("u_depth_range",
                                  QVector2D(m_near_plane, m_far_plane));

  m_composite_shader->set_uniform(
      m_composite_shader->optional_uniform_handle("u_portrait_lens"), m_portrait_lens);

  const int output_width = m_passes.fxaa ? m_composite.width : m_scene.width;
  const int output_height = m_passes.fxaa ? m_composite.height : m_scene.height;
  m_composite_shader->set_uniform(
      m_composite_shader->optional_uniform_handle("u_inverse_resolution"),
      QVector2D(1.0F / static_cast<float>(std::max(output_width, 1)),
                1.0F / static_cast<float>(std::max(output_height, 1))));
  m_composite_shader->set_uniform("u_inverse_view_proj", m_inverse_view_proj);
  m_composite_shader->set_uniform(
      m_composite_shader->optional_uniform_handle("u_view_proj"), m_view_proj);
  m_composite_shader->set_uniform("u_camera_position", m_camera_position);
  m_composite_shader->set_uniform("u_fog_range", QVector2D(m_fog_start, m_fog_end));
  m_composite_shader->set_uniform("u_time", m_mist_time);
  m_composite_shader->set_uniform(
      "u_ground_fog",
      QVector4D(
          m_ground_fog.floor_y, m_ground_fog.ceiling_y, m_ground_fog.strength, 0.0F));
  if (m_mist_dirty) {
    const int mist_count = static_cast<int>(m_mist_volumes.size());
    m_composite_shader->set_uniform("u_mist_count", mist_count);
    for (int i = 0; i < mist_count; ++i) {
      const auto& volume = m_mist_volumes[static_cast<std::size_t>(i)];
      m_composite_shader->set_uniform(
          QStringLiteral("u_mist_seg[%1]").arg(i),
          QVector4D(
              volume.start.x(), volume.start.z(), volume.end.x(), volume.end.z()));
      m_composite_shader->set_uniform(
          QStringLiteral("u_mist_info[%1]").arg(i),
          QVector4D(volume.radius,
                    volume.strength,
                    static_cast<float>(static_cast<int>(volume.kind)),
                    volume.start.y()));
      const auto rim = Render::rim_of(volume);
      m_composite_shader->set_uniform(QStringLiteral("u_mist_rim[%1]").arg(i),
                                      QVector3D(rim.ceiling, rim.fringe, rim.ragged));
    }
    m_mist_dirty = false;
  }
  glActiveTexture(GL_TEXTURE4);
  glBindTexture(GL_TEXTURE_2D, occlusion_enabled ? m_occlusion.front().color.id() : 0);
  glActiveTexture(GL_TEXTURE3);
  glBindTexture(GL_TEXTURE_2D, rays_enabled ? m_rays.color.id() : 0);
  glActiveTexture(GL_TEXTURE2);
  glBindTexture(GL_TEXTURE_2D, m_scene_depth.id());
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, m_bloom[0].color.id());
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, m_scene.color.id());
  draw_fullscreen();

  if (m_passes.fxaa) {
    render_state().bind_framebuffer(m_output_fbo);
    render_state().set_viewport(m_output_viewport);
    m_fxaa_shader->use();
    m_fxaa_shader->set_uniform("u_source", 0);
    m_fxaa_shader->set_uniform(
        m_fxaa_shader->optional_uniform_handle("u_inverse_resolution"),
        QVector2D(1.0F / static_cast<float>(std::max(m_composite.width, 1)),
                  1.0F / static_cast<float>(std::max(m_composite.height, 1))));
    glBindTexture(GL_TEXTURE_2D, m_composite.color.id());
    draw_fullscreen();
  }

  glActiveTexture(GL_TEXTURE4);
  glBindTexture(GL_TEXTURE_2D, 0);
  glActiveTexture(GL_TEXTURE3);
  glBindTexture(GL_TEXTURE_2D, 0);
  glActiveTexture(GL_TEXTURE2);
  glBindTexture(GL_TEXTURE_2D, 0);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, 0);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, 0);
}

} // namespace Render::GL::BackendPipelines
