#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "render/cache/static_building_batch.h"

namespace Render::GL {

// Each draw has a visible prefix and may also contain hidden shadow casters.
// With no hidden instances upload the original vector directly. Otherwise
// compact the visible rows in the order of the colour draws.
[[nodiscard]] inline auto visible_building_rows(
    const StaticBuildingBatch& batch,
    std::vector<BuildingInstanceGpu>& scratch) -> std::span<const BuildingInstanceGpu> {
  const auto& instances = batch.instances();
  if (batch.hidden_count() == 0U) {
    return instances;
  }
  scratch.clear();
  scratch.reserve(instances.size() - batch.hidden_count());
  for (const std::uint32_t index : batch.front_to_back()) {
    const StaticBatchDraw& draw = batch.draws()[index];
    const auto first = instances.begin() + draw.first;
    scratch.insert(scratch.end(), first, first + draw.seen);
  }
  return scratch;
}

// The depth shader reads just the three affine columns, including translation.
using BuildingShadowInstance = std::array<float, 12>;
static_assert(sizeof(BuildingShadowInstance) == 48U);

[[nodiscard]] inline auto
shadow_transform(const BuildingInstanceGpu& instance) -> BuildingShadowInstance {
  BuildingShadowInstance transform;
  std::copy_n(instance.model_col0, 4, transform.begin());
  std::copy_n(instance.model_col1, 4, transform.begin() + 4);
  std::copy_n(instance.model_col2, 4, transform.begin() + 8);
  return transform;
}

} // namespace Render::GL
