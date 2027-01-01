#include "render/backend/backend.h"

#include <QDebug>
#include <QOpenGLContext>
#include <QOpenGLFunctions_3_3_Core>
#include <qglobal.h>
#include <qmatrix4x4.h>
#include <qopenglcontext.h>
#include <qstringliteral.h>
#include <qvectornd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "render/backend/banner_pipeline.h"
#include "render/backend/combat_dust_pipeline.h"
#include "render/backend/creature_pipeline.h"
#include "render/backend/cylinder_pipeline.h"
#include "render/backend/dark_portal_pipeline.h"
#include "render/backend/directional_shadow_block.h"
#include "render/backend/effects_pipeline.h"
#include "render/backend/fog_range.h"
#include "render/backend/frame_data.h"
#include "render/backend/ground_marker_pipeline.h"
#include "render/backend/healer_aura_pipeline.h"
#include "render/backend/healing_beam_pipeline.h"
#include "render/backend/mesh_instancing_pipeline.h"
#include "render/backend/mode_indicator_pipeline.h"
#include "render/backend/post_process_pipeline.h"
#include "render/backend/primitive_batch_pipeline.h"
#include "render/backend/rain_pipeline.h"
#include "render/backend/shader_uniform_cache.h"
#include "render/backend/shadow_cascade_fit.h"
#include "render/backend/sky_box_pipeline.h"
#include "render/backend/state_scopes.h"
#include "render/backend/terrain_pipeline.h"
#include "render/backend/vegetation_pipeline.h"
#include "render/backend/water_pipeline.h"
#include "render/frame/camera_visibility.h"
#include "render/frame/decoration_gpu.h"
#include "render/frame/draw_queue.h"
#include "render/frame/graphics_settings.h"
#include "render/frame/local_lighting.h"
#include "render/frame/material.h"
#include "render/frame/portrait_lens.h"
#include "render/frame/primitive_batch.h"
#include "render/frame/rain_gpu.h"
#include "render/frame/seen_effects.h"
#include "render/geom/instance_block.h"
#include "render/geom/mesh.h"
#include "render/geom/mode_indicator.h"
#include "render/geom/rigged_mesh.h"
#include "render/geom/shared_geometry_cache.h"
#include "render/gl/buffer.h"
#include "render/gl/draw_tally.h"
#include "render/gl/gl_lifetime.h"
#include "render/gl/gl_resource_tracking.h"
#include "render/gl/platform_gl.h"
#include "render/gl/render_constants.h"
#include "render/gl/resources.h"
#include "render/gl/shader.h"
#include "render/gl/texture.h"
#include "render/gl/ubo_bindings.h"
#include "render/profiling/frame_profile.h"
#include "scene/camera.h"

