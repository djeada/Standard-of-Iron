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

void DeferredPoses::begin_frame(float animation_time) {
  const std::uint64_t next_id = frame().first_id + frame().poses.size();
  ++m_count;
  Frame& now = frame();
  now.time = animation_time;
  now.first_id = next_id;
  now.poses.clear();
  now.owners.forget_all();
}

auto DeferredPoses::keep(const PoseOwner& owner,
                         float longest_s) const -> std::optional<Drawn> {
  const std::uint64_t key = owner.key();
  const bool his_turn = (scattered(key) + m_count) % 2U == 0U;
  const Frame& last = last_frame();
  const float age = frame().time - last.time;
  if (!his_turn || owner.entity_id == 0U || age < 0.0F || age > longest_s) {
    return std::nullopt;
  }
  const auto place = last.owners.find(key);
  return place && *place != k_nobodys ? std::optional(last.drawn(*place))
                                      : std::nullopt;
}

auto DeferredPoses::add(creature_pipeline_detail::LayeredPose&& pose) -> Drawn {
  Frame& now = frame();
  const std::size_t place = now.poses.size();
  if (place == now.packed.size()) {
    now.packed.emplace_back();
  }
  const std::uint64_t name = pose.owner.key();
  const auto named = now.owners.find_or_add(name, static_cast<std::uint32_t>(place));
  if (!named.is_new) {
    if (named.at != k_nobodys) {
      now.poses[named.at].owner = {};
      now.owners.move(name, k_nobodys);
    }
    pose.owner = {};
  }
  now.poses.push_back(std::move(pose));
  return now.drawn(place);
}

auto DeferredPoses::batch_count() const noexcept -> std::size_t {
  return (frame().poses.size() + k_batch_size - 1U) / k_batch_size;
}

void DeferredPoses::compose_batch(std::size_t batch) {
  Frame& now = frame();
  const std::size_t begin = batch * k_batch_size;
  const std::size_t end = std::min(begin + k_batch_size, now.poses.size());
  creature_pipeline_detail::BonePaletteArray palette;
  for (std::size_t index = begin; index < end; ++index) {
    const creature_pipeline_detail::LayeredPose& pose = now.poses[index];
    creature_pipeline_detail::compose_palette(pose, palette);
    now.packed[index].pack(std::span(palette).first(pose.bone_count));
  }
}

} // namespace Render::Creature::Pipeline
