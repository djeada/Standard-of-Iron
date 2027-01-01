#include "render/backend/terrain_pipeline.h"

#include <QDebug>
#include <QOpenGLExtraFunctions>
#include <qglobal.h>
#include <qopenglext.h>
#include <qvectornd.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <ranges>
#include <span>

#include "render/gl/gl_resource_tracking.h"
#include "render/gl/platform_gl.h"
#include "render/gl/render_constants.h"
#include "render/gl/shader_cache.h"

namespace Render::GL::BackendPipelines {

using namespace Render::GL::VertexAttrib;
using namespace Render::GL::ComponentCount;
using namespace Render::GL::Geometry;

auto TerrainPipeline::initialize() -> bool {
  initializeOpenGLFunctions();

  if (m_shader_cache == nullptr) {
    qWarning() << "TerrainPipeline::initialize: null ShaderCache";
    return false;
  }

  m_grass_shader = m_shader_cache->get("grass_instanced");
  m_terrain_shader = m_shader_cache->get("terrain_chunk");
  m_terrain_baked_shader = m_shader_cache->get("terrain_chunk_baked");
  m_depth_shader = m_shader_cache->get("terrain_depth");

  if (m_grass_shader == nullptr) {
    qWarning() << "TerrainPipeline: Failed to load grass_instanced shader";
  }
  if (m_terrain_shader == nullptr) {
    qWarning() << "TerrainPipeline: Failed to load basic (terrain) shader";
  }
  if (m_depth_shader == nullptr) {
    qWarning() << "TerrainPipeline: Failed to load terrain_depth shader";
  }

  initialize_grass_geometry();

  cache_uniforms();

  return is_initialized();
}

void TerrainPipeline::shutdown() {
  shutdown_grass_geometry();
  m_grass_shader = nullptr;
  m_terrain_shader = nullptr;
  m_terrain_baked_shader = nullptr;
  m_depth_shader = nullptr;
}

void TerrainPipeline::sync_noise_atlas(const TerrainNoiseRequest& request) {
  if (!request.enabled) {
    return;
  }
  m_noise_atlas.bake_microdetail(request.low_detail);
  if (m_noise_baked && request.revision == m_baked_noise_revision) {
    return;
  }
  GL::TerrainNoiseAtlas::AtlasBakeParams params;
  params.width = request.width;
  params.height = request.height;
  params.tile_size = request.tile_size;
  params.noise_offset = request.noise_offset;
  params.macro_noise_scale = request.macro_noise_scale;
  params.low_detail = request.low_detail;
  if (m_noise_atlas.bake_atlas(params)) {
    m_noise_baked = true;
    m_baked_noise_revision = request.revision;
  }
}

void TerrainPipeline::cache_uniforms() {
  cache_grass_uniforms();
  cache_terrain_uniforms();
}

auto TerrainPipeline::is_initialized() const -> bool {
  return m_grass_shader != nullptr && m_terrain_shader != nullptr &&
         m_depth_shader != nullptr && m_grass_vao.valid();
}

void TerrainPipeline::cache_grass_uniforms() {
  if (m_grass_shader == nullptr) {
    return;
  }

  m_grass_uniforms.view_proj = m_grass_shader->optional_uniform_handle("u_view_proj");
  m_grass_uniforms.time = m_grass_shader->uniform_handle("u_time");
  m_grass_uniforms.wind_strength = m_grass_shader->uniform_handle("u_wind_strength");
  m_grass_uniforms.wind_speed = m_grass_shader->uniform_handle("u_wind_speed");
  m_grass_uniforms.soil_color = m_grass_shader->uniform_handle("u_soil_color");
  m_grass_uniforms.light_dir = m_grass_shader->optional_uniform_handle("u_light_dir");
  m_grass_uniforms.viewport_size =
      m_grass_shader->optional_uniform_handle("u_viewport_size");
  m_grass_uniforms.camera_pos = m_grass_shader->optional_uniform_handle("u_camera_pos");
  m_grass_uniforms.ambient_boost =
      m_grass_shader->optional_uniform_handle("u_ambient_boost");
  m_grass_uniforms.has_cover_texture =
      m_grass_shader->optional_uniform_handle("u_has_cover_tex");
  m_grass_uniforms.cover_texture =
      m_grass_shader->optional_uniform_handle("u_cover_tex");
  m_grass_uniforms.cover_uv_scale =
      m_grass_shader->optional_uniform_handle("u_cover_uv_scale");
  m_grass_uniforms.cover_uv_offset =
      m_grass_shader->optional_uniform_handle("u_cover_uv_offset");
  m_grass_uniforms.farm_fields.find_in(*m_grass_shader);
  m_grass_uniforms.has_corruption_texture =
      m_grass_shader->optional_uniform_handle("u_has_corruption_tex");
  m_grass_uniforms.corruption_texture =
      m_grass_shader->optional_uniform_handle("u_corruption_tex");
  m_grass_uniforms.corruption_uv_scale =
      m_grass_shader->optional_uniform_handle("u_corruption_uv_scale");
  m_grass_uniforms.corruption_uv_offset =
      m_grass_shader->optional_uniform_handle("u_corruption_uv_offset");
}

void TerrainPipeline::FarmFieldUniforms::find_in(GL::Shader& shader) {
  lines = shader.optional_uniform_handle("u_farm_fields");
  count = shader.optional_uniform_handle("u_farm_field_count");
}

void TerrainPipeline::FarmFieldUniforms::set(GL::Shader& shader,
                                             const GL::FarmFields* fields) const {
  if (lines == GL::Shader::InvalidUniform || count == GL::Shader::InvalidUniform) {
    return;
  }
  shader.set_uniform(count, fields != nullptr ? fields->count : 0);
  if (fields != nullptr) {
    shader.set_uniform(
        lines,
        std::span{fields->lines}.first(static_cast<std::size_t>(fields->count) * 2U));
  }
}

void TerrainPipeline::TerrainShapeUniforms::find_in(GL::Shader& shader) {
  mvp = shader.uniform_handle("u_mvp");
  model = shader.uniform_handle("u_model");
  noise_offset = shader.uniform_handle("u_noise_offset");
  height_noise_strength = shader.uniform_handle("u_height_noise_strength");
  height_noise_frequency = shader.uniform_handle("u_height_noise_frequency");
}

void TerrainPipeline::cache_terrain_uniforms() {
  cache_terrain_uniforms(m_terrain_shader, m_terrain_uniforms, false);
  cache_terrain_uniforms(m_terrain_baked_shader, m_terrain_baked_uniforms, true);
  if (m_depth_shader != nullptr) {
    m_depth_uniforms.find_in(*m_depth_shader);
  }
}

void TerrainPipeline::cache_terrain_uniforms(GL::Shader* shader,
                                             TerrainUniforms& uniforms,
                                             bool all_optional) {
  if (shader == nullptr) {
    return;
  }
  auto required = [shader, all_optional](const char* name) {
    return all_optional ? shader->optional_uniform_handle(name)
                        : shader->uniform_handle(name);
  };

  uniforms.shape.find_in(*shader);
  uniforms.ground_type = shader->optional_uniform_handle("u_ground_type");
  uniforms.grass_primary = required("u_grass_primary");
  uniforms.grass_secondary = required("u_grass_secondary");
  uniforms.grass_dry = required("u_grass_dry");
  uniforms.soil_color = required("u_soil_color");
  uniforms.rock_low = required("u_rock_low");
  uniforms.rock_high = required("u_rock_high");
  uniforms.tint = required("u_tint");
  uniforms.tile_size = shader->optional_uniform_handle("u_tile_size");
  uniforms.macro_noise_scale = shader->optional_uniform_handle("u_macro_noise_scale");
  uniforms.detail_noise_scale = shader->optional_uniform_handle("u_detail_noise_scale");
  uniforms.slope_rock_threshold = required("u_slope_rock_threshold");
  uniforms.slope_rock_sharpness =
      shader->optional_uniform_handle("u_slope_rock_sharpness");
  uniforms.soil_blend_height = shader->optional_uniform_handle("u_soil_blend_height");
  uniforms.soil_blend_sharpness =
      shader->optional_uniform_handle("u_soil_blend_sharpness");
  uniforms.ambient_boost = required("u_ambient_boost");
  uniforms.rock_detail_strength =
      shader->optional_uniform_handle("u_rock_detail_strength");
  uniforms.horizon_dressing = shader->optional_uniform_handle("u_horizon_dressing");
  uniforms.light_dir = shader->optional_uniform_handle("u_light_dir");

  uniforms.snow_coverage = required("u_snow_coverage");
  uniforms.moisture_level = shader->optional_uniform_handle("u_moisture_level");
  uniforms.crack_intensity = shader->optional_uniform_handle("u_crack_intensity");
  uniforms.rock_exposure = shader->optional_uniform_handle("u_rock_exposure");
  uniforms.grass_saturation = required("u_grass_saturation");
  uniforms.soil_roughness = shader->optional_uniform_handle("u_soil_roughness");
  uniforms.curvature_response = shader->optional_uniform_handle("u_curvature_response");
  uniforms.ridge_response = shader->optional_uniform_handle("u_ridge_response");
  uniforms.gully_response = shader->optional_uniform_handle("u_gully_response");
  uniforms.snow_color = required("u_snow_color");
  uniforms.soil_foot_height = shader->optional_uniform_handle("u_soil_foot_height");
  uniforms.screen_toe_mul = shader->optional_uniform_handle("u_screen_toe_mul");
  uniforms.screen_toe_clamp = shader->optional_uniform_handle("u_screen_toe_clamp");
  uniforms.has_height_texture = shader->optional_uniform_handle("u_has_height_tex");
  uniforms.height_texture = shader->optional_uniform_handle("u_height_tex");
  uniforms.has_field_texture = shader->optional_uniform_handle("u_has_field_tex");
  uniforms.has_cover_texture = shader->optional_uniform_handle("u_has_cover_tex");
  uniforms.has_noise_atlas = shader->optional_uniform_handle("u_has_noise_atlas");
  uniforms.noise_atlas = shader->optional_uniform_handle("u_noise_atlas");
  uniforms.noise_atlas_detail = shader->optional_uniform_handle("u_noise_atlas_detail");
  uniforms.has_microdetail = shader->optional_uniform_handle("u_has_microdetail");
  uniforms.microdetail = shader->optional_uniform_handle("u_microdetail");
  uniforms.noise_atlas_world_size =
      shader->optional_uniform_handle("u_noise_atlas_world_size");
  uniforms.field_texture = shader->optional_uniform_handle("u_field_tex");
  uniforms.cover_texture = shader->optional_uniform_handle("u_cover_tex");
  uniforms.farm_fields.find_in(*shader);
  uniforms.has_corruption_texture =
      shader->optional_uniform_handle("u_has_corruption_tex");
  uniforms.corruption_texture = shader->optional_uniform_handle("u_corruption_tex");
  uniforms.corruption_uv_scale =
      shader->optional_uniform_handle("u_corruption_uv_scale");
  uniforms.corruption_uv_offset =
      shader->optional_uniform_handle("u_corruption_uv_offset");
  uniforms.height_texel_size = shader->optional_uniform_handle("u_height_texel_size");
  uniforms.height_uv_scale = shader->optional_uniform_handle("u_height_uv_scale");
  uniforms.height_uv_offset = shader->optional_uniform_handle("u_height_uv_offset");
  uniforms.height_to_world = shader->optional_uniform_handle("u_height_tex_to_world");
  uniforms.camera_position = required("u_camera_pos");
  uniforms.has_visibility = shader->optional_uniform_handle("u_has_visibility");
  uniforms.visibility_texture = shader->optional_uniform_handle("u_visibility_tex");
  uniforms.visibility_size = shader->optional_uniform_handle("u_visibility_size");
  uniforms.visibility_tile_size =
      shader->optional_uniform_handle("u_visibility_tile_size");
  uniforms.explored_alpha = shader->optional_uniform_handle("u_explored_alpha");
}

void TerrainPipeline::initialize_grass_geometry() {
  auto* gl = QOpenGLContext::currentContext()->extraFunctions();
  if (gl == nullptr) {
    qWarning() << "TerrainPipeline::initialize_grass_geometry: no OpenGL context";
    return;
  }

  shutdown_grass_geometry();

  struct GrassVertex {
    QVector3D position;
    QVector4D uv;
  };

  // Two corners on every ring of a blade, shared by the segments above and below it.
  constexpr int k_rings = grass_blade_segments + 1;
  constexpr int k_corners_per_blade = 2 * k_rings;
  std::array<GrassVertex, grass_blades_per_tuft * k_corners_per_blade> corners;
  std::array<std::uint16_t, grass_blades_per_tuft * grass_blade_segments * 6> indices{};
  constexpr float k_ring_height[k_rings] = {0.0F, 0.40F, 0.74F, 1.0F};
  constexpr float k_ring_half_width[k_rings] = {0.34F, 0.31F, 0.20F, 0.04F};
  constexpr float k_ring_splay[k_rings] = {0.0F, 0.30F, 1.00F, 2.30F};
  constexpr float k_blade_height_scale[grass_blades_per_tuft] = {
      1.0F, 0.70F, 0.88F, 0.58F, 0.96F, 0.66F, 0.80F};
  constexpr float k_blade_splay_scale[grass_blades_per_tuft] = {
      0.42F, 1.30F, 0.80F, 1.55F, 0.60F, 1.40F, 1.05F};
  constexpr float k_blade_root_offset[grass_blades_per_tuft] = {
      0.15F, 1.05F, 0.55F, 1.35F, 0.35F, 1.20F, 0.80F};
  constexpr float k_blade_angle_jitter[grass_blades_per_tuft] = {
      0.00F, 0.21F, -0.17F, 0.12F, -0.24F, 0.08F, -0.11F};

  for (int blade = 0; blade < grass_blades_per_tuft; ++blade) {
    const float angle = (2.0F * std::numbers::pi_v<float> * static_cast<float>(blade)) /
                            static_cast<float>(grass_blades_per_tuft) +
                        k_blade_angle_jitter[blade];
    const QVector2D splay(std::cos(angle), std::sin(angle));
    const QVector2D right(-splay.y(), splay.x());
    const float height = k_blade_height_scale[blade];
    const float splay_scale = k_blade_splay_scale[blade];
    const float root_offset = k_blade_root_offset[blade];

    auto ring_vertex = [&](int ring, float side, float u) {
      const QVector2D plane =
          (right * (side * k_ring_half_width[ring])) +
          (splay * (root_offset + k_ring_splay[ring] * splay_scale));
      GrassVertex out;
      out.position = QVector3D(plane.x(), k_ring_height[ring] * height, plane.y());
      out.uv = QVector4D(u, k_ring_height[ring], splay.x(), splay.y());
      return out;
    };

    const int first_corner = blade * k_corners_per_blade;
    for (int ring = 0; ring < k_rings; ++ring) {
      corners[first_corner + 2 * ring] = ring_vertex(ring, -1.0F, 0.0F);
      corners[first_corner + 2 * ring + 1] = ring_vertex(ring, 1.0F, 1.0F);
    }
    for (int segment = 0; segment < grass_blade_segments; ++segment) {
      const int left = first_corner + 2 * segment;
      std::ranges::transform(
          std::array{left, left + 1, left + 2, left + 2, left + 1, left + 3},
          &indices[(blade * grass_blade_segments + segment) * 6],
          [](int corner) { return static_cast<std::uint16_t>(corner); });
    }
  }

  m_grass_vao = VertexArrayHandle::create();
  gl->glBindVertexArray(m_grass_vao.id());

  m_grass_vertex_buffer = BufferHandle::create();
  gl->glBindBuffer(GL_ARRAY_BUFFER, m_grass_vertex_buffer.id());
  gl->glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners.data(), GL_STATIC_DRAW);
  note_buffer_storage(sizeof(corners), true);

