#pragma once

#include <QImage>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "game/core/component_presentation.h"
#include "game/systems/unit_activity.h"
#include "render/cache/static_building_batch.h"
#include "render/cache/static_mesh_pack.h"
#include "render/creature/gpu/rigged_mesh_cache.h"
#include "render/creature/humanoid/runtime/runtime_context.h"
#include "render/creature/pipeline/creature_render_graph.h"
#include "render/creature/pipeline/creature_submission_context.h"
#include "render/creature/pipeline/deferred_poses.h"
#include "render/creature/quadruped/runtime_context.h"
#include "render/entity/farm_activity.h"
#include "render/entity/home_activity.h"
#include "render/entity/registry.h"
#include "render/frame/draw_queue.h"
#include "render/frame/draw_resources.h"
#include "render/frame/frame_budget.h"
#include "render/frame/frame_submitter.h"
#include "render/frame/i_render_backend.h"
#include "render/frame/mist_volume.h"
#include "render/frame/pass/frame_pass_runner.h"
#include "render/frame/pipeline/screen_metrics.h"
#include "render/frame/playback_stats.h"
#include "render/frame/render_view_state.h"
#include "render/frame/submission_visibility.h"
#include "render/frame/submitter.h"
#include "render/frame/visibility_budget.h"
#include "render/frame/world_render_mode.h"
#include "render/frame/world_view.h"
#include "render/geom/mesh.h"
#include "render/ground/building_ground.h"
#include "render/scene/async_template_prewarm.h"
#include "render/scene/battle_render_optimizer.h"
#include "render/scene/prepare_worker_pool.h"
#include "render/scene/template_prewarm_catalog.h"
#include "render/scene/unit_render_cache.h"
#include "render/scene/world_frame.h"
#include "scene/camera.h"
#include "scene/environment_lighting.h"

namespace Engine::Core {
class World;
class Entity;
class TransformComponent;
class UnitComponent;
using EntityID = std::uint64_t;
} // namespace Engine::Core

namespace Game::Map {
class VisibilityService;
}

namespace Render::Profiling {
struct FrameProfile;
}

namespace Render::Creature::Pipeline {
struct CreaturePreparationResult;
struct SubmitStats;
} // namespace Render::Creature::Pipeline

namespace Render::GL {
class EntityRendererRegistry;
}

namespace Render::Ground {
class VisibilityTextureHelper;
}

namespace Game::Systems {
class ArrowSystem;
}

namespace Render::GL {

class EffectsSubmitter;
struct UnitRenderEntry;
struct RenderEntry;
struct UnitSubmitContext;
struct UnitDrawPlan;

class Renderer : public FrameSubmitter {
public:
  using WorldRenderMode = Render::GL::WorldRenderMode;

  explicit Renderer(ShaderQuality quality = ShaderQuality::Full);
  ~Renderer() override;

  auto initialize() -> bool;
  void shutdown();

  void begin_frame();
  void end_frame();
  void set_viewport(int width, int height);
  void set_loading_overlay_active(bool active) { m_loading_overlay_active = active; }
  [[nodiscard]] auto has_pending_template_prewarm() const -> bool {
    return m_async_prewarm.current() != nullptr;
  }
  // Whether a program is left that nothing was drawn with yet. The first draw can
  // take a driver more than a second.
  [[nodiscard]] auto has_cold_programs() const -> bool {
    return m_backend && m_backend->has_cold_programs();
  }

  void set_world_view(const Render::WorldView& view) { m_world_view = view; }
  [[nodiscard]] auto world_view() const noexcept -> const Render::WorldView& override {
    return m_world_view;
  }

  void set_camera(Camera* camera);
  void set_clear_color(float r, float g, float b, float a = 1.0F);
  auto camera() const -> Camera* override { return m_camera; }
  // True when frames go to a GPU backend rather than the software rasteriser.
  [[nodiscard]] auto has_gpu_backend() const -> bool {
    return m_backend && m_backend->supports_shaders();
  }
  // The lighting the backend draws with, or null when it draws unlit.
  [[nodiscard]] auto
  backend_lighting() const noexcept -> const EnvironmentLightingState* {
    return m_backend ? m_backend->lighting_state() : nullptr;
  }

