#include <QMatrix4x4>
#include <QVector3D>

#include <array>
#include <cstddef>
#include <cstring>
#include <span>

#include "render/backend/pipeline_draw_context.h"
#include "render/backend/state_scopes.h"
#include "render/backend/static_mesh_upload.h"
#include "render/backend/vegetation_pipeline.h"
#include "render/backend/visibility_mask_binding.h"
#include "render/frame/decoration_gpu.h"
#include "render/frame/draw_commands.h"
#include "render/frame/scouted_land.h"
#include "render/geom/instance_block.h"
#include "render/gl/platform_gl.h"
#include "render/gl/render_constants.h"
#include "render/gl/render_state.h"
#include "render/gl/vertex_attrib_layout.h"
#include "scene/camera.h"

namespace Render::GL::BackendPipelines {

using namespace Render::GL::VertexAttrib;
using namespace Render::GL::ComponentCount;

auto VegetationPipeline::resolve_foliage_draw(TerrainScatterCmd::Species species) const
    -> FoliageDraw {
  using S = TerrainScatterCmd::Species;
  switch (species) {
  case S::Plant:
    return {plant_shader(), &m_plant_uniforms};
  case S::Pine:
    return {pine_shader(), &m_pine_uniforms};
  case S::Olive:
    return {olive_shader(), &m_olive_uniforms};
  case S::Cypress:
    return {cypress_shader(), &m_cypress_uniforms};
  case S::Palm:
    return {palm_shader(), &m_palm_uniforms};
  default:
    return {};
  }
}

auto VegetationPipeline::resolve_prop_draw(TerrainScatterCmd::Species species) const
    -> PropDraw {
  using S = TerrainScatterCmd::Species;
  switch (species) {
  case S::Tent:
    return {tent_shader(), &m_tent_uniforms};
  case S::SupplyCart:
    return {supply_cart_shader(), &m_supply_cart_uniforms};
  case S::WeaponRack:
    return {weapon_rack_shader(), &m_weapon_rack_uniforms};
  case S::Ruins:
    return {ruins_shader(), &m_ruins_uniforms};
  case S::AbandonedHome:
    return {ruins_shader(), &m_ruins_uniforms};
  case S::DeadTree:
    return {dead_tree_shader(), &m_dead_tree_uniforms};
  case S::Statue:
    return {statue_shader(), &m_statue_uniforms};
  case S::Graves:
    return {ruins_shader(), &m_ruins_uniforms};
  case S::Mausoleum:
    return {ruins_shader(), &m_ruins_uniforms};
  case S::IronOre:
    return {iron_ore_shader(), &m_iron_ore_uniforms, 1.15F};
  case S::MagicShrine:
    return {magic_shrine_shader(), &m_magic_shrine_uniforms, 0.95F};
  case S::CursedGoldVein:
    return {cursed_gold_vein_shader(), &m_cursed_gold_vein_uniforms, 1.10F};
  default:
    return {};
  }
}

auto VegetationPipeline::is_for_scatter(const Shader& shader) const -> bool {
  if (&shader == m_stone_shader || &shader == m_firecamp_shader) {
    return true;
  }
  for (std::size_t i = 0; i < k_species_count; ++i) {
    const auto species = static_cast<Species>(i);
    if (&shader == resolve_foliage_draw(species).shader ||
        &shader == resolve_prop_draw(species).shader) {
      return true;
    }
  }
  return false;
}

void VegetationPipeline::draw_instances(const StaticMeshBuffers& model,
                                        ScatterRun run,
                                        PipelineDrawContext& context) {
  if (model.instance_locations.size() == 2U) {
    draw_instances(m_two_rows, model, run, context);
  } else {
    draw_instances(m_three_rows, model, run, context);
  }
}

static_assert(sizeof(PropInstanceGpu) == 2U * sizeof(QVector4D) &&
              sizeof(StoneInstanceGpu) == 3U * sizeof(QVector4D) &&
              sizeof(PlantInstanceGpu) == 3U * sizeof(QVector4D) &&
              sizeof(TreeInstanceGpu) == 3U * sizeof(QVector4D) &&
              sizeof(FireCampInstanceGpu) == 3U * sizeof(QVector4D));

template <std::size_t Rows>
void VegetationPipeline::draw_instances(Instances<Rows>& instances,
                                        const StaticMeshBuffers& model,
                                        ScatterRun run,
                                        PipelineDrawContext& context) {
  using Row = Instance<Rows>;
  instances.all.clear();
  for (const TerrainScatterCmd* const cmd : run) {
    const std::size_t first = instances.all.size();
    instances.all.resize(first + cmd->instance_count);
    std::memcpy(&instances.all[first],
                cmd->instances->data(),
                cmd->instance_count * sizeof(Row));
  }
  // They look alike, and so they all have the same mask.
  const VisibilityMaskResources& scouting = run.front()->visibility;
  const DetailView& scouted = context.frame.detail;
  const DetailView unscouted = scouted.in_unscouted_land();
  const auto level_of = [&](const Row& instance) {
    const QVector4D& at = instance.front();
    const DetailView& detail =
        lies_unscouted(scouting, at.x(), at.z()) ? unscouted : scouted;
    return model.levels.within(
        detail.allowed_error(at.toVector3D(), model.reach * at.w(), at.w()));
  };
  const auto sorted =
      instances.levels.sort(std::span<const Row>(instances.all), level_of);
  const FrameStream::Place start =
      context.stream.write(sorted.data(), sorted.size_bytes());
  if (!start) {
    return;
  }

  std::array<InstanceAttrib, Rows> attribs{};
  for (std::size_t row = 0; row < Rows; ++row) {
    attribs[row] = {.index = model.instance_locations[row],
                    .floats = vec4,
                    .offset = row * sizeof(QVector4D)};
  }
  glBindVertexArray(model.vao.id());
  instances.levels.each([&](std::size_t level, std::size_t first, std::size_t count) {
    point_instance_attribs(start.after(first * sizeof(Row)), sizeof(Row), attribs);
    draw_static_mesh(*this, model, model.levels[level], count);
  });
  glBindVertexArray(0);
}

void VegetationPipeline::draw_stone(ScatterRun run, PipelineDrawContext& context) {
  const Camera& cam = *context.frame.camera;
  const QMatrix4x4& view_proj = context.frame.view_proj;
  const TerrainScatterCmd& head = *run.front();
  const StaticMeshBuffers* const model = model_of(head);
  if (stone_shader() == nullptr || model == nullptr) {
    return;
  }

  DepthMaskScope const depth_mask(true);
  BlendScope const blend(false);

  Shader* stone_shader = this->stone_shader();
  if (context.state.bound_shader != stone_shader) {
    stone_shader->use();
    context.state.bound_shader = stone_shader;
    context.state.bound_texture = nullptr;
  }
  bind_visibility_mask(*stone_shader, head.visibility, context.textures);

  if (m_stone_uniforms.view_proj != Shader::InvalidUniform) {
    stone_shader->set_uniform(m_stone_uniforms.view_proj, view_proj);
  }
  if (m_stone_uniforms.light_direction != Shader::InvalidUniform) {
    QVector3D light_dir = head.stone.light_direction;
    if (!light_dir.isNull()) {
      light_dir.normalize();
    }
    stone_shader->set_uniform(m_stone_uniforms.light_direction, light_dir);
  }
  if (m_stone_uniforms.camera_pos != Shader::InvalidUniform) {
    stone_shader->set_uniform(m_stone_uniforms.camera_pos, cam.get_position());
  }

  draw_instances(*model, run, context);
}

void VegetationPipeline::draw_foliage(ScatterRun run, PipelineDrawContext& context) {
  const Camera& cam = *context.frame.camera;
  const QMatrix4x4& view_proj = context.frame.view_proj;
  const TerrainScatterCmd& head = *run.front();
  const FoliageDraw foliage = resolve_foliage_draw(head.species);
  const FoliageBatchParams& params = head.foliage;
  const StaticMeshBuffers* const model = model_of(head);
  if (foliage.shader == nullptr || model == nullptr) {
    return;
  }

  DepthMaskScope const depth_mask(true);
  render_state().enable(GL_DEPTH_TEST);
  BlendScope const blend(false);
  CullFaceScope const cull(false);

  Shader* shader = foliage.shader;
  if (context.state.bound_shader != shader) {
    shader->use();
    context.state.bound_shader = shader;
    context.state.bound_texture = nullptr;
  }
  bind_visibility_mask(*shader, head.visibility, context.textures);

  const auto& uniforms = *foliage.uniforms;
  if (uniforms.view_proj != Shader::InvalidUniform) {
    shader->set_uniform(uniforms.view_proj, view_proj);
  }
  if (uniforms.time != Shader::InvalidUniform) {
    shader->set_uniform(uniforms.time, params.time);
  }
  if (uniforms.wind_strength != Shader::InvalidUniform) {
    shader->set_uniform(uniforms.wind_strength, params.wind_strength);
  }
  if (uniforms.wind_speed != Shader::InvalidUniform) {
    shader->set_uniform(uniforms.wind_speed, params.wind_speed);
  }
  if (uniforms.light_direction != Shader::InvalidUniform) {
    QVector3D light_dir = params.light_direction;
    if (!light_dir.isNull()) {
      light_dir.normalize();
    }
    shader->set_uniform(uniforms.light_direction, light_dir);
  }
  if (uniforms.camera_pos != Shader::InvalidUniform) {
    shader->set_uniform(uniforms.camera_pos, cam.get_position());
  }
  if (uniforms.snow_coverage != Shader::InvalidUniform) {
    shader->set_uniform(uniforms.snow_coverage, params.snow_coverage);
  }
  {
    const auto& cover = context.frame.surface.ground_cover;
    const bool corruption_ready = cover.corruption_texture != nullptr;
    if (uniforms.has_corruption_texture != Shader::InvalidUniform) {
      shader->set_uniform(uniforms.has_corruption_texture, corruption_ready ? 1 : 0);
    }
    if (corruption_ready) {
      cover.corruption_texture->bind(TextureUnit::terrain_corruption);
      glActiveTexture(GL_TEXTURE0);
      if (uniforms.corruption_texture != Shader::InvalidUniform) {
        shader->set_uniform(uniforms.corruption_texture,
                            TextureUnit::terrain_corruption);
      }
      if (uniforms.corruption_uv_scale != Shader::InvalidUniform) {
        shader->set_uniform(uniforms.corruption_uv_scale, cover.uv_scale);
      }
      if (uniforms.corruption_uv_offset != Shader::InvalidUniform) {
        shader->set_uniform(uniforms.corruption_uv_offset, cover.uv_offset);
      }
    }
  }

  draw_instances(*model, run, context);
}

void VegetationPipeline::draw_firecamp(ScatterRun run, PipelineDrawContext& context) {
  const Camera& cam = *context.frame.camera;
  const QMatrix4x4& view_proj = context.frame.view_proj;
  const TerrainScatterCmd& head = *run.front();
  const FireCampBatchParams& params = head.firecamp;
  const StaticMeshBuffers* const model = model_of(head);
  if (firecamp_shader() == nullptr || model == nullptr) {
    return;
  }

  DepthMaskScope const depth_mask(false);
  render_state().enable(GL_DEPTH_TEST);
  BlendScope const blend(true);
  render_state().set_blend_func(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  CullFaceScope const cull(false);

  Shader* firecamp_shader = this->firecamp_shader();
  if (context.state.bound_shader != firecamp_shader) {
    firecamp_shader->use();
    context.state.bound_shader = firecamp_shader;
    context.state.bound_texture = nullptr;
  }

  if (m_firecamp_uniforms.view_proj != Shader::InvalidUniform) {
    firecamp_shader->set_uniform(m_firecamp_uniforms.view_proj, view_proj);
  }
  if (m_firecamp_uniforms.time != Shader::InvalidUniform) {
    firecamp_shader->set_uniform(m_firecamp_uniforms.time, params.time);
  }
  if (m_firecamp_uniforms.flicker_speed != Shader::InvalidUniform) {
    firecamp_shader->set_uniform(m_firecamp_uniforms.flicker_speed,
                                 params.flicker_speed);
  }
  if (m_firecamp_uniforms.flicker_amount != Shader::InvalidUniform) {
    firecamp_shader->set_uniform(m_firecamp_uniforms.flicker_amount,
                                 params.flicker_amount);
  }
  if (m_firecamp_uniforms.glow_strength != Shader::InvalidUniform) {
    firecamp_shader->set_uniform(m_firecamp_uniforms.glow_strength,
                                 params.glow_strength);
  }
  if (m_firecamp_uniforms.camera_right != Shader::InvalidUniform) {
    QVector3D camera_right = cam.get_right_vector();
    if (camera_right.lengthSquared() < 1e-6F) {
      camera_right = QVector3D(1.0F, 0.0F, 0.0F);
    } else {
      camera_right.normalize();
    }
    firecamp_shader->set_uniform(m_firecamp_uniforms.camera_right, camera_right);
  }
  if (m_firecamp_uniforms.camera_forward != Shader::InvalidUniform) {
    QVector3D camera_forward = cam.get_forward_vector();
    if (camera_forward.lengthSquared() < 1e-6F) {
      camera_forward = QVector3D(0.0F, 0.0F, -1.0F);
    } else {
      camera_forward.normalize();
    }
    firecamp_shader->set_uniform(m_firecamp_uniforms.camera_forward, camera_forward);
  }

  draw_instances(*model, run, context);
}

void VegetationPipeline::draw_prop(ScatterRun run, PipelineDrawContext& context) {
  const Camera& cam = *context.frame.camera;
  const QMatrix4x4& view_proj = context.frame.view_proj;
  const TerrainScatterCmd& head = *run.front();
  const PropDraw prop = resolve_prop_draw(head.species);
  Shader* const prop_shader = prop.shader;
  const PropUniforms* const prop_uniforms = prop.uniforms;
  const StaticMeshBuffers* const model = model_of(head);
  if (prop_shader == nullptr || prop_uniforms == nullptr || model == nullptr) {
    return;
  }

  DepthMaskScope const depth_mask(true);
  BlendScope const blend(false);
  CullFaceScope const cull(false);

  if (context.state.bound_shader != prop_shader) {
    prop_shader->use();
    context.state.bound_shader = prop_shader;
    context.state.bound_texture = nullptr;
  }
  bind_visibility_mask(*prop_shader, head.visibility, context.textures);

  if (prop_uniforms->view_proj != Shader::InvalidUniform) {
    prop_shader->set_uniform(prop_uniforms->view_proj, view_proj);
  }
  if (prop_uniforms->light_direction != Shader::InvalidUniform) {
    QVector3D ld = head.prop.light_direction;
    if (!ld.isNull()) {
      ld.normalize();
    }
    prop_shader->set_uniform(prop_uniforms->light_direction, ld);
  }
  if (prop_uniforms->camera_pos != Shader::InvalidUniform) {
    prop_shader->set_uniform(prop_uniforms->camera_pos, cam.get_position());
  }
  if (prop_uniforms->time != Shader::InvalidUniform) {
    prop_shader->set_uniform(prop_uniforms->time, context.frame.animation_time);
  }
  if (prop_uniforms->magic_strength != Shader::InvalidUniform) {
    const float magic = head.prop.magic_strength >= 0.0F ? head.prop.magic_strength
                                                         : prop.magic_strength;
    prop_shader->set_uniform(prop_uniforms->magic_strength, magic);
  }
  {
    const auto& cover = context.frame.surface.ground_cover;
    const bool corruption_ready =
        head.prop.use_corruption_mask && cover.corruption_texture != nullptr;
    if (prop_uniforms->has_corruption_texture != Shader::InvalidUniform) {
      prop_shader->set_uniform(prop_uniforms->has_corruption_texture,
                               corruption_ready ? 1 : 0);
    }
    if (corruption_ready) {
      cover.corruption_texture->bind(TextureUnit::terrain_corruption);
      glActiveTexture(GL_TEXTURE0);
      if (prop_uniforms->corruption_texture != Shader::InvalidUniform) {
        prop_shader->set_uniform(prop_uniforms->corruption_texture,
                                 TextureUnit::terrain_corruption);
      }
      if (prop_uniforms->corruption_uv_scale != Shader::InvalidUniform) {
        prop_shader->set_uniform(prop_uniforms->corruption_uv_scale, cover.uv_scale);
      }
      if (prop_uniforms->corruption_uv_offset != Shader::InvalidUniform) {
        prop_shader->set_uniform(prop_uniforms->corruption_uv_offset, cover.uv_offset);
      }
    }
  }

  draw_instances(*model, run, context);
}

} // namespace Render::GL::BackendPipelines
