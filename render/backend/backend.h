#pragma once

#include <QDebug>
#include <QMatrix4x4>
#include <QOpenGLFunctions_3_3_Core>
#include <QVector2D>
#include <QVector3D>

#include <array>
#include <atomic>
#include <memory>
#include <optional>
#include <type_traits>
#include <vector>

#include "render/backend/building_upload.h"
#include "render/backend/creature_frame.h"
#include "render/backend/directional_shadow_block.h"
#include "render/backend/frame_environment.h"
#include "render/backend/pipeline_draw_context.h"
#include "render/backend/pipeline_interface.h"
#include "render/backend/shader_uniform_cache.h"
#include "render/backend/shadow_cascade_fit.h"
#include "render/backend/sky_box_transition.h"
#include "render/cache/static_building_batch.h"
#include "render/frame/decoration_gpu.h"
#include "render/frame/draw_queue.h"
#include "render/frame/draw_resources.h"
#include "render/frame/frame_budget.h"
#include "render/frame/graphics_settings.h"
#include "render/frame/i_render_backend.h"
#include "render/frame/local_lighting.h"
#include "render/frame/mist_volume.h"
#include "render/frame/playback_stats.h"
#include "render/frame/world_chunk.h"
#include "render/frame/world_render_mode.h"
#include "render/geom/visible_pieces.h"
#include "render/gl/frame_stream.h"
#include "render/gl/frames_in_flight.h"
#include "render/gl/gl_handle.h"
#include "render/gl/render_context.h"
#include "render/gl/render_state.h"
#include "render/gl/resources.h"
#include "render/gl/shader.h"
#include "render/gl/shader_cache.h"
#include "render/gl/surface_textures.h"
#include "scene/camera.h"
#include "scene/environment_lighting.h"

namespace Render::GL::BackendPipelines {
class CylinderPipeline;
class VegetationPipeline;
class TerrainPipeline;
class CreaturePipeline;
class WaterPipeline;
class EffectsPipeline;
class PrimitiveBatchPipeline;
class BannerPipeline;
class HealingBeamPipeline;
class HealerAuraPipeline;
class DarkPortalPipeline;
class CombatDustPipeline;
class RainPipeline;
class ModeIndicatorPipeline;
class GroundMarkerPipeline;
class PostProcessPipeline;
class MeshInstancingPipeline;
class SkyBoxPipeline;
} // namespace Render::GL::BackendPipelines