  // Upload CPU data ahead of the frame that first draws it. Each returns false
  // while an upload is still pending; without a GPU backend they do nothing.
  auto prewarm_meshes(const MeshSource& source) -> bool {
    return !m_backend || m_backend->prewarm_meshes(source);
  }
  auto prewarm_instance_blocks(const InstanceBlockSource& source) -> bool {
    return !m_backend || m_backend->prewarm_instance_blocks(source);
  }
  auto prewarm_rigged_meshes(const RiggedMeshSource& source) -> bool {
    return !m_backend || m_backend->prewarm_rigged_meshes(source);
  }
  auto prewarm_static_meshes(
      std::span<const std::shared_ptr<const MergedBuildingMesh>> meshes) -> bool {
    return !m_backend || m_backend->prewarm_static_meshes(meshes);
  }

  void update_animation_time(float delta_time) {
    m_accumulated_time += delta_time;
    m_last_frame_delta = delta_time;
  }
  // Moves the clock to where the presented frame says it stands. The step is what
  // passed since the last picture, so it is right at any frame rate.
  void advance_animation_to(float seconds, float presentation_time) {
    m_last_frame_delta = std::max(0.0F, seconds - m_accumulated_time);
    m_accumulated_time = seconds;
    // The camera can bring different lights into view while the battle is paused.
    if (m_backend) {
      m_backend->set_local_light_time(presentation_time);
    }
  }
  auto get_animation_time() const -> float override { return m_accumulated_time; }

  void set_animation_time(float seconds) {
    m_accumulated_time = seconds;
    m_last_frame_delta = 0.0F;
  }

  void reset_animation_time() {
    m_accumulated_time = 0.0F;
    m_last_frame_delta = 0.0F;
    m_animation_time_cache.clear();
  }

  auto resources() const -> const DrawResources* override {
    return m_backend ? m_backend->draw_resources() : nullptr;
  }
  [[nodiscard]] auto is_ready() const -> bool {
    return m_backend && m_backend->is_ready();
  }
  [[nodiscard]] auto last_software_frame() const -> const QImage* {
    return m_backend ? m_backend->presented_frame() : nullptr;
  }
  void wait_for_graphics_card() {
    if (m_backend) {
      m_backend->wait_for_graphics_card();
    }
  }
  void frame_handed_over() {
    if (m_backend) {
      m_backend->frame_handed_over();
    }
  }

  [[nodiscard]] auto view() noexcept -> RenderViewState& { return m_view; }
  [[nodiscard]] auto view() const noexcept -> const RenderViewState& { return m_view; }

  void set_hovered_entity_id(Engine::Core::EntityID id) {
    m_view.set_hovered_entity_id(id);
  }
  void set_presented_commander_pose(
      const std::optional<Engine::Core::PresentedCommanderPose>& pose) {
    m_presented_commander = pose;
  }
  void set_local_owner_id(int owner_id) { m_view.set_local_owner_id(owner_id); }
  void set_order_marker_spectator_mode(bool enabled) {
    m_view.set_order_marker_spectator_mode(enabled);
  }
  [[nodiscard]] auto
  order_markers_visible_for_owner(int owner_id) const noexcept -> bool override {
    return m_view.order_markers_visible_for_owner(owner_id);
  }
  [[nodiscard]] auto command_marks_visible() const noexcept -> bool {
    return m_view.command_marks_visible();
  }
  void set_force_full_creature_lod(bool enabled) {
    m_view.set_force_full_creature_lod(enabled);
  }

