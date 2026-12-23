#pragma once

#include <QVector2D>
#include <QVector3D>
#include <QVector4D>

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "render/backend/instance_levels.h"
#include "render/backend/mesh_buffers.h"
#include "render/backend/pipeline_interface.h"
#include "render/frame/draw_commands.h"
#include "render/geom/props/sculpted_props.h"
#include "render/gl/shader_cache.h"

namespace Render::GL {
struct PipelineDrawContext;
}

namespace Render::GL::BackendPipelines {

class VegetationPipeline : public IPipeline {
public:
  explicit VegetationPipeline(GL::ShaderCache* shader_cache);
  ~VegetationPipeline() override;

  auto initialize() -> bool override;
  void shutdown() override;
  void cache_uniforms() override;
  [[nodiscard]] auto is_initialized() const -> bool override { return m_initialized; }

  void draw_stone(ScatterRun run, PipelineDrawContext& context);
  void draw_foliage(ScatterRun run, PipelineDrawContext& context);
  void draw_firecamp(ScatterRun run, PipelineDrawContext& context);
  void draw_prop(ScatterRun run, PipelineDrawContext& context);

  // Whether `shader` is for a plant or a prop, which not every map has.
  [[nodiscard]] auto is_for_scatter(const GL::Shader& shader) const -> bool;

private:
  [[nodiscard]] auto stone_shader() const -> GL::Shader* { return m_stone_shader; }
  [[nodiscard]] auto plant_shader() const -> GL::Shader* { return m_plant_shader; }
  [[nodiscard]] auto pine_shader() const -> GL::Shader* { return m_pine_shader; }
  [[nodiscard]] auto cypress_shader() const -> GL::Shader* { return m_cypress_shader; }
  [[nodiscard]] auto olive_shader() const -> GL::Shader* { return m_olive_shader; }
  [[nodiscard]] auto palm_shader() const -> GL::Shader* { return m_palm_shader; }
  [[nodiscard]] auto firecamp_shader() const -> GL::Shader* {
    return m_firecamp_shader;
  }

