#include "render/creature/pipeline/tracked_bone.h"

#include <atomic>
#include <mutex>
#include <unordered_map>

namespace Render::Creature::Pipeline {
namespace {

struct Bone {
  std::uint16_t index{0U};
  QVector3D world;
  bool drawn{false};
  bool watched{true};
};

struct Bones {
  std::mutex mutex;
  std::unordered_map<std::uint32_t, Bone> by_entity;
  // Read for every creature drawn, so the common case takes no lock.
  std::atomic<bool> any{false};
};

auto bones() -> Bones& {
  static Bones instance;
  return instance;
}

} // namespace

auto tracked_bone(std::uint32_t entity_id,
                  std::uint16_t bone_index) -> std::optional<QVector3D> {
  auto& all = bones();
  std::lock_guard const lock(all.mutex);
  auto& bone = all.by_entity[entity_id];
  bone.index = bone_index;
  bone.watched = true;
  all.any.store(true, std::memory_order_relaxed);
  return bone.drawn ? std::optional(bone.world) : std::nullopt;
}

void forget_unwatched_bones() {
  auto& all = bones();
  if (!all.any.load(std::memory_order_relaxed)) {
    return;
  }
  std::lock_guard const lock(all.mutex);
  std::erase_if(all.by_entity, [](const auto& entry) { return !entry.second.watched; });
  for (auto& [entity_id, bone] : all.by_entity) {
    bone.watched = false;
  }
  all.any.store(!all.by_entity.empty(), std::memory_order_relaxed);
}

auto watched_bone(std::uint32_t entity_id) -> std::optional<std::uint16_t> {
  auto& all = bones();
  if (!all.any.load(std::memory_order_relaxed)) {
    return std::nullopt;
  }
  std::lock_guard const lock(all.mutex);
  auto const found = all.by_entity.find(entity_id);
  return found != all.by_entity.end() ? std::optional(found->second.index)
                                      : std::nullopt;
}

void place_tracked_bone(std::uint32_t entity_id, const QVector3D& world) {
  auto& all = bones();
  std::lock_guard const lock(all.mutex);
  if (auto const found = all.by_entity.find(entity_id); found != all.by_entity.end()) {
    found->second.world = world;
    found->second.drawn = true;
  }
}

} // namespace Render::Creature::Pipeline
