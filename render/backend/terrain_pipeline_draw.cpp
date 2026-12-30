#include <QMatrix4x4>
#include <QVector2D>
#include <QVector3D>

#include <algorithm>
#include <cstddef>
#include <optional>

#include "render/backend/pipeline_draw_context.h"
#include "render/backend/state_scopes.h"
#include "render/backend/terrain_pipeline.h"
#include "render/backend/visibility_mask_binding.h"
#include "render/frame/decoration_gpu.h"
#include "render/frame/draw_commands.h"
#include "render/frame/draw_queue.h"
#include "render/geom/mesh.h"
#include "render/gl/buffer.h"
#include "render/gl/draw_tally.h"
#include "render/gl/platform_gl.h"
#include "render/gl/render_constants.h"
#include "render/gl/render_state.h"
#include "render/gl/texture.h"
#include "render/gl/vertex_attrib_layout.h"
#include "scene/camera.h"

namespace Render::GL::BackendPipelines {

using namespace Render::GL::VertexAttrib;
using namespace Render::GL::ComponentCount;

namespace {

// Calls `prepare` with the program, bound, before each of the surfaces is drawn.
template <typename ShaderFor, typename Prepare>
void draw_each_surface(const PreparedBatch& prepared,
                       PipelineDrawContext& context,
                       const ShaderFor& shader_for,
                       const Prepare& prepare) {
  const auto surface_at = [&](std::size_t i) -> const TerrainSurfaceCmd& {
    return std::get<TerrainSurfaceCmdIndex>(context.queue.get_sorted(i));
  };
  std::optional<PolygonModeScope> wires;
  if (surface_at(prepared.start).wireframe) {
    wires.emplace(GL_LINE);
  }
  for (std::size_t i = prepared.start; i < prepared.end(); ++i) {
    const TerrainSurfaceCmd& surface = surface_at(i);
    Shader* const shader = shader_for(surface);
    if (surface.mesh == nullptr || shader == nullptr) {
      continue;
    }
    if (context.state.bound_shader != shader) {
      shader->use();
      context.state.bound_shader = shader;
      context.state.bound_texture = nullptr;
    }
    prepare(*shader, surface);
    context.meshes.draw_in_view(
        *surface.mesh, context.view_of(surface.model), PieceOrder::NearFirst);
  }
}

} // namespace

void TerrainPipeline::TerrainShapeUniforms::set(Shader& shader,
                                                const TerrainSurfaceCmd& surface,
                                                const QMatrix4x4& view_proj) const {
  shader.set_uniform(mvp, view_proj * surface.model);
  shader.set_uniform(model, surface.model);
  shader.set_uniform(noise_offset, surface.params.noise_offset);
  shader.set_uniform(height_noise_strength, surface.params.height_noise_strength);
  shader.set_uniform(height_noise_frequency, surface.params.height_noise_frequency);
}

void TerrainPipeline::set_surface_uniforms(Shader& shader,
                                           const TerrainSurfaceCmd& single,
                                           const QVector3D& camera_position,
                                           PipelineDrawContext& context) {
  const auto& uniforms = terrain_uniforms_for(shader);
  const auto& visibility = single.visibility;
  Texture* const visibility_tex = context.textures.resolve(visibility.texture);
  if (uniforms.has_visibility != Shader::InvalidUniform) {
    int const has_vis = visibility.enabled && (visibility_tex != nullptr) ? 1 : 0;
    shader.set_uniform(uniforms.has_visibility, has_vis);
  }
  if (visibility.enabled && visibility_tex != nullptr) {
    if (uniforms.visibility_size != Shader::InvalidUniform) {
      shader.set_uniform(uniforms.visibility_size, visibility.size);
    }
    if (uniforms.visibility_tile_size != Shader::InvalidUniform) {
      shader.set_uniform(uniforms.visibility_tile_size, visibility.tile_size);
    }
    if (uniforms.explored_alpha != Shader::InvalidUniform) {
      shader.set_uniform(uniforms.explored_alpha, visibility.explored_alpha);
    }
    visibility_tex->bind(TextureUnit::terrain_visibility);
    context.state.bound_texture = visibility_tex;
    if (uniforms.visibility_texture != Shader::InvalidUniform) {
      shader.set_uniform(uniforms.visibility_texture, TextureUnit::terrain_visibility);
    }
  }
  uniforms.shape.set(shader, single, context.frame.view_proj);
  if (uniforms.ground_type != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.ground_type, single.params.ground_type);
  }
  if (uniforms.grass_primary != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.grass_primary, single.params.grass_primary);
  }
  if (uniforms.grass_secondary != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.grass_secondary, single.params.grass_secondary);
  }
  if (uniforms.grass_dry != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.grass_dry, single.params.grass_dry);
  }
  if (uniforms.soil_color != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.soil_color, single.params.soil_color);
  }
  if (uniforms.rock_low != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.rock_low, single.params.rock_low);
  }
  if (uniforms.rock_high != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.rock_high, single.params.rock_high);
  }
  if (uniforms.tint != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.tint, single.params.tint);
  }
  if (uniforms.tile_size != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.tile_size, single.params.tile_size);
  }
  if (uniforms.macro_noise_scale != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.macro_noise_scale, single.params.macro_noise_scale);
  }
  if (uniforms.detail_noise_scale != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.detail_noise_scale, single.params.detail_noise_scale);
  }
  if (uniforms.slope_rock_threshold != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.slope_rock_threshold,
                       single.params.slope_rock_threshold);
  }
  if (uniforms.slope_rock_sharpness != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.slope_rock_sharpness,
                       single.params.slope_rock_sharpness);
  }
  if (uniforms.soil_blend_height != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.soil_blend_height, single.params.soil_blend_height);
  }
  if (uniforms.soil_blend_sharpness != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.soil_blend_sharpness,
                       single.params.soil_blend_sharpness);
  }
  if (uniforms.ambient_boost != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.ambient_boost, single.params.ambient_boost);
  }
  if (uniforms.rock_detail_strength != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.rock_detail_strength,
                       single.params.rock_detail_strength);
  }
  if (uniforms.horizon_dressing != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.horizon_dressing,
                       single.horizon_dressing ? 1.0F : 0.0F);
  }
  if (uniforms.light_dir != Shader::InvalidUniform) {
    QVector3D light_dir = single.params.light_direction;
    if (!light_dir.isNull()) {
      light_dir.normalize();
    }
    shader.set_uniform(uniforms.light_dir, light_dir);
  }
  if (uniforms.snow_coverage != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.snow_coverage, single.params.snow_coverage);
  }
  if (uniforms.moisture_level != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.moisture_level, single.params.moisture_level);
  }
  if (uniforms.crack_intensity != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.crack_intensity, single.params.crack_intensity);
  }
  if (uniforms.rock_exposure != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.rock_exposure, single.params.rock_exposure);
  }
  if (uniforms.grass_saturation != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.grass_saturation, single.params.grass_saturation);
  }
  if (uniforms.soil_roughness != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.soil_roughness, single.params.soil_roughness);
  }
  if (uniforms.curvature_response != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.curvature_response, single.params.curvature_response);
  }
  if (uniforms.ridge_response != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.ridge_response, single.params.ridge_response);
  }
  if (uniforms.gully_response != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.gully_response, single.params.gully_response);
  }
  if (uniforms.snow_color != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.snow_color, single.params.snow_color);
  }
  if (uniforms.soil_foot_height != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.soil_foot_height, single.params.soil_foot_height);
  }
  if (uniforms.screen_toe_mul != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.screen_toe_mul, single.params.screen_toe_mul);
  }
  if (uniforms.screen_toe_clamp != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.screen_toe_clamp, single.params.screen_toe_clamp);
  }
  const auto& height = single.height;
  Texture* const height_tex = context.textures.resolve(height.texture);
  Texture* const field_tex = context.textures.resolve(height.field_texture);
  Texture* const cover_tex = context.textures.resolve(height.cover_texture);
  Texture* const corruption_tex = context.textures.resolve(height.corruption_texture);
  if (uniforms.has_height_texture != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.has_height_texture,
                       height.enabled && height_tex != nullptr ? 1 : 0);
  }
  if (height.enabled && height_tex != nullptr) {
    height_tex->bind(TextureUnit::terrain_height);
    context.state.bound_texture = height_tex;
    if (uniforms.height_texture != Shader::InvalidUniform) {
      shader.set_uniform(uniforms.height_texture, TextureUnit::terrain_height);
    }
    if (uniforms.height_texel_size != Shader::InvalidUniform) {
      shader.set_uniform(uniforms.height_texel_size, height.texel_size);
    }
    if (uniforms.height_uv_scale != Shader::InvalidUniform) {
      shader.set_uniform(uniforms.height_uv_scale, height.uv_scale);
    }
    if (uniforms.height_uv_offset != Shader::InvalidUniform) {
      shader.set_uniform(uniforms.height_uv_offset, height.uv_offset);
    }
    if (uniforms.height_to_world != Shader::InvalidUniform) {
      shader.set_uniform(uniforms.height_to_world, height.to_world);
    }
  }
  const bool field_ready = height.enabled && field_tex != nullptr;
  if (uniforms.has_field_texture != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.has_field_texture, field_ready ? 1 : 0);
  }
  if (field_ready) {
    field_tex->bind(TextureUnit::terrain_fields);
    if (uniforms.field_texture != Shader::InvalidUniform) {
      shader.set_uniform(uniforms.field_texture, TextureUnit::terrain_fields);
    }
  }
  const bool cover_ready = height.enabled && cover_tex != nullptr;
  const bool corruption_ready = height.enabled && corruption_tex != nullptr;
  if (uniforms.has_cover_texture != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.has_cover_texture, cover_ready ? 1 : 0);
  }
  if (cover_ready || corruption_ready) {
    context.frame.surface.ground_cover = {cover_tex,
                                          corruption_tex,
                                          height.farm_fields,
                                          height.uv_scale,
                                          height.uv_offset};
  }
  if (cover_ready) {
    cover_tex->bind(TextureUnit::terrain_cover);
    if (uniforms.cover_texture != Shader::InvalidUniform) {
      shader.set_uniform(uniforms.cover_texture, TextureUnit::terrain_cover);
    }
    uniforms.farm_fields.set(shader, height.farm_fields);
  }
  if (uniforms.has_corruption_texture != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.has_corruption_texture, corruption_ready ? 1 : 0);
  }
  if (corruption_ready) {
    corruption_tex->bind(TextureUnit::terrain_corruption);
    glActiveTexture(GL_TEXTURE0);
    if (uniforms.corruption_texture != Shader::InvalidUniform) {
      shader.set_uniform(uniforms.corruption_texture, TextureUnit::terrain_corruption);
    }
    if (uniforms.corruption_uv_scale != Shader::InvalidUniform) {
      shader.set_uniform(uniforms.corruption_uv_scale, height.uv_scale);
    }
    if (uniforms.corruption_uv_offset != Shader::InvalidUniform) {
      shader.set_uniform(uniforms.corruption_uv_offset, height.uv_offset);
    }
  }

  const unsigned int noise_atlas =
      height.noise.enabled ? m_noise_atlas.atlas_texture() : 0U;
  const unsigned int noise_atlas_detail =
      height.noise.enabled ? m_noise_atlas.atlas_detail_texture() : 0U;
  const unsigned int microdetail =
      height.noise.enabled ? m_noise_atlas.microdetail_texture() : 0U;
  const bool atlas_ready = noise_atlas != 0U && noise_atlas_detail != 0U;
  if (uniforms.has_noise_atlas != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.has_noise_atlas, atlas_ready ? 1 : 0);
  }
  if (atlas_ready) {
    glActiveTexture(GL_TEXTURE0 + TextureUnit::terrain_noise_atlas);
    glBindTexture(GL_TEXTURE_2D, noise_atlas);
    glActiveTexture(GL_TEXTURE0);
    if (uniforms.noise_atlas != Shader::InvalidUniform) {
      shader.set_uniform(uniforms.noise_atlas, TextureUnit::terrain_noise_atlas);
    }
    glActiveTexture(GL_TEXTURE0 + TextureUnit::terrain_noise_atlas_detail);
    glBindTexture(GL_TEXTURE_2D, noise_atlas_detail);
    glActiveTexture(GL_TEXTURE0);
    if (uniforms.noise_atlas_detail != Shader::InvalidUniform) {
      shader.set_uniform(uniforms.noise_atlas_detail,
                         TextureUnit::terrain_noise_atlas_detail);
    }
    if (uniforms.noise_atlas_world_size != Shader::InvalidUniform) {
      shader.set_uniform(uniforms.noise_atlas_world_size,
                         height.noise_atlas_world_size);
    }
  }
  const bool microdetail_ready = microdetail != 0U;
  if (uniforms.has_microdetail != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.has_microdetail, microdetail_ready ? 1 : 0);
  }
  if (microdetail_ready) {
    glActiveTexture(GL_TEXTURE0 + TextureUnit::terrain_microdetail);
    glBindTexture(GL_TEXTURE_2D, microdetail);
    glActiveTexture(GL_TEXTURE0);
    if (uniforms.microdetail != Shader::InvalidUniform) {
      shader.set_uniform(uniforms.microdetail, TextureUnit::terrain_microdetail);
    }
  }

  if (uniforms.camera_position != Shader::InvalidUniform) {
    shader.set_uniform(uniforms.camera_position, camera_position);
  }
}

