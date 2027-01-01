#include <QMatrix4x4>
#include <QOpenGLFunctions_3_3_Core>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "render/backend/backend.h"
#include "render/backend/creature_pipeline.h"
#include "render/backend/directional_shadow_block.h"
#include "render/backend/mesh_instancing_pipeline.h"
#include "render/backend/shadow_cascade_fit.h"
#include "render/backend/state_scopes.h"
#include "render/frame/draw_queue.h"
#include "render/geom/mesh.h"
#include "render/geom/mesh_detail.h"
#include "render/geom/visible_pieces.h"
#include "render/gl/gl_resource_tracking.h"
#include "render/gl/render_constants.h"
#include "render/gl/render_state.h"
#include "render/gl/shader.h"
#include "render/gl/ubo_bindings.h"
#include "scene/camera.h"

namespace Render::GL {

namespace {

constexpr float k_shadow_min_caster_texels = 0.75F;
constexpr double k_shadow_cache_triangles_per_texel = 0.1;
// The steps of 16 bits are well under the bias a receiver is given, and a soft shadow
// reads dozens of texels for every pixel.
constexpr GLint k_shadow_depth_format = GL_DEPTH_COMPONENT16;
constexpr std::size_t k_shadow_texel_bytes = 2U;
// A larger map never holds enough triangles for a copy of it to pay, and a copy at
// that size takes 64 MB.
constexpr int k_shadow_cache_max_resolution = 2048;
constexpr float k_shadow_flat_terrain_relief = 0.30F;
constexpr std::size_t k_shadow_min_instanced_run = 2;
constexpr float k_shadow_receiver_margin_texels = 16.0F;
// How far off its finest version a model may be while it throws its shadow. The edge of
// a shadow is softened over several texels, so half of one is lost in it.
constexpr float k_shadow_detail_texels = 0.5F;
// How old a distant map may get. A galloping horse covers a tenth of a metre meanwhile,
// about a texel of such a map.
constexpr float k_shadow_longest_rest_s = 1.0F / 80.0F;

[[nodiscard]] auto shadow_content_mix(std::uint64_t seed,
                                      std::uint64_t value) -> std::uint64_t {
  seed ^= value + 0x9E3779B97F4A7C15ULL + (seed << 6U) + (seed >> 2U);
  return seed;
}

[[nodiscard]] auto shadow_float_bits(float value) -> std::uint64_t {
  std::uint32_t bits = 0;
  std::memcpy(&bits, &value, sizeof(bits));
  return bits;
}

auto allocate_shadow_array(QOpenGLFunctions_3_3_Core& gl,
                           TextureHandle& texture,
                           int resolution,
                           int layers) -> void {
  texture = TextureHandle::create();
  gl.glBindTexture(GL_TEXTURE_2D_ARRAY, texture.id());
  gl.glTexImage3D(GL_TEXTURE_2D_ARRAY,
                  0,
                  k_shadow_depth_format,
                  resolution,
                  resolution,
                  layers,
                  0,
                  GL_DEPTH_COMPONENT,
                  GL_FLOAT,
                  nullptr);
  note_texture_storage(
      texture_transfer_bytes(static_cast<std::size_t>(resolution),
                             static_cast<std::size_t>(resolution),
                             static_cast<std::size_t>(layers) * k_shadow_texel_bytes),
      false);
  gl.glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  gl.glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  gl.glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
  gl.glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
  const std::array<GLfloat, 4> border{1.0F, 1.0F, 1.0F, 1.0F};
  gl.glTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BORDER_COLOR, border.data());
  gl.glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
}

auto near_cascade_split(int cascades, int resolution) -> int {
  if (cascades <= 2 || resolution <= 512) {
    return cascades;
  }
  return 2;
}

} // namespace

void Backend::release_directional_shadow_resources() {
  m_directional_shadow_texture.reset();
  m_directional_shadow_far_texture.reset();
  m_directional_shadow_fbo.reset();
  m_directional_shadow_static_texture.reset();
  m_directional_shadow_static_far_texture.reset();
  m_directional_shadow_cache_fbo.reset();
  m_shadow_static_layers.fill(ShadowStaticLayer{});
  m_drawn_shadow_cascades.fill(DrawnShadowCascade{});
  m_directional_shadow_compare_sampler.reset();
  m_directional_shadow_depth_sampler.reset();
  m_directional_shadow_fallback_texture.reset();
  m_directional_shadow_resolution = 0;
  m_directional_shadow_far_resolution = 0;
  m_directional_shadow_cascades = 0;
  m_directional_shadow_near_cascades = 0;
}

