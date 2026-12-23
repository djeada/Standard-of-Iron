#pragma once

#include <cstddef>
#include <deque>
#include <vector>

#include "render/geom/packed_pose.h"

namespace Render::Creature::Pipeline {

namespace creature_pipeline_detail {
struct LayeredPose;
}

// Blended poses collected while creatures are submitted. Submission stays on one
// thread because it reads shared caches, but each pose is independent, so worker
// threads can compose and pack them before the frame is drawn. The draw commands
// already hold the places that the poses are written to.
class DeferredPoses {
public:
  DeferredPoses();
  ~DeferredPoses();
  DeferredPoses(const DeferredPoses&) = delete;
  DeferredPoses(DeferredPoses&&) = delete;
  auto operator=(const DeferredPoses&) -> DeferredPoses& = delete;
  auto operator=(DeferredPoses&&) -> DeferredPoses& = delete;

  // Returns where the pose will lie packed. It stays there until the poses of the next
  // frame are added.
  [[nodiscard]] auto
  add(creature_pipeline_detail::LayeredPose&& pose) -> const Render::GL::PackedPose*;

  [[nodiscard]] auto batch_count() const noexcept -> std::size_t;
  void compose_batch(std::size_t batch);

  void clear() noexcept;

private:
  std::vector<creature_pipeline_detail::LayeredPose> m_poses;
  // One for each of them. A deque never moves what is already in it.
  std::deque<Render::GL::PackedPose> m_packed;
};

} // namespace Render::Creature::Pipeline