  void set_order_marker_all_owners(bool enabled) {
    m_view.set_order_marker_all_owners(enabled);
  }
  void set_cinematic_mode(bool enabled) { m_view.set_cinematic_mode(enabled); }
  [[nodiscard]] auto cinematic_mode() const noexcept -> bool {
    return m_view.cinematic_mode();
  }
  void set_world_render_mode(WorldRenderMode mode);
  [[nodiscard]] auto world_render_mode() const -> WorldRenderMode {
    return m_view.world_render_mode();
  }

  void set_rpg_camera_focus(Engine::Core::EntityID entity_id) {
    m_view.set_rpg_camera_focus(entity_id);
  }
  [[nodiscard]] auto rpg_camera_focus() const -> Engine::Core::EntityID {
    return m_view.rpg_camera_focus();
  }
  void set_rpg_lens_detached(bool detached) { m_view.set_rpg_lens_detached(detached); }
  [[nodiscard]] auto rpg_lens_gap_applies() const noexcept -> bool {
    return m_view.rpg_lens_gap_applies();
  }
  [[nodiscard]] auto non_local_unit_visibility_filter_enabled() const -> bool;
  [[nodiscard]] auto static_world_visibility_filter_enabled() const -> bool override;
  [[nodiscard]] auto
  submission_visibility() const noexcept -> const SubmissionVisibilityPolicy& override {
    return m_submission_visibility;
  }

  [[nodiscard]] auto
  visibility_mask() -> const TerrainSurfaceCmd::VisibilityResources& override;

  void set_frame_budget(const FrameBudgetConfig& config) {
    if (m_backend) {
      m_backend->set_frame_budget(config);
    }
  }
  [[nodiscard]] auto frame_tracker() const -> const FrameTimeTracker* {
    return m_backend ? m_backend->frame_tracker() : nullptr;
  }
  [[nodiscard]] auto last_draw_command_count() const -> std::size_t {
    return m_queues[m_render_queue_index].size();
  }
  [[nodiscard]] auto last_playback_stats() const noexcept -> PlaybackStats;

  void set_selected_entities(const std::vector<Engine::Core::EntityID>& ids) {
    m_selected_ids.clear();
    m_selected_ids.insert(ids.begin(), ids.end());
  }

  auto get_mesh_cube() const -> Mesh* override {
    const DrawResources* shared = resources();
    return shared != nullptr ? shared->unit() : nullptr;
  }

  auto get_white_texture() const -> Texture* override {
    const DrawResources* shared = resources();
    return shared != nullptr ? shared->white() : nullptr;
  }

  void set_current_shader(Shader* shader) override { m_current_shader = shader; }
  auto get_current_shader() const -> Shader* override { return m_current_shader; }

  struct GridParams {
    float cell_size = 1.0F;
    float thickness = 0.06F;
    QVector3D grid_color{0.15F, 0.18F, 0.15F};
    float extent = 50.0F;
  };
  void set_grid_params(const GridParams& gp) { m_grid_params = gp; }

  void set_environment_lighting(const EnvironmentLightingState& lighting) {
    m_environment_lighting = lighting.sanitized();
    m_light_dir = m_environment_lighting.primary_direction;
    m_ambient_strength = m_environment_lighting.ambient_intensity;
    if (has_gpu_backend()) {
      m_backend->apply_environment_lighting(m_environment_lighting);
      const float haze =
          std::clamp(m_environment_lighting.fog_density * 28.0F, 0.0F, 0.72F);
      const QVector3D sky =
          (m_environment_lighting.sky_color +
           (m_environment_lighting.fog_color - m_environment_lighting.sky_color) *
               haze) *
          m_environment_lighting.exposure;
      m_backend->set_clear_color(sky.x(), sky.y(), sky.z(), 1.0F);
    }
  }
  [[nodiscard]] auto
  environment_lighting() const noexcept -> const EnvironmentLightingState& override {
    return m_environment_lighting;
  }

  void pause() { m_paused = true; }
  void resume() { m_paused = false; }
  auto is_paused() const -> bool { return m_paused; }