  m_grass_index_buffer = BufferHandle::create();
  gl->glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_grass_index_buffer.id());
  gl->glBufferData(
      GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices.data(), GL_STATIC_DRAW);
  note_buffer_storage(sizeof(indices), true);
  m_grass_index_count = static_cast<GLsizei>(indices.size());

  gl->glEnableVertexAttribArray(position);
  gl->glVertexAttribPointer(position,
                            vec3,
                            GL_FLOAT,
                            GL_FALSE,
                            sizeof(GrassVertex),
                            reinterpret_cast<void*>(offsetof(GrassVertex, position)));

  gl->glEnableVertexAttribArray(normal);
  gl->glVertexAttribPointer(normal,
                            vec4,
                            GL_FLOAT,
                            GL_FALSE,
                            sizeof(GrassVertex),
                            reinterpret_cast<void*>(offsetof(GrassVertex, uv)));

  gl->glEnableVertexAttribArray(tex_coord);
  gl->glVertexAttribDivisor(tex_coord, 1);
  gl->glEnableVertexAttribArray(instance_position);
  gl->glVertexAttribDivisor(instance_position, 1);
  gl->glEnableVertexAttribArray(instance_scale);
  gl->glVertexAttribDivisor(instance_scale, 1);

  gl->glBindVertexArray(0);
  gl->glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void TerrainPipeline::shutdown_grass_geometry() {
  m_grass_index_buffer.reset();
  m_grass_vertex_buffer.reset();
  m_grass_vao.reset();
  m_grass_index_count = 0;
}

} // namespace Render::GL::BackendPipelines