auto TerrainPipeline::surface_shader_for(const TerrainSurfaceCmd& single) const
    -> Shader* {
  if (m_terrain_baked_shader != nullptr && single.height.noise.enabled &&
      m_noise_atlas.atlas_texture() != 0U &&
      m_noise_atlas.atlas_detail_texture() != 0U &&
      m_noise_atlas.microdetail_texture() != 0U) {
    return m_terrain_baked_shader;
  }
  return m_terrain_shader;
}

void TerrainPipeline::draw_surfaces(const PreparedBatch& prepared,
                                    PipelineDrawContext& context) {
  const QVector3D camera_position = context.frame.camera->get_position();
  draw_each_surface(
      prepared,
      context,
      [this](const TerrainSurfaceCmd& surface) { return surface_shader_for(surface); },
      [&](Shader& shader, const TerrainSurfaceCmd& surface) {
        set_surface_uniforms(shader, surface, camera_position, context);
      });
}

void TerrainPipeline::draw_depth(const PreparedBatch& prepared,
                                 PipelineDrawContext& context) {
  draw_each_surface(
      prepared,
      context,
      [this](const TerrainSurfaceCmd&) { return m_depth_shader; },
      [&](Shader& shader, const TerrainSurfaceCmd& surface) {
        m_depth_uniforms.set(shader, surface, context.frame.view_proj);
      });
}