  void clear_entity_render_caches(bool keep_formation_assets = false) {
    clear_missing_body_warnings();
    m_unit_render_cache.clear();
    m_model_matrix_cache.clear();
    if (!keep_formation_assets || !m_completed_muster || !m_forbids_runtime_bake) {
      m_rigged_mesh_cache.clear();
      m_completed_muster.reset();
    }
    m_animation_time_cache.clear();
    if (m_backend) {
      m_backend->reset_local_lights();
    }
  }

  void set_mist_volumes(const std::vector<Render::MistVolume>& volumes) {
    if (m_backend) {
      m_backend->set_mist_volumes(volumes);
    }
  }
  void set_ground_fog(const Render::GroundFogSettings& fog) override {
    if (m_backend) {
      Render::GroundFogSettings thinned = fog;
      thinned.strength *= m_ground_fog_scale;
      m_backend->set_ground_fog(thinned);
    }
  }
  // A film can thin the valley fog a map's relief would give it.
  void set_ground_fog_scale(float scale) noexcept {
    m_ground_fog_scale = std::clamp(scale, 0.0F, 1.0F);
  }

  [[nodiscard]] auto render_software_preview(int width, int height) -> QImage;

  void mesh(Mesh* mesh,
            const QMatrix4x4& model,
            const QVector3D& color,
            Texture* texture = nullptr,
            float alpha = 1.0F,
            int material_id = 0) override;
  void banner(Mesh* mesh,
              const QMatrix4x4& model,
              const QVector3D& color,
              const QVector3D& trim_color,
              Texture* texture = nullptr,
              float alpha = 1.0F,
              int material_id = 0) override;
  void part(Mesh* mesh,
            Material* material,
            const QMatrix4x4& model,
            const QVector3D& color,
            Texture* texture = nullptr,
            float alpha = 1.0F,
            int material_id = 0) override;
  void render_instance(const RenderInstance& instance) override;
  [[nodiscard]] auto
  stands_before_the_lens(const RenderInstance& instance) const -> bool;
  void cylinder(const QVector3D& start,
                const QVector3D& end,
                float radius,
                const QVector3D& color,
                float alpha = 1.0F) override;
  void ground_marker(const GroundMarkerCmd& marker) override;

  void set_terrain_height_resources(
      const TerrainSurfaceCmd::HeightResources& height) override {
    m_terrain_height_resources = height;
  }

  void grid(const QMatrix4x4& model,
            const QVector3D& color,
            float cell_size,
            float thickness,
            float extent) override;

  void healing_beam(const QVector3D& start,
                    const QVector3D& end,
                    const QVector3D& color,
                    float progress,
                    float beam_width,
                    float intensity,
                    float time) override;
  void healer_aura(const QVector3D& position,
                   const QVector3D& color,
                   float radius,
                   float intensity,
                   float time) override;
  void hearth_smoke(const QVector3D& position,
                    const QVector3D& color,
                    float radius,
                    float intensity,
                    float time) override;
  void combat_dust(const QVector3D& position,
                   const QVector3D& color,
                   float radius,
                   float intensity,
                   float time) override;
  void building_flame(const QVector3D& position,
                      const QVector3D& color,
                      float radius,
                      float intensity,
                      float time) override;
  void burning_flame(const QVector3D& position,
                     const QVector3D& color,
                     float radius,
                     float intensity,
                     float time) override;
  void fireball(const QVector3D& position,
                const QVector3D& color,
                float radius,
                float intensity,
                float time) override;
  void stone_impact(const QVector3D& position,
                    const QVector3D& color,
                    float radius,
                    float intensity,
                    float time) override;

