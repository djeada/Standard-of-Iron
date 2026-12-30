#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <optional>
#include <vector>

#include "render/geom/packed_pose.h"
#include "render/math/place_table.h"

namespace Render::Creature::Pipeline {

namespace creature_pipeline_detail {
struct LayeredPose;
}

// Whose pose it is. A rider and the horse under him differ in their species alone.
struct PoseOwner {
  std::uint32_t entity_id{0};
  std::uint16_t instance_index{0};
  std::uint8_t species{0};

  [[nodiscard]] auto key() const noexcept -> std::uint64_t {
    return (std::uint64_t{entity_id} << 24U) | (std::uint64_t{instance_index} << 8U) |
           species;
  }
};

// Blended poses collected while creatures are submitted. Submission stays on one
// thread because it reads shared caches, but each pose is independent, so worker
// threads can compose and pack them before the frame is drawn. The draw commands
// already hold the places that the poses are written to.
//
// Those of the last frame stay until the next one begins. Whoever is so far away that
// nobody could tell keeps his for a second frame, which halves the work for an army.
class DeferredPoses {
public:
  struct Drawn {
    // Where the pose lies as soon as it is composed, until the end of the next frame.
    const Render::GL::PackedPose* packed{nullptr};
    // No two poses share one.
    std::uint64_t id{0};
  };

  DeferredPoses();
  ~DeferredPoses();
  DeferredPoses(const DeferredPoses&) = delete;
  DeferredPoses(DeferredPoses&&) = delete;
  auto operator=(const DeferredPoses&) -> DeferredPoses& = delete;
  auto operator=(DeferredPoses&&) -> DeferredPoses& = delete;

  // Forgets the poses of the frame before the last one.
  void begin_frame(float animation_time);

  // His pose of the last frame, if it is his turn to keep it and it is at most this
  // many seconds old. The turns go by the owner, so that every frame has as much work.
  [[nodiscard]] auto keep(const PoseOwner& owner,
                          float longest_s) const -> std::optional<Drawn>;

  [[nodiscard]] auto add(creature_pipeline_detail::LayeredPose&& pose) -> Drawn;

  // Of this frame. The batches can be composed in any order and on any thread.
  [[nodiscard]] auto batch_count() const noexcept -> std::size_t;
  void compose_batch(std::size_t batch);

private:
  struct Frame {
    float time{0.0F};
    // That of its first pose. The others count on from there.
    std::uint64_t first_id{1};
    std::vector<creature_pipeline_detail::LayeredPose> poses;
    // One for each of them. A deque never moves what is already in it.
    std::deque<Render::GL::PackedPose> packed;
    // Which of them belongs to whom, or k_nobodys.
    PlaceTable owners;

    [[nodiscard]] auto drawn(std::size_t place) const -> Drawn {
      return {.packed = &packed[place], .id = first_id + place};
    }
  };
  // Two that go by the same name cannot be told apart later, so neither owns a pose.
  static constexpr auto k_nobodys = std::numeric_limits<std::uint32_t>::max();

  [[nodiscard]] auto frame() -> Frame& { return m_frames[m_count % 2U]; }
  [[nodiscard]] auto frame() const -> const Frame& { return m_frames[m_count % 2U]; }
  [[nodiscard]] auto last_frame() const -> const Frame& {
    return m_frames[(m_count + 1U) % 2U];
  }

  std::array<Frame, 2> m_frames;
  std::uint64_t m_count{0};
};

} // namespace Render::Creature::Pipeline
