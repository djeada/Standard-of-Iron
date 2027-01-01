#pragma once

#include <array>

#include "render/backend/pipeline_draw_context.h"
#include "render/backend/pipeline_interface.h"
#include "render/backend/water_wakes.h"
#include "render/frame/draw_commands.h"
#include "render/gl/shader.h"

namespace Render::GL {
class ShaderCache;
struct PreparedBatch;
struct TerrainFeatureCmd;

namespace BackendPipelines {

class WaterPipeline final : public IPipeline {
public:
  explicit WaterPipeline(GL::ShaderCache* shader_cache)
      : m_shader_cache(shader_cache) {}
  ~WaterPipeline() override { shutdown(); }

  auto initialize() -> bool override;
  void shutdown() override;
  void cache_uniforms() override;
  [[nodiscard]] auto is_initialized() const -> bool override;

  void draw_terrain_features(const PreparedBatch& prepared,
                             PipelineDrawContext& context);

  // Whether these are roads, with any part of them in view.
  [[nodiscard]] static auto shows_road(const PreparedBatch& prepared,
                                       const PipelineDrawContext& context) -> bool;
  // The part of these roads that nothing of the ground can be seen through, where the
  // roads themselves will be drawn. Of anything else it draws nothing.
  void draw_solid_roads(const PreparedBatch& prepared, PipelineDrawContext& context);

private:
  struct WaterUniforms {
    GL::Shader::UniformHandle wake_count{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle wakes{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle soil_color{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle moisture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle snow_coverage{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle model{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle view{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle projection{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle time{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle visibility_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle visibility_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle visibility_tile_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle explored_alpha{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_visibility{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle segment_visibility{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle surface_kind{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle calm{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle camera_position{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle light_direction{GL::Shader::InvalidUniform};
    std::array<GL::Shader::UniformHandle, 2> ford_a{GL::Shader::InvalidUniform,
                                                    GL::Shader::InvalidUniform};
    std::array<GL::Shader::UniformHandle, 2> ford_b{GL::Shader::InvalidUniform,
                                                    GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle ford_count{GL::Shader::InvalidUniform};
    struct Neighbor {
      GL::Shader::UniformHandle segment{GL::Shader::InvalidUniform};
      GL::Shader::UniformHandle radius{GL::Shader::InvalidUniform};
    };
    std::array<Neighbor, GL::TerrainFeatureCmd::k_max_water_neighbors> neighbors{};
    GL::Shader::UniformHandle neighbor_count{GL::Shader::InvalidUniform};
  };

  struct RiverbankUniforms {
    GL::Shader::UniformHandle model{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle view{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle projection{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle time{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle visibility_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle visibility_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle visibility_tile_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle explored_alpha{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_visibility{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle segment_visibility{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle surface_kind{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle ground_type{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle ground_color{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle grass_secondary{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle grass_dry{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle soil_color{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle rock_low{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle rock_high{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle snow_color{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle moisture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle rock_exposure{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle snow_coverage{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle ambient_boost{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle camera_position{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle light_direction{GL::Shader::InvalidUniform};
  };

  struct BridgeUniforms {
    GL::Shader::UniformHandle mvp{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle model{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle color{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle light_direction{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle camera_position{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle visibility_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle visibility_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle visibility_tile_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle explored_alpha{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_visibility{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle fog_mask_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle fog_mask_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle fog_mask_tile_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_fog_mask{GL::Shader::InvalidUniform};
  };

  struct RoadUniforms {
    GL::Shader::UniformHandle verge_grass{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle verge_soil{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle ground_type{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle mvp{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle model{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle color{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle light_direction{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle camera_position{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle surface_kind{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle visibility_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle visibility_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle visibility_tile_size{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle explored_alpha{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_visibility{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle snow_coverage{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle snow_color{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_cover_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle cover_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle cover_uv_scale{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle cover_uv_offset{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_corruption_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle corruption_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle corruption_uv_scale{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle corruption_uv_offset{GL::Shader::InvalidUniform};
  };

  struct SolidRoadUniforms {
    GL::Shader::UniformHandle mvp{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle surface_kind{GL::Shader::InvalidUniform};
  };

  void draw_water(const PreparedBatch& prepared,
                  PipelineDrawContext& context,
                  const TerrainFeatureCmd& feature);
  void draw_riverbank(const PreparedBatch& prepared,
                      PipelineDrawContext& context,
                      const TerrainFeatureCmd& feature,
                      bool is_transparent);
  void draw_bridge(const PreparedBatch& prepared,
                   PipelineDrawContext& context,
                   const TerrainFeatureCmd& feature);
  void draw_road(const PreparedBatch& prepared,
                 PipelineDrawContext& context,
                 const TerrainFeatureCmd& feature);
  void draw_feature_models(
      const PreparedBatch& prepared,
      PipelineDrawContext& context,
      GL::Shader* shader,
      GL::Shader::UniformHandle model_uniform,
      GL::Shader::UniformHandle mvp_uniform,
      GL::Shader::UniformHandle color_uniform,
      GL::Shader::UniformHandle road_surface_uniform = GL::Shader::InvalidUniform);

  GL::Shader* m_water_shader = nullptr;
  GL::Shader* m_riverbank_shader = nullptr;
  GL::Shader* m_bridge_shader = nullptr;
  GL::Shader* m_road_shader = nullptr;
  GL::Shader* m_solid_road_shader = nullptr;

  WaterWakes m_wakes;
  WaterUniforms m_water_uniforms;
  RiverbankUniforms m_riverbank_uniforms;
  BridgeUniforms m_bridge_uniforms;
  RoadUniforms m_road_uniforms;
  SolidRoadUniforms m_solid_road_uniforms;

  GL::ShaderCache* m_shader_cache = nullptr;

  void cache_water_uniforms();
  void cache_riverbank_uniforms();
  void cache_bridge_uniforms();
  void cache_road_uniforms();
};

} // namespace BackendPipelines
} // namespace Render::GL