auto Backend::directional_shadow_fallback_texture() -> GLuint {
  if (m_directional_shadow_fallback_texture.valid()) {
    return m_directional_shadow_fallback_texture.id();
  }
  m_directional_shadow_fallback_texture = TextureHandle::create();
  glBindTexture(GL_TEXTURE_2D_ARRAY, m_directional_shadow_fallback_texture.id());
  const GLfloat lit_depth = 1.0F;
  glTexImage3D(GL_TEXTURE_2D_ARRAY,
               0,
               k_shadow_depth_format,
               1,
               1,
               1,
               0,
               GL_DEPTH_COMPONENT,
               GL_FLOAT,
               &lit_depth);
  note_texture_storage(texture_transfer_bytes(1U, 1U, k_shadow_texel_bytes), false);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(
      GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
  glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
  return m_directional_shadow_fallback_texture.id();
}

void Backend::bind_directional_shadow_samplers() {
  const std::array<GLfloat, 4> border{1.0F, 1.0F, 1.0F, 1.0F};
  if (!m_directional_shadow_compare_sampler) {
    m_directional_shadow_compare_sampler = SamplerHandle::create();
    glSamplerParameteri(
        m_directional_shadow_compare_sampler.id(), GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glSamplerParameteri(
        m_directional_shadow_compare_sampler.id(), GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glSamplerParameteri(m_directional_shadow_compare_sampler.id(),
                        GL_TEXTURE_WRAP_S,
                        GL_CLAMP_TO_BORDER);
    glSamplerParameteri(m_directional_shadow_compare_sampler.id(),
                        GL_TEXTURE_WRAP_T,
                        GL_CLAMP_TO_BORDER);
    glSamplerParameterfv(m_directional_shadow_compare_sampler.id(),
                         GL_TEXTURE_BORDER_COLOR,
                         border.data());
    glSamplerParameteri(m_directional_shadow_compare_sampler.id(),
                        GL_TEXTURE_COMPARE_MODE,
                        GL_COMPARE_REF_TO_TEXTURE);
    glSamplerParameteri(
        m_directional_shadow_compare_sampler.id(), GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
  }
  if (!m_directional_shadow_depth_sampler) {
    m_directional_shadow_depth_sampler = SamplerHandle::create();
    glSamplerParameteri(
        m_directional_shadow_depth_sampler.id(), GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glSamplerParameteri(
        m_directional_shadow_depth_sampler.id(), GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glSamplerParameteri(
        m_directional_shadow_depth_sampler.id(), GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glSamplerParameteri(
        m_directional_shadow_depth_sampler.id(), GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    glSamplerParameterfv(m_directional_shadow_depth_sampler.id(),
                         GL_TEXTURE_BORDER_COLOR,
                         border.data());
    glSamplerParameteri(
        m_directional_shadow_depth_sampler.id(), GL_TEXTURE_COMPARE_MODE, GL_NONE);
  }
  // The Qt scene graph shares this context. Reassert both the raw-depth
  // and comparison samplers even when the shadow arrays have not changed.
  glBindSampler(static_cast<GLuint>(TextureUnit::directional_shadow_map),
                m_directional_shadow_compare_sampler.id());
  glBindSampler(static_cast<GLuint>(TextureUnit::directional_shadow_map_far),
                m_directional_shadow_compare_sampler.id());
  glBindSampler(static_cast<GLuint>(TextureUnit::directional_shadow_depth),
                m_directional_shadow_depth_sampler.id());
}

void Backend::bind_directional_shadow_textures() {
  const GLuint near_texture = m_directional_shadow_texture.valid()
                                  ? m_directional_shadow_texture.id()
                                  : directional_shadow_fallback_texture();
  const GLuint far_texture = m_directional_shadow_far_texture.valid()
                                 ? m_directional_shadow_far_texture.id()
                                 : near_texture;
  glActiveTexture(GL_TEXTURE0 + TextureUnit::directional_shadow_map);
  glBindTexture(GL_TEXTURE_2D_ARRAY, near_texture);
  glActiveTexture(GL_TEXTURE0 + TextureUnit::directional_shadow_map_far);
  glBindTexture(GL_TEXTURE_2D_ARRAY, far_texture);
  glActiveTexture(GL_TEXTURE0 + TextureUnit::directional_shadow_depth);
  glBindTexture(GL_TEXTURE_2D_ARRAY, near_texture);
  glActiveTexture(GL_TEXTURE0);
}

void Backend::park_directional_shadow_textures() {
  const GLuint parked = directional_shadow_fallback_texture();
  glActiveTexture(GL_TEXTURE0 + TextureUnit::directional_shadow_map);
  glBindTexture(GL_TEXTURE_2D_ARRAY, parked);
  glActiveTexture(GL_TEXTURE0 + TextureUnit::directional_shadow_map_far);
  glBindTexture(GL_TEXTURE_2D_ARRAY, parked);
  glActiveTexture(GL_TEXTURE0 + TextureUnit::directional_shadow_depth);
  glBindTexture(GL_TEXTURE_2D_ARRAY, parked);
  glActiveTexture(GL_TEXTURE0);
}

void Backend::ensure_directional_shadow_resources(int resolution, int cascades) {
  resolution = std::clamp(resolution, 512, 4096);
  cascades = std::clamp(cascades, 1, 4);
  const int near_cascades = near_cascade_split(cascades, resolution);
  const int far_cascades = cascades - near_cascades;
  const int far_resolution = far_cascades > 0 ? std::max(512, resolution / 2) : 0;

  if (m_directional_shadow_texture.valid() &&
      m_directional_shadow_resolution == resolution &&
      m_directional_shadow_cascades == cascades &&
      m_directional_shadow_near_cascades == near_cascades &&
      m_directional_shadow_far_resolution == far_resolution) {
    return;
  }

  release_directional_shadow_resources();
  allocate_shadow_array(*this, m_directional_shadow_texture, resolution, near_cascades);
  if (resolution <= k_shadow_cache_max_resolution) {
    allocate_shadow_array(
        *this, m_directional_shadow_static_texture, resolution, near_cascades);
  }
  if (far_cascades > 0) {
    allocate_shadow_array(
        *this, m_directional_shadow_far_texture, far_resolution, far_cascades);
    if (far_resolution <= k_shadow_cache_max_resolution) {
      allocate_shadow_array(
          *this, m_directional_shadow_static_far_texture, far_resolution, far_cascades);
    }
  }

  m_directional_shadow_fbo = FramebufferHandle::create();
  m_directional_shadow_cache_fbo = FramebufferHandle::create();
  m_shadow_static_layers.fill(ShadowStaticLayer{});
  m_directional_shadow_resolution = resolution;
  m_directional_shadow_far_resolution = far_resolution;
  m_directional_shadow_cascades = cascades;
  m_directional_shadow_near_cascades = near_cascades;
}

void Backend::upload_directional_shadow_block(const DirectionalShadowBlock& block) {
  if (!m_directional_shadow_ubo) {
    return;
  }
  const auto packed = block.packed_std140();
  glBindBuffer(GL_UNIFORM_BUFFER, m_directional_shadow_ubo.id());
  glBufferSubData(GL_UNIFORM_BUFFER,
                  0,
                  static_cast<GLsizeiptr>(sizeof(float) * packed.size()),
                  packed.data());
  note_buffer_transfer(static_cast<std::size_t>(sizeof(float) * packed.size()));
  glBindBufferBase(GL_UNIFORM_BUFFER,
                   k_directional_shadow_binding_point,
                   m_directional_shadow_ubo.id());
  glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void Backend::publish_directional_shadow_block(const Camera& cam,
                                               const ShadowPlan& plan) {
  const Render::DirectionalShadowSettings& settings = m_shadow_settings;
  DirectionalShadowBlock block;
  for (int cascade = 0; cascade < k_max_shadow_cascades; ++cascade) {
    const auto slot = static_cast<std::size_t>(cascade);
    block.light_view_projection[slot] = m_directional_shadow_matrices[slot];
    block.split_distances[slot] = m_directional_shadow_splits[slot];
    block.cascade_texel_world[slot] = plan.cascades[slot].frame.world_texel;
    block.cascade_depth_span[slot] = plan.cascades[slot].frame.depth_span;
  }
  block.enabled = 1.0F;
  block.cascade_count = static_cast<float>(plan.cascade_count);
  block.shadow_map_texel_size =
      1.0F / static_cast<float>(m_directional_shadow_resolution);
  block.far_shadow_map_texel_size =
      m_directional_shadow_far_resolution > 0
          ? 1.0F / static_cast<float>(m_directional_shadow_far_resolution)
          : block.shadow_map_texel_size;
  block.near_cascade_count = static_cast<float>(m_directional_shadow_near_cascades);

  block.pcf_radius = 0.0F;
  block.camera_position = cam.get_position();
  block.depth_bias = settings.depth_bias;
  block.normal_bias = settings.normal_bias;
  block.cascade_blend = settings.cascade_blend;

  upload_directional_shadow_block(block);
}

auto Backend::measure_shadow_receiver_slab(const DrawQueue& queue)
    -> ShadowReceiverSlab {
  float slab_min = std::numeric_limits<float>::max();
  float slab_max = std::numeric_limits<float>::lowest();
  for (const auto& item : queue.items()) {
    const auto* const ground = std::get_if<TerrainSurfaceCmd>(&item);
    if (ground == nullptr || ground->mesh == nullptr || ground->horizon_dressing) {
      continue;
    }
    // Fit the whole playable surface. A hill entering the edge of the
    // viewport must not change the texel scale on every wall in town.
    for (const MeshPiece& piece : ground->mesh->pieces()) {
      const float y_a = ground->model.map(piece.low).y();
      const float y_b = ground->model.map(piece.high).y();
      slab_min = std::min({slab_min, y_a, y_b});
      slab_max = std::max({slab_max, y_a, y_b});
    }
  }
  return finish_shadow_receiver_slab(slab_min, slab_max);
}

void Backend::collect_shadow_static_casters(const DrawQueue& queue) {
  const auto add_static_caster = [this](Mesh* mesh, const QMatrix4x4& model) {
    if (mesh == nullptr) {
      return;
    }
    ShadowStaticCaster caster;
    caster.mesh = mesh;
    caster.model = &model;
    caster.world_center = model.map(mesh->bounds_center());
    const float scale = std::max({model.column(0).toVector3D().length(),
                                  model.column(1).toVector3D().length(),
                                  model.column(2).toVector3D().length()});
    caster.world_radius = mesh->bounds_radius() * scale;
    m_shadow_static_casters.push_back(caster);
  };

  m_shadow_static_casters.clear();
  m_shadow_ground.clear();
  for (const auto& item : queue.items()) {
    if (const auto* mesh = std::get_if<MeshCmd>(&item)) {
      if (mesh->alpha >= k_opaque_threshold && mesh->shader != m_shadow_shader) {
        add_static_caster(mesh->mesh, mesh->model);
      }
    } else if (const auto* part = std::get_if<DrawPartCmd>(&item)) {
      if (part->alpha >= k_opaque_threshold) {
        add_static_caster(part->mesh, part->world);
      }
    } else if (const auto* terrain = std::get_if<TerrainSurfaceCmd>(&item)) {
      if (terrain->mesh != nullptr && !terrain->horizon_dressing) {
        m_shadow_ground.push_back({.surface = terrain, .pieces = {}});
      }
    }
  }
  std::sort(m_shadow_static_casters.begin(),
            m_shadow_static_casters.end(),
            [](const ShadowStaticCaster& lhs, const ShadowStaticCaster& rhs) {
              return lhs.mesh < rhs.mesh;
            });
}

auto Backend::begin_directional_shadow_pass() -> ShadowPassRestore {
  ShadowPassRestore restore;
  restore.framebuffer = render_state().framebuffer();
  restore.viewport = render_state().viewport();
  restore.blend = render_state().is_enabled(GL_BLEND);
  restore.cull = render_state().is_enabled(GL_CULL_FACE);
  render_state().bind_framebuffer(m_directional_shadow_fbo.id());
  glDrawBuffer(GL_NONE);
  glReadBuffer(GL_NONE);
  render_state().disable(GL_BLEND);
  render_state().enable(GL_DEPTH_TEST);
  render_state().set_depth_write(true);
  render_state().enable(GL_CULL_FACE);
  render_state().set_cull_face(GL_FRONT);
  render_state().enable(GL_POLYGON_OFFSET_FILL);
  render_state().set_polygon_offset(2.0F, 0.0F);
  return restore;
}

void Backend::end_directional_shadow_pass(const ShadowPassRestore& restore) {
  render_state().disable(GL_POLYGON_OFFSET_FILL);
  render_state().set_cull_face(GL_BACK);
  render_state().set_enabled(GL_CULL_FACE, restore.cull);
  render_state().set_enabled(GL_BLEND, restore.blend);
  render_state().bind_framebuffer(restore.framebuffer);
  render_state().set_viewport(restore.viewport);
}

auto Backend::shadow_cascade_target(int cascade) const -> ShadowCascadeTarget {
  ShadowCascadeTarget target;
  target.cascade = cascade;
  target.distant = cascade >= m_directional_shadow_near_cascades;
  target.resolution = target.distant ? m_directional_shadow_far_resolution
                                     : m_directional_shadow_resolution;
  target.texture = target.distant ? m_directional_shadow_far_texture.id()
                                  : m_directional_shadow_texture.id();
  target.static_texture = target.distant ? m_directional_shadow_static_far_texture.id()
                                         : m_directional_shadow_static_texture.id();
  target.layer =
      target.distant ? cascade - m_directional_shadow_near_cascades : cascade;
  return target;
}

void Backend::partition_shadow_cascade_casters(const ShadowCascadeCull& cull) {
  m_shadow_cascade_casters.clear();
  for (const auto& caster : m_shadow_static_casters) {
    if (caster.world_radius >= cull.min_caster_radius &&
        cull.accepts(caster.world_center, caster.world_radius)) {
      m_shadow_cascade_casters.push_back(&caster);
    }
  }
  // Only hills throw shadows, level ground does not.
  for (ShadowGround& ground : m_shadow_ground) {
    const QMatrix4x4& model = ground.surface->model;
    ground.pieces.find(*ground.surface->mesh, [&](const MeshPiece& piece) {
      const QVector3D low = model.map(piece.low);
      const QVector3D high = model.map(piece.high);
      return std::abs(high.y() - low.y()) >= k_shadow_flat_terrain_relief &&
             cull.accepts((low + high) * 0.5F, (high - low).length() * 0.5F);
    });
  }
}

// The ground is an open sheet: what the light sees of it is what throws the shadow.
auto Backend::draw_shadow_ground(ShadowDepthBinding& binding) -> bool {
  bool complete = true;
  CullFaceScope const both_sides(false);
  for (const ShadowGround& ground : m_shadow_ground) {
    if (ground.pieces.empty()) {
      continue;
    }
    bind_shadow_depth_shader(
        binding, m_directional_shadow_depth_shader, m_shadow_depth_light_vp);
    m_directional_shadow_depth_shader->set_uniform(m_shadow_depth_model,
                                                   ground.surface->model);
    if (!m_context.meshes().draw(*ground.surface->mesh, ground.pieces)) {
      complete = false;
      continue;
    }
    m_last_playback_stats.shadow_static_single_draws += 1;
  }
  return complete;
}

void Backend::bind_shadow_depth_shader(ShadowDepthBinding& binding,
                                       Shader* shader,
                                       Shader::UniformHandle light_vp_handle) {
  if (binding.bound == shader) {
    return;
  }
  shader->use();
  shader->set_uniform(light_vp_handle, binding.light_view_projection);
  binding.bound = shader;
}

void Backend::draw_shadow_casters(const std::vector<const ShadowStaticCaster*>& casters,
                                  ShadowDepthBinding& binding) {
  const bool can_instance = supports_instanced_shadows();
  for (std::size_t index = 0; index < casters.size();) {
    Mesh* const mesh = casters[index]->mesh;
    std::size_t run_end = index + 1;
    while (run_end < casters.size() && casters[run_end]->mesh == mesh) {
      ++run_end;
    }
    const std::size_t run = run_end - index;

    if (can_instance && run >= k_shadow_min_instanced_run) {
      bind_shadow_depth_shader(binding,
                               m_directional_shadow_depth_instanced_shader,
                               m_shadow_depth_instanced_light_vp);
      m_mesh_instancing_pipeline->begin_batch(mesh);
      for (std::size_t j = index; j < run_end; ++j) {
        m_mesh_instancing_pipeline->accumulate(
            *casters[j]->model, QVector3D(1.0F, 1.0F, 1.0F), 1.0F);
      }
      m_mesh_instancing_pipeline->flush(m_context.meshes(), binding.detail);
      m_last_playback_stats.shadow_static_instanced_draws += 1;
      m_last_playback_stats.shadow_static_instanced_instances += run;
    } else {
      bind_shadow_depth_shader(
          binding, m_directional_shadow_depth_shader, m_shadow_depth_light_vp);
      for (std::size_t j = index; j < run_end; ++j) {
        m_directional_shadow_depth_shader->set_uniform(m_shadow_depth_model,
                                                       *casters[j]->model);
        m_context.meshes().draw(
            *mesh, detail_level_of(*mesh, binding.detail, *casters[j]->model));
        m_last_playback_stats.shadow_static_single_draws += 1;
      }
    }
    index = run_end;
  }
}

auto Backend::render_shadow_cascade_static(const ShadowCascade& cascade,
                                           const StaticBuildingBatch* static_batch,
                                           ShadowDepthBinding& binding) -> bool {
  const ShadowCascadeTarget& target = cascade.target;
  std::size_t static_triangles = 0;
  for (const ShadowGround& ground : m_shadow_ground) {
    static_triangles += ground.pieces.index_count() / 3U;
  }
  if (static_batch != nullptr) {
    // The widest filter a receiver may read this cascade with: the soft shadow
    // spread and the blocker search around it, with room to spare.
    constexpr float k_blur_texels = 16.0F;
    float const blur_reach =
        0.25F + (k_blur_texels * 2.0F * cascade.cull.radius /
                 static_cast<float>(std::max(target.resolution, 1)));
    collect_static_batch_shadow(
        *static_batch, cascade.cull, cascade.detail, blur_reach);
    static_triangles += m_static_shadow_triangles;
  }

  const auto draw_static_casters = [&]() -> bool {
    const bool ground_complete = draw_shadow_ground(binding);
    if (static_batch != nullptr) {
      bind_shadow_depth_shader(binding,
                               m_directional_shadow_depth_instanced_shader,
                               m_shadow_depth_instanced_light_vp);
      return draw_collected_static_batch_shadow(*static_batch) && ground_complete;
    }
    return ground_complete;
  };

  auto& static_layer = m_shadow_static_layers[static_cast<std::size_t>(target.cascade)];
  const auto cascade_texels =
      static_cast<double>(target.resolution) * static_cast<double>(target.resolution);
  // The copy is made once the light looks at the same ground twice. While the camera
  // moves it would be drawn and copied anew in every frame, which is slower than none.
  const bool cache_worthwhile =
      target.static_texture != 0U &&
      static_layer.light_vp == binding.light_view_projection &&
      static_cast<double>(static_triangles) >=
          cascade_texels * k_shadow_cache_triangles_per_texel;
  if (!cache_worthwhile) {
    static_layer = ShadowStaticLayer{.light_vp = binding.light_view_projection};
    glFramebufferTextureLayer(
        GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, target.texture, 0, target.layer);
    glClear(GL_DEPTH_BUFFER_BIT);
    const bool complete = draw_static_casters();
    ++m_last_playback_stats.shadow_static_cache_bypasses;
    return complete;
  }

  std::uint64_t static_content = 0;
  for (const ShadowGround& ground : m_shadow_ground) {
    static_content = shadow_content_mix(static_content, ground.surface->mesh->id());
    for (std::size_t i = 0; i < ground.pieces.stretches(); ++i) {
      static_content = shadow_content_mix(
          static_content, static_cast<std::uint64_t>(ground.pieces.counts()[i]));
      static_content = shadow_content_mix(
          static_content, static_cast<std::uint64_t>(ground.pieces.firsts()[i]));
    }
    for (int element = 0; element < 16; ++element) {
      static_content = shadow_content_mix(
          static_content,
          shadow_float_bits(ground.surface->model.constData()[element]));
    }
  }
  if (static_batch != nullptr) {
    static_content = shadow_content_mix(static_content,
                                        static_batch_shadow_signature(*static_batch));
  }
  const bool static_layer_current =
      static_layer.valid && static_layer.content == static_content;
  if (!static_layer_current) {
    glFramebufferTextureLayer(
        GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, target.static_texture, 0, target.layer);
    glClear(GL_DEPTH_BUFFER_BIT);
    const bool complete = draw_static_casters();
    static_layer = ShadowStaticLayer{.light_vp = binding.light_view_projection,
                                     .content = static_content,
                                     .valid = complete};
    ++m_last_playback_stats.shadow_static_cache_misses;
  } else {
    ++m_last_playback_stats.shadow_static_cache_hits;
  }

  glFramebufferTextureLayer(
      GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, target.texture, 0, target.layer);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, m_directional_shadow_cache_fbo.id());
  glFramebufferTextureLayer(
      GL_READ_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, target.static_texture, 0, target.layer);
  glReadBuffer(GL_NONE);
  glBlitFramebuffer(0,
                    0,
                    target.resolution,
                    target.resolution,
                    0,
                    0,
                    target.resolution,
                    target.resolution,
                    GL_DEPTH_BUFFER_BIT,
                    GL_NEAREST);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, m_directional_shadow_fbo.id());
  return static_layer.valid;
}

void Backend::render_shadow_cascade_scatter(const DrawQueue& queue,
                                            const Camera& cam,
                                            const ShadowCascade& cascade) {
  const ShadowCascadeFrame& frame = cascade.frame;
  m_gl_state.forget_bindings();
  Render::Pass::FrameContext shadow_frame = m_frame;
  shadow_frame.camera = &cam;
  shadow_frame.view = frame.light_view;
  shadow_frame.projection = frame.light_projection;
  shadow_frame.view_proj = frame.light_view_projection;
  shadow_frame.detail = cascade.detail;
  shadow_frame.banner_wind_strength = 0.0F;
  GlStateCache shadow_state = m_gl_state;
  PipelineDrawContext shadow_context{queue,
                                     shadow_frame,
                                     shadow_state,
                                     m_context.meshes(),
                                     m_context.instances(),
                                     m_context.textures(),
                                     m_frame_stream};

  upload_frame_data(frame.light_view_projection, nullptr);
  if (queue.loading_draws().enabled) {
    prewarm_draws(shadow_context, true);
  }
  for (const PreparedBatch& prepared : queue.prepared_batches()) {
    if (prepared.type != DrawCmdType::TerrainScatter) {
      continue;
    }
    m_scatter_run.clear();
    for (std::size_t i = 0; i < prepared.count; ++i) {
      const auto& scatter =
          std::get<TerrainScatterCmdIndex>(queue.get_sorted(prepared.start + i));
      if (scatter.species != TerrainScatterCmd::Species::FireCamp &&
          scatter.species != TerrainScatterCmd::Species::Grass &&
          cascade.cull.accepts(scatter.bounds_center, scatter.bounds_radius)) {
        m_scatter_run.push_back(&scatter);
      }
    }
    draw_scatter(m_scatter_run, shadow_context);
  }
}

void Backend::render_shadow_cascade(const DrawQueue& queue,
                                    const Camera& cam,
                                    std::size_t index,
                                    const ShadowCascade& cascade) {
  const ShadowCascadeTarget& target = cascade.target;
  const QMatrix4x4& light_view_projection = cascade.frame.light_view_projection;
  render_state().set_viewport(0, 0, target.resolution, target.resolution);
  partition_shadow_cascade_casters(cascade.cull);

  const StaticBuildingBatch* const static_batch =
      supports_instanced_shadows() ? queue.static_batch() : nullptr;
  ShadowDepthBinding binding{.bound = nullptr,
                             .light_view_projection = light_view_projection,
                             .detail = cascade.detail};
  if (!render_shadow_cascade_static(cascade, static_batch, binding)) {
    // A map with gaps is as good as none: the next frame has to draw it again.
    m_drawn_shadow_cascades[index].rested = true;
  }
  draw_shadow_casters(m_shadow_cascade_casters, binding);

  m_last_playback_stats.shadow_rigged_instanced_draws +=
      m_creature_pipeline->draw_shadows(
          m_creatures, index, light_view_projection, target.distant);
  for (const CreatureBatch& batch : m_creatures.casters(index)) {
    m_last_playback_stats.shadow_rigged_instanced_instances += batch.count;
  }
  render_shadow_cascade_scatter(queue, cam, cascade);
}

auto Backend::shadow_map_is_still_good(
    std::size_t slot, const ShadowCascadeSphere& sphere) const -> bool {
  const DrawnShadowCascade& drawn = m_drawn_shadow_cascades[slot];
  return !drawn.rested &&
         std::abs(m_animation_time - drawn.time) <= k_shadow_longest_rest_s &&
         shadow_frame_suits(drawn.frame, sphere);
}

// Works out what each cascade covers and which creatures it takes, so that the list
// of them can travel in the frame's one upload. Nothing is drawn here.
auto Backend::plan_directional_shadows(const DrawQueue& queue,
                                       const Camera& cam,
                                       const ShadowReceiverSlab& slab) -> ShadowPlan {
  const Render::DirectionalShadowSettings& settings = m_shadow_settings;
  ShadowPlan plan;
  if (!settings.enabled || m_environment_lighting.shadow_strength <= 0.0F ||
      m_directional_shadow_depth_shader == nullptr) {
    return plan;
  }

  const int cascade_count =
      std::clamp(settings.cascade_count, 1, k_max_shadow_cascades);
  ensure_directional_shadow_resources(settings.resolution, cascade_count);
  if (!m_directional_shadow_fbo || !m_directional_shadow_texture) {
    return plan;
  }

  bool invertible = false;
  // The rays are directions. Keep translation out of the inverse, especially
  // with the short near plane and long sight lines of the commander camera.
  auto rotation = m_frame.view;
  rotation.setColumn(3, QVector4D(0.0F, 0.0F, 0.0F, 1.0F));
  const QMatrix4x4 inverse_view_projection =
      (m_frame.projection * rotation).inverted(&invertible);
  if (!invertible) {
    return plan;
  }

  const std::array<QVector3D, 5> view_rays =
      shadow_view_rays(inverse_view_projection, cam.get_forward_vector());

  const float camera_near = std::max(cam.get_near(), 0.05F);
  const float shadow_reach =
      std::max(camera_near + 1.0F, std::min(settings.distance, cam.get_far()));
  const ShadowRangeFit range = fit_shadow_distance_range(
      cam.get_position(), view_rays, slab.min_y, slab.max_y, camera_near, shadow_reach);
  m_directional_shadow_splits = compute_shadow_cascade_splits(
      range.near_distance, range.far_distance, cascade_count);

  const QVector3D light_of_last_frame = m_shadow_light_direction;
  m_shadow_light_direction = follow_shadow_light_direction(
      m_shadow_light_direction, m_environment_lighting.primary_direction.normalized());
  const ShadowLightBasis light = shadow_light_basis(m_shadow_light_direction);
  const ShadowSunThrow sun = shadow_sun_throw(light.direction);

  // At a high frame rate the distant maps take turns, so that each is drawn in every
  // other frame.
  bool one_may_rest = light_of_last_frame == m_shadow_light_direction;
  for (int index = 0; index < cascade_count; ++index) {
    const auto slot = static_cast<std::size_t>(index);
    const float cascade_near =
        index == 0 ? range.near_distance
                   : shadow_blend_start(m_directional_shadow_splits[slot - 1],
                                        settings.cascade_blend);
    const float cascade_far = m_directional_shadow_splits[slot];
    ShadowCascade& cascade = plan.cascades[slot];
    cascade.target = shadow_cascade_target(index);
    const ShadowCascadeSphere sphere =
        fit_shadow_cascade_sphere(cam.get_position(),
                                  std::span<const QVector3D, 4>(view_rays.data(), 4),
                                  view_rays[4],
                                  cascade_near,
                                  cascade_far);
    DrawnShadowCascade& drawn = m_drawn_shadow_cascades[slot];
    cascade.rests = one_may_rest && cascade.target.distant &&
                    shadow_map_is_still_good(slot, sphere);
    if (!cascade.rests) {
      drawn.frame = fit_shadow_cascade_frame(sphere, light, cascade.target.resolution);
      drawn.time = m_animation_time;
    }
    drawn.rested = cascade.rests;
    cascade.frame = drawn.frame;
    m_directional_shadow_matrices[slot] = cascade.frame.light_view_projection;
    if (cascade.rests) {
      one_may_rest = false;
      m_creatures.skip_shadow_cascade();
      continue;
    }
    // A distant map has to do for the next view as well.
    const float leeway =
        cascade.target.distant ? shadow_frame_leeway(cascade.frame.radius) : 0.0F;
    cascade.cull = {
        .center = cascade.frame.center,
        .radius = cascade.frame.radius,
        .light_right = light.right,
        .light_up = light.up,
        .camera_position = cam.get_position(),
        .receiver_near = index == 0 ? 0.0F : cascade_near,
        .receiver_far = cascade_far,
        .receiver_margin =
            cascade.frame.world_texel * k_shadow_receiver_margin_texels + leeway,
        .ground_height = slab.min_y,
        .shadow_throw = sun.throw_scale,
        .min_caster_radius = cascade.frame.world_texel * k_shadow_min_caster_texels,
    };
    cascade.detail =
        DetailView::everywhere(cascade.frame.world_texel * k_shadow_detail_texels);
    m_last_playback_stats.shadow_rigged_casters_dropped +=
        m_creatures.add_shadow_cascade(
            {.near_distance = cascade_near,
             .far_distance = cascade_far,
             .slack = sun.rigged_slack + leeway,
             .most = static_cast<std::size_t>(
                 std::max(settings.max_rigged_casters_per_cascade, 0)),
             .detail = cascade.detail});
  }
  plan.cascade_count = cascade_count;
  return plan;
}

void Backend::render_directional_shadows(const DrawQueue& queue,
                                         const Camera& cam,
                                         const ShadowPlan& plan,
                                         FrameGpuTiming& timing) {
  bind_directional_shadow_samplers();
  upload_directional_shadow_block(DirectionalShadowBlock{});
  if (plan.cascade_count == 0) {
    bind_directional_shadow_textures();
    return;
  }

  const ShadowPassRestore restore = begin_directional_shadow_pass();
  collect_shadow_static_casters(queue);
  park_directional_shadow_textures();
  for (int index = 0; index < plan.cascade_count; ++index) {
    const auto slot = static_cast<std::size_t>(index);
    if (!plan.cascades[slot].rests) {
      render_shadow_cascade(queue, cam, slot, plan.cascades[slot]);
    }
    gpu_breakdown_mark(
        timing,
        static_cast<std::uint8_t>(static_cast<std::size_t>(GpuStage::Shadows) + slot));
  }
  m_gl_state.bound_shader = nullptr;
  m_gl_state.bound_texture = nullptr;
  end_directional_shadow_pass(restore);

  publish_directional_shadow_block(cam, plan);
  bind_directional_shadow_textures();
}

} // namespace Render::GL
