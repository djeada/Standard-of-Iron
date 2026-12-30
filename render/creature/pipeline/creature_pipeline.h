#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "render/creature/pipeline/creature_render_state.h"
#include "render/creature/pipeline/playback_layers.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/creature/render_request.h"

namespace Render::GL {
class ISubmitter;
class DetailView;
} // namespace Render::GL

namespace Render::Creature::Pipeline {

struct SubmitStats {
  std::uint32_t entities_submitted{0};
  std::uint32_t lod_full{0};
  std::uint32_t lod_minimal{0};
  std::uint32_t lod_billboard{0};

  std::uint32_t rigged_cache_hits{0};
  std::uint32_t rigged_cache_misses{0};
  std::uint32_t rigged_cache_bakes{0};
  std::uint32_t skin_atlas_builds{0};
  std::uint32_t skin_ubo_uploads{0};
  std::uint64_t skin_ubo_bytes_uploaded{0};

  std::uint32_t full_body_blend_requests{0};
  std::uint32_t upper_body_overlay_requests{0};
  std::uint32_t transition_blend_requests{0};
  std::uint32_t far_blends_left_out{0};

  void reset() noexcept { *this = SubmitStats{}; }

  void operator+=(const SubmitStats& other) noexcept {
    entities_submitted += other.entities_submitted;
    lod_full += other.lod_full;
    lod_minimal += other.lod_minimal;
    lod_billboard += other.lod_billboard;
    rigged_cache_hits += other.rigged_cache_hits;
    rigged_cache_misses += other.rigged_cache_misses;
    rigged_cache_bakes += other.rigged_cache_bakes;
    skin_atlas_builds += other.skin_atlas_builds;
    skin_ubo_uploads += other.skin_ubo_uploads;
    skin_ubo_bytes_uploaded += other.skin_ubo_bytes_uploaded;
    full_body_blend_requests += other.full_body_blend_requests;
    upper_body_overlay_requests += other.upper_body_overlay_requests;
    transition_blend_requests += other.transition_blend_requests;
    far_blends_left_out += other.far_blends_left_out;
  }
};

// What place_requests() found out, one for each request.
struct PlacedRequests {
  std::vector<PlacedRequest> each;
  SubmitStats stats;

  void clear() noexcept {
    each.clear();
    stats.reset();
  }
};

class CreaturePipeline {
public:
  CreaturePipeline() = default;

  // The first half of submit_requests(). It asks for nothing but the request itself, so
  // the men of an army can be placed on many threads.
  static void
  place_requests(std::span<const Render::Creature::CreatureRenderRequest> requests,
                 const Render::GL::DetailView& detail,
                 PlacedRequests& placed);

  // The second half. It shares meshes and poses among creatures: one thread only.
  auto submit_placed(std::span<const Render::Creature::CreatureRenderRequest> requests,
                     const PlacedRequests& placed,
                     Render::GL::ISubmitter& out) const -> SubmitStats;

  auto
  submit_requests(std::span<const Render::Creature::CreatureRenderRequest> requests,
                  Render::GL::ISubmitter& out) const -> SubmitStats;
};

} // namespace Render::Creature::Pipeline