  void metal_spark(const QVector3D& position,
                   const QVector3D& color,
                   float radius,
                   float intensity,
                   float time,
                   const QVector3D& direction = {}) override;
  void spatter(const QVector3D& position,
               const QVector3D& color,
               float radius,
               float intensity,
               float time,
               const QVector3D& way,
               float height) override;
  void shock_ring(const QVector3D& position,
                  const QVector3D& color,
                  float radius,
                  float intensity,
                  float time) override;
  void dark_portal(const QVector3D& sill,
                   const QVector3D& along,
                   float half_width,
                   float openness,
                   float seed,
                   float time) override;
  void blade_trail(const Render::BladeSlice& slice, const QVector3D& color) override;
  void lightning(const QVector3D& from,
                 const QVector3D& struck,
                 const QVector3D& color,
                 float width,
                 float intensity,
                 int strike) override;
  void mode_indicator(const QMatrix4x4& model,
                      int mode_type,
                      const QVector3D& color,
                      float alpha = 1.0F) override;
  void rigged(const RiggedCreatureCmd& cmd) override;
  void rigged(RiggedCreatureCmd&& cmd) override;
  void terrain_surface(const TerrainSurfaceCmd& cmd) override;
  void terrain_feature(const TerrainFeatureCmd& cmd) override;
  void terrain_scatter(const TerrainScatterCmd& cmd) override;
  void request_scatter_sample(TerrainScatterCmd::Species species) override;

  void vessel_wake(const VesselWake& wake) override;
  void local_light(const Render::LocalLight& light) override;

  struct TemplatePrewarmProgress {
    enum class Phase {
      CollectingProfiles,
      BuildingCoreTemplates,
      QueueingExtendedTemplates,
      Completed,
      Cancelled
    };

    Phase phase{Phase::CollectingProfiles};
    std::size_t completed{0};
    std::size_t total{0};
  };

  using TemplatePrewarmProgressCallback =
      std::function<bool(const TemplatePrewarmProgress&)>;

  void render_frame(const WorldFrameSources& sources);

  void render_world(Engine::Core::World* world);
  void run_frame_source_terrain();
  void run_frame_source_overlays();
  void prewarm_unit_templates(Engine::Core::World* world = nullptr,
                              TemplatePrewarmProgressCallback progress_callback = {});
  void prime_building_ground(Engine::Core::World& world);

  void lock_world_for_modification() { m_world_mutex.lock(); }
  void unlock_world_for_modification() { m_world_mutex.unlock(); }

  void fog_batch(const FogInstanceData* instances,
                 std::size_t count,
                 const FogMaskResources& mask = {}) override;
  void fog_batch(const InstanceBlock* instance_block,
                 std::size_t count,
                 const FogMaskResources& mask = {}) override;
  void rain_batch(const RainBatchParams& params) override;

  void render_construction_previews_public(Engine::Core::World* world,
                                           const Game::Map::VisibilityService* vis,
                                           bool visibility_enabled) {
    render_construction_previews(world, vis, visibility_enabled && vis != nullptr);
  }

  [[nodiscard]] auto creature_submission() noexcept
      -> Render::Creature::Pipeline::CreatureSubmissionContext* override {
    return &m_creature_submission;
  }

  auto rigged_mesh_cache() noexcept -> RiggedMeshCache& { return m_rigged_mesh_cache; }

  [[nodiscard]] auto building_ground() const noexcept
      -> const Render::Ground::BuildingGroundSet& override {
    return m_building_ground;
  }

private:
  Render::Pass::FramePassRunner m_frame_passes;
  Render::Pass::FramePassRunner m_world_passes;
  const WorldFrameSources* m_frame_sources = nullptr;
  struct VisibilityModeConfig {
    bool filter_non_local_units = true;
    bool filter_static_world = true;
  };

  [[nodiscard]] auto visibility_mode_config() const -> VisibilityModeConfig;

  [[nodiscard]] auto frame_screen_metrics() const -> Render::Pipeline::ScreenMetrics;

  void show_work_done(const QVector3D& at, float progress);
  void render_construction_previews(Engine::Core::World* world,
                                    const Game::Map::VisibilityService* vis,
                                    bool visibility_enabled);

  [[nodiscard]] auto
  compute_rpg_lens_gap(Engine::Core::World& world) const -> LensGapExclusion;
  void refresh_building_ground_from(Engine::Core::World& world);