namespace Render::GL {

using namespace Render::GL::ColorIndex;
using namespace Render::GL::VertexAttrib;
using namespace Render::GL::ComponentCount;

namespace {

// Qt shares this context. Its clipping and write masks can leave parts of a
// texture unwritten when we bake the surface layers before the first frame.
void prepare_shared_context(QOpenGLFunctions_3_3_Core& gl) {
  render_state().forget();
  render_state().disable(GL_SCISSOR_TEST);
  render_state().disable(GL_STENCIL_TEST);
  render_state().set_polygon_mode(GL_FILL);
  render_state().set_color_write(true);
  gl.glStencilMask(0xFFU);
}

} // namespace

Backend::Backend() = default;

Backend::Backend(ShaderQuality quality)
    : m_shader_quality(quality) {
}

Backend::~Backend() {
  if (QOpenGLContext::currentContext() != nullptr) {
    for (FrameGpuTiming& slot : m_frame_timings) {
      wait_for_frame_slot(slot);
    }
  }
  for_each_pipeline_slot([](auto& slot) { slot.reset(); });
}

auto Backend::initialize() -> bool {

  if (!initializeOpenGLFunctions()) {
    qCritical() << "Backend::initialize() FAILED: QOpenGLFunctions_3_3_Core could not"
                   " be initialized. The current OpenGL context does not support"
                   " OpenGL 3.3 Core Profile. Check that GPU drivers are up to date"
                   " and that the application window has a valid Core Profile context.";
    return false;
  }

  while (glGetError() != GL_NO_ERROR) {
  }
  prepare_shared_context(*this);

  apply_graphics_profile(Render::GraphicsSettings::instance().snapshot(), true);

  m_frame_ubo = BufferHandle::create();
  glBindBuffer(GL_UNIFORM_BUFFER, m_frame_ubo.id());
  glBufferData(GL_UNIFORM_BUFFER,
               static_cast<GLsizeiptr>(k_frame_data_bytes),
               nullptr,
               GL_DYNAMIC_DRAW);
  note_buffer_storage(k_frame_data_bytes, false);
  glBindBufferBase(GL_UNIFORM_BUFFER, k_frame_data_binding_point, m_frame_ubo.id());
  glBindBuffer(GL_UNIFORM_BUFFER, 0);
  m_environment_lighting_ubo = BufferHandle::create();
  glBindBuffer(GL_UNIFORM_BUFFER, m_environment_lighting_ubo.id());
  constexpr GLsizeiptr environment_ubo_size =
      sizeof(float) * EnvironmentLightingState::k_packed_float_count;
  glBufferData(GL_UNIFORM_BUFFER, environment_ubo_size, nullptr, GL_DYNAMIC_DRAW);
  note_buffer_storage(static_cast<std::size_t>(environment_ubo_size), false);
  glBindBufferBase(GL_UNIFORM_BUFFER,
                   k_environment_lighting_binding_point,
                   m_environment_lighting_ubo.id());
  glBindBuffer(GL_UNIFORM_BUFFER, 0);
  m_local_lighting_ubo = BufferHandle::create();
  glBindBuffer(GL_UNIFORM_BUFFER, m_local_lighting_ubo.id());
  constexpr GLsizeiptr local_lighting_ubo_size = sizeof(Render::LocalLightingBlock);
  glBufferData(GL_UNIFORM_BUFFER, local_lighting_ubo_size, nullptr, GL_DYNAMIC_DRAW);
  note_buffer_storage(static_cast<std::size_t>(local_lighting_ubo_size), false);
  glBindBufferBase(
      GL_UNIFORM_BUFFER, k_local_lighting_binding_point, m_local_lighting_ubo.id());
  glBindBuffer(GL_UNIFORM_BUFFER, 0);
  m_directional_shadow_ubo = BufferHandle::create();
  glBindBuffer(GL_UNIFORM_BUFFER, m_directional_shadow_ubo.id());
  glBufferData(GL_UNIFORM_BUFFER,
               sizeof(float) * DirectionalShadowBlock::k_float_count,
               nullptr,
               GL_DYNAMIC_DRAW);
  note_buffer_storage(
      static_cast<std::size_t>(sizeof(float) * DirectionalShadowBlock::k_float_count),
      false);
  glBindBufferBase(GL_UNIFORM_BUFFER,
                   k_directional_shadow_binding_point,
                   m_directional_shadow_ubo.id());
  glBindBuffer(GL_UNIFORM_BUFFER, 0);

  render_state().enable(GL_DEPTH_TEST);
  render_state().set_depth_func(GL_LESS);
  glDepthRange(0.0, 1.0);
  render_state().set_depth_write(true);

  render_state().enable(GL_BLEND);
  render_state().set_blend_func(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  if (!m_context.initialize()) {
    qCritical()
        << "Backend::initialize() FAILED: ResourceManager initialization failed";
    return false;
  }

  if (!m_frame_stream.initialize()) {
    qCritical() << "Backend::initialize() FAILED: FrameStream";
    return false;
  }

  if (!create_subsystem(m_cylinder_pipeline, "CylinderPipeline", m_context.shaders())) {
    return false;
  }
  if (!create_subsystem(
          m_vegetation_pipeline, "VegetationPipeline", m_context.shaders())) {
    return false;
  }
  if (!create_subsystem(m_terrain_pipeline, "TerrainPipeline", m_context.shaders())) {
    return false;
  }
  if (!create_subsystem(
          m_shader_uniform_cache, "ShaderUniformCache", m_context.shaders())) {
    return false;
  }
  if (!create_subsystem(m_creature_pipeline,
                        "CreaturePipeline",
                        m_context.shaders(),
                        m_context.rigged_meshes(),
                        m_context.instances(),
                        m_frame_stream)) {
    return false;
  }
  if (m_context.resources() != nullptr) {
    m_creature_pipeline->set_wear_volume(m_context.resources()->wear_volume());
  }

  if (!create_subsystem(m_water_pipeline, "WaterPipeline", m_context.shaders())) {
    return false;
  }
  if (!create_subsystem(m_effects_pipeline, "EffectsPipeline", m_context.shaders())) {
    return false;
  }
  if (!create_subsystem(
          m_primitive_batch_pipeline, "PrimitiveBatchPipeline", m_context.shaders())) {
    return false;
  }
  if (!create_subsystem(m_banner_pipeline, "BannerPipeline", m_context.shaders())) {
    return false;
  }
  if (!create_subsystem(
          m_healing_beam_pipeline, "HealingBeamPipeline", m_context.shaders())) {
    return false;
  }
  if (!create_subsystem(
          m_healer_aura_pipeline, "HealerAuraPipeline", m_context.shaders())) {
    return false;
  }
  if (!create_subsystem(
          m_dark_portal_pipeline, "DarkPortalPipeline", m_context.shaders())) {
    return false;
  }
  if (!create_subsystem(
          m_combat_dust_pipeline, "CombatDustPipeline", m_context.shaders())) {
    return false;
  }
  if (!create_subsystem(m_rain_pipeline, "RainPipeline", this, m_context.shaders())) {
    return false;
  }
  if (!create_subsystem(
          m_ground_marker_pipeline, "GroundMarkerPipeline", m_context.shaders())) {
    return false;
  }
  if (!create_subsystem(
          m_mode_indicator_pipeline, "ModeIndicatorPipeline", m_context.shaders())) {
    return false;
  }
  if (!create_subsystem(
          m_mesh_instancing_pipeline, "MeshInstancingPipeline", m_frame_stream)) {
    return false;
  }
  if (!create_subsystem(
          m_post_process_pipeline, "PostProcessPipeline", m_context.shaders())) {
    return false;
  }
  m_sky_box_pipeline =
      std::make_unique<BackendPipelines::SkyBoxPipeline>(m_context.shaders());
  if (!m_sky_box_pipeline->initialize()) {
    qWarning() << "Backend: SkyBoxPipeline unavailable, commander view keeps the flat"
                  " sky";
    m_sky_box_pipeline.reset();
  }

  m_basic_shader = m_context.shaders()->get(QStringLiteral("basic"));
  m_grid_shader = m_context.shaders()->get(QStringLiteral("grid"));
  m_shadow_shader = m_context.shaders()->get(QStringLiteral("troop_shadow"));
  m_shadow_instanced_shader =
      m_context.shaders()->get(QStringLiteral("troop_shadow_instanced"));
  m_directional_shadow_depth_shader = m_context.shaders()->get_or_load(
      QStringLiteral(":/assets/shaders/directional_shadow_depth.vert"),
      QStringLiteral(":/assets/shaders/directional_shadow_depth.frag"));
  m_gpu_breakdown_enabled = qEnvironmentVariableIntValue("SOI_GPU_BREAKDOWN") != 0;
  m_directional_shadow_depth_instanced_shader = m_context.shaders()->get_or_load(
      QStringLiteral(":/assets/shaders/directional_shadow_depth_instanced.vert"),
      QStringLiteral(":/assets/shaders/directional_shadow_depth.frag"));
  m_building_merged_shader =
      m_context.shaders()->load(QStringLiteral("building_merged"),
                                QStringLiteral(":/assets/shaders/building_merged.vert"),
                                QStringLiteral(":/assets/shaders/basic_instanced.frag"),
                                QStringLiteral("#define SOI_OPAQUE_ONLY 1\n"));
  m_building_ghost_shader = m_context.shaders()->get_or_load(
      QStringLiteral(":/assets/shaders/building_merged.vert"),
      QStringLiteral(":/assets/shaders/basic_instanced.frag"));
  // Both variants consume the same building layout. Keep the town visible
  // if a driver rejects one specialization.
  if (m_building_merged_shader == nullptr && m_building_ghost_shader != nullptr) {
    qWarning() << "Drawing opaque buildings with the lens shader";
    m_building_merged_shader = m_building_ghost_shader;
  } else if (m_building_ghost_shader == nullptr &&
             m_building_merged_shader != nullptr) {
    qWarning() << "Drawing buildings without lens cutouts";
    m_building_ghost_shader = m_building_merged_shader;
  }
  if (m_directional_shadow_depth_shader != nullptr) {
    m_shadow_depth_light_vp =
        m_directional_shadow_depth_shader->uniform_handle("u_light_vp");
    m_shadow_depth_model = m_directional_shadow_depth_shader->uniform_handle("u_model");
  }
  if (m_directional_shadow_depth_instanced_shader != nullptr) {
    m_shadow_depth_instanced_light_vp =
        m_directional_shadow_depth_instanced_shader->uniform_handle("u_light_vp");
  }
  if (m_basic_shader == nullptr) {
    qCritical() << "Backend::initialize() FAILED: required basic shader missing";
    return false;
  }
  if (m_grid_shader == nullptr) {
    qCritical() << "Backend::initialize() FAILED: required grid shader missing";
    return false;
  }
  if (m_shadow_shader == nullptr) {
    qCritical() << "Backend::initialize() FAILED: required troop shadow shader missing";
    return false;
  }

  MaterialRegistry::instance().init(m_basic_shader, m_shadow_shader);

  apply_graphics_profile(Render::GraphicsSettings::instance().snapshot(), false);
  refresh_draw_resources();
  return true;
}

namespace {

auto shader_tier_defines(Render::ShaderTier tier) -> QString {
  return QStringLiteral("#define SOI_QUALITY_TIER %1\n").arg(static_cast<int>(tier));
}

// On Low the shaders leave the surfaces plain.
auto surface_texture_size(Render::ShaderTier tier) -> int {
  switch (tier) {
  case Render::ShaderTier::Low:
    return 0;
  case Render::ShaderTier::Medium:
    return 512;
  default:
    return 1024;
  }
}

} // namespace

void Backend::sync_graphics_profile() {
  const auto settings = Render::GraphicsSettings::instance().snapshot();
  if (m_graphics_profile_applied && settings.generation == m_graphics_generation) {
    return;
  }
  apply_graphics_profile(settings, !m_graphics_profile_applied);
}

void Backend::apply_graphics_profile(const Render::GraphicsSettings::Snapshot& settings,
                                     bool initial) {
  const Render::GraphicsProfile& profile = *settings.profile;
  m_graphics_generation = settings.generation;
  const bool tier_changed = initial || profile.shader_tier != m_shader_tier;
  if (tier_changed) {
    // Program specializations belong to the current tier and GL context.
    m_warm_up = {};
    m_has_cold_programs.store(true, std::memory_order_release);
  }
  m_shader_tier = profile.shader_tier;
  m_shadow_settings = profile.directional_shadows;
  m_detail_error_px = profile.detail_error_px;
  Shader::set_global_defines(shader_tier_defines(m_shader_tier));
  if (tier_changed) {
    m_surface_textures.bake(surface_texture_size(m_shader_tier));
  }
  if (tier_changed && !initial) {
    const std::size_t reloaded = Shader::reload_all();
    qInfo() << "Backend: shader tier" << static_cast<int>(m_shader_tier) << "-"
            << reloaded << "programs recompiled";
  }
  m_contact_shadow_uniforms_valid = false;

  if (!m_shadow_settings.enabled) {
    release_directional_shadow_resources();
  }

  if (m_post_process_pipeline != nullptr) {
    m_post_process_pipeline->set_passes(
        {.bloom = profile.post_process.bloom,
         .godrays = profile.post_process.godrays,
         .ambient_occlusion = profile.post_process.ambient_occlusion,
         .fxaa = profile.post_process.fxaa});
  }
  m_graphics_profile_applied = true;
}

void Backend::update_contact_shadow_uniforms() {
  const QVector3D sun = m_environment_lighting.primary_direction;
  QVector2D ground(-sun.x(), -sun.z());
  if (ground.lengthSquared() < 1e-6F) {
    ground = QVector2D(0.0F, 1.0F);
  }
  ground.normalize();
  const float cast_weight = m_shadow_settings.enabled ? 0.0F : 1.0F;

  if (m_contact_shadow_uniforms_valid &&
      qFuzzyCompare(m_contact_shadow_ground, ground) &&
      m_contact_shadow_cast_weight == cast_weight) {
    return;
  }
  m_contact_shadow_ground = ground;
  m_contact_shadow_cast_weight = cast_weight;
  m_contact_shadow_uniforms_valid = true;

  for (Shader* shader : {m_shadow_shader, m_shadow_instanced_shader}) {
    if (shader == nullptr) {
      continue;
    }
    const auto dir_handle = shader->optional_uniform_handle("u_ground_light_dir");
    const auto cast_handle = shader->optional_uniform_handle("u_cast_weight");
    if (dir_handle == Shader::InvalidUniform && cast_handle == Shader::InvalidUniform) {
      continue;
    }
    shader->use();
    shader->set_uniform(dir_handle, ground);
    shader->set_uniform(cast_handle, cast_weight);
  }
  glUseProgram(0);
}

void Backend::begin_frame() {

  // Qt has drawn the interface since our last frame. Nothing it left behind may
  // decide how this one looks, so every state is set here, before the clear: a
  // clear obeys the scissor and the depth mask as well.
  prepare_shared_context(*this);
  render_state().disable(GL_CULL_FACE);
  render_state().set_cull_face(GL_BACK);
  render_state().set_front_face(GL_CCW);
  render_state().disable(GL_POLYGON_OFFSET_FILL);
  render_state().enable(GL_DEPTH_TEST);
  render_state().set_depth_func(GL_LESS);
  render_state().set_depth_write(true);
  render_state().disable(GL_BLEND);
  render_state().set_blend_equation(GL_FUNC_ADD);
  render_state().set_blend_func(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  drain_deferred_gl_deletes();
  refresh_draw_resources();
  m_context.meshes().collect_retired();
  m_context.instances().collect_retired();
  m_context.textures().collect_retired();
  m_context.rigged_meshes().collect_retired();
  m_frame.surface.ground_cover = {};

  sync_graphics_profile();
  if (m_viewport_width > 0 && m_viewport_height > 0) {
    render_state().set_viewport(0, 0, m_viewport_width, m_viewport_height);
  }
  if (m_post_process_pipeline != nullptr) {
    (void)m_post_process_pipeline->begin_scene(m_viewport_width, m_viewport_height);
  }
  glClearColor(m_clear_color[red],
               m_clear_color[green],
               m_clear_color[blue],
               m_clear_color[alpha]);

  glClearDepth(1.0);
  glClearStencil(0);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

  glBindVertexArray(0);
  glUseProgram(0);
  glActiveTexture(GL_TEXTURE0);

  m_surface_textures.bind();
  m_frame_stream.begin_frame();
  if (m_mesh_instancing_pipeline) {
    m_mesh_instancing_pipeline->begin_frame();
  }
}

void Backend::set_viewport(int w, int h) {
  m_viewport_width = w;
  m_viewport_height = h;
}

void Backend::set_clear_color(float r, float g, float b, float a) {
  m_clear_color[red] = r;
  m_clear_color[green] = g;
  m_clear_color[blue] = b;
  m_clear_color[alpha] = a;
}

void Backend::upload_frame_data(const QMatrix4x4& view_proj,
                                const QMatrix4x4* projection,
                                const ShadowReceiverSlab* slab) {
  if (!m_frame_ubo) {
    return;
  }
  const auto& camera = *m_frame.camera;
  std::optional<CameraDepthFit> fit;
  if (slab != nullptr) {
    fit = CameraDepthFit{camera.get_near(), camera.get_far(), slab->max_y};
  }
  const auto block =
      pack_frame_data(view_proj, projection, camera.get_position(), m_lens_focus, fit);
  glBindBuffer(GL_UNIFORM_BUFFER, m_frame_ubo.id());
  glBufferSubData(
      GL_UNIFORM_BUFFER, 0, static_cast<GLsizeiptr>(k_frame_data_bytes), block.data());
  note_buffer_transfer(k_frame_data_bytes);
  glBindBufferBase(GL_UNIFORM_BUFFER, k_frame_data_binding_point, m_frame_ubo.id());
  glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void Backend::upload_lighting(const DrawQueue& queue) {
  if (m_environment_lighting_ubo.valid()) {
    EnvironmentLightingState frame_lighting = m_environment_lighting;
    frame_lighting.cloud_time = m_animation_time;
    const auto packed = frame_lighting.packed_std140();
    glBindBuffer(GL_UNIFORM_BUFFER, m_environment_lighting_ubo.id());
    glBufferSubData(GL_UNIFORM_BUFFER,
                    0,
                    static_cast<GLsizeiptr>(packed.size() * sizeof(float)),
                    packed.data());
    note_buffer_transfer(static_cast<std::size_t>(packed.size() * sizeof(float)));
    glBindBufferBase(GL_UNIFORM_BUFFER,
                     k_environment_lighting_binding_point,
                     m_environment_lighting_ubo.id());
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
  }
  if (m_local_lighting_ubo.valid()) {
    std::vector<Render::LocalLight> candidates;
    for (const auto& item : queue.items()) {
      const auto* effect = std::get_if<EffectBatchCmd>(&item);
      if (effect == nullptr) {
        continue;
      }
      if (effect->kind != EffectBatchCmd::Kind::BurningFlame &&
          effect->kind != EffectBatchCmd::Kind::Fireball) {
        continue;
      }
      Render::LocalLight light;
      light.position = effect->position + QVector3D(0.0F, 0.8F, 0.0F);
      light.color =
          effect->color.isNull() ? QVector3D(1.0F, 0.48F, 0.16F) : effect->color;
      light.radius = std::clamp(effect->radius * 5.0F, 3.0F, 12.0F);
      light.intensity = std::clamp(effect->intensity, 0.0F, 2.5F);
      candidates.push_back(light);
    }
    const auto& submitted_lights = queue.local_lights();
    candidates.insert(
        candidates.end(), submitted_lights.begin(), submitted_lights.end());
    const auto budget = m_shader_tier == Render::ShaderTier::Low
                            ? Render::k_low_local_lights
                            : Render::k_max_local_lights;
    auto selected = m_local_light_fader.update(candidates,
                                               m_frame.camera->get_position(),
                                               m_animation_time,
                                               budget,
                                               m_local_light_time);
    put_out_unseen(selected, CameraVisibility(m_frame.camera));
    const Render::LocalLightingBlock block = Render::pack_local_lights(selected);
    glBindBuffer(GL_UNIFORM_BUFFER, m_local_lighting_ubo.id());
    glBufferSubData(
        GL_UNIFORM_BUFFER, 0, static_cast<GLsizeiptr>(sizeof(block)), &block);
    note_buffer_transfer(sizeof(block));
    glBindBufferBase(
        GL_UNIFORM_BUFFER, k_local_lighting_binding_point, m_local_lighting_ubo.id());
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
  }
}

// Tells the passes that run on the finished picture where the camera and the sun are.
void Backend::aim_post_process() {
  if (m_post_process_pipeline == nullptr || !m_post_process_pipeline->is_capturing()) {
    return;
  }
  const Camera& cam = *m_frame.camera;
  const auto& projection = m_frame.projection;
  const auto& view_proj = m_frame.view_proj;
  m_post_process_pipeline->set_depth_range(cam.get_near(), cam.get_far());
  float const focus = cam.get_distance();
  m_post_process_pipeline->set_portrait_lens(
      focus,
      Render::portrait_aperture(focus, projection(1, 1), projection(3, 3) == 0.0F));
  const auto [fog_start, fog_end] = fog_range_for_camera(cam);
  m_post_process_pipeline->set_atmosphere(view_proj,
                                          view_proj.inverted(),
                                          cam.get_position(),
                                          fog_start,
                                          fog_end,
                                          m_animation_time);
  m_post_process_pipeline->set_mist(
      mist_in_view(m_mist_volumes, CameraVisibility(&cam)));
  m_post_process_pipeline->set_ground_fog(m_ground_fog);
  {
    const QVector3D sun_direction =
        m_environment_lighting.primary_direction.normalized();
    constexpr float k_sun_projection_distance = 4000.0F;
    const QVector4D sun_clip =
        view_proj *
        QVector4D(cam.get_position() + sun_direction * k_sun_projection_distance, 1.0F);
    float sun_visibility = 0.0F;
    QVector2D sun_screen(0.5F, 0.5F);
    if (sun_clip.w() > 1e-3F) {
      sun_screen = QVector2D(sun_clip.x() / sun_clip.w() * 0.5F + 0.5F,
                             sun_clip.y() / sun_clip.w() * 0.5F + 0.5F);
      const float outside_x = std::max({0.0F, -sun_screen.x(), sun_screen.x() - 1.0F});
      const float outside_y = std::max({0.0F, -sun_screen.y(), sun_screen.y() - 1.0F});
      const float outside = std::sqrt(outside_x * outside_x + outside_y * outside_y);
      constexpr float k_sun_offscreen_reach = 0.65F;
      const float frame_weight =
          1.0F - std::clamp(outside / k_sun_offscreen_reach, 0.0F, 1.0F);
      const float low_sun_weight =
          1.0F - std::clamp((sun_direction.y() - 0.15F) / 0.55F, 0.0F, 1.0F);
      const float cloud_weight =
          1.0F - 0.6F * std::clamp(m_environment_lighting.cloud_cover, 0.0F, 1.0F);
      const float intensity_weight =
          std::clamp(m_environment_lighting.primary_intensity / 0.6F, 0.0F, 1.0F);
      sun_visibility = frame_weight * (0.35F + 0.65F * low_sun_weight) * cloud_weight *
                       intensity_weight;
    }
    m_post_process_pipeline->set_sun_screen(sun_screen, sun_visibility);
  }
}

// Fills what is still empty. To be called once all that is solid has been drawn: the
// sky is expensive, and in a street only a strip of it can be seen between the roofs.
void Backend::draw_sky() {
  if (m_post_process_pipeline == nullptr || !m_post_process_pipeline->is_capturing()) {
    return;
  }
  const float blend =
      m_sky_box_pipeline != nullptr ? m_sky_box_transition.blend() : 0.0F;
  if (blend < 1.0F) {
    m_post_process_pipeline->draw_sky();
  }
  if (blend > 0.0F) {
    m_sky_box_pipeline->draw(m_frame.view,
                             m_frame.projection,
                             {.size = {m_viewport_width, m_viewport_height},
                              .depth = m_post_process_pipeline->scene_depth()},
                             m_animation_time,
                             blend);
  }
}

void Backend::execute_scene(const DrawQueue& queue, const Camera& cam) {
  m_last_playback_stats = {};
  m_last_playback_stats.submitted_commands = queue.size();
  m_last_playback_stats.prepared_batches = queue.prepared_batches().size();

  if (m_basic_shader == nullptr) {
    m_frame_tracker.begin_frame();
    return;
  }

  m_frame_timing_active =
      Render::Profiling::global_profile().enabled || m_gpu_breakdown_enabled;

  FrameGpuTiming& frame_timing = m_frame_timings[m_frame_timing_slot];
  m_frame_timing_slot = (m_frame_timing_slot + 1U) % m_frame_timings.size();
  m_last_playback_stats.gpu_submission_frame = ++m_frame_timing_index;
  const bool timing_requested = m_frame_timing_active;
  const bool slot_ready = try_collect_frame_slot(frame_timing);
  m_frame_timing_active = timing_requested && slot_ready;
  m_frame_tracker.begin_frame();
  if (m_frame_timing_active) {
    frame_timing.frame_index = m_frame_timing_index;
    if (!frame_timing.timestamps[0]) {
      for (QueryHandle& query : frame_timing.timestamps) {
        query = QueryHandle::create();
      }
    }
    glQueryCounter(frame_timing.timestamps[0].id(), GL_TIMESTAMP);
  } else {
    m_active_frame_timing = nullptr;
    if (!timing_requested) {
      m_last_playback_stats.gpu_shadow_ms = 0.0;
      m_last_playback_stats.gpu_color_ms = 0.0;
      m_last_playback_stats.gpu_wait_ms = 0.0;
      m_last_playback_stats.gpu_sample_frame = 0;
      m_last_playback_stats.gpu_sample_age_frames = 0;
    }
  }

  // Every pass starts from this frame. Shadow passes replace only the
  // matrices and detail settings in their own copy.
  m_frame.camera = &cam;
  m_frame.view = cam.get_view_matrix();
  m_frame.projection = cam.get_projection_matrix();
  m_frame.view_proj = m_frame.projection * m_frame.view;
  m_frame.viewport_width = m_viewport_width;
  m_frame.viewport_height = m_viewport_height;
  m_frame.animation_time = m_animation_time;
  m_frame.banner_wind_strength = 0.8F + 0.2F * std::sin(m_animation_time * 0.5F);
  m_frame.light_direction = m_light_dir;
  m_frame.ambient_strength = m_ambient_strength;
  m_frame.detail = DetailView::from_eye(cam.get_position(),
                                        0.5F * static_cast<float>(m_viewport_height) *
                                            std::abs(m_frame.projection(1, 1)),
                                        m_detail_error_px);
  m_sky_box_transition.advance(m_animation_time - m_sky_box_blend_time);
  m_sky_box_blend_time = m_animation_time;
  upload_lighting(queue);
  update_contact_shadow_uniforms();
  m_creatures.gather(queue,
                     cam.get_position(),
                     m_frame.detail,
                     m_creature_pipeline->texels_per_page(),
                     m_creature_pipeline->keeps_last_page());
  const auto slab = measure_shadow_receiver_slab(queue);
  const ShadowPlan shadow_plan = plan_directional_shadows(queue, cam, slab);
  gpu_breakdown_mark(frame_timing, GpuStage::Prepare);
  m_creature_pipeline->upload(m_creatures);
  gpu_breakdown_mark(frame_timing, GpuStage::SendCreatures);
  sync_frame_resources(queue);
  gpu_breakdown_mark(frame_timing, GpuStage::SendResources);
  {
    Render::Profiling::PhaseScope const shadow_scope(
        &Render::Profiling::global_profile(), Render::Profiling::Phase::Shadow);
    render_directional_shadows(queue, cam, shadow_plan, frame_timing);
  }
  if (m_frame_timing_active) {
    glQueryCounter(frame_timing.timestamps[1].id(), GL_TIMESTAMP);
  }
  upload_frame_data(m_frame.view_proj, &m_frame.projection, &slab);
  aim_post_process();
  m_gl_state.forget_bindings();

  const auto& prepared_batches = queue.prepared_batches();
  PipelineDrawContext context{queue,
                              m_frame,
                              m_gl_state,
                              m_context.meshes(),
                              m_context.instances(),
                              m_context.textures(),
                              m_frame_stream};

  auto& draw_tally = DrawTally::instance();
  draw_tally.reset();

  if (queue.loading_draws().enabled) {
    prewarm_draws(context, false);
  }

  int breakdown_last_type = -1;
  const auto breakdown_enter = [&](DrawCmdType type) {
    const int index = static_cast<int>(type);
    if (m_gpu_breakdown_enabled && index != breakdown_last_type) {
      if (breakdown_last_type >= 0) {
        gpu_breakdown_mark(frame_timing,
                           static_cast<std::uint8_t>(breakdown_last_type));
      }
      breakdown_last_type = index;
    }
  };

  const auto draw_sky_behind = [&]() {
    if (breakdown_last_type >= 0) {
      gpu_breakdown_mark(frame_timing, static_cast<std::uint8_t>(breakdown_last_type));
      breakdown_last_type = -1;
    }
    draw_tally.set_type(DrawTally::k_other);
    draw_sky();
    context.state.forget_bindings();
    gpu_breakdown_mark(frame_timing, GpuStage::Sky);
  };

  if (const StaticBuildingBatch* const batch = queue.static_batch();
      batch != nullptr && supports_static_batch()) {
    breakdown_enter(DrawCmdType::Mesh);
    draw_tally.set_type(static_cast<std::size_t>(DrawCmdType::Mesh));
    execute_static_batch(*batch, context);
  }

  breakdown_enter(DrawCmdType::RiggedCreature);
  draw_tally.set_type(static_cast<std::size_t>(DrawCmdType::RiggedCreature));
  draw_creatures(context);

  breakdown_enter(DrawCmdType::TerrainSurface);
  draw_tally.set_type(static_cast<std::size_t>(DrawCmdType::TerrainSurface));
  draw_ground(context);

  // From here on things may be see-through, and need the sky behind them.
  draw_sky_behind();
  std::size_t batch_index = 0;
  while (batch_index < prepared_batches.size()) {
    const PreparedBatch& prepared = prepared_batches[batch_index];
    if (prepared.type == DrawCmdType::RiggedCreature ||
        prepared.type == DrawCmdType::TerrainSurface) {
      ++batch_index;
      continue;
    }
    const std::size_t i = prepared.start;
    const auto& cmd = queue.get_sorted(i);
    breakdown_enter(draw_cmd_type(cmd));
    draw_tally.set_type(static_cast<std::size_t>(draw_cmd_type(cmd)));
    switch (draw_cmd_type(cmd)) {
    case DrawCmdType::Cylinder:
    case DrawCmdType::FogBatch:
      execute_cylinder_commands(prepared, context);
      break;
    case DrawCmdType::TerrainScatter:
      execute_scatter_commands(prepared, context);
      break;
    case DrawCmdType::TerrainFeature:
      execute_water_linear_commands(prepared, context);
      break;
    case DrawCmdType::Mesh:
    case DrawCmdType::DrawPart:
      execute_mesh_commands(prepared, context);
      break;
    case DrawCmdType::RainBatch:
    case DrawCmdType::Grid:
    case DrawCmdType::GroundMarker:
    case DrawCmdType::PrimitiveBatch:
    case DrawCmdType::EffectBatch:
    case DrawCmdType::ModeIndicator:
      execute_effects_commands(prepared, context);
      break;
    case DrawCmdType::TerrainSurface:
    case DrawCmdType::RiggedCreature:
      break;
    }

    if (m_frame_budget_config.allow_partial_render &&
        m_frame_tracker.should_defer(m_frame_budget_config) &&
        queue.only_low_priority_from(batch_index + 1U)) {
      break;
    }

    ++batch_index;
  }
  if (m_gl_state.bound_shader != nullptr) {
    m_gl_state.bound_shader->release();
    m_gl_state.bound_shader = nullptr;
  }

  draw_tally.set_type(DrawTally::k_other);
  m_last_playback_stats.triangles_by_type = draw_tally.triangles;
  m_last_playback_stats.instances_by_type = draw_tally.instances;
  m_frame_stream.end_frame();
  if (breakdown_last_type >= 0) {
    gpu_breakdown_mark(frame_timing, static_cast<std::uint8_t>(breakdown_last_type));
  }
  if (m_frame_timing_active) {
    glQueryCounter(frame_timing.timestamps[2].id(), GL_TIMESTAMP);
    m_active_frame_timing = &frame_timing;
  }
}

// Before anything else that is solid: they hide much of the ground and the walls.
void Backend::draw_creatures(PipelineDrawContext& context) {
  if (m_creatures.batches().empty()) {
    return;
  }
  render_state().disable(GL_POLYGON_OFFSET_FILL);
  render_state().set_depth_write(true);
  auto& stats = m_last_playback_stats;
  stats.rigged_prepared_batches = m_creatures.batches().size();
  stats.rigged_commands = m_creatures.creature_count();
  stats.rigged_instanced_instances = m_creatures.creature_count();
  stats.rigged_instanced_draws = m_creature_pipeline->draw(
      m_creatures, context.frame.view_proj, context.frame.camera->get_position());
  context.state.bound_shader = m_creature_pipeline->shader();
  context.state.bound_texture = nullptr;
}

void Backend::execute(const DrawQueue& queue, const Camera& cam) {
  execute_scene(queue, cam);
  if (m_post_process_pipeline != nullptr) {
    m_post_process_pipeline->resolve_scene();
  }
  if (m_active_frame_timing != nullptr) {
    glQueryCounter(m_active_frame_timing->timestamps[3].id(), GL_TIMESTAMP);
    m_active_frame_timing->fence = FenceHandle::insert();
    m_active_frame_timing->pending = m_active_frame_timing->fence.valid();
    m_active_frame_timing = nullptr;
  }
#ifndef NDEBUG
  if (const char* const state = render_state().disagreement()) {
    qCritical() << "Backend: the driver's" << state
                << "changed during a frame without RenderState hearing of it";
  }
#endif
}

} // namespace Render::GL
