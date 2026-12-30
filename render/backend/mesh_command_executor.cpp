#include <algorithm>
#include <cstdint>
#include <cstring>
#include <type_traits>

#include "render/backend/building_upload.h"
#include "render/backend/command_executor_common.h"
#include "render/geom/mesh_detail.h"

namespace Render::GL {

namespace {

auto world_of(const MeshCmd& cmd) -> const QMatrix4x4& {
  return cmd.model;
}

auto world_of(const DrawPartCmd& cmd) -> const QMatrix4x4& {
  return cmd.world;
}

} // namespace

void Backend::execute_mesh_commands(const PreparedBatch& prepared,
                                    PipelineDrawContext& context) {
  const auto& queue = context.queue;
  const QMatrix4x4& view_proj = context.frame.view_proj;
  const std::size_t batch_end = prepared.end();

  const auto execute = [&](const auto& head,
                           Shader* active_shader,
                           bool instanced_kind) {
    using Cmd = std::decay_t<decltype(head)>;
    if (head.mesh == nullptr || active_shader == nullptr) {
      return;
    }

    render_state().disable(GL_POLYGON_OFFSET_FILL);

    const bool is_shadow_shader = (active_shader == m_shadow_shader);
    const bool is_transparent = !is_shadow_shader && head.alpha < k_opaque_threshold;
    std::optional<DepthMaskScope> depth_scope;
    std::optional<BlendScope> blend_scope;
    if (is_shadow_shader || is_transparent) {
      depth_scope.emplace(false);
      blend_scope.emplace(true);
    }

    if constexpr (std::is_same_v<Cmd, MeshCmd>) {
      if (m_banner_pipeline != nullptr &&
          active_shader == m_banner_pipeline->shader()) {
        m_banner_pipeline->draw_banners(
            prepared,
            head,
            is_transparent,
            m_context.resources() != nullptr ? m_context.resources()->white() : nullptr,
            context);
        return;
      }
    }

    if (is_transparent) {
      render_state().set_depth_func(GL_LEQUAL);
    }
    const MeshShaderBinding binding =
        bind_mesh_shader(active_shader,
                         head.texture,
                         head.material_id,
                         !instanced_kind  ? MeshDrawMode::Single
                         : is_transparent ? MeshDrawMode::InstancedBlend
                                          : MeshDrawMode::Instanced,
                         context);
    Shader* const shader = binding.shader;
    const auto* const uniforms = binding.uniforms;
    const bool instanced = binding.instanced;
    if (shader == nullptr) {
      if (is_transparent) {
        render_state().set_depth_func(GL_LESS);
      }
      return;
    }

    if (instanced) {
      m_mesh_instancing_pipeline->begin_batch(head.mesh);
      for (std::size_t j = prepared.start; j < batch_end; ++j) {
        const auto& single = std::get<Cmd>(queue.get_sorted(j));
        m_mesh_instancing_pipeline->accumulate(
            world_of(single), single.color, single.alpha);
      }
      m_mesh_instancing_pipeline->flush(
          context.meshes, context.frame.detail, is_transparent);
      shader->set_uniform(uniforms->instanced, false);
    } else if (context.meshes.bind(*head.mesh)) {
      const bool upload_mvp = uniforms->view_proj == Shader::InvalidUniform;
      for (std::size_t j = prepared.start; j < batch_end; ++j) {
        const auto& single = std::get<Cmd>(queue.get_sorted(j));
        shader->set_uniform(uniforms->model, world_of(single));
        if (upload_mvp) {
          shader->set_uniform(uniforms->mvp, view_proj * world_of(single));
        }
        shader->set_uniform(uniforms->color, single.color);
        shader->set_uniform(uniforms->alpha, single.alpha);
        context.meshes.draw_bound(
            *head.mesh,
            1U,
            detail_level_of(*head.mesh, context.frame.detail, world_of(single)));
      }
      context.meshes.unbind();
    }

    if (is_transparent) {
      render_state().set_depth_func(GL_LESS);
    }
  };

  const auto& cmd = queue.get_sorted(prepared.start);
  if (const auto* mesh = std::get_if<MeshCmd>(&cmd)) {
    execute(*mesh,
            (mesh->shader != nullptr) ? mesh->shader : m_basic_shader,
            prepared.kind == PreparedBatchKind::MeshInstanced);
  } else if (const auto* part = std::get_if<DrawPartCmd>(&cmd)) {
    Shader* const material_shader = (part->material != nullptr)
                                        ? part->material->resolve(m_shader_quality)
                                        : nullptr;
    execute(*part,
            (material_shader != nullptr) ? material_shader : m_basic_shader,
            prepared.kind == PreparedBatchKind::DrawPartInstanced);
  }
}

void Backend::bind_mesh_texture(Texture* texture) {
  Texture* const tex_to_use =
      (texture != nullptr)
          ? texture
          : (m_context.resources() != nullptr ? m_context.resources()->white()
                                              : nullptr);
  if ((tex_to_use != nullptr) && tex_to_use != m_gl_state.bound_texture) {
    tex_to_use->bind(0);
    m_gl_state.bound_texture = tex_to_use;
  }
}

auto Backend::bind_mesh_shader(Shader* active_shader,
                               Texture* texture,
                               int material_id,
                               MeshDrawMode mode,
                               PipelineDrawContext& context) -> MeshShaderBinding {
  auto* const base_uniforms =
      m_shader_uniform_cache ? m_shader_uniform_cache->resolve_uniforms(active_shader)
                             : nullptr;
  if (base_uniforms == nullptr) {
    return {};
  }

  Shader* shader = active_shader;
  auto* uniforms = base_uniforms;
  Shader* const variant =
      mode == MeshDrawMode::Instanced        ? base_uniforms->instanced_variant
      : mode == MeshDrawMode::InstancedBlend ? base_uniforms->instanced_blend_variant
                                             : nullptr;
  bool instanced = mode != MeshDrawMode::Single && m_mesh_instancing_pipeline &&
                   m_mesh_instancing_pipeline->is_initialized();
  if (instanced && variant != nullptr) {
    if (auto* variant_uniforms = m_shader_uniform_cache->resolve_uniforms(variant)) {
      shader = variant;
      uniforms = variant_uniforms;
    }
  }
  instanced = instanced && (shader != active_shader ||
                            uniforms->instanced != Shader::InvalidUniform);

  if (m_gl_state.bound_shader != shader) {
    shader->use();
    shader->set_uniform(uniforms->view_proj, context.frame.view_proj);
    shader->set_uniform(uniforms->time, m_animation_time);
    shader->set_uniform(uniforms->light_dir, m_light_dir);
    shader->set_uniform(uniforms->ambient_strength, m_ambient_strength);
    shader->set_uniform(uniforms->camera_pos, (*context.frame.camera).get_position());
    bind_material_detail(*shader, *uniforms, m_context.resources());
    m_gl_state.bound_shader = shader;
  }

  bind_mesh_texture(texture);
  shader->set_uniform(uniforms->texture, 0);
  shader->set_uniform(uniforms->use_texture, texture != nullptr);
  shader->set_uniform(uniforms->material_id, material_id);
  shader->set_uniform(uniforms->instanced, instanced);
  return {.shader = shader, .uniforms = uniforms, .instanced = instanced};
}

auto Backend::supports_static_batch() const noexcept -> bool {
  return m_building_merged_shader != nullptr && m_building_ghost_shader != nullptr &&
         m_mesh_instancing_pipeline != nullptr &&
         m_mesh_instancing_pipeline->is_initialized();
}

auto Backend::supports_instanced_shadows() const noexcept -> bool {
  return m_directional_shadow_depth_instanced_shader != nullptr &&
         m_mesh_instancing_pipeline != nullptr &&
         m_mesh_instancing_pipeline->is_initialized();
}

auto Backend::prewarm_static_meshes(
    std::span<const std::shared_ptr<const MergedBuildingMesh>> meshes) -> bool {
  if (!supports_static_batch()) {
    return false;
  }
  bool ready = true;
  for (const auto& mesh : meshes) {
    if (mesh != nullptr && !mesh->empty()) {
      ready = m_mesh_instancing_pipeline->ensure_merged_uploaded(*mesh) && ready;
    }
  }
  return ready;
}

void Backend::execute_static_batch(const StaticBuildingBatch& batch,
                                   PipelineDrawContext& context) {
  m_last_playback_stats.static_batch_hidden += batch.hidden_count();
  const auto rows = visible_building_rows(batch, m_visible_building_instances);
  if (rows.empty()) {
    return;
  }
  const auto place = m_frame_stream.write(rows.data(), rows.size_bytes());
  if (!place) {
    return;
  }
  render_state().disable(GL_POLYGON_OFFSET_FILL);
  CullFaceScope const no_backs(true);
  // Water in a building marks itself with an alpha above one, which must not blend.
  BlendScope const solid(false);
  std::size_t next_visible = 0;
  for (const std::uint32_t index : batch.front_to_back()) {
    const StaticBatchDraw& draw = batch.draws()[index];
    if (draw.seen == 0U) {
      continue;
    }
    Shader* const shader =
        draw.ghost ? m_building_ghost_shader : m_building_merged_shader;
    if (bind_mesh_shader(shader, draw.default_texture, 0, MeshDrawMode::Single, context)
            .shader == nullptr) {
      return;
    }
    // The back of a wall shows only through a building that is itself seen through.
    // Those come last.
    if (draw.ghost) {
      render_state().disable(GL_CULL_FACE);
      render_state().enable(GL_BLEND);
    }
    const std::size_t first = batch.hidden_count() == 0U ? draw.first : next_visible;
    next_visible += draw.seen;
    if (!m_mesh_instancing_pipeline->draw_merged(
            *draw.mesh,
            place.after(first * sizeof(BuildingInstanceGpu)),
            draw.seen,
            draw.level)) {
      continue;
    }
    m_last_playback_stats.static_batch_draws += 1;
    m_last_playback_stats.static_batch_instances += draw.seen;
  }
}

namespace {

[[nodiscard]] auto mix_shadow_signature(std::uint64_t seed,
                                        std::uint64_t value) -> std::uint64_t {
  seed ^= value + 0x9E3779B97F4A7C15ULL + (seed << 6U) + (seed >> 2U);
  return seed;
}

[[nodiscard]] auto float_bits(float value) -> std::uint64_t {
  std::uint32_t bits = 0;
  std::memcpy(&bits, &value, sizeof(bits));
  return bits;
}

} // namespace

void Backend::collect_static_batch_shadow(const StaticBuildingBatch& batch,
                                          const ShadowCascadeCull& cull,
                                          const DetailView& detail,
                                          float blur_reach) {
  m_static_shadow_indices.clear();
  m_static_shadow_draws.clear();
  m_static_shadow_triangles = 0;
  for (const StaticBatchDraw& draw : batch.draws()) {
    auto const first = static_cast<std::uint32_t>(m_static_shadow_indices.size());
    float largest_scale = 0.0F;
    for (std::uint32_t index = draw.first; index < draw.first + draw.count; ++index) {
      const StaticBatchBounds& bounds = batch.bounds()[index];

      if (!batch.instances()[index].is_ghost() &&
          bounds.radius >= cull.min_caster_radius &&
          cull.accepts(bounds.center, bounds.radius)) {
        // A building nobody can see still shades the street beside it. It is
        // dropped only when everything its shadow could fall on is hidden too.
        if (batch.shadow_hidden(
                index, m_shadow_light_direction, blur_reach, cull.ground_height)) {
          ++m_last_playback_stats.shadow_static_hidden;
          continue;
        }
        m_static_shadow_indices.push_back(index);
        largest_scale = std::max(largest_scale, bounds.scale);
      }
    }
    auto const count =
        static_cast<std::uint32_t>(m_static_shadow_indices.size()) - first;
    if (count == 0U) {
      continue;
    }
    const DetailLevels& levels = draw.mesh->levels;
    const DetailLevel& level =
        levels[levels.within(detail.allowed_error({}, 0.0F, largest_scale))];
    m_static_shadow_triangles += std::size_t{level.index_count / 3U} * count;
    if (!m_static_shadow_draws.empty() &&
        m_static_shadow_draws.back().mesh == draw.mesh &&
        m_static_shadow_draws.back().level.first_index == level.first_index) {
      m_static_shadow_draws.back().count += count;
    } else {
      m_static_shadow_draws.push_back(StaticBatchDraw{
          .mesh = draw.mesh, .level = level, .first = first, .count = count});
    }
  }
}

// Compute the content key only for layers that can actually be reused.
// The camera can reorder equal casters without changing their shadow.
auto Backend::static_batch_shadow_signature(const StaticBuildingBatch& batch) const
    -> std::uint64_t {
  std::uint64_t signature = 0;
  for (const StaticBatchDraw& draw : m_static_shadow_draws) {
    const auto mesh_key = mix_shadow_signature(draw.mesh->id, draw.level.first_index);
    for (std::size_t i = draw.first; i < draw.first + draw.count; ++i) {
      const auto& instance = batch.instances()[m_static_shadow_indices[i]];
      auto building = mesh_key;
      for (const float* column :
           {instance.model_col0, instance.model_col1, instance.model_col2}) {
        for (int component = 0; component < 4; ++component) {
          building = mix_shadow_signature(building, float_bits(column[component]));
        }
      }
      signature += building;
    }
  }
  return mix_shadow_signature(signature, m_static_shadow_indices.size());
}

auto Backend::draw_collected_static_batch_shadow(const StaticBuildingBatch& batch)
    -> bool {
  if (m_static_shadow_indices.empty()) {
    return true;
  }
  m_static_shadow_instances.clear();
  m_static_shadow_instances.reserve(m_static_shadow_indices.size());
  for (const auto index : m_static_shadow_indices) {
    m_static_shadow_instances.push_back(shadow_transform(batch.instances()[index]));
  }
  const auto place = m_frame_stream.write(m_static_shadow_instances.data(),
                                          m_static_shadow_instances.size() *
                                              sizeof(BuildingShadowInstance));
  if (!place) {
    return false;
  }
  bool complete = true;
  for (const StaticBatchDraw& draw : m_static_shadow_draws) {
    if (!m_mesh_instancing_pipeline->draw_merged(
            *draw.mesh,
            place.after(std::size_t{draw.first} * sizeof(BuildingShadowInstance)),
            draw.count,
            draw.level,
            BackendPipelines::MeshInstancingPipeline::BuildingPass::Shadow)) {
      complete = false;
      continue;
    }
    m_last_playback_stats.shadow_static_instanced_draws += 1;
    m_last_playback_stats.shadow_static_instanced_instances += draw.count;
  }
  return complete;
}

} // namespace Render::GL