  void collect_unit_entries(Engine::Core::World& world,
                            std::span<const Engine::Core::EntityID> entity_ids,
                            bool visibility_enabled,
                            std::vector<UnitRenderEntry>& out,
                            int& visible_unit_count);

  void collect_non_unit_entries(Engine::Core::World& world,
                                std::span<const Engine::Core::EntityID> entity_ids,
                                float cull_radius,
                                bool visibility_enabled,
                                std::vector<RenderEntry>& out);

  void submit_non_unit_entry(const RenderEntry& entry,
                             Engine::Core::World* world,
                             const DrawResources* res);

  auto plan_unit_entry(UnitRenderEntry& entry,
                       const UnitSubmitContext& ctx) -> UnitDrawPlan;
  void prepare_unit_plans(std::vector<UnitRenderEntry>& entries,
                          std::vector<UnitDrawPlan>& plans,
                          Render::Profiling::FrameProfile& frame_profile);
  auto
  submit_unit_entry(UnitRenderEntry& entry,
                    UnitDrawPlan& plan,
                    const UnitSubmitContext& ctx,
                    Render::Creature::Pipeline::CreaturePreparationResult* prepared)
      -> Render::Creature::Pipeline::SubmitStats;

  // A standing gold ring under the player's own commander in the army view,
  // where they are one cloak among a company.
  void enqueue_commander_marker(Engine::Core::Entity* entity,
                                Engine::Core::TransformComponent* transform,
                                int owner_id);
  void enqueue_selection_ring(Engine::Core::Entity* entity,
                              Engine::Core::TransformComponent* transform,
                              Engine::Core::UnitComponent* unit_comp,
                              bool selected,
                              bool hovered,
                              bool sheltered = false,
                              int individual_limit = 0);
  void enqueue_activity_indicator(Engine::Core::EntityID entity_id,
                                  Engine::Core::TransformComponent* transform,
                                  const Game::Systems::UnitActivity& activity,
                                  int owner_id,
                                  float anchor_height,
                                  float distance_sq);
  void enqueue_layout_indicator(const UnitRenderEntry& entry, float focal_length_px);

  void refresh_billboard_basis();

  struct AnimationTimeCacheEntry {
    float time = 0.0F;
    uint32_t last_frame = 0;
  };

  static constexpr std::size_t k_max_missing_body_warnings = 512;
  void clear_missing_body_warnings();
  [[nodiscard]] auto note_missing_body_warning(const std::string& key) -> bool;
  mutable std::mutex m_missing_body_warning_mutex;
  std::unordered_set<std::string> m_missing_body_warnings;

  auto resolve_animation_time(Engine::Core::EntityID entity_id,
                              bool update,
                              float current_time,
                              uint32_t frame) -> float;
  void prune_animation_time_cache(uint32_t frame);
  void process_async_template_prewarm();
  void cancel_async_template_prewarm();

  void run_template_prewarm_item(const PrewarmProfile& profile,
                                 const PrewarmWorkItem& item);

  Camera* m_camera = nullptr;
  std::unique_ptr<IRenderBackend> m_backend;
  float m_ground_fog_scale = 1.0F;

  ShaderQuality m_shader_quality{ShaderQuality::Full};
  DrawQueue m_queues[2];
  DrawQueue* m_active_queue = nullptr;
  int m_fill_queue_index = 0;
  int m_render_queue_index = 1;

  std::unique_ptr<EntityRendererRegistry> m_entity_registry;

  Render::Humanoid::HumanoidRuntimeContext m_humanoid_runtime;
  FarmActivity m_farm_activity;
  HomeActivity m_home_activity;

  Render::Creature::Quadruped::QuadrupedRuntimeContext m_quadruped_runtime;
  std::optional<Render::Creature::Quadruped::ScopedQuadrupedRuntimeContext>
      m_quadruped_runtime_scope;
  std::unique_ptr<EffectsSubmitter> m_effects_submitter;
  TerrainSurfaceCmd::HeightResources m_terrain_height_resources{};
  std::unordered_set<Engine::Core::EntityID> m_selected_ids;
  static constexpr int k_max_layout_indicators = 32;
  int m_layout_indicator_count = 0;

