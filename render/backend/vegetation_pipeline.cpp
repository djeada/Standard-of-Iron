#include "render/backend/vegetation_pipeline.h"

#include <QDebug>
#include <QOpenGLContext>
#include <QString>
#include <qglobal.h>
#include <qopenglcontext.h>
#include <qopenglext.h>
#include <qstringliteral.h>
#include <qvectornd.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "render/backend/static_mesh_upload.h"
#include "render/cache/static_mesh_pack.h"
#include "render/geom/packed_corner.h"
#include "render/geom/props/carved_corner.h"
#include "render/geom/props/sculpted_props.h"
#include "render/gl/platform_gl.h"
#include "render/gl/render_constants.h"
#include "render/gl/shader_cache.h"

namespace Render::GL::BackendPipelines {

using namespace Render::GL::VertexAttrib;
using namespace Render::GL::ComponentCount;
using namespace Render::GL::Geometry;

VegetationPipeline::VegetationPipeline(ShaderCache* shader_cache)
    : m_shader_cache(shader_cache) {
}

VegetationPipeline::~VegetationPipeline() {
  shutdown();
}

auto VegetationPipeline::initialize() -> bool {
  initializeOpenGLFunctions();

  if (m_shader_cache == nullptr) {
    return false;
  }

  const std::array<std::pair<GL::Shader**, const char*>, 16> shaders{{
      {&m_stone_shader, "stone_instanced"},
      {&m_plant_shader, "plant_instanced"},
      {&m_pine_shader, "pine_instanced"},
      {&m_cypress_shader, "cypress_instanced"},
      {&m_olive_shader, "olive_instanced"},
      {&m_palm_shader, "palm_instanced"},
      {&m_firecamp_shader, "firecamp"},
      {&m_tent_shader, "tent_instanced"},
      {&m_supply_cart_shader, "supply_cart_instanced"},
      {&m_weapon_rack_shader, "weapon_rack_instanced"},
      {&m_ruins_shader, "ruins_instanced"},
      {&m_dead_tree_shader, "dead_tree_instanced"},
      {&m_iron_ore_shader, "iron_ore_instanced"},
      {&m_magic_shrine_shader, "magic_shrine_instanced"},
      {&m_cursed_gold_vein_shader, "cursed_gold_vein_instanced"},
      {&m_statue_shader, "statue_instanced"},
  }};

  for (const auto& [slot, name] : shaders) {
    *slot = m_shader_cache->get(QString::fromLatin1(name));
    if (*slot == nullptr) {
      qWarning() << "VegetationPipeline: shader missing:" << name;
    }
  }

  initialize_stone_pipeline();
  initialize_plant_pipeline();
  initialize_pine_pipeline();
  initialize_olive_pipeline();
  initialize_cypress_pipeline();
  initialize_palm_pipeline();
  initialize_fire_camp_pipeline();
  initialize_tent_pipeline();
  initialize_supply_cart_pipeline();
  initialize_weapon_rack_pipeline();
  initialize_ruins_pipeline();
  initialize_dead_tree_pipeline();
  initialize_iron_ore_pipeline();
  initialize_magic_shrine_pipeline();
  initialize_cursed_gold_vein_pipeline();
  initialize_abandoned_home_pipeline();
  initialize_statue_pipeline();
  initialize_graveyard_pipelines();
  cache_uniforms();

  m_initialized = true;
  return true;
}

void VegetationPipeline::shutdown() {
  for (auto& variants : m_models) {
    variants.clear();
  }
  m_initialized = false;
}

auto VegetationPipeline::add_model(Species species) -> StaticMeshBuffers& {
  return m_models[static_cast<std::size_t>(species)].emplace_back();
}

auto VegetationPipeline::model_of(const TerrainScatterCmd& cmd) const
    -> const StaticMeshBuffers* {
  const auto& variants = m_models[static_cast<std::size_t>(cmd.species)];
  if (variants.empty()) {
    return nullptr;
  }
  const StaticMeshBuffers& model = variants[cmd.variant % variants.size()];
  return model.drawable() ? &model : nullptr;
}

void VegetationPipeline::cache_uniforms() {
  if (m_stone_shader != nullptr) {
    m_stone_uniforms.view_proj = m_stone_shader->optional_uniform_handle("u_view_proj");
    m_stone_uniforms.light_direction =
        m_stone_shader->optional_uniform_handle("u_light_direction");
    m_stone_uniforms.camera_pos =
        m_stone_shader->optional_uniform_handle("u_camera_pos");
  }

  auto cache_foliage_uniforms = [](FoliageUniforms& u, GL::Shader* shader) {
    if (shader == nullptr) {
      return;
    }
    u.view_proj = shader->optional_uniform_handle("u_view_proj");
    u.time = shader->uniform_handle("u_time");
    u.wind_strength = shader->uniform_handle("u_wind_strength");
    u.wind_speed = shader->uniform_handle("u_wind_speed");
    u.light_direction = shader->optional_uniform_handle("u_light_direction");
    u.camera_pos = shader->optional_uniform_handle("u_camera_pos");
    u.snow_coverage = shader->optional_uniform_handle("u_snow_coverage");
    u.has_corruption_texture = shader->optional_uniform_handle("u_has_corruption_tex");
    u.corruption_texture = shader->optional_uniform_handle("u_corruption_tex");
    u.corruption_uv_scale = shader->optional_uniform_handle("u_corruption_uv_scale");
    u.corruption_uv_offset = shader->optional_uniform_handle("u_corruption_uv_offset");
  };

  cache_foliage_uniforms(m_plant_uniforms, m_plant_shader);
  cache_foliage_uniforms(m_pine_uniforms, m_pine_shader);
  cache_foliage_uniforms(m_cypress_uniforms, m_cypress_shader);
  cache_foliage_uniforms(m_olive_uniforms, m_olive_shader);
  cache_foliage_uniforms(m_palm_uniforms, m_palm_shader);

  if (m_firecamp_shader != nullptr) {
    m_firecamp_uniforms.view_proj =
        m_firecamp_shader->optional_uniform_handle("u_view_proj");
    m_firecamp_uniforms.time = m_firecamp_shader->uniform_handle("u_time");
    m_firecamp_uniforms.flicker_speed =
        m_firecamp_shader->uniform_handle("u_flicker_speed");
    m_firecamp_uniforms.flicker_amount =
        m_firecamp_shader->uniform_handle("u_flicker_amount");
    m_firecamp_uniforms.glow_strength =
        m_firecamp_shader->uniform_handle("u_glow_strength");
    m_firecamp_uniforms.camera_right =
        m_firecamp_shader->uniform_handle("u_camera_right");
    m_firecamp_uniforms.camera_forward =
        m_firecamp_shader->uniform_handle("u_camera_forward");
  }

  auto cache_prop_uniforms = [&](PropUniforms& u, GL::Shader* shader) {
    if (shader == nullptr) {
      return;
    }
    u.view_proj = shader->optional_uniform_handle("u_view_proj");
    u.light_direction = shader->optional_uniform_handle("u_light_direction");
    u.camera_pos = shader->optional_uniform_handle("u_camera_pos");
    u.time = shader->optional_uniform_handle("u_time");
    u.magic_strength = shader->optional_uniform_handle("u_magic_strength");
    u.has_corruption_texture = shader->optional_uniform_handle("u_has_corruption_tex");
    u.corruption_texture = shader->optional_uniform_handle("u_corruption_tex");
    u.corruption_uv_scale = shader->optional_uniform_handle("u_corruption_uv_scale");
    u.corruption_uv_offset = shader->optional_uniform_handle("u_corruption_uv_offset");
  };

  cache_prop_uniforms(m_tent_uniforms, m_tent_shader);
  cache_prop_uniforms(m_supply_cart_uniforms, m_supply_cart_shader);
  cache_prop_uniforms(m_weapon_rack_uniforms, m_weapon_rack_shader);
  cache_prop_uniforms(m_ruins_uniforms, m_ruins_shader);
  cache_prop_uniforms(m_dead_tree_uniforms, m_dead_tree_shader);
  cache_prop_uniforms(m_iron_ore_uniforms, m_iron_ore_shader);
  cache_prop_uniforms(m_magic_shrine_uniforms, m_magic_shrine_shader);
  cache_prop_uniforms(m_cursed_gold_vein_uniforms, m_cursed_gold_vein_shader);
  cache_prop_uniforms(m_statue_uniforms, m_statue_shader);
}

void VegetationPipeline::upload_prop(
    Species species,
    const std::vector<std::pair<QVector3D, QVector3D>>& verts,
    const std::vector<uint16_t>& idx) {
  struct Corner {
    QVector3D position;
    QVector3D normal;
  };
  std::vector<Corner> corners;
  corners.reserve(verts.size());
  for (const auto& [at, facing] : verts) {
    corners.push_back({at, facing});
  }
  constexpr std::array<VertexAttributeLayout, 2> k_attributes{{
      {position, vec3, offsetof(Corner, position)},
      {normal, vec3, offsetof(Corner, normal)},
  }};
  constexpr std::array<GLuint, 2> k_instance_locations{tex_coord, instance_position};
  upload_static_model(
      *this,
      add_model(species),
      corner_rows(std::span<const Corner>(corners), k_attributes, k_instance_locations),
      {idx.begin(), idx.end()},
      {.words = sizeof(Corner) / sizeof(std::uint32_t)});
}

void VegetationPipeline::upload_sculpted_prop(Species species, SculptedProp prop) {
  StaticMeshBuffers& model = add_model(species);
  auto const mesh = StaticMeshLibrary::instance().load(name_of(prop));
  if (mesh == nullptr) {
    qWarning() << "VegetationPipeline: no baked mesh for"
               << QByteArray(name_of(prop).data(),
                             static_cast<qsizetype>(name_of(prop).size()));
    return;
  }
  struct Corner {
    std::array<float, 3> position;
    std::array<float, 3> normal;
  };
  std::vector<Corner> corners;
  corners.reserve(mesh->vertices.size());
  for (const MergedBuildingVertex& vertex : mesh->vertices) {
    QVector3D const normal =
        carved_normal(unpack_direction(vertex.normal),
                      {.material = vertex.material.back(),
                       .openness = unpack_color(vertex.color).x()});
    corners.push_back({vertex.position, {normal.x(), normal.y(), normal.z()}});
  }
  constexpr std::array<VertexAttributeLayout, 2> k_attributes{{
      {position, vec3, offsetof(Corner, position)},
      {normal, vec3, offsetof(Corner, normal)},
  }};
  constexpr std::array<GLuint, 2> k_instance_locations{tex_coord, instance_position};
  upload_static_mesh(
      *this,
      model,
      corner_rows(std::span<const Corner>(corners), k_attributes, k_instance_locations),
      mesh->indices,
      mesh->levels);
}

} // namespace Render::GL::BackendPipelines
