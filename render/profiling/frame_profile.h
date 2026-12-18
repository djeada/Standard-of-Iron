#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>

#include "game/core/simulation_timing.h"
#include "utils/percentile.h"

namespace Render::Profiling {

enum class Phase : std::uint8_t {
  Simulation = 0,
  Frame = 1,
  Snapshot = 2,
  Collection = 3,
  Submit = 4,
  Sort = 5,
  Shadow = 6,
  Playback = 7,
  Present = 8,
  PortraitPrewarm = 9,
  PresentationLockWait = 10,
  EffectsLockWait = 11,
  _Count
};

[[nodiscard]] inline auto phase_name(Phase p) noexcept -> const char* {
  switch (p) {
  case Phase::Simulation:
    return "sim";
  case Phase::Frame:
    return "frame";
  case Phase::Snapshot:
    return "snapshot";
  case Phase::Collection:
    return "collect";
  case Phase::Submit:
    return "submit";
  case Phase::Sort:
    return "sort";
  case Phase::Shadow:
    return "shadow";
  case Phase::Playback:
    return "play";
  case Phase::Present:
    return "present";
  case Phase::PortraitPrewarm:
    return "portrait_prewarm";
  case Phase::PresentationLockWait:
    return "presentation_lock_wait";
  case Phase::EffectsLockWait:
    return "effects_lock_wait";
  case Phase::_Count:
    break;
  }
  return "?";
}

struct FrameProfile {
  std::array<std::uint64_t, static_cast<std::size_t>(Phase::_Count)> phase_us{};

  std::uint64_t combat_state_update_us{0};
  std::atomic<std::uint64_t> world_update_us{0};
  std::atomic<std::uint64_t> visibility_update_us{0};
  std::atomic<std::uint64_t> minimap_update_us{0};
  std::atomic<std::uint64_t> weather_lighting_us{0};
  std::atomic<std::uint64_t> victory_update_us{0};
  std::atomic<std::uint64_t> view_model_sync_us{0};
  std::atomic<std::uint64_t> dropped_sim_ticks{0};
  std::atomic<std::uint64_t> simulation_tick{0};
  std::atomic<std::uint64_t> animation_input_sampling_us{0};
  std::atomic<std::uint64_t> humanoid_preparation_us{0};
  std::atomic<std::uint64_t> bpat_playback_us{0};
  std::atomic<std::uint64_t> render_asset_cache_lookup_us{0};
  std::atomic<std::uint64_t> soldier_layout_generation_us{0};

  std::uint64_t visible_soldiers{0};

  std::uint64_t soldiers_lod_full{0};
  std::uint64_t soldiers_lod_minimal{0};
  std::atomic<std::uint64_t> render_asset_cache_hits{0};
  std::atomic<std::uint64_t> render_asset_cache_misses{0};

  std::uint64_t draw_calls{0};
  std::uint64_t triangles{0};
  std::uint64_t instances{0};

  std::array<std::uint64_t, 16> triangles_by_type{};

  static constexpr std::size_t k_draw_cmd_slots = 16;
  std::array<std::uint32_t, k_draw_cmd_slots> draw_cmd_counts{};

  std::uint64_t snapshot_cache_bytes{0};

  std::uint64_t prepared_batches{0};
  std::uint64_t instanced_batches{0};

  std::uint64_t rigged_commands{0};
  std::uint64_t rigged_instanced_draws{0};
  std::uint64_t rigged_instanced_instances{0};
  std::uint64_t rigged_single_draws{0};
  std::uint64_t shadow_static_cache_hits{0};
  std::uint64_t shadow_rigged_casters_dropped{0};
  std::uint64_t shadow_static_cache_misses{0};
  std::uint64_t shadow_static_cache_bypasses{0};

  double gpu_shadow_ms{0.0};
  double gpu_color_ms{0.0};
  double gpu_wait_ms{0.0};
  double gpu_post_ms{0.0};
  std::uint64_t gpu_submission_frame{0};
  std::uint64_t gpu_sample_frame{0};
  bool rpg_view{false};

  double budget_headroom_ms{16.67};
  double average_frame_ms{0.0};
  double p50_frame_ms{0.0};
  double p95_frame_ms{0.0};
  double p99_frame_ms{0.0};

  std::uint64_t frame_index{0};

  bool enabled{false};
  bool frame_open{false};
  std::uint64_t* child_us_sink{nullptr};

  void begin_frame() {
    reset();
    frame_index += 1;
    frame_open = true;
    child_us_sink = nullptr;
  }

  void end_frame() {
    frame_open = false;
    child_us_sink = nullptr;
  }