  int m_viewport_width = 0;
  int m_viewport_height = 0;
  float m_building_focal_length_px = 0.0F;
  GridParams m_grid_params;
  float m_accumulated_time = 0.0F;
  float m_last_frame_delta = 0.0F;
  std::atomic<bool> m_paused{false};
  RenderViewState m_view;
  Render::WorldView m_world_view;
  float m_alpha_override = 1.0F;

  float m_ghost_coverage = 0.0F;
  [[nodiscard]] auto submitted_alpha(float alpha) const -> float;

  Mesh* m_unit_cylinder_mesh = nullptr;
  std::shared_ptr<Engine::Core::World> m_render_world_snapshot;

  std::mutex m_world_mutex;

  QMatrix4x4 m_view_proj;
  QVector3D m_billboard_right{1.0F, 0.0F, 0.0F};
  QVector3D m_billboard_up{0.0F, 1.0F, 0.0F};
  QVector3D m_billboard_forward{0.0F, 0.0F, 1.0F};
  Game::Map::VisibilityService::SnapshotPtr m_frame_visibility_snapshot;
  std::unique_ptr<Ground::VisibilityTextureHelper> m_visibility_mask_helper;
  TerrainSurfaceCmd::VisibilityResources m_visibility_mask_resources{};
  SubmissionVisibilityPolicy m_submission_visibility;
  Shader* m_current_shader = nullptr;
  QVector3D m_light_dir{0.65F, 0.50F, 0.40F};
  float m_ambient_strength{0.30F};
  EnvironmentLightingState m_environment_lighting{};

  std::unordered_map<Engine::Core::EntityID, AnimationTimeCacheEntry>
      m_animation_time_cache;
  UnitRenderCache m_unit_render_cache;
  std::vector<Render::Creature::Pipeline::CreaturePreparationResult>
      m_unit_preparations;
  std::vector<std::uint8_t> m_prepare_warmed_handles;
  std::vector<std::size_t> m_parallel_prepare_jobs;
  ModelMatrixCache m_model_matrix_cache;
  RiggedMeshCache m_rigged_mesh_cache;
  Render::Creature::Pipeline::CreatureSubmissionContext m_creature_submission{
      m_rigged_mesh_cache, m_current_shader};
  Render::Creature::Pipeline::DeferredPoses m_deferred_poses;
  // Goes first, for its threads may still be busy with what is above.
  Render::PrepareWorkerPool m_prepare_pool;
  Render::Ground::BuildingGroundSet m_building_ground;
  std::uint64_t m_building_ground_signature = 0U;
  StaticBuildingBatch m_static_buildings;
  std::uint32_t m_frame_counter{0};

  Render::BattleRenderOptimizer m_battle_optimizer;
  Render::VisibilityBudgetTracker m_visibility_budget;

  Engine::Core::World* m_cached_world{nullptr};
  std::optional<Engine::Core::PresentedCommanderPose> m_presented_commander;

  // Only fully resident, unchanged assets can be reused across world resets.
  struct CompletedMuster {
    std::uint64_t epoch;
    std::uint32_t graphics;
    bool full_lod_only;
    std::vector<int> owners;
    std::vector<PrewarmProfile> profiles;
    TemplatePrewarmAnimSelection animations;
  };
  std::optional<CompletedMuster> m_completed_muster;
  AsyncTemplatePrewarm m_async_prewarm;
  bool m_loading_overlay_active = false;
  bool m_forbids_runtime_bake = false;

  std::uint32_t m_prewarmed_graphics_generation = 0;

  void set_forbids_runtime_bake(bool forbidden);
  void allow_bakes_after_preset_change();
};

struct FrameScope {
  Renderer& r;
  FrameScope(Renderer& renderer)
      : r(renderer) {
    r.begin_frame();
  }
  ~FrameScope() { r.end_frame(); }
};

} // namespace Render::GL