namespace Render::GL {

class Backend : public IRenderBackend,
                public IFrameEnvironment,
                protected QOpenGLFunctions_3_3_Core {
public:
  using PlaybackStats = Render::GL::PlaybackStats;

  Backend();
  explicit Backend(ShaderQuality quality);
  ~Backend() override;

  Backend(const Backend&) = delete;
  auto operator=(const Backend&) -> Backend& = delete;
  Backend(Backend&&) = delete;
  auto operator=(Backend&&) -> Backend& = delete;

  [[nodiscard]] auto initialize() -> bool override;
  void begin_frame() override;
  void set_viewport(int w, int h) override;
  void set_clear_color(float r, float g, float b, float a) override;
  void set_animation_time(float time) noexcept override { m_animation_time = time; }
  void set_lens_focus(std::optional<QVector3D> focus) noexcept override {
    m_lens_focus = focus;
  }
  void execute(const DrawQueue& queue, const Camera& cam) override;
  void execute_scene(const DrawQueue& queue, const Camera& cam);

  void set_world_render_mode(WorldRenderMode mode) noexcept override {
    m_sky_box_transition.set_target(mode == WorldRenderMode::Rpg);
  }

  void set_environment_lighting(const EnvironmentLightingState& lighting) noexcept {
    m_environment_lighting = lighting.sanitized();
    m_light_dir = m_environment_lighting.primary_direction;
    m_ambient_strength = m_environment_lighting.ambient_intensity;
  }
  void apply_environment_lighting(const EnvironmentLightingState& lighting) override {
    set_environment_lighting(lighting);
  }
  [[nodiscard]] auto
  environment_lighting() const noexcept -> const EnvironmentLightingState& override {
    return m_environment_lighting;
  }
  [[nodiscard]] auto
  lighting_state() const noexcept -> const EnvironmentLightingState* override {
    return &m_environment_lighting;
  }
  void set_local_light_time(float seconds) noexcept override {
    m_local_light_time = seconds;
  }
  void reset_local_lights() noexcept override {
    m_local_light_time.reset();
    m_local_light_fader.reset();
  }
  void wait_for_graphics_card() override { m_frames_in_flight.wait_for_room(); }
  void frame_handed_over() override { m_frames_in_flight.frame_submitted(); }
  void set_mist_volumes(const std::vector<Render::MistVolume>& volumes) override {
    m_mist_volumes = volumes;
  }
  void set_ground_fog(const Render::GroundFogSettings& fog) noexcept override {
    m_ground_fog = fog;
  }
  [[nodiscard]] auto light_direction() const noexcept -> const QVector3D& override {
    return m_light_dir;
  }
  [[nodiscard]] auto ambient_strength() const noexcept -> float override {
    return m_ambient_strength;
  }
  [[nodiscard]] auto viewport_height() const noexcept -> int override {
    return m_viewport_height;
  }
  [[nodiscard]] auto last_playback_stats() const noexcept -> const PlaybackStats& {
    return m_last_playback_stats;
  }
  [[nodiscard]] auto playback_stats() const noexcept -> const PlaybackStats* override {
    return &m_last_playback_stats;
  }

  [[nodiscard]] auto render_context() noexcept -> RenderContext& { return m_context; }

  [[nodiscard]] auto resources() const -> ResourceManager* {
    return m_context.resources();
  }
  [[nodiscard]] auto draw_resources() const -> const DrawResources* override {
    return m_context.resources() != nullptr ? &m_draw_resources : nullptr;
  }

  [[nodiscard]] auto shader(const QString& name) const -> Shader* override {
    return m_context.shaders() != nullptr ? m_context.shaders()->get(name) : nullptr;
  }

  [[nodiscard]] auto supports_shaders() const -> bool override { return true; }
  [[nodiscard]] auto shader_quality() const -> ShaderQuality override {
    return m_shader_quality;
  }

  [[nodiscard]] auto banner_mesh() const -> Mesh*;

  [[nodiscard]] auto banner_shader() const -> Shader*;

  [[nodiscard]] auto troop_shadow_shader() const noexcept -> Shader* {
    return m_shadow_shader;
  }

  [[nodiscard]] auto supports_static_batch() const noexcept -> bool;

  auto prewarm_static_meshes(std::span<const std::shared_ptr<const MergedBuildingMesh>>
                                 meshes) -> bool override;
  auto prewarm_meshes(const MeshSource& source) -> bool override;
  auto prewarm_instance_blocks(const InstanceBlockSource& source) -> bool override;
  [[nodiscard]] auto has_cold_programs() const noexcept -> bool override {
    return m_has_cold_programs.load(std::memory_order_acquire);
  }
  auto prewarm_rigged_meshes(const RiggedMeshSource& source) -> bool override;

  void set_frame_budget(const Render::FrameBudgetConfig& config) override {
    m_frame_budget_config = config;
  }
  [[nodiscard]] auto frame_tracker() const -> const Render::FrameTimeTracker* override {
    return &m_frame_tracker;
  }

private:
  void upload_lighting(const DrawQueue& queue);
  void upload_frame_data(const QMatrix4x4& view_proj,
                         const QMatrix4x4* projection,
                         const ShadowReceiverSlab* slab = nullptr);

  void execute_cylinder_commands(const PreparedBatch& prepared,
                                 PipelineDrawContext& context);
  // Draws one of everything outside the picture while the loading screen is up, so
  // that no driver has to finish a program in the middle of a battle.
  void prewarm_draws(PipelineDrawContext& context, bool shadow);
  void prewarm_building_draws(PipelineDrawContext& context);
  void prewarm_shadow_casters(const QMatrix4x4& light_view_projection);
  // Every program that nothing was drawn with by then, so that none can be forgotten.
  void try_out_remaining_programs();
  std::unique_ptr<InstanceBlock> m_scatter_sample;
  // What was drawn that way since the programs were compiled.
  struct WarmUp {
    std::uint32_t scatter{0U};
    std::uint32_t shadow_scatter{0U};
    bool effects{false};
    bool features{false};
    bool buildings{false};
    bool shadow_casters{false};
  };
  WarmUp m_warm_up;
  std::atomic_bool m_has_cold_programs{true};
  VertexArrayHandle m_no_corners;

  std::vector<const TerrainScatterCmd*> m_scatter_run;
  void draw_scatter(ScatterRun run, PipelineDrawContext& context);
  void execute_scatter_commands(const PreparedBatch& prepared,
                                PipelineDrawContext& context);
  void draw_ground(PipelineDrawContext& context);
  void execute_water_linear_commands(const PreparedBatch& prepared,
                                     PipelineDrawContext& context);
  void execute_mesh_commands(const PreparedBatch& prepared,
                             PipelineDrawContext& context);
  void execute_static_batch(const StaticBuildingBatch& batch,
                            PipelineDrawContext& context);
  using ShadowCascadeCull = ::Render::GL::ShadowCascadeCull;
  void collect_static_batch_shadow(const StaticBuildingBatch& batch,
                                   const ShadowCascadeCull& cull,
                                   const DetailView& detail,
                                   float blur_reach);
  [[nodiscard]] auto static_batch_shadow_signature(
      const StaticBuildingBatch& batch) const -> std::uint64_t;
  [[nodiscard]] auto supports_instanced_shadows() const noexcept -> bool;
  [[nodiscard]] auto
  draw_collected_static_batch_shadow(const StaticBuildingBatch& batch) -> bool;

  struct MeshShaderBinding {
    Shader* shader = nullptr;
    const ShaderUniformCache::BasicUniforms* uniforms = nullptr;
    bool instanced = false;
  };
  enum class MeshDrawMode : std::uint8_t {
    Single,
    Instanced,
    InstancedBlend
  };
  void bind_mesh_texture(Texture* texture);
  auto bind_mesh_shader(Shader* active_shader,
                        Texture* texture,
                        int material_id,
                        MeshDrawMode mode,
                        PipelineDrawContext& context) -> MeshShaderBinding;
  void execute_effects_commands(const PreparedBatch& prepared,
                                PipelineDrawContext& context);
  void draw_creatures(PipelineDrawContext& context);
  void draw_sky();
  void aim_post_process();

  void sync_graphics_profile();
  void update_contact_shadow_uniforms();
  void apply_graphics_profile(const Render::GraphicsSettings::Snapshot& settings,
                              bool initial);

  void ensure_directional_shadow_resources(int resolution, int cascades);
  void release_directional_shadow_resources();
  void bind_directional_shadow_textures();
  void bind_directional_shadow_samplers();
  auto directional_shadow_fallback_texture() -> GLuint;

  struct ShadowStaticCaster {
    Mesh* mesh = nullptr;
    const QMatrix4x4* model = nullptr;
    QVector3D world_center;
    float world_radius = 0.0F;
  };
  struct ShadowGround {
    const TerrainSurfaceCmd* surface = nullptr;
    VisiblePieces pieces;
  };
  struct ShadowPassRestore {
    BorrowedGlName framebuffer{0};
    RenderState::Viewport viewport;
    bool blend{false};
    bool cull{false};
  };
  struct ShadowDepthBinding {
    Shader* bound{nullptr};
    QMatrix4x4 light_view_projection;
    DetailView detail;
  };
  struct ShadowCascadeTarget {
    int cascade{0};
    bool distant{false};
    int resolution{0};
    BorrowedGlName texture{0};
    BorrowedGlName static_texture{0};
    GLint layer{0};
  };
  struct ShadowCascade {
    ShadowCascadeTarget target;
    ShadowCascadeFrame frame;
    ShadowCascadeCull cull;
    DetailView detail;
    // Its map is still good from the last frame and is left as it is.
    bool rests{false};
  };
  struct FrameGpuTiming;
  struct ShadowPlan {
    // Zero when the sun throws no shadows in this frame.
    int cascade_count{0};
    std::array<ShadowCascade, k_max_shadow_cascades> cascades{};
  };
  auto plan_directional_shadows(const DrawQueue& queue,
                                const Camera& cam,
                                const ShadowReceiverSlab& slab) -> ShadowPlan;
  void render_directional_shadows(const DrawQueue& queue,
                                  const Camera& cam,
                                  const ShadowPlan& plan,
                                  FrameGpuTiming& timing);
  void upload_directional_shadow_block(const DirectionalShadowBlock& block);
  void publish_directional_shadow_block(const Camera& cam, const ShadowPlan& plan);
  [[nodiscard]] auto
  shadow_map_is_still_good(std::size_t slot,
                           const ShadowCascadeSphere& sphere) const -> bool;
  auto measure_shadow_receiver_slab(const DrawQueue& queue) -> ShadowReceiverSlab;
  void collect_shadow_static_casters(const DrawQueue& queue);
  void park_directional_shadow_textures();
  auto begin_directional_shadow_pass() -> ShadowPassRestore;
  void end_directional_shadow_pass(const ShadowPassRestore& restore);
  [[nodiscard]] auto shadow_cascade_target(int cascade) const -> ShadowCascadeTarget;
  void partition_shadow_cascade_casters(const ShadowCascadeCull& cull);
  void bind_shadow_depth_shader(ShadowDepthBinding& binding,
                                Shader* shader,
                                Shader::UniformHandle light_vp_handle);
  auto draw_shadow_ground(ShadowDepthBinding& binding) -> bool;
  void draw_shadow_casters(const std::vector<const ShadowStaticCaster*>& casters,
                           ShadowDepthBinding& binding);
  // False if something could not be drawn.
  auto render_shadow_cascade_static(const ShadowCascade& cascade,
                                    const StaticBuildingBatch* static_batch,
                                    ShadowDepthBinding& binding) -> bool;
  void render_shadow_cascade_scatter(const DrawQueue& queue,
                                     const Camera& cam,
                                     const ShadowCascade& cascade);
  void render_shadow_cascade(const DrawQueue& queue,
                             const Camera& cam,
                             std::size_t index,
                             const ShadowCascade& cascade);

  template <typename Visitor>
  void for_each_pipeline_slot(Visitor&& visit) {
    visit(m_cylinder_pipeline);
    visit(m_vegetation_pipeline);
    visit(m_terrain_pipeline);
    visit(m_creature_pipeline);
    visit(m_water_pipeline);
    visit(m_effects_pipeline);
    visit(m_primitive_batch_pipeline);
    visit(m_banner_pipeline);
    visit(m_healing_beam_pipeline);
    visit(m_healer_aura_pipeline);
    visit(m_dark_portal_pipeline);
    visit(m_combat_dust_pipeline);
    visit(m_rain_pipeline);
    visit(m_mode_indicator_pipeline);
    visit(m_ground_marker_pipeline);
    visit(m_mesh_instancing_pipeline);
    visit(m_post_process_pipeline);
    visit(m_sky_box_pipeline);
  }

  template <typename Subsystem, typename... Args>
  auto create_subsystem(std::unique_ptr<Subsystem>& slot,
                        const char* name,
                        Args&&... args) -> bool {
    slot = std::make_unique<Subsystem>(std::forward<Args>(args)...);
    if constexpr (std::is_base_of_v<BackendPipelines::IPipeline, Subsystem>) {
      slot->initialize_gl_functions();
    }
    if (!slot->initialize()) {
      qCritical() << "Backend::initialize() FAILED:" << name;
      return false;
    }
    return true;
  }

  int m_viewport_width{0};
  int m_viewport_height{0};

  std::array<float, 4> m_clear_color{0.055F, 0.065F, 0.05F, 1.0F};
  RenderContext m_context;
  FrameStream m_frame_stream;
  SurfaceTextures m_surface_textures;
  FramesInFlight m_frames_in_flight;

  DrawResources m_draw_resources;
  void refresh_draw_resources();

  void sync_frame_resources(const DrawQueue& queue);
  std::unique_ptr<BackendPipelines::CylinderPipeline> m_cylinder_pipeline;
  std::unique_ptr<BackendPipelines::VegetationPipeline> m_vegetation_pipeline;
  std::unique_ptr<BackendPipelines::TerrainPipeline> m_terrain_pipeline;
  std::unique_ptr<ShaderUniformCache> m_shader_uniform_cache;
  std::unique_ptr<BackendPipelines::CreaturePipeline> m_creature_pipeline;
  std::unique_ptr<BackendPipelines::WaterPipeline> m_water_pipeline;
  std::unique_ptr<BackendPipelines::EffectsPipeline> m_effects_pipeline;
  std::unique_ptr<BackendPipelines::PrimitiveBatchPipeline> m_primitive_batch_pipeline;
  std::unique_ptr<BackendPipelines::BannerPipeline> m_banner_pipeline;
  std::unique_ptr<BackendPipelines::HealingBeamPipeline> m_healing_beam_pipeline;
  std::unique_ptr<BackendPipelines::HealerAuraPipeline> m_healer_aura_pipeline;
  std::unique_ptr<BackendPipelines::DarkPortalPipeline> m_dark_portal_pipeline;
  std::unique_ptr<BackendPipelines::CombatDustPipeline> m_combat_dust_pipeline;
  std::unique_ptr<BackendPipelines::RainPipeline> m_rain_pipeline;
  std::unique_ptr<BackendPipelines::ModeIndicatorPipeline> m_mode_indicator_pipeline;
  std::unique_ptr<BackendPipelines::GroundMarkerPipeline> m_ground_marker_pipeline;
  std::unique_ptr<BackendPipelines::MeshInstancingPipeline> m_mesh_instancing_pipeline;
  std::unique_ptr<BackendPipelines::PostProcessPipeline> m_post_process_pipeline;
  std::unique_ptr<BackendPipelines::SkyBoxPipeline> m_sky_box_pipeline;

  Shader* m_basic_shader = nullptr;
  Shader* m_grid_shader = nullptr;
  Shader* m_shadow_shader = nullptr;
  Shader* m_shadow_instanced_shader = nullptr;

  GlStateCache m_gl_state;
  Render::Pass::FrameContext m_frame;
  bool m_depth_testEnabled = true;
  float m_animation_time = 0.0F;
  std::optional<QVector3D> m_lens_focus;
  float m_sky_box_blend_time = 0.0F;
  BackendPipelines::SkyBoxTransition m_sky_box_transition;
  BufferHandle m_frame_ubo;
  BufferHandle m_environment_lighting_ubo;
  BufferHandle m_local_lighting_ubo;
  std::optional<float> m_local_light_time;
  Render::LocalLightFader m_local_light_fader{};
  BufferHandle m_directional_shadow_ubo;
  FramebufferHandle m_directional_shadow_fbo;
  TextureHandle m_directional_shadow_static_texture;
  TextureHandle m_directional_shadow_static_far_texture;
  FramebufferHandle m_directional_shadow_cache_fbo;
  struct ShadowStaticLayer {
    QMatrix4x4 light_vp;
    std::uint64_t content{0};
    bool valid{false};
  };
  std::array<ShadowStaticLayer, k_max_shadow_cascades> m_shadow_static_layers{};
  QVector3D m_shadow_light_direction;
  // What the map of a cascade shows, and since when.
  struct DrawnShadowCascade {
    ShadowCascadeFrame frame;
    float time{0.0F};
    // In the last frame it was left as it was. True as well if there is no map yet.
    bool rested{true};
  };
  std::array<DrawnShadowCascade, k_max_shadow_cascades> m_drawn_shadow_cascades{};
  std::uint32_t m_graphics_generation{0U};
  bool m_graphics_profile_applied{false};
  Render::ShaderTier m_shader_tier{Render::ShaderTier::High};
  Render::DirectionalShadowSettings m_shadow_settings{};
  float m_detail_error_px{0.0F};
  TextureHandle m_directional_shadow_texture;
  TextureHandle m_directional_shadow_far_texture;
  SamplerHandle m_directional_shadow_compare_sampler;
  SamplerHandle m_directional_shadow_depth_sampler;
  TextureHandle m_directional_shadow_fallback_texture;
  int m_directional_shadow_resolution{0};
  int m_directional_shadow_far_resolution{0};
  int m_directional_shadow_cascades{0};
  int m_directional_shadow_near_cascades{0};

  std::vector<BuildingInstanceGpu> m_visible_building_instances;
  std::vector<std::uint32_t> m_static_shadow_indices;
  std::vector<BuildingShadowInstance> m_static_shadow_instances;
  std::vector<StaticBatchDraw> m_static_shadow_draws;
  std::size_t m_static_shadow_triangles{0};

  CreatureFrame m_creatures;
  std::vector<ShadowStaticCaster> m_shadow_static_casters;
  std::vector<const ShadowStaticCaster*> m_shadow_cascade_casters;
  std::vector<ShadowGround> m_shadow_ground;

  PlaybackStats m_last_playback_stats{};

  std::array<QMatrix4x4, k_max_shadow_cascades> m_directional_shadow_matrices{};
  std::array<float, k_max_shadow_cascades> m_directional_shadow_splits{};
  Shader* m_directional_shadow_depth_shader = nullptr;
  Shader* m_directional_shadow_depth_instanced_shader = nullptr;
  Shader* m_building_merged_shader = nullptr;
  Shader* m_building_ghost_shader = nullptr;
  Shader::UniformHandle m_shadow_depth_light_vp = Shader::InvalidUniform;
  Shader::UniformHandle m_shadow_depth_model = Shader::InvalidUniform;
  Shader::UniformHandle m_shadow_depth_instanced_light_vp = Shader::InvalidUniform;

  QVector3D m_light_dir{0.65F, 0.50F, 0.40F};
  float m_ambient_strength{0.30F};
  EnvironmentLightingState m_environment_lighting{};
  std::vector<Render::MistVolume> m_mist_volumes;
  Render::GroundFogSettings m_ground_fog{};

  Render::FrameBudgetConfig m_frame_budget_config;
  Render::FrameTimeTracker m_frame_tracker;

  static constexpr std::size_t k_frames_in_flight = 3;
  // What a frame does besides drawing one kind of command after the other.
  enum class GpuStage : std::uint8_t {
    Prepare = k_draw_cmd_type_count,
    SendCreatures,
    SendResources,
    Sky,
    // One for each cascade, the nearest first.
    Shadows
  };
  static constexpr std::size_t k_gpu_stage_count =
      static_cast<std::size_t>(GpuStage::Shadows) + k_max_shadow_cascades;
  [[nodiscard]] static auto gpu_stage_name(std::size_t stage) -> const char*;
  static constexpr std::size_t k_gpu_breakdown_marks = 48;
  struct FrameGpuTiming {
    FenceHandle fence;
    std::array<QueryHandle, 4> timestamps{};
    std::array<QueryHandle, k_gpu_breakdown_marks> marks{};
    std::array<std::uint8_t, k_gpu_breakdown_marks> mark_types{};
    std::size_t mark_count{0};
    bool pending{false};
    std::uint64_t frame_index{0};
  };
  QVector2D m_contact_shadow_ground{0.0F, 1.0F};
  float m_contact_shadow_cast_weight{-1.0F};
  bool m_contact_shadow_uniforms_valid{false};

  bool m_gpu_breakdown_enabled{false};

  bool m_frame_timing_active{false};
  std::array<double, k_gpu_stage_count> m_gpu_breakdown_ms{};
  double m_gpu_breakdown_post_ms{0.0};
  std::size_t m_gpu_breakdown_frames{0};
  void gpu_breakdown_mark(FrameGpuTiming& slot, std::uint8_t type);
  void gpu_breakdown_mark(FrameGpuTiming& slot, GpuStage stage) {
    gpu_breakdown_mark(slot, static_cast<std::uint8_t>(stage));
  }
  std::array<FrameGpuTiming, k_frames_in_flight> m_frame_timings{};
  std::size_t m_frame_timing_slot{0};
  FrameGpuTiming* m_active_frame_timing{nullptr};
  auto try_collect_frame_slot(FrameGpuTiming& slot) -> bool;
  void collect_frame_slot(FrameGpuTiming& slot);
  void wait_for_frame_slot(FrameGpuTiming& slot);
  std::uint64_t m_frame_timing_index{0};
  ShaderQuality m_shader_quality{ShaderQuality::Full};
};

} // namespace Render::GL
