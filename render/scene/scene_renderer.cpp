#include "render/scene/scene_renderer.h"

#include <QDebug>
#include <qglobal.h>
#include <qvectornd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <numbers>
#include <optional>
#include <string>
#include <thread>
#include <unordered_set>
#include <utility>

#include "animation/bpat/bpat_registry.h"
#include "game/core/component.h"
#include "game/core/world.h"
#include "game/map/render_visibility_rules.h"
#include "game/map/terrain_service.h"
#include "game/map/visibility_service.h"
#include "game/systems/combat_rules.h"
#include "game/systems/nation_registry.h"
#include "game/systems/owner_registry.h"
#include "game/systems/troop_profile_service.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_catalog.h"
#include "game/units/troop_config.h"
#include "game/visuals/team_colors.h"
#include "render/backend/render_backend_factory.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/combat_animation_diagnostics.h"
#include "render/creature/elephant/dimensions.h"
#include "render/creature/elephant/elephant_renderer_base.h"
#include "render/creature/horse/dimensions.h"
#include "render/creature/horse/horse_renderer_base.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "render/creature/humanoid/runtime/frame_control.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/runtime_stats.h"
#include "render/creature/pose_intent.h"
#include "render/creature/quadruped/render_stats.h"
#include "render/creature/rigged_mesh_registry.h"
#include "render/creature/runtime_bake_guard.h"
#include "render/entity/building_render_common.h"
#include "render/entity/registry.h"
#include "render/entity/selection_ring_layout.h"
#include "render/equipment/equipment_registry.h"
#include "render/equipment/render_archetype_registry.h"
#include "render/frame/decoration_gpu.h"
#include "render/frame/draw_queue.h"
#include "render/frame/draw_resources.h"
#include "render/frame/effects_submitter.h"
#include "render/frame/graphics_settings.h"
#include "render/frame/material_classification.h"
#include "render/frame/pass/frame_context.h"
#include "render/frame/pass/frame_pass_runner.h"
#include "render/frame/pipeline/lod_selector.h"
#include "render/frame/primitive_batch.h"
#include "render/frame/submitter.h"
#include "render/frame/world_chunk.h"
#include "render/geom/mode_indicator.h"
#include "render/geom/primitives.h"
#include "render/ground/visibility_texture_helper.h"
#include "render/profiling/frame_profile.h"
#include "render/scene/battle_render_optimizer.h"
#include "render/scene/construction_preview_pass.h"
#include "render/scene/primitive_flush_pass.h"
#include "render/scene/template_prewarm_catalog.h"
#include "render/scene/template_recorder.h"
#include "scene/camera.h"