  struct StoneUniforms {
    GL::Shader::UniformHandle view_proj{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle light_direction{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle camera_pos{GL::Shader::InvalidUniform};
  } m_stone_uniforms;

  struct FoliageUniforms {
    GL::Shader::UniformHandle view_proj{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle time{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle wind_strength{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle wind_speed{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle light_direction{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle camera_pos{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle snow_coverage{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_corruption_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle corruption_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle corruption_uv_scale{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle corruption_uv_offset{GL::Shader::InvalidUniform};
  };

  FoliageUniforms m_plant_uniforms;
  FoliageUniforms m_pine_uniforms;
  FoliageUniforms m_cypress_uniforms;
  FoliageUniforms m_olive_uniforms;
  FoliageUniforms m_palm_uniforms;

  struct FireCampUniforms {
    GL::Shader::UniformHandle view_proj{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle time{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle flicker_speed{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle flicker_amount{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle glow_strength{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle camera_right{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle camera_forward{GL::Shader::InvalidUniform};
  } m_firecamp_uniforms;

  [[nodiscard]] auto tent_shader() const -> GL::Shader* { return m_tent_shader; }
  [[nodiscard]] auto supply_cart_shader() const -> GL::Shader* {
    return m_supply_cart_shader;
  }
  [[nodiscard]] auto weapon_rack_shader() const -> GL::Shader* {
    return m_weapon_rack_shader;
  }
  [[nodiscard]] auto ruins_shader() const -> GL::Shader* { return m_ruins_shader; }
  [[nodiscard]] auto dead_tree_shader() const -> GL::Shader* {
    return m_dead_tree_shader;
  }
  [[nodiscard]] auto iron_ore_shader() const -> GL::Shader* {
    return m_iron_ore_shader;
  }
  [[nodiscard]] auto cursed_gold_vein_shader() const -> GL::Shader* {
    return m_cursed_gold_vein_shader;
  }
  [[nodiscard]] auto magic_shrine_shader() const -> GL::Shader* {
    return m_magic_shrine_shader;
  }
  [[nodiscard]] auto statue_shader() const -> GL::Shader* { return m_statue_shader; }

  struct PropUniforms {
    GL::Shader::UniformHandle view_proj{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle light_direction{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle camera_pos{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle time{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle magic_strength{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle has_corruption_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle corruption_texture{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle corruption_uv_scale{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle corruption_uv_offset{GL::Shader::InvalidUniform};
  };

  PropUniforms m_tent_uniforms;
  PropUniforms m_supply_cart_uniforms;
  PropUniforms m_weapon_rack_uniforms;
  PropUniforms m_ruins_uniforms;
  PropUniforms m_dead_tree_uniforms;
  PropUniforms m_iron_ore_uniforms;
  PropUniforms m_magic_shrine_uniforms;
  PropUniforms m_cursed_gold_vein_uniforms;
  PropUniforms m_statue_uniforms;

  using Species = TerrainScatterCmd::Species;
  static constexpr std::size_t k_species_count =
      static_cast<std::size_t>(Species::Mausoleum) + 1U;

  // What each species looks like. One may have several models, which its commands
  // choose from with `variant`.
  std::array<std::vector<StaticMeshBuffers>, k_species_count> m_models;

  auto add_model(Species species) -> StaticMeshBuffers&;
  [[nodiscard]] auto
  model_of(const TerrainScatterCmd& cmd) const -> const StaticMeshBuffers*;

  // What a shader is told about one instance: rows of four numbers, the first of which
  // are its place and its size.
  template <std::size_t Rows>
  using Instance = std::array<QVector4D, Rows>;
  template <std::size_t Rows>
  struct Instances {
    std::vector<Instance<Rows>> all;
    InstanceLevels<Instance<Rows>> levels;
  };

  // Draws all instances of a run, each in the coarsest version of the model nobody can
  // tell from the finest where it stands. That takes one draw for each version, no
  // matter how many commands the run is made of.
  void draw_instances(const StaticMeshBuffers& model,
                      ScatterRun run,
                      PipelineDrawContext& context);
  template <std::size_t Rows>
  void draw_instances(Instances<Rows>& instances,
                      const StaticMeshBuffers& model,
                      ScatterRun run,
                      PipelineDrawContext& context);

  Instances<2> m_two_rows;
  Instances<3> m_three_rows;

  struct FoliageDraw {
    GL::Shader* shader{nullptr};
    const FoliageUniforms* uniforms{nullptr};
  };

  struct PropDraw {
    GL::Shader* shader{nullptr};
    const PropUniforms* uniforms{nullptr};
    float magic_strength{0.0F};
  };

  [[nodiscard]] auto resolve_foliage_draw(Species species) const -> FoliageDraw;
  [[nodiscard]] auto resolve_prop_draw(Species species) const -> PropDraw;

  void initialize_stone_pipeline();
  void initialize_plant_pipeline();
  void initialize_pine_pipeline();
  void initialize_olive_pipeline();
  void initialize_cypress_pipeline();
  void initialize_palm_pipeline();
  void initialize_fire_camp_pipeline();
  void initialize_tent_pipeline();
  void initialize_supply_cart_pipeline();
  void initialize_weapon_rack_pipeline();
  void initialize_ruins_pipeline();
  void initialize_dead_tree_pipeline();
  void initialize_iron_ore_pipeline();
  void initialize_magic_shrine_pipeline();
  void initialize_cursed_gold_vein_pipeline();
  void initialize_abandoned_home_pipeline();
  void initialize_statue_pipeline();
  void initialize_graveyard_pipelines();

  void upload_prop(Species species,
                   const std::vector<std::pair<QVector3D, QVector3D>>& verts,
                   const std::vector<uint16_t>& idx);
  // Hands over a prop that was carved, coarser versions and all, when the game was
  // built.
  void upload_sculpted_prop(Species species, SculptedProp prop);

  GL::ShaderCache* m_shader_cache;
  bool m_initialized{false};

  GL::Shader* m_stone_shader{nullptr};
  GL::Shader* m_plant_shader{nullptr};
  GL::Shader* m_pine_shader{nullptr};
  GL::Shader* m_cypress_shader{nullptr};
  GL::Shader* m_olive_shader{nullptr};
  GL::Shader* m_palm_shader{nullptr};
  GL::Shader* m_firecamp_shader{nullptr};
  GL::Shader* m_tent_shader{nullptr};
  GL::Shader* m_supply_cart_shader{nullptr};
  GL::Shader* m_weapon_rack_shader{nullptr};
  GL::Shader* m_ruins_shader{nullptr};
  GL::Shader* m_dead_tree_shader{nullptr};
  GL::Shader* m_iron_ore_shader{nullptr};
  GL::Shader* m_magic_shrine_shader{nullptr};
  GL::Shader* m_cursed_gold_vein_shader{nullptr};
  GL::Shader* m_statue_shader{nullptr};
};

} // namespace Render::GL::BackendPipelines
