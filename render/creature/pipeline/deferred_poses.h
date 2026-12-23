#pragma once

#include <cstddef>
#include <vector>

namespace Render::Creature::Pipeline {

namespace creature_pipeline_detail {
struct LayeredPose;
}

// Blended poses collected while creatures are submitted. Submission stays on one
// thread because it reads shared caches, but each pose is independent, so worker
// threads can compose them before the frame is drawn. The draw commands already
// hold the palettes that the poses are written into.
class DeferredPoses {
public:
  DeferredPoses();
  ~DeferredPoses();
  DeferredPoses(const DeferredPoses&) = delete;
  DeferredPoses(DeferredPoses&&) = delete;
  auto operator=(const DeferredPoses&) -> DeferredPoses& = delete;
  auto operator=(DeferredPoses&&) -> DeferredPoses& = delete;

  void add(creature_pipeline_detail::LayeredPose&& pose);

  [[nodiscard]] auto batch_count() const noexcept -> std::size_t;
  void compose_batch(std::size_t batch) const;

  void clear() noexcept;

private:
  std::vector<creature_pipeline_detail::LayeredPose> m_poses;
};

} // namespace Render::Creature::Pipeline