namespace Render::GL {

namespace {
constexpr uint32_t k_animation_cache_cleanup_mask = 0x3F;
constexpr uint32_t k_animation_cache_max_age = 240;

} // namespace

Renderer::Renderer(ShaderQuality quality)
    : m_shader_quality(quality)
    , m_effects_submitter(std::make_unique<EffectsSubmitter>()) {
  m_active_queue = &m_queues[m_fill_queue_index];

  constexpr std::uint64_t k_default_creature_budget_mb = 768U;
  std::uint64_t budget_mb = k_default_creature_budget_mb;
  if (const QByteArray override_mb = qgetenv("SOI_CREATURE_CACHE_BUDGET_MB");
      !override_mb.isEmpty()) {
    bool parsed = false;
    const auto value = override_mb.toULongLong(&parsed);
    if (parsed) {
      budget_mb = value;
    }
  }
  m_rigged_mesh_cache.set_residency_budget_bytes(budget_mb * 1024U * 1024U);
  build_world_frame_passes(*this, m_frame_passes, m_world_passes);
}

void Renderer::render_frame(const WorldFrameSources& sources) {
  m_frame_sources = &sources;
  begin_frame();
  Render::Pass::FrameContext ctx;
  ctx.renderer = this;
  ctx.world = sources.world;
  m_frame_passes.execute(ctx);
  end_frame();
  m_frame_sources = nullptr;
}

void Renderer::run_frame_source_terrain() {
  if (m_frame_sources != nullptr && m_frame_sources->terrain) {
    m_frame_sources->terrain(*this);
  }
}

void Renderer::run_frame_source_overlays() {
  if (m_frame_sources != nullptr && m_frame_sources->overlays) {
    m_frame_sources->overlays(*this);
  }
}

Renderer::~Renderer() {
  shutdown();
}

void Renderer::set_world_render_mode(WorldRenderMode mode) {
  if (m_view.world_render_mode() == mode) {
    return;
  }
  m_view.set_world_render_mode(mode);
  if (m_backend) {
    m_backend->set_world_render_mode(mode);
  }
}

auto Renderer::visibility_mode_config() const -> VisibilityModeConfig {
  switch (m_view.world_render_mode()) {
  case WorldRenderMode::Rts:
    return {.filter_non_local_units = true, .filter_static_world = true};
  case WorldRenderMode::Rpg:
    return {.filter_non_local_units = true, .filter_static_world = false};
  }
  return {};
}

auto Renderer::non_local_unit_visibility_filter_enabled() const -> bool {
  return visibility_mode_config().filter_non_local_units;
}

auto Renderer::static_world_visibility_filter_enabled() const -> bool {
  return visibility_mode_config().filter_static_world;
}

auto Renderer::visibility_mask() -> const TerrainSurfaceCmd::VisibilityResources& {
  if (!static_world_visibility_filter_enabled() ||
      m_frame_visibility_snapshot == nullptr ||
      !m_frame_visibility_snapshot->initialized) {
    m_visibility_mask_resources = {};
    return m_visibility_mask_resources;
  }
  if (!m_visibility_mask_helper) {
    m_visibility_mask_helper = std::make_unique<Ground::VisibilityTextureHelper>();
  }

  m_visibility_mask_resources = m_visibility_mask_helper->update(
      *m_frame_visibility_snapshot, m_frame_visibility_snapshot->tile_size);
  return m_visibility_mask_resources;
}

auto Renderer::initialize() -> bool {
  set_forbids_runtime_bake(false);
  m_prewarmed_graphics_generation = Render::GraphicsSettings::instance().generation();
  if (!m_backend) {
    m_backend = RenderBackendFactory::create(m_shader_quality);
  }
  if (!m_backend->initialize()) {
    qCritical() << "Renderer::initialize() - backend initialization failed;"
                   " rendering is disabled.";
    return false;
  }
  m_rigged_mesh_cache.set_palette_blocks_enabled(has_gpu_backend());
  m_backend->set_world_render_mode(m_view.world_render_mode());
  m_entity_registry = std::make_unique<EntityRendererRegistry>();
  m_quadruped_runtime_scope.emplace(m_quadruped_runtime);
  register_built_in_entity_renderers(*m_entity_registry);
  register_built_in_equipment();
  (void)RenderArchetypeRegistry::instance().warm_all();

  const std::string creature_asset_directory =
      find_baked_mesh_directory("assets/creatures").string();
  const std::size_t loaded_bpat =
      Render::Creature::Bpat::BpatRegistry::instance().load_all(
          creature_asset_directory);
  if (loaded_bpat != Render::Creature::Bpat::k_species_count) {
    qWarning() << "Renderer: loaded" << loaded_bpat << "of"
               << Render::Creature::Bpat::k_species_count << "BPAT creature assets:"
               << QString::fromStdString(std::string(
                      Render::Creature::Bpat::BpatRegistry::instance().last_error()));
  }
  (void)Render::Creature::Rigged::RiggedMeshRegistry::instance().load_all(
      creature_asset_directory);
  m_unit_cylinder_mesh = get_unit_cylinder();
  return true;
}

void Renderer::set_forbids_runtime_bake(bool forbidden) {
  const bool owned_barrier = m_forbids_runtime_bake;
  m_forbids_runtime_bake = forbidden;
  if (forbidden || owned_barrier) {
    Render::Creature::set_runtime_bake_forbidden(forbidden);
  }
}

void Renderer::allow_bakes_after_preset_change() {
  const std::uint32_t generation = Render::GraphicsSettings::instance().generation();
  if (generation == m_prewarmed_graphics_generation) {
    return;
  }
  m_prewarmed_graphics_generation = generation;
  if (!m_forbids_runtime_bake && !m_async_prewarm.current()) {
    return;
  }

  cancel_async_template_prewarm();
  set_forbids_runtime_bake(false);
  qInfo() << "Renderer: graphics preset changed mid-match; baking missing unit "
             "templates on demand";
}

void Renderer::shutdown() {
  m_completed_muster.reset();
  cancel_async_template_prewarm();
  set_forbids_runtime_bake(false);
  m_unit_cylinder_mesh = nullptr;
  m_rigged_mesh_cache.set_palette_blocks_enabled(false);
  m_backend.reset();
}

void Renderer::begin_frame() {
  auto& profile = Render::Profiling::global_profile();
  if (!profile.frame_open) {
    profile.begin_frame();
  }
  Render::Profiling::CombatAnimationDiagnostics::instance().begin_frame(
      profile.frame_index);
  Render::Profiling::PhaseScope const collect_scope(
      &profile, Render::Profiling::Phase::Collection);

  m_humanoid_runtime.begin_frame();
  m_humanoid_runtime.reset_stats();
  m_quadruped_runtime.reset();
  m_rigged_mesh_cache.begin_frame();

  m_visibility_budget.reset_frame();
  m_layout_indicator_count = 0;
  m_battle_optimizer.begin_frame();
  prune_animation_time_cache(m_battle_optimizer.frame_counter());

  m_active_queue = &m_queues[m_fill_queue_index];
  m_active_queue->clear();
  // Behind the loading screen everything on the map is drawn, wherever it is. All that
  // has to be made, sent or compiled for it is done before the player sees a frame.
  const bool draw_everything = m_loading_overlay_active && has_gpu_backend();
  if (draw_everything || has_cold_programs()) {
    m_active_queue->enable_loading_draws();
  }
  m_active_queue->reserve_for_frame();
  m_static_buildings.begin_frame();
  m_building_focal_length_px = 0.0F;

  if (m_camera != nullptr) {
    m_view_proj = m_camera->get_view_projection_matrix();
    refresh_billboard_basis();
  }
  m_frame_visibility_snapshot = m_world_view.has_visibility()
                                    ? m_world_view.visibility()->snapshot_ptr()
                                    : nullptr;
  m_submission_visibility.reset(draw_everything ? nullptr : m_camera,
                                draw_everything ? nullptr
                                                : m_frame_visibility_snapshot.get());

  if (m_backend) {
    m_backend->begin_frame();
  }

  allow_bakes_after_preset_change();
  process_async_template_prewarm();
  m_rigged_mesh_cache.upload_pending_skin_ubos();
}

void Renderer::end_frame() {
  if (m_paused.load()) {
    Render::Profiling::global_profile().end_frame();
    return;
  }
  if (m_backend && (m_camera != nullptr)) {
    auto& profile = Render::Profiling::global_profile();
    std::swap(m_fill_queue_index, m_render_queue_index);
    DrawQueue& render_queue = m_queues[m_render_queue_index];
    {
      Render::Profiling::PhaseScope const sort_scope(&profile,
                                                     Render::Profiling::Phase::Sort);
      static const bool hide_occluded_buildings =
          qEnvironmentVariable("SOI_BUILDING_OCCLUSION") != QStringLiteral("0");
      const OcclusionEye eye{.position = m_camera->get_position(),
                             .forward = m_camera->get_forward_vector(),
                             .near_plane = m_camera->get_near()};
      m_static_buildings.finish_frame(
          DetailView::from_eye(eye.position,
                               frame_screen_metrics().focal_length_px,
                               GraphicsSettings::instance().profile().detail_error_px),
          hide_occluded_buildings ? &eye : nullptr);
      render_queue.set_static_batch(&m_static_buildings);
      render_queue.sort_for_batching(eye.forward);
    }
    profile.draw_calls = static_cast<std::uint64_t>(render_queue.size());
    static_assert(Render::GL::k_draw_cmd_type_count <=
                      Render::Profiling::FrameProfile::k_draw_cmd_slots,
                  "FrameProfile::draw_cmd_counts is too small for DrawCmd");
    const auto& type_counts = render_queue.type_counts();
    for (std::size_t i = 0; i < type_counts.size(); ++i) {
      profile.draw_cmd_counts[i] = type_counts[i];
    }
    const auto& prepared = render_queue.prepared_batches();
    profile.prepared_batches = static_cast<std::uint64_t>(prepared.size());
    profile.instanced_batches = static_cast<std::uint64_t>(
        std::count_if(prepared.begin(), prepared.end(), [](const auto& batch) {
          return batch.is_instanced();
        }));
    m_backend->set_animation_time(m_accumulated_time);
    m_backend->set_lens_focus(m_submission_visibility.lens_gap().focus_chest());
    {
      Render::Profiling::PhaseScope const play_scope(
          &profile, Render::Profiling::Phase::Playback);

      m_backend->execute(render_queue, *m_camera);
    }
    if (const PlaybackStats* playback = m_backend->playback_stats();
        playback != nullptr) {
      const PlaybackStats& stats = *playback;
      profile.gpu_shadow_ms = stats.gpu_shadow_ms;
      profile.gpu_color_ms = stats.gpu_color_ms;
      profile.gpu_wait_ms = stats.gpu_wait_ms;
      profile.gpu_post_ms = stats.gpu_post_ms;
      profile.gpu_submission_frame = stats.gpu_submission_frame;
      profile.gpu_sample_frame = stats.gpu_sample_frame;
      profile.rpg_view = world_render_mode() == WorldRenderMode::Rpg;
      profile.rigged_commands = static_cast<std::uint64_t>(stats.rigged_commands);
      profile.rigged_instanced_draws =
          static_cast<std::uint64_t>(stats.rigged_instanced_draws);
      profile.rigged_instanced_instances =
          static_cast<std::uint64_t>(stats.rigged_instanced_instances);
      profile.shadow_static_cache_hits =
          static_cast<std::uint64_t>(stats.shadow_static_cache_hits);
      profile.shadow_rigged_casters_dropped =
          static_cast<std::uint64_t>(stats.shadow_rigged_casters_dropped);
      profile.shadow_static_cache_misses =
          static_cast<std::uint64_t>(stats.shadow_static_cache_misses);
      profile.shadow_static_cache_bypasses =
          static_cast<std::uint64_t>(stats.shadow_static_cache_bypasses);
      profile.triangles_by_type = stats.triangles_by_type;
      profile.triangles = 0;
      profile.instances = 0;
      for (std::size_t i = 0; i < stats.triangles_by_type.size(); ++i) {
        profile.triangles += stats.triangles_by_type[i];
        profile.instances += stats.instances_by_type[i];
      }
    }
    constexpr double k_frame_budget_ms = 16.67;
    profile.budget_headroom_ms =
        k_frame_budget_ms - static_cast<double>(profile.total_us()) / 1000.0;
    profile.finish_frame_sample();
  }
  Render::Profiling::global_profile().end_frame();
}

void Renderer::set_camera(Camera* camera) {
  m_camera = camera;
  m_building_focal_length_px = 0.0F;
  m_submission_visibility.reset(m_camera, m_frame_visibility_snapshot.get());
}

auto Renderer::render_software_preview(int width, int height) -> QImage {
  if (m_camera == nullptr || width <= 0 || height <= 0) {
    return {};
  }
  DrawQueue const& queue = m_queues[m_render_queue_index];
  return RenderBackendFactory::render_software_image(queue, *m_camera, width, height);
}

void Renderer::set_clear_color(float r, float g, float b, float a) {
  if (m_backend) {
    m_backend->set_clear_color(r, g, b, a);
  }
}

void Renderer::set_viewport(int width, int height) {
  m_viewport_width = width;
  m_viewport_height = height;
  m_building_focal_length_px = 0.0F;
  if (m_backend) {
    m_backend->set_viewport(width, height);
  }
  if ((m_camera != nullptr) && height > 0) {
    float const aspect = float(width) / float(height);
    m_camera->set_perspective(
        m_camera->get_fov(), aspect, m_camera->get_near(), m_camera->get_far());
  }
}

void Renderer::clear_missing_body_warnings() {
  const std::lock_guard<std::mutex> lock(m_missing_body_warning_mutex);
  m_missing_body_warnings.clear();
}

auto Renderer::note_missing_body_warning(const std::string& key) -> bool {
  const std::lock_guard<std::mutex> lock(m_missing_body_warning_mutex);
  if (m_missing_body_warnings.size() >= k_max_missing_body_warnings) {

    return false;
  }
  return m_missing_body_warnings.emplace(key).second;
}

auto Renderer::resolve_animation_time(Engine::Core::EntityID entity_id,
                                      bool update,
                                      float current_time,
                                      uint32_t frame) -> float {
  if (entity_id == 0U) {
    return current_time;
  }

  auto& entry = m_animation_time_cache[entity_id];
  if (update || entry.last_frame == 0U) {
    entry.time = current_time;
  }
  entry.last_frame = frame;
  return entry.time;
}

void Renderer::prune_animation_time_cache(uint32_t frame) {
  if ((frame & k_animation_cache_cleanup_mask) != 0U) {
    return;
  }

  for (auto it = m_animation_time_cache.begin(); it != m_animation_time_cache.end();) {
    if (frame - it->second.last_frame > k_animation_cache_max_age) {
      it = m_animation_time_cache.erase(it);
    } else {
      ++it;
    }
  }
}

void Renderer::mesh(Mesh* mesh,
                    const QMatrix4x4& model,
                    const QVector3D& color,
                    Texture* texture,
                    float alpha,
                    int material_id) {
  if (mesh == nullptr) {
    return;
  }

  float const effective_alpha = submitted_alpha(alpha);

  if (mesh == m_unit_cylinder_mesh && (texture == nullptr) &&
      (m_current_shader == nullptr) && m_ghost_coverage <= 0.0F) {
    QVector3D start;
    QVector3D end;
    float radius = 0.0F;
    if (detail::decompose_unit_cylinder(model, start, end, radius)) {
      cylinder(start, end, radius, color, effective_alpha);
      return;
    }
  }
  MeshCmd cmd;
  cmd.mesh = mesh;
  cmd.texture = texture;
  cmd.model = model;
  cmd.color = color;
  cmd.alpha = effective_alpha;
  cmd.material_id = resolve_material_id(material_id, color);
  cmd.shader = m_current_shader;
  if (m_active_queue != nullptr) {
    m_active_queue->submit(std::move(cmd));
  }
}

void Renderer::banner(Mesh* mesh,
                      const QMatrix4x4& model,
                      const QVector3D& color,
                      const QVector3D& trim_color,
                      Texture* texture,
                      float alpha,
                      int material_id) {
  if (mesh == nullptr) {
    return;
  }

  MeshCmd cmd;
  cmd.mesh = mesh;
  cmd.texture = texture;
  cmd.model = model;
  cmd.color = color;
  cmd.trim_color = trim_color;
  cmd.has_trim_color = true;
  cmd.alpha = submitted_alpha(alpha);
  cmd.material_id = resolve_material_id(material_id, color);
  cmd.shader = m_current_shader;
  if (m_active_queue != nullptr) {
    m_active_queue->submit(std::move(cmd));
  }
}

void Renderer::part(Mesh* mesh,
                    Material* material,
                    const QMatrix4x4& model,
                    const QVector3D& color,
                    Texture* texture,
                    float alpha,
                    int material_id) {
  if (mesh == nullptr) {
    return;
  }
  if (material == nullptr) {

    this->mesh(mesh, model, color, texture, alpha, material_id);
    return;
  }
  float const effective_alpha = submitted_alpha(alpha);
  DrawPartCmd cmd;
  cmd.mesh = mesh;
  cmd.material = material;
  cmd.world = model;
  cmd.color = color;
  cmd.alpha = effective_alpha;
  cmd.texture = texture;
  cmd.material_id = resolve_material_id(material_id, color);
  if (m_active_queue != nullptr) {
    m_active_queue->submit(std::move(cmd));
  }
}

auto Renderer::stands_before_the_lens(const RenderInstance& instance) const -> bool {
  if (instance.archetype == nullptr || instance.archetype->merged_full == nullptr) {
    return false;
  }
  const auto& mesh = *instance.archetype->merged_full;
  return m_submission_visibility.lens_gap().crosses(
      instance.world.map(mesh.bounds_center),
      mesh.bounds_radius * max_axis_scale(instance.world));
}

void Renderer::render_instance(const RenderInstance& instance) {

  // The see-through program at full coverage opens only along the lens line.
  constexpr float k_opens_for_the_lens = 1.0F;
  const float coverage = m_ghost_coverage > 0.0F ? m_ghost_coverage
                         : instance.alpha_multiplier < 1.0F
                             ? std::max(instance.alpha_multiplier, 0.0F)
                         : stands_before_the_lens(instance) ? k_opens_for_the_lens
                                                            : 0.0F;
  if (instance.archetype != nullptr && instance.archetype->merged_full != nullptr &&
      instance.archetype->merged_minimal != nullptr && m_camera != nullptr &&
      Render::GraphicsSettings::instance().quality() == Render::GraphicsQuality::Low) {
    // Test the nearest surface rather than just the pivot. Walking up to a
    // large wall or a gate must bring back its trim before it fills the view.
    const auto& full = *instance.archetype->merged_full;
    const float scale = max_axis_scale(instance.world);
    const float closest =
        (instance.world.map(full.bounds_center) - m_camera->get_position()).length() -
        scale * full.bounds_radius;
    constexpr float k_distant_pixels_per_meter = 12.0F;
    if (m_building_focal_length_px <= 0.0F) {
      m_building_focal_length_px = frame_screen_metrics().focal_length_px;
    }
    if (m_building_focal_length_px > 0.0F && closest > 24.0F &&
        m_building_focal_length_px * scale < k_distant_pixels_per_meter * closest) {
      auto distant = instance;
      distant.lod = RenderArchetypeLod::Minimal;
      if (m_static_buildings.place(distant, coverage)) {
        return;
      }
    }
  }
  if (!m_static_buildings.place(instance, coverage)) {
    submit_render_instance(*this, instance);
  }
}

auto Renderer::submitted_alpha(float alpha) const -> float {
  float const effective = alpha * m_alpha_override;
  if (m_ghost_coverage <= 0.0F) {
    return effective;
  }
  if (effective >= k_opaque_threshold) {
    return 1.0F + std::clamp(m_ghost_coverage, 0.05F, 0.95F);
  }
  return effective * m_ghost_coverage;
}

void Renderer::cylinder(const QVector3D& start,
                        const QVector3D& end,
                        float radius,
                        const QVector3D& color,
                        float alpha) {

  float const effective_alpha = m_ghost_coverage > 0.0F
                                    ? alpha * m_alpha_override * m_ghost_coverage
                                    : alpha * m_alpha_override;
  CylinderCmd cmd;
  cmd.start = start;
  cmd.end = end;
  cmd.radius = radius;
  cmd.color = color;
  cmd.alpha = effective_alpha;
  if (m_active_queue != nullptr) {
    m_active_queue->submit(std::move(cmd));
  }
}

void Renderer::fog_batch(const FogInstanceData* instances,
                         std::size_t count,
                         const FogMaskResources& mask) {
  if ((instances == nullptr) || count == 0 || (m_active_queue == nullptr)) {
    return;
  }
  FogBatchCmd cmd;
  cmd.instances = instances;
  cmd.count = count;
  cmd.mask = mask;
  m_active_queue->submit(std::move(cmd));
}

void Renderer::fog_batch(const InstanceBlock* instance_block,
                         std::size_t count,
                         const FogMaskResources& mask) {
  if ((instance_block == nullptr) || count == 0 || (m_active_queue == nullptr)) {
    return;
  }
  FogBatchCmd cmd;
  cmd.instance_block = instance_block;
  cmd.count = count;
  cmd.mask = mask;
  m_active_queue->submit(std::move(cmd));
}

void Renderer::rain_batch(const RainBatchParams& params) {
  if (m_active_queue == nullptr || params.density <= 0.0F) {
    return;
  }
  RainBatchCmd cmd;
  cmd.params = params;
  cmd.params.time = m_accumulated_time;
  m_active_queue->submit(std::move(cmd));
}

void Renderer::terrain_surface(const TerrainSurfaceCmd& cmd) {
  if ((cmd.mesh == nullptr) || (m_active_queue == nullptr)) {
    return;
  }
  m_active_queue->submit(cmd);
}

void Renderer::terrain_feature(const TerrainFeatureCmd& cmd) {
  if ((cmd.mesh == nullptr) || (m_active_queue == nullptr)) {
    return;
  }
  const QVector3D world_center = cmd.model.map(cmd.mesh->bounds_center());
  const QVector3D scale_x(cmd.model(0, 0), cmd.model(1, 0), cmd.model(2, 0));
  const QVector3D scale_y(cmd.model(0, 1), cmd.model(1, 1), cmd.model(2, 1));
  const QVector3D scale_z(cmd.model(0, 2), cmd.model(1, 2), cmd.model(2, 2));
  const float max_scale =
      std::max({scale_x.length(), scale_y.length(), scale_z.length()});
  if (!m_submission_visibility.accepts_sphere(world_center,
                                              cmd.mesh->bounds_radius() * max_scale,
                                              SubmissionFogMode::Ignore)) {
    return;
  }
  TerrainFeatureCmd submitted = cmd;
  submitted.alpha *= m_alpha_override;
  m_active_queue->submit(std::move(submitted));
}

void Renderer::vessel_wake(const VesselWake& wake) {
  if (m_active_queue != nullptr) {
    m_active_queue->submit_wake(wake);
  }
}

void Renderer::local_light(const Render::LocalLight& light) {
  if (m_active_queue == nullptr || light.intensity <= 0.0F || light.radius <= 0.0F) {
    return;
  }
  m_active_queue->submit_local_light(light);
}

void Renderer::request_scatter_sample(TerrainScatterCmd::Species species) {
  if (m_loading_overlay_active && m_active_queue != nullptr) {
    m_active_queue->request_scatter_sample(species, visibility_mask());
  }
}

void Renderer::terrain_scatter(const TerrainScatterCmd& cmd) {
  if ((cmd.instances == nullptr) || cmd.instance_count == 0 ||
      (m_active_queue == nullptr)) {
    return;
  }
  TerrainScatterCmd submitted = cmd;
  switch (submitted.species) {
  case TerrainScatterCmd::Species::Grass:
    submitted.grass.time = m_accumulated_time;
    break;
  case TerrainScatterCmd::Species::Plant:
  case TerrainScatterCmd::Species::Pine:
  case TerrainScatterCmd::Species::Olive:
  case TerrainScatterCmd::Species::Cypress:
  case TerrainScatterCmd::Species::Palm:
    submitted.foliage.time = m_accumulated_time;
    break;
  case TerrainScatterCmd::Species::FireCamp:
    submitted.firecamp.time = m_accumulated_time;
    break;
  case TerrainScatterCmd::Species::Stone:
  case TerrainScatterCmd::Species::Tent:
  case TerrainScatterCmd::Species::SupplyCart:
  case TerrainScatterCmd::Species::WeaponRack:
  case TerrainScatterCmd::Species::Ruins:
  case TerrainScatterCmd::Species::DeadTree:
  case TerrainScatterCmd::Species::IronOre:
  case TerrainScatterCmd::Species::MagicShrine:
  case TerrainScatterCmd::Species::AbandonedHome:
  case TerrainScatterCmd::Species::Statue:
  case TerrainScatterCmd::Species::CursedGoldVein:
  case TerrainScatterCmd::Species::Graves:
  case TerrainScatterCmd::Species::Mausoleum:
    break;
  }
  m_active_queue->submit(std::move(submitted));
}

void Renderer::ground_marker(const GroundMarkerCmd& marker) {
  if (m_active_queue == nullptr || marker.outer_radius <= 0.0F) {
    return;
  }
  GroundMarkerCmd cmd = marker;
  cmd.alpha *= m_alpha_override;
  cmd.height = m_terrain_height_resources;
  m_active_queue->submit(std::move(cmd));
}

void Renderer::grid(const QMatrix4x4& model,
                    const QVector3D& color,
                    float cell_size,
                    float thickness,
                    float extent) {
  GridCmd cmd;
  cmd.model = model;
  cmd.mvp = m_view_proj * model;
  cmd.color = color;
  cmd.cell_size = cell_size;
  cmd.thickness = thickness;
  cmd.extent = extent;
  if (m_active_queue != nullptr) {
    m_active_queue->submit(std::move(cmd));
  }
}

void Renderer::selection_smoke(const QMatrix4x4& model,
                               const QVector3D& color,
                               float base_alpha) {
  SelectionSmokeCmd cmd;
  cmd.model = model;
  cmd.color = color;
  cmd.base_alpha = base_alpha;
  if (m_active_queue != nullptr) {
    m_active_queue->submit(std::move(cmd));
  }
}

void Renderer::mode_indicator(const QMatrix4x4& model,
                              int mode_type,
                              const QVector3D& color,
                              float alpha) {
  ModeIndicatorCmd cmd;
  cmd.model = model;
  cmd.mode_type = mode_type;
  cmd.color = color;
  cmd.alpha = alpha;
  if (m_active_queue != nullptr) {
    m_active_queue->submit(std::move(cmd));
  }
}

void Renderer::rigged(const RiggedCreatureCmd& cmd) {
  if (m_active_queue == nullptr || cmd.mesh == nullptr) {
    return;
  }
  RiggedCreatureCmd submitted = cmd;
  submitted.alpha *= m_alpha_override;
  m_active_queue->submit(std::move(submitted));
}

void Renderer::rigged(RiggedCreatureCmd&& cmd) {
  if (m_active_queue == nullptr || cmd.mesh == nullptr) {
    return;
  }
  cmd.alpha *= m_alpha_override;
  m_active_queue->submit(std::move(cmd));
}

auto Renderer::last_playback_stats() const noexcept -> PlaybackStats {
  const PlaybackStats* stats = m_backend ? m_backend->playback_stats() : nullptr;
  return stats != nullptr ? *stats : PlaybackStats{};
}

} // namespace Render::GL