  void reset() {
    for (auto& v : phase_us) {
      v = 0;
    }

    combat_state_update_us = Engine::Core::Timing::combat_state_update().value();
    Engine::Core::Timing::combat_state_update().reset();
    world_update_us = 0;
    visibility_update_us = 0;
    minimap_update_us = 0;
    weather_lighting_us = 0;
    victory_update_us = 0;
    view_model_sync_us = 0;
    animation_input_sampling_us = 0;
    humanoid_preparation_us = 0;
    bpat_playback_us = 0;
    render_asset_cache_lookup_us = 0;
    soldier_layout_generation_us = 0;
    visible_soldiers = 0;
    soldiers_lod_full = 0;
    soldiers_lod_minimal = 0;
    render_asset_cache_hits = 0;
    render_asset_cache_misses = 0;
    draw_calls = 0;
    triangles = 0;
    instances = 0;
    draw_cmd_counts.fill(0);
    snapshot_cache_bytes = 0;
    prepared_batches = 0;
    instanced_batches = 0;
    rigged_commands = 0;
    rigged_instanced_draws = 0;
    rigged_instanced_instances = 0;
    rigged_single_draws = 0;
    shadow_static_cache_hits = 0;
    shadow_rigged_casters_dropped = 0;
    shadow_static_cache_misses = 0;
    shadow_static_cache_bypasses = 0;
    triangles = 0;
    instances = 0;
    triangles_by_type.fill(0);
    gpu_shadow_ms = 0.0;
    gpu_color_ms = 0.0;
    gpu_wait_ms = 0.0;
    gpu_post_ms = 0.0;
    gpu_submission_frame = 0;
    gpu_sample_frame = 0;
    rpg_view = false;
    budget_headroom_ms = 16.67;
  }

  void add_phase_us(Phase p, std::uint64_t us) {
    if (!enabled) {
      return;
    }
    phase_us[static_cast<std::size_t>(p)] += us;
  }

  [[nodiscard]] auto total_us() const noexcept -> std::uint64_t {
    std::uint64_t total = 0;
    for (auto v : phase_us) {
      total += v;
    }
    return total;
  }

  void finish_frame_sample() {
    if (!enabled) {
      return;
    }
    m_recent_ms.push(static_cast<double>(total_us()) / 1000.0);
    const Utils::Stats::Distribution spread = m_recent_ms.distribution();
    average_frame_ms = spread.average;
    p50_frame_ms = spread.p50;
    p95_frame_ms = spread.p95;
    p99_frame_ms = spread.p99;
  }

private:
  Utils::Stats::SampleWindow<120> m_recent_ms;
};

[[nodiscard]] auto global_profile() -> FrameProfile&;

class ScopedFrameProfileRedirect {
public:
  explicit ScopedFrameProfileRedirect(FrameProfile& target) noexcept;
  ~ScopedFrameProfileRedirect();
  ScopedFrameProfileRedirect(const ScopedFrameProfileRedirect&) = delete;
  auto
  operator=(const ScopedFrameProfileRedirect&) -> ScopedFrameProfileRedirect& = delete;

private:
  FrameProfile* m_previous;
};

class PhaseScope {
public:
  PhaseScope(FrameProfile* profile, Phase phase)
      : m_profile(profile)
      , m_phase(phase)
      , m_start(profile != nullptr && profile->enabled
                    ? std::chrono::steady_clock::now()
                    : std::chrono::steady_clock::time_point{}) {
    if (m_profile != nullptr && m_profile->enabled) {
      m_parent_sink = m_profile->child_us_sink;
      m_profile->child_us_sink = &m_child_us;
    }
  }

  PhaseScope(const PhaseScope&) = delete;
  auto operator=(const PhaseScope&) -> PhaseScope& = delete;
  PhaseScope(PhaseScope&&) = delete;
  auto operator=(PhaseScope&&) -> PhaseScope& = delete;

  ~PhaseScope() {
    if (m_profile == nullptr || !m_profile->enabled) {
      return;
    }
    auto const now = std::chrono::steady_clock::now();
    auto const elapsed = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(now - m_start).count());
    m_profile->child_us_sink = m_parent_sink;
    m_profile->add_phase_us(m_phase, elapsed > m_child_us ? elapsed - m_child_us : 0U);
    if (m_parent_sink != nullptr) {
      *m_parent_sink += elapsed;
    }
  }

private:
  FrameProfile* m_profile;
  Phase m_phase;
  std::chrono::steady_clock::time_point m_start;
  std::uint64_t m_child_us{0};
  std::uint64_t* m_parent_sink{nullptr};
};

class AccumulatorScope {
public:
  explicit AccumulatorScope(std::atomic<std::uint64_t>* accumulator)
      : m_accumulator(global_profile().enabled ? accumulator : nullptr)
      , m_start(m_accumulator != nullptr ? std::chrono::steady_clock::now()
                                         : std::chrono::steady_clock::time_point{}) {}

  AccumulatorScope(const AccumulatorScope&) = delete;
  auto operator=(const AccumulatorScope&) -> AccumulatorScope& = delete;
  AccumulatorScope(AccumulatorScope&&) = delete;
  auto operator=(AccumulatorScope&&) -> AccumulatorScope& = delete;

  ~AccumulatorScope() {
    if (m_accumulator == nullptr) {
      return;
    }
    auto const now = std::chrono::steady_clock::now();
    auto const us =
        std::chrono::duration_cast<std::chrono::microseconds>(now - m_start).count();
    *m_accumulator += static_cast<std::uint64_t>(us);
  }

private:
  std::atomic<std::uint64_t>* m_accumulator;
  std::chrono::steady_clock::time_point m_start;
};

[[nodiscard]] auto format_overlay(const FrameProfile& profile) -> std::string;

} // namespace Render::Profiling
