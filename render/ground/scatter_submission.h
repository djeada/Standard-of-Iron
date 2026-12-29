#pragma once

#include "render/frame/frame_submitter.h"
#include "render/ground/scatter_renderer_state.h"

namespace Render::Ground::Scatter {

// `chunk_budget` says how many instances of a chunk are worth drawing from here.
template <typename Instance, typename Params, typename ChunkBudget>
void submit_visible_chunks_lod(Render::GL::FrameSubmitter& renderer,
                               const FilteredRendererState<Instance, Params>& state,
                               Render::GL::TerrainScatterCmd command,
                               ChunkBudget chunk_budget) {
  const std::uint8_t first_model = command.variant;
  for (const auto& chunk : state.spatial_chunks) {
    if (chunk.visible_count == 0 || chunk.block == nullptr) {
      continue;
    }
    if (!renderer.submission_visibility().accepts_sphere(
            chunk.center, chunk.radius, Render::GL::SubmissionFogMode::Ignore)) {
      continue;
    }
    const std::size_t budget = chunk_budget(chunk.center, chunk.visible_count);
    if (budget == 0) {
      continue;
    }
    command.variant = static_cast<std::uint8_t>(first_model + chunk.variant);
    command.instances = chunk.block.get();
    command.instance_count = std::min(budget, chunk.visible_count);
    command.bounds_center = chunk.center;
    command.bounds_radius = chunk.radius;
    renderer.terrain_scatter(command);
  }
}

template <typename Instance, typename Params>
void submit_visible_chunks(Render::GL::FrameSubmitter& renderer,
                           const FilteredRendererState<Instance, Params>& state,
                           const Render::GL::TerrainScatterCmd& command) {
  submit_visible_chunks_lod(
      renderer, state, command, [](const QVector3D&, std::size_t all) { return all; });
}

} // namespace Render::Ground::Scatter
