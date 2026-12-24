#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>

#include "render/frame/i_render_backend.h"

namespace Render {

enum class GraphicsQuality : std::uint8_t {
  Low = 0,
  Medium = 1,
  High = 2,
  Ultra = 3
};

inline constexpr GraphicsQuality k_default_graphics_quality = GraphicsQuality::High;
inline constexpr std::size_t k_graphics_quality_count = 4;

[[nodiscard]] inline constexpr auto
graphics_quality_key(GraphicsQuality q) noexcept -> const char* {
  switch (q) {
  case GraphicsQuality::Low:
    return "low";
  case GraphicsQuality::Medium:
    return "medium";
  case GraphicsQuality::High:
    return "high";
  case GraphicsQuality::Ultra:
    return "ultra";
  }
  return "unknown";
}

enum class ShaderTier : std::uint8_t {
  Low = 0,
  Medium = 1,
  High = 2,
  Ultra = 3
};

inline constexpr float k_never_cull_distance = 1.0e9F;

struct CreatureLodSettings {
  bool enabled = true;
  float full_distance_scale = 1.0F;
  float cull_distance = 200.0F;

  bool visibility_budget = true;
  int max_full_detail_units = 300;
};

struct BatchingConfig {
  bool force_batching = false;
  bool never_batch = false;
  int batching_unit_threshold = 50;
  float batching_zoom_start = 80.0F;
  float batching_zoom_full = 120.0F;
};

struct ContactShadowBudget {
  int max_casters = 6000;

  float max_distance = 140.0F;
};

struct DirectionalShadowSettings {
  bool enabled = true;
  int cascade_count = 3;
  int resolution = 2048;
  float distance = 80.0F;

  float depth_bias = 0.030F;

  float normal_bias = 1.40F;
  float cascade_blend = 0.12F;

  int max_rigged_casters_per_cascade = 160;
};

struct PostProcessSettings {
  bool bloom = true;
  bool godrays = true;
  bool ambient_occlusion = true;
  bool fxaa = true;
};

struct WeatherBudget {
  float particle_scale = 1.0F;
};

struct RenderScaleSettings {

  float scale = 1.0F;

  int max_pixels = 0;
};

struct TemplatePrewarmBudget {
  std::size_t items_per_tick = 160;
  std::uint32_t tick_budget_us = 2000;
  std::size_t template_cache_budget = 512;
};

// How many pixels a model may be off its finest version. Up to about a third of one
// nobody can tell the two apart, and further away than that nothing is worth more
// triangles.
inline constexpr float k_unseen_error_px = 0.36F;

struct GraphicsProfile {
  GraphicsQuality quality = GraphicsQuality::High;
  ShaderTier shader_tier = ShaderTier::High;
  CreatureLodSettings creature_lod{};
  BatchingConfig batching{};
  ContactShadowBudget contact_shadows{};
  DirectionalShadowSettings directional_shadows{};
  PostProcessSettings post_process{};
  WeatherBudget weather{};
  TemplatePrewarmBudget prewarm{};
  RenderScaleSettings render_scale{};

