#pragma once

#include <QVector2D>
#include <QVector3D>
#include <QtOpenGL>

#include <cstddef>
#include <cstdint>
#include <vector>

#include "render/backend/pipeline_interface.h"
#include "render/frame/draw_commands.h"
#include "render/gl/gl_handle.h"
#include "render/gl/shader.h"
#include "render/gl/terrain_noise_atlas.h"

namespace Render {
struct LocalLight;
}

namespace Render::GL {
class ShaderCache;
class Texture;
struct PipelineDrawContext;
struct PreparedBatch;
struct TerrainScatterCmd;
struct TerrainSurfaceCmd;

namespace BackendPipelines {

class TerrainPipeline final : public IPipeline {
public:
  explicit TerrainPipeline(GL::ShaderCache* shader_cache)
      : m_shader_cache(shader_cache) {}
  ~TerrainPipeline() override { shutdown(); }

  auto initialize() -> bool override;
  void shutdown() override;
  void cache_uniforms() override;
  [[nodiscard]] auto is_initialized() const -> bool override;

  struct GrassUniforms {
    GL::Shader::UniformHandle view_proj{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle time{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle wind_strength{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle wind_speed{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle soil_color{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle light_dir{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle viewport_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle camera_pos{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle ambient_boost{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_cover_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle cover_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle cover_uv_scale{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle cover_uv_offset{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_corruption_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle corruption_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle corruption_uv_scale{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle corruption_uv_offset{GL::Shader::InvalidUniform};
  };

  struct GroundUniforms {
    GL::Shader::UniformHandle mvp{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle model{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle ground_type{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle grass_primary{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle grass_secondary{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle grass_dry{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle soil_color{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle rock_low{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle rock_high{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle tint{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle noise_offset{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle noise_angle{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle tile_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle macro_noise_scale{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle detail_noise_scale{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle soil_blend_height{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle soil_blend_sharpness{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle height_noise_strength{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle height_noise_frequency{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle ambient_boost{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle light_dir{GL::Shader::InvalidUniform};

    GL::Shader::UniformHandle snow_coverage{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle moisture_level{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle crack_intensity{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle rock_exposure{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle grass_saturation{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle soil_roughness{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle micro_bump_amp{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle micro_bump_freq{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle micro_normal_weight{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle albedo_jitter{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle snow_color{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle camera_position{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_visibility{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle visibility_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle visibility_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle visibility_tile_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle explored_alpha{GL::Shader::InvalidUniform};
  };

  struct TerrainUniforms {
    GL::Shader::UniformHandle mvp{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle model{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle ground_type{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle terrain_type{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle grass_primary{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle grass_secondary{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle grass_dry{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle soil_color{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle rock_low{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle rock_high{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle tint{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle noise_offset{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle tile_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle macro_noise_scale{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle detail_noise_scale{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle slope_rock_threshold{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle slope_rock_sharpness{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle soil_blend_height{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle soil_blend_sharpness{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle height_noise_strength{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle height_noise_frequency{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle ambient_boost{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle rock_detail_strength{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle horizon_dressing{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle light_dir{GL::Shader::InvalidUniform};

    GL::Shader::UniformHandle snow_coverage{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle moisture_level{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle crack_intensity{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle rock_exposure{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle grass_saturation{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle soil_roughness{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle curvature_response{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle ridge_response{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle gully_response{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle snow_color{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle soil_foot_height{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle screen_toe_mul{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle screen_toe_clamp{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_height_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle height_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_field_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_cover_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_noise_atlas{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle noise_atlas{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle noise_atlas_detail{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle local_light_mask{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_local_light_mask{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_microdetail{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle microdetail{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle noise_atlas_world_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle field_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle cover_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_corruption_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle corruption_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle corruption_uv_scale{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle corruption_uv_offset{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle height_texel_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle height_uv_scale{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle height_uv_offset{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle height_to_world{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle camera_position{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_visibility{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle visibility_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle visibility_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle visibility_tile_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle explored_alpha{GL::Shader::InvalidUniform};
  };

  void draw_grass(const TerrainScatterCmd& cmd, PipelineDrawContext& context);

  void draw_surfaces(const PreparedBatch& prepared,
                     PipelineDrawContext& context,
                     const std::vector<Render::LocalLight>& local_lights);

  void sync_noise_atlas(const TerrainNoiseRequest& request);

private:
  GL::TerrainNoiseAtlas m_noise_atlas;
  bool m_noise_baked = false;
  std::uint64_t m_baked_noise_revision = 0;

  GL::Shader* m_grass_shader = nullptr;
  GL::Shader* m_ground_shader = nullptr;
  GL::Shader* m_terrain_shader = nullptr;
  GL::Shader* m_terrain_baked_shader = nullptr;

  GrassUniforms m_grass_uniforms;
  GroundUniforms m_ground_uniforms;
  TerrainUniforms m_terrain_uniforms;
  TerrainUniforms m_terrain_baked_uniforms;

  [[nodiscard]] auto
  terrain_uniforms_for(const GL::Shader& shader) const -> const TerrainUniforms& {
    return &shader == m_terrain_baked_shader ? m_terrain_baked_uniforms
                                             : m_terrain_uniforms;
  }

  VertexArrayHandle m_grass_vao;
  BufferHandle m_grass_vertex_buffer;
  GLsizei m_grass_vertex_count = 0;

  GL::ShaderCache* m_shader_cache = nullptr;

  void cache_grass_uniforms();
  void cache_ground_uniforms();
  void cache_terrain_uniforms();
  static void cache_terrain_uniforms(GL::Shader* shader,
                                     TerrainUniforms& uniforms,
                                     bool all_optional);

  void initialize_grass_geometry();
  void shutdown_grass_geometry();

  [[nodiscard]] auto
  surface_shader_for(const TerrainSurfaceCmd& single) const -> GL::Shader*;

  void set_ground_plane_uniforms(GL::Shader& shader,
                                 const TerrainSurfaceCmd& single,
                                 const QMatrix4x4& mvp,
                                 const QVector3D& camera_position);

  void set_terrain_chunk_uniforms(GL::Shader& shader,
                                  const TerrainSurfaceCmd& single,
                                  const QMatrix4x4& mvp,
                                  const QVector3D& camera_position,
                                  PipelineDrawContext& context,
                                  const std::vector<Render::LocalLight>& local_lights);
};

} // namespace BackendPipelines
} // namespace Render::GL
