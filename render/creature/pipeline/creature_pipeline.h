#pragma once

#include <cstdint>
#include <span>

#include "render/creature/pipeline/creature_render_state.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/creature/render_request.h"

namespace Render::GL {
class ISubmitter;
}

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

class CreaturePipeline {
public:
  CreaturePipeline() = default;

  auto
  submit_requests(std::span<const Render::Creature::CreatureRenderRequest> requests,
                  Render::GL::ISubmitter& out) const -> SubmitStats;
};

} // namespace Render::Creature::Pipeline