  float grass_density = 1.0F;
  float detail_error_px = k_unseen_error_px;
};

[[nodiscard]] inline auto
scaled_render_extent(const RenderScaleSettings& settings,
                     int window_width,
                     int window_height) noexcept -> std::array<int, 2> {
  if (window_width <= 0 || window_height <= 0) {
    return {std::max(window_width, 1), std::max(window_height, 1)};
  }
  float factor = std::clamp(settings.scale, 0.25F, 1.0F);
  if (settings.max_pixels > 0) {
    const float pixels =
        static_cast<float>(window_width) * static_cast<float>(window_height);
    const float cap = static_cast<float>(settings.max_pixels);
    if (pixels * factor * factor > cap) {
      factor = std::min(factor, std::sqrt(cap / pixels));
    }
  }
  const int width =
      std::clamp(static_cast<int>(static_cast<float>(window_width) * factor + 0.5F),
                 1,
                 window_width);
  const int height =
      std::clamp(static_cast<int>(static_cast<float>(window_height) * factor + 0.5F),
                 1,
                 window_height);
  return {width, height};
}

namespace Detail {

inline constexpr std::array<GraphicsProfile, k_graphics_quality_count>
    k_graphics_profiles{{
        GraphicsProfile{
            .quality = GraphicsQuality::Low,
            .shader_tier = ShaderTier::Low,
            .creature_lod = {.enabled = true,
                             .full_distance_scale = 0.6F,
                             .cull_distance = 120.0F,
                             .visibility_budget = true,
                             .max_full_detail_units = 120},
            .batching = {.force_batching = true,
                         .never_batch = false,
                         .batching_unit_threshold = 0,
                         .batching_zoom_start = 0.0F,
                         .batching_zoom_full = 0.0F},
            .contact_shadows = {.max_casters = 256, .max_distance = 38.0F},
            .directional_shadows = {.enabled = false,
                                    .cascade_count = 1,
                                    .resolution = 1024,
                                    .distance = 25.0F,
                                    .depth_bias = 0.040F,
                                    .normal_bias = 1.80F,
                                    .cascade_blend = 0.0F,
                                    .max_rigged_casters_per_cascade = 60},
            .post_process = {.bloom = false,
                             .godrays = false,
                             .ambient_occlusion = false,
                             .fxaa = false},
            .weather = {.particle_scale = 0.15F},
            .prewarm = {.items_per_tick = 96,
                        .tick_budget_us = 1200,
                        .template_cache_budget = 256},
            // Scale only the 3D framebuffer. Keep the HUD and text native.
            .render_scale = {.scale = 2.0F / 3.0F, .max_pixels = 960 * 540},
            .grass_density = 0.25F,
            .detail_error_px = 1.0F,
        },
        GraphicsProfile{
            .quality = GraphicsQuality::Medium,
            .shader_tier = ShaderTier::Medium,
            .creature_lod = {.enabled = true,
                             .full_distance_scale = 1.0F,
                             .cull_distance = 200.0F,
                             .visibility_budget = true,
                             .max_full_detail_units = 300},
            .batching = {.force_batching = false,
                         .never_batch = false,
                         .batching_unit_threshold = 30,
                         .batching_zoom_start = 60.0F,
                         .batching_zoom_full = 90.0F},
            .contact_shadows = {.max_casters = 2500, .max_distance = 140.0F},
            .directional_shadows = {.enabled = true,
                                    .cascade_count = 2,
                                    .resolution = 1024,
                                    .distance = 50.0F,
                                    .depth_bias = 0.035F,
                                    .normal_bias = 1.60F,
                                    .cascade_blend = 0.08F,
                                    .max_rigged_casters_per_cascade = 100},
            .post_process = {.bloom = true,
                             .godrays = false,
                             .ambient_occlusion = true,
                             .fxaa = true},
            .weather = {.particle_scale = 0.60F},
            .prewarm = {.items_per_tick = 160,
                        .tick_budget_us = 2000,
                        .template_cache_budget = 512},
            .render_scale = {.scale = 1.0F, .max_pixels = 2100000},
            .grass_density = 0.65F,
            .detail_error_px = 0.5F,
        },
        GraphicsProfile{
            .quality = GraphicsQuality::High,
            .shader_tier = ShaderTier::High,
            .creature_lod = {.enabled = false,
                             .full_distance_scale = 1.0F,
                             .cull_distance = k_never_cull_distance,
                             .visibility_budget = false,
                             .max_full_detail_units = 5000},
            .batching = {.force_batching = false,
                         .never_batch = true,
                         .batching_unit_threshold = 999999,
                         .batching_zoom_start = 999999.0F,
                         .batching_zoom_full = 999999.0F},
            .contact_shadows = {.max_casters = 6000, .max_distance = 200.0F},
            .directional_shadows = {.enabled = true,
                                    .cascade_count = 4,
                                    .resolution = 4096,
                                    .distance = 200.0F,
                                    .depth_bias = 0.025F,
                                    .normal_bias = 1.20F,
                                    .cascade_blend = 0.15F,
                                    .max_rigged_casters_per_cascade = 160},
            .post_process = {.bloom = true,
                             .godrays = true,
                             .ambient_occlusion = true,
                             .fxaa = true},
            .weather = {.particle_scale = 1.00F},
            .prewarm = {.items_per_tick = 320,
                        .tick_budget_us = 4000,
                        .template_cache_budget = 2048},
            .render_scale = {.scale = 1.0F, .max_pixels = 0},
            .grass_density = 1.0F,
        },
        GraphicsProfile{
            .quality = GraphicsQuality::Ultra,
            .shader_tier = ShaderTier::Ultra,
            .creature_lod = {.enabled = false,
                             .full_distance_scale = 1.0F,
                             .cull_distance = k_never_cull_distance,
                             .visibility_budget = false,
                             .max_full_detail_units = 5000},
            .batching = {.force_batching = false,
                         .never_batch = true,
                         .batching_unit_threshold = 999999,
                         .batching_zoom_start = 999999.0F,
                         .batching_zoom_full = 999999.0F},
            .contact_shadows = {.max_casters = 6000, .max_distance = 200.0F},
            .directional_shadows = {.enabled = true,
                                    .cascade_count = 4,
                                    .resolution = 4096,
                                    .distance = 200.0F,
                                    .depth_bias = 0.025F,
                                    .normal_bias = 1.20F,
                                    .cascade_blend = 0.15F,
                                    .max_rigged_casters_per_cascade = 240},
            .post_process = {.bloom = true,
                             .godrays = true,
                             .ambient_occlusion = true,
                             .fxaa = true},
            .weather = {.particle_scale = 1.00F},
            .prewarm = {.items_per_tick = 320,
                        .tick_budget_us = 4000,
                        .template_cache_budget = 2048},
            .render_scale = {.scale = 1.0F, .max_pixels = 0},
            .grass_density = 1.0F,
        },
    }};

} // namespace Detail

[[nodiscard]] constexpr auto
graphics_profile_for(GraphicsQuality quality) noexcept -> const GraphicsProfile& {
  return Detail::k_graphics_profiles[static_cast<std::size_t>(quality)];
}

class GraphicsSettings {
public:
  static auto instance() noexcept -> GraphicsSettings& {
    static GraphicsSettings inst;
    return inst;
  }