void TerrainPipeline::draw_grass(ScatterRun run, PipelineDrawContext& context) {
  if (m_grass_shader == nullptr || !m_grass_vao || m_grass_index_count == 0) {
    return;
  }
  const Camera& cam = *context.frame.camera;
  const QMatrix4x4& view_proj = context.frame.view_proj;
  const GrassBatchParams& params = run.front()->grass;

  DepthMaskScope const depth_mask(true);
  BlendScope const blend(true);
  render_state().set_blend_func(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  CullFaceScope const cull(false);

  if (context.state.bound_shader != m_grass_shader) {
    m_grass_shader->use();
    context.state.bound_shader = m_grass_shader;
    context.state.bound_texture = nullptr;
  }
  bind_visibility_mask(*m_grass_shader, run.front()->visibility, context.textures);

  if (m_grass_uniforms.view_proj != Shader::InvalidUniform) {
    m_grass_shader->set_uniform(m_grass_uniforms.view_proj, view_proj);
  }
  if (m_grass_uniforms.time != Shader::InvalidUniform) {
    m_grass_shader->set_uniform(m_grass_uniforms.time, params.time);
  }
  if (m_grass_uniforms.wind_strength != Shader::InvalidUniform) {
    m_grass_shader->set_uniform(m_grass_uniforms.wind_strength, params.wind_strength);
  }
  if (m_grass_uniforms.wind_speed != Shader::InvalidUniform) {
    m_grass_shader->set_uniform(m_grass_uniforms.wind_speed, params.wind_speed);
  }
  if (m_grass_uniforms.soil_color != Shader::InvalidUniform) {
    m_grass_shader->set_uniform(m_grass_uniforms.soil_color, params.soil_color);
  }
  if (m_grass_uniforms.light_dir != Shader::InvalidUniform) {
    QVector3D light_dir = params.light_direction;
    if (!light_dir.isNull()) {
      light_dir.normalize();
    }
    m_grass_shader->set_uniform(m_grass_uniforms.light_dir, light_dir);
  }

  if (m_grass_uniforms.viewport_size != Shader::InvalidUniform) {
    m_grass_shader->set_uniform(
        m_grass_uniforms.viewport_size,
        QVector2D(static_cast<float>(std::max(context.frame.viewport_width, 1)),
                  static_cast<float>(std::max(context.frame.viewport_height, 1))));
  }
  if (m_grass_uniforms.camera_pos != Shader::InvalidUniform) {
    m_grass_shader->set_uniform(m_grass_uniforms.camera_pos, cam.get_position());
  }
  if (m_grass_uniforms.ambient_boost != Shader::InvalidUniform) {
    m_grass_shader->set_uniform(m_grass_uniforms.ambient_boost, params.ambient_boost);
  }

  {
    const auto& grass_uniforms = m_grass_uniforms;
    const auto& cover = context.frame.surface.ground_cover;
    const bool cover_ready = cover.texture != nullptr;
    if (grass_uniforms.has_cover_texture != Shader::InvalidUniform) {
      m_grass_shader->set_uniform(grass_uniforms.has_cover_texture,
                                  cover_ready ? 1 : 0);
    }
    if (cover_ready) {
      cover.texture->bind(TextureUnit::terrain_cover);
      glActiveTexture(GL_TEXTURE0);
      if (grass_uniforms.cover_texture != Shader::InvalidUniform) {
        m_grass_shader->set_uniform(grass_uniforms.cover_texture,
                                    TextureUnit::terrain_cover);
      }
      if (grass_uniforms.cover_uv_scale != Shader::InvalidUniform) {
        m_grass_shader->set_uniform(grass_uniforms.cover_uv_scale, cover.uv_scale);
      }
      if (grass_uniforms.cover_uv_offset != Shader::InvalidUniform) {
        m_grass_shader->set_uniform(grass_uniforms.cover_uv_offset, cover.uv_offset);
      }
      grass_uniforms.farm_fields.set(*m_grass_shader, cover.farm_fields);
    }
    const bool corruption_ready = cover.corruption_texture != nullptr;
    if (grass_uniforms.has_corruption_texture != Shader::InvalidUniform) {
      m_grass_shader->set_uniform(grass_uniforms.has_corruption_texture,
                                  corruption_ready ? 1 : 0);
    }
    if (corruption_ready) {
      cover.corruption_texture->bind(TextureUnit::terrain_corruption);
      glActiveTexture(GL_TEXTURE0);
      if (grass_uniforms.corruption_texture != Shader::InvalidUniform) {
        m_grass_shader->set_uniform(grass_uniforms.corruption_texture,
                                    TextureUnit::terrain_corruption);
      }
      if (grass_uniforms.corruption_uv_scale != Shader::InvalidUniform) {
        m_grass_shader->set_uniform(grass_uniforms.corruption_uv_scale, cover.uv_scale);
      }
      if (grass_uniforms.corruption_uv_offset != Shader::InvalidUniform) {
        m_grass_shader->set_uniform(grass_uniforms.corruption_uv_offset,
                                    cover.uv_offset);
      }
    }
  }

  glBindVertexArray(m_grass_vao.id());
  const auto stride = static_cast<GLsizei>(sizeof(GrassInstanceGpu));
  for (const TerrainScatterCmd* const cmd : run) {
    Buffer* const blades = context.instances.resolve(cmd->instances);
    if (blades == nullptr) {
      continue;
    }
    blades->bind();
    apply_vertex_attrib_layout({{tex_coord,
                                 vec4,
                                 GL_FLOAT,
                                 GL_FALSE,
                                 stride,
                                 offsetof(GrassInstanceGpu, pos_height)},
                                {instance_position,
                                 vec4,
                                 GL_FLOAT,
                                 GL_FALSE,
                                 stride,
                                 offsetof(GrassInstanceGpu, color_width)},
                                {instance_scale,
                                 vec4,
                                 GL_FLOAT,
                                 GL_FALSE,
                                 stride,
                                 offsetof(GrassInstanceGpu, sway_params)}});
    blades->unbind();

    glDrawElementsInstanced(GL_TRIANGLES,
                            m_grass_index_count,
                            GL_UNSIGNED_SHORT,
                            nullptr,
                            static_cast<GLsizei>(cmd->instance_count));
    tally_draw(static_cast<std::size_t>(m_grass_index_count), cmd->instance_count);
  }
  glBindVertexArray(0);
}

} // namespace Render::GL::BackendPipelines
