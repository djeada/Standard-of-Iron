#include "render/creature/pipeline/deferred_poses.h"

#include <algorithm>
#include <span>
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

auto DeferredPoses::add(creature_pipeline_detail::LayeredPose&& pose)
    -> const Render::GL::PackedPose* {
  if (m_poses.size() == m_packed.size()) {
    m_packed.emplace_back();
  }
  const Render::GL::PackedPose* const packed = &m_packed[m_poses.size()];
  m_poses.push_back(std::move(pose));
  return packed;
}

auto DeferredPoses::batch_count() const noexcept -> std::size_t {
  return (m_poses.size() + k_batch_size - 1U) / k_batch_size;
}

void DeferredPoses::compose_batch(std::size_t batch) {
  const std::size_t begin = batch * k_batch_size;
  const std::size_t end = std::min(begin + k_batch_size, m_poses.size());
  for (std::size_t index = begin; index < end; ++index) {
    const creature_pipeline_detail::LayeredPose& pose = m_poses[index];
    creature_pipeline_detail::compose_palette(pose);
    m_packed[index].pack({pose.palette->data(), pose.bone_count});
  }
}

void DeferredPoses::clear() noexcept {
  m_poses.clear();
}

} // namespace Render::Creature::Pipeline