  [[nodiscard]] auto quality() const noexcept -> GraphicsQuality {
    return m_quality.load(std::memory_order_acquire);
  }

  // The profile together with the generation it is at least as new as. The generation
  // is read first and every change raises it last, so a change that comes in between
  // leaves an old generation behind and is picked up at the next look.
  struct Snapshot {
    const GraphicsProfile* profile;
    std::uint32_t generation;
  };
  [[nodiscard]] auto snapshot() const noexcept -> Snapshot {
    const std::uint32_t seen = generation();
    return {&profile(), seen};
  }

  void set_quality(GraphicsQuality q) noexcept {
    std::scoped_lock lock(m_override_mutex);
    m_render_scale_override.reset();
    m_shadows_override.reset();
    m_grass_density_override.reset();
    m_post_process_override.reset();
    m_has_custom_overrides.store(false, std::memory_order_release);
    m_profile.store(&graphics_profile_for(q), std::memory_order_release);
    m_quality.store(q, std::memory_order_release);
    m_generation.fetch_add(1U, std::memory_order_release);
  }

  [[nodiscard]] auto has_custom_overrides() const noexcept -> bool {
    return m_has_custom_overrides.load(std::memory_order_acquire);
  }

  void clear_overrides() noexcept {
    std::scoped_lock lock(m_override_mutex);
    m_render_scale_override.reset();
    m_shadows_override.reset();
    m_grass_density_override.reset();
    m_post_process_override.reset();
    rebuild_locked();
  }

  void set_render_scale_override(std::optional<float> scale) noexcept {
    std::scoped_lock lock(m_override_mutex);
    if (scale.has_value()) {
      m_render_scale_override = std::clamp(*scale, 0.50F, 1.00F);
    } else {
      m_render_scale_override.reset();
    }
    rebuild_locked();
  }

  void set_shadows_override(std::optional<int> tier) noexcept {
    std::scoped_lock lock(m_override_mutex);
    if (tier.has_value()) {
      m_shadows_override = std::clamp(*tier, 0, 2);
    } else {
      m_shadows_override.reset();
    }
    rebuild_locked();
  }

  void set_grass_density_override(std::optional<float> density) noexcept {
    std::scoped_lock lock(m_override_mutex);
    if (density.has_value()) {
      m_grass_density_override = std::clamp(*density, 0.25F, 1.00F);
    } else {
      m_grass_density_override.reset();
    }
    rebuild_locked();
  }

