#include "render/creature/pipeline/deferred_poses.h"

#include <algorithm>
#include <utility>

#include "render/creature/pipeline/creature_pipeline_internal.h"

namespace Render::Creature::Pipeline {

namespace {

// A pose takes a few microseconds. Hand out several at a time so that workers
// don't spend that long fetching the next one.
constexpr std::size_t k_batch_size = 16U;

} // namespace

DeferredPoses::DeferredPoses() = default;
DeferredPoses::~DeferredPoses() = default;

void DeferredPoses::add(creature_pipeline_detail::LayeredPose&& pose) {
  m_poses.push_back(std::move(pose));
}

auto DeferredPoses::batch_count() const noexcept -> std::size_t {
  return (m_poses.size() + k_batch_size - 1U) / k_batch_size;
}

void DeferredPoses::compose_batch(std::size_t batch) const {
  const std::size_t begin = batch * k_batch_size;
  const std::size_t end = std::min(begin + k_batch_size, m_poses.size());
  for (std::size_t index = begin; index < end; ++index) {
    creature_pipeline_detail::compose_palette(m_poses[index]);
  }
}

void DeferredPoses::clear() noexcept {
  m_poses.clear();
}

} // namespace Render::Creature::Pipeline
