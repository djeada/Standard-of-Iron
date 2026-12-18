#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace Render::GL {

// What the last executed queue cost the backend: command, batch and draw
// counts per stage, and GPU timings when a timer query was available.
struct PlaybackStats {
  std::size_t submitted_commands{0};
  std::size_t prepared_batches{0};
  std::size_t rigged_commands{0};
  std::size_t rigged_prepared_batches{0};
  std::size_t rigged_instanced_draws{0};
  std::size_t rigged_instanced_instances{0};
  std::size_t rigged_single_draws{0};
  std::array<std::uint64_t, 16> triangles_by_type{};
  std::array<std::uint64_t, 16> instances_by_type{};
  std::size_t shadow_rigged_instanced_draws{0};
  std::size_t shadow_rigged_instanced_instances{0};
  std::size_t shadow_rigged_single_draws{0};
  std::size_t shadow_rigged_casters_dropped{0};
  std::size_t shadow_static_single_draws{0};
  std::size_t shadow_static_instanced_draws{0};
  std::size_t shadow_static_instanced_instances{0};
  std::size_t shadow_static_cache_hits{0};
  std::size_t shadow_static_cache_misses{0};
  std::size_t shadow_static_cache_bypasses{0};
  std::size_t static_batch_draws{0};
  std::size_t static_batch_instances{0};
  std::size_t static_batch_hidden{0};
  std::size_t shadow_static_hidden{0};
  double gpu_shadow_ms{0.0};
  double gpu_color_ms{0.0};
  double gpu_wait_ms{0.0};
  double gpu_post_ms{0.0};
  std::uint64_t gpu_submission_frame{0};
  std::uint64_t gpu_sample_frame{0};
  std::uint64_t gpu_sample_age_frames{0};
  std::uint64_t gpu_samples_deferred{0};
};

} // namespace Render::GL