  void set_post_process_override(std::optional<bool> enabled) noexcept {
    std::scoped_lock lock(m_override_mutex);
    m_post_process_override = enabled;
    rebuild_locked();
  }

  [[nodiscard]] auto effective_shadows_tier() const noexcept -> int {
    const auto& ds = profile().directional_shadows;
    if (!ds.enabled) {
      return 0;
    }
    return ds.cascade_count >= 3 ? 2 : 1;
  }

  [[nodiscard]] auto effective_post_process_enabled() const noexcept -> bool {
    const auto& pp = profile().post_process;
    return pp.bloom || pp.godrays || pp.ambient_occlusion || pp.fxaa;
  }

  [[nodiscard]] auto frame_rate_limit() const noexcept -> int {
    return m_frame_rate_limit.load(std::memory_order_acquire);
  }

  void set_frame_rate_limit(int fps) noexcept {
    const int normalized = fps > 0 ? std::clamp(fps, 15, 360) : 0;
    if (m_frame_rate_limit.exchange(normalized, std::memory_order_acq_rel) !=
        normalized) {
      m_generation.fetch_add(1U, std::memory_order_release);
    }
  }

  [[nodiscard]] auto quality_chosen_by_user() const noexcept -> bool {
    return m_quality_chosen_by_user.load(std::memory_order_acquire);
  }
  void set_quality_chosen_by_user(bool chosen) noexcept {
    m_quality_chosen_by_user.store(chosen, std::memory_order_release);
  }

  [[nodiscard]] auto profile() const noexcept -> const GraphicsProfile& {
    return *m_profile.load(std::memory_order_acquire);
  }

  [[nodiscard]] auto generation() const noexcept -> std::uint32_t {
    return m_generation.load(std::memory_order_acquire);
  }

  [[nodiscard]] auto backend_kind() const noexcept -> ShaderQuality {
    return m_backend_kind.load(std::memory_order_acquire);
  }
  void set_backend_kind(ShaderQuality kind) noexcept {
    m_backend_kind.store(kind, std::memory_order_release);
  }

  [[nodiscard]] auto creature_lod() const noexcept -> const CreatureLodSettings& {
    return profile().creature_lod;
  }
  [[nodiscard]] auto batching_config() const noexcept -> const BatchingConfig& {
    return profile().batching;
  }
  [[nodiscard]] auto
  contact_shadow_budget() const noexcept -> const ContactShadowBudget& {
    return profile().contact_shadows;
  }
  [[nodiscard]] auto
  directional_shadows() const noexcept -> const DirectionalShadowSettings& {
    return profile().directional_shadows;
  }
  [[nodiscard]] auto weather_budget() const noexcept -> const WeatherBudget& {
    return profile().weather;
  }
  [[nodiscard]] auto post_process() const noexcept -> const PostProcessSettings& {
    return profile().post_process;
  }
  [[nodiscard]] auto prewarm_budget() const noexcept -> const TemplatePrewarmBudget& {
    return profile().prewarm;
  }
  [[nodiscard]] auto render_scale() const noexcept -> const RenderScaleSettings& {
    return profile().render_scale;
  }

  [[nodiscard]] auto creature_lod_enabled() const noexcept -> bool {
    return profile().creature_lod.enabled;
  }

  [[nodiscard]] auto
  calculate_batching_ratio(int visible_units,
                           float camera_height) const noexcept -> float {
    const BatchingConfig& batching = profile().batching;
    if (batching.never_batch) {
      return 0.0F;
    }
    if (batching.force_batching) {
      return 1.0F;
    }

    float unit_factor = 0.0F;
    if (visible_units > batching.batching_unit_threshold) {
      const int excess = visible_units - batching.batching_unit_threshold;
      const int range = std::max(batching.batching_unit_threshold * 3, 1);
      unit_factor = static_cast<float>(excess) / static_cast<float>(range);
      unit_factor = std::clamp(unit_factor, 0.0F, 1.0F);
    }

    float zoom_factor = 0.0F;
    if (camera_height > batching.batching_zoom_start) {
      const float range = batching.batching_zoom_full - batching.batching_zoom_start;
      if (range > 0.0F) {
        zoom_factor = (camera_height - batching.batching_zoom_start) / range;
        zoom_factor = std::clamp(zoom_factor, 0.0F, 1.0F);
      }
    }

    return std::max(unit_factor, zoom_factor);
  }

  [[nodiscard]] auto humanoid_full_detail_distance() const noexcept -> float {
    return k_base_humanoid_full * profile().creature_lod.full_distance_scale;
  }
  [[nodiscard]] auto horse_full_detail_distance() const noexcept -> float {
    return k_base_horse_full * profile().creature_lod.full_distance_scale;
  }
  [[nodiscard]] auto elephant_full_detail_distance() const noexcept -> float {
    return k_base_elephant_full * profile().creature_lod.full_distance_scale;
  }
  [[nodiscard]] auto creature_cull_distance() const noexcept -> float {
    return profile().creature_lod.cull_distance;
  }

  [[nodiscard]] auto shadow_max_distance() const noexcept -> float {
    return profile().contact_shadows.max_distance;
  }

private:
  GraphicsSettings() { set_quality(k_default_graphics_quality); }

  void rebuild_locked() noexcept {
    const GraphicsQuality q = m_quality.load(std::memory_order_relaxed);
    const bool any_override =
        m_render_scale_override.has_value() || m_shadows_override.has_value() ||
        m_grass_density_override.has_value() || m_post_process_override.has_value();
    m_has_custom_overrides.store(any_override, std::memory_order_release);
    if (!any_override) {
      m_profile.store(&graphics_profile_for(q), std::memory_order_release);
      m_generation.fetch_add(1U, std::memory_order_release);
      return;
    }

    GraphicsProfile custom = graphics_profile_for(q);
    if (m_render_scale_override.has_value()) {
      custom.render_scale.scale = *m_render_scale_override;
      custom.render_scale.max_pixels = 0;
    }
    if (m_shadows_override.has_value()) {
      if (*m_shadows_override <= 0) {
        custom.directional_shadows =
            graphics_profile_for(GraphicsQuality::Low).directional_shadows;
      } else if (*m_shadows_override == 1) {
        custom.directional_shadows =
            graphics_profile_for(GraphicsQuality::Medium).directional_shadows;
      } else {
        custom.directional_shadows =
            graphics_profile_for(q == GraphicsQuality::Ultra ? GraphicsQuality::Ultra
                                                             : GraphicsQuality::High)
                .directional_shadows;
      }
    }
    if (m_grass_density_override.has_value()) {
      custom.grass_density = *m_grass_density_override;
    }
    if (m_post_process_override.has_value()) {
      const bool on = *m_post_process_override;
      custom.post_process.bloom = on;
      custom.post_process.ambient_occlusion = on;
      custom.post_process.fxaa = on;
      custom.post_process.godrays =
          on && (q == GraphicsQuality::High || q == GraphicsQuality::Ultra);
    }

    const std::size_t slot = m_custom_ring_index % m_custom_ring.size();
    m_custom_ring_index += 1U;
    m_custom_ring[slot] = custom;
    m_profile.store(&m_custom_ring[slot], std::memory_order_release);
    m_generation.fetch_add(1U, std::memory_order_release);
  }

  static constexpr float k_base_humanoid_full = 10.0F;
  static constexpr float k_base_horse_full = 20.0F;
  static constexpr float k_base_elephant_full = 35.0F;

  mutable std::mutex m_override_mutex;
  std::array<GraphicsProfile, 16> m_custom_ring{};
  std::size_t m_custom_ring_index = 0U;
  std::optional<float> m_render_scale_override;
  std::optional<int> m_shadows_override;
  std::optional<float> m_grass_density_override;
  std::optional<bool> m_post_process_override;

  std::atomic<GraphicsQuality> m_quality{k_default_graphics_quality};
  std::atomic<const GraphicsProfile*> m_profile{
      &graphics_profile_for(k_default_graphics_quality)};
  std::atomic<ShaderQuality> m_backend_kind{ShaderQuality::Full};
  std::atomic<std::uint32_t> m_generation{0U};
  std::atomic<bool> m_quality_chosen_by_user{false};
  std::atomic<bool> m_has_custom_overrides{false};
  std::atomic<int> m_frame_rate_limit{0};
};

} // namespace Render
