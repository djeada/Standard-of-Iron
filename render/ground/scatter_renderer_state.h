#pragma once

#include <QVector2D>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

#include "game/map/render_visibility_rules.h"
#include "game/map/visibility_service.h"
#include "render/geom/instance_block.h"
#include "render/ground/scatter_runtime.h"

namespace Render::Ground::Scatter {

inline constexpr float k_chunk_world_size = 24.0F;
inline constexpr float k_chunk_bounds_padding = 8.0F;

template <typename Instance>
struct SpatialChunk {
  std::size_t first = 0;
  std::size_t count = 0;
  std::vector<std::uint8_t> accepted;

  std::unique_ptr<Render::GL::InstanceBlock> block;
  std::size_t visible_count = 0;
  bool all_accepted = false;
  QVector3D center;
  float radius = 0.0F;
  // The land the instances stand on, and the stamp it bore when they were last sorted
  // into those that may be shown and those that may not.
  QVector2D land_min;
  QVector2D land_max;
  std::uint64_t land_stamp = 0;
};

template <typename Instance, typename Params>
struct FilteredRendererState {
  std::vector<Instance> instances;
  std::size_t instance_count = 0;
  Params params{};
  bool instances_dirty = false;

  bool track_visible_instances = false;
  std::vector<Instance> visible_instances;

  std::vector<SpatialChunk<Instance>> spatial_chunks;
  std::vector<std::unique_ptr<Render::GL::InstanceBlock>> retired_blocks;
  std::uint64_t cached_visibility_version = 0;
  std::uint64_t cached_land_stamp = 0;
  bool visibility_dirty = true;
  SyncStats last_sync_stats{};

  void retire_chunk_blocks() {
    for (auto& chunk : spatial_chunks) {
      if (chunk.block != nullptr) {
        retired_blocks.push_back(std::move(chunk.block));
      }
    }
  }

  [[nodiscard]] auto
  take_retired_block() -> std::unique_ptr<Render::GL::InstanceBlock> {
    if (retired_blocks.empty()) {
      return nullptr;
    }
    auto block = std::move(retired_blocks.back());
    retired_blocks.pop_back();
    return block;
  }

  void reset_instances() {
    retire_chunk_blocks();
    instances.clear();
    visible_instances.clear();
    spatial_chunks.clear();
    instance_count = 0;
    instances_dirty = false;
    cached_visibility_version = 0;
    cached_land_stamp = 0;
    visibility_dirty = true;
    last_sync_stats = {};
  }

  [[nodiscard]] auto is_gpu_ready() const -> bool {
    if (instances.empty()) {
      return true;
    }
    if (visibility_dirty) {
      return false;
    }
    return std::all_of(
        spatial_chunks.begin(), spatial_chunks.end(), [](const auto& chunk) {
          return chunk.visible_count == 0 || chunk.block != nullptr;
        });
  }
};

enum class ScatterMemoryMode : std::uint8_t {
  VisibleOnly,
  Remembered
};

template <typename Instance, typename PositionAccessor>
void rebuild_spatial_partition(std::vector<Instance>& instances,
                               std::vector<SpatialChunk<Instance>>& chunks,
                               PositionAccessor position_accessor,
                               std::vector<std::unique_ptr<Render::GL::InstanceBlock>>*
                                   recycled_blocks = nullptr) {
  std::vector<std::unique_ptr<Render::GL::InstanceBlock>> local_recycled;
  std::vector<std::unique_ptr<Render::GL::InstanceBlock>>& recycled =
      recycled_blocks != nullptr ? *recycled_blocks : local_recycled;
  recycled.reserve(recycled.size() + chunks.size());
  for (auto& chunk : chunks) {
    if (chunk.block != nullptr) {
      recycled.push_back(std::move(chunk.block));
    }
  }
  chunks.clear();
  if (instances.empty()) {
    return;
  }

  std::unordered_map<std::uint64_t, std::size_t> chunk_indices;
  chunk_indices.reserve(instances.size() / 16U + 1U);
  std::vector<std::size_t> chunk_of_instance(instances.size(), 0U);
  std::vector<std::size_t> counts;

  for (std::size_t index = 0; index < instances.size(); ++index) {
    const auto position = position_accessor(instances[index]);
    const auto chunk_x =
        static_cast<std::int32_t>(std::floor(position.x() / k_chunk_world_size));
    const auto chunk_z =
        static_cast<std::int32_t>(std::floor(position.z() / k_chunk_world_size));
    const std::uint64_t key =
        (static_cast<std::uint64_t>(static_cast<std::uint32_t>(chunk_x)) << 32U) |
        static_cast<std::uint32_t>(chunk_z);
    auto [it, inserted] = chunk_indices.emplace(key, chunks.size());
    if (inserted) {
      chunks.emplace_back();
      counts.push_back(0U);
    }
    chunk_of_instance[index] = it->second;
    ++counts[it->second];
  }

  std::size_t offset = 0;
  std::vector<std::size_t> cursor(chunks.size(), 0U);
  for (std::size_t index = 0; index < chunks.size(); ++index) {
    chunks[index].first = offset;
    chunks[index].count = counts[index];
    cursor[index] = offset;
    offset += counts[index];
  }

  std::vector<Instance> reordered(instances.size());
  for (std::size_t index = 0; index < instances.size(); ++index) {
    reordered[cursor[chunk_of_instance[index]]++] = instances[index];
  }
  instances = std::move(reordered);

  for (auto& chunk : chunks) {
    QVector3D min{std::numeric_limits<float>::max(),
                  std::numeric_limits<float>::max(),
                  std::numeric_limits<float>::max()};
    QVector3D max{std::numeric_limits<float>::lowest(),
                  std::numeric_limits<float>::lowest(),
                  std::numeric_limits<float>::lowest()};
    for (std::size_t i = 0; i < chunk.count; ++i) {
      const auto position = position_accessor(instances[chunk.first + i]);
      min.setX(std::min(min.x(), position.x()));
      min.setY(std::min(min.y(), position.y()));
      min.setZ(std::min(min.z(), position.z()));
      max.setX(std::max(max.x(), position.x()));
      max.setY(std::max(max.y(), position.y()));
      max.setZ(std::max(max.z(), position.z()));
    }
    chunk.center = (min + max) * 0.5F;
    chunk.radius = (max - chunk.center).length() + k_chunk_bounds_padding;
    chunk.land_min = {min.x(), min.z()};
    chunk.land_max = {max.x(), max.z()};
    chunk.land_stamp = 0;
    chunk.accepted.assign(chunk.count, 0U);
    chunk.visible_count = 0;
    chunk.all_accepted = false;
    if (!recycled.empty()) {
      chunk.block = std::move(recycled.back());
      recycled.pop_back();
    } else {
      chunk.block.reset();
    }
  }
}

template <typename Instance, typename PositionAccessor, typename Accepts>
auto refresh_chunk_acceptance(const std::vector<Instance>& instances,
                              SpatialChunk<Instance>& chunk,
                              PositionAccessor position_accessor,
                              Accepts accepts,
                              std::vector<std::uint8_t>& flags,
                              std::vector<Instance>& packed) -> bool {
  flags.assign(chunk.count, 0U);
  packed.clear();

  bool changed = chunk.accepted.size() != chunk.count;
  for (std::size_t i = 0; i < chunk.count; ++i) {
    const auto& instance = instances[chunk.first + i];
    const auto position = position_accessor(instance);
    const bool is_accepted = accepts(position.x(), position.z());
    flags[i] = is_accepted ? std::uint8_t{1} : std::uint8_t{0};
    if (is_accepted) {
      packed.push_back(instance);
    }
    if (!changed && flags[i] != chunk.accepted[i]) {
      changed = true;
    }
  }

  if (!changed) {
    return false;
  }

  chunk.accepted.assign(flags.begin(), flags.end());
  chunk.visible_count = packed.size();
  chunk.all_accepted = chunk.visible_count == chunk.count;
  return true;
}

template <typename Instance, typename Params, typename PositionAccessor>
void prepare_filtered_blocks(FilteredRendererState<Instance, Params>& state,
                             PositionAccessor position_accessor) {
  if (state.instances.empty()) {
    return;
  }
  if (state.spatial_chunks.empty()) {
    rebuild_spatial_partition(state.instances,
                              state.spatial_chunks,
                              position_accessor,
                              &state.retired_blocks);
    state.instances_dirty = false;
    state.visibility_dirty = true;
  }
  for (auto& chunk : state.spatial_chunks) {
    if (chunk.count == 0) {
      continue;
    }
    if (chunk.block == nullptr) {
      chunk.block = state.take_retired_block();
    }
    if (chunk.block == nullptr) {
      chunk.block = std::make_unique<Render::GL::InstanceBlock>();
    }
    chunk.block->reserve_bytes(chunk.count * sizeof(Instance));
  }
}

template <typename Instance, typename Params>
void for_each_filtered_block(const FilteredRendererState<Instance, Params>& state,
                             const Render::GL::InstanceBlockVisitor& visit) {
  for (const auto& chunk : state.spatial_chunks) {
    if (chunk.block != nullptr) {
      visit(*chunk.block);
    }
  }
}

template <typename Instance, typename Params, typename PositionAccessor>
auto sync_filtered_state(FilteredRendererState<Instance, Params>& state,
                         PositionAccessor position_accessor,
                         const Game::Map::VisibilityService::Snapshot* snapshot,
                         ScatterMemoryMode memory_mode = ScatterMemoryMode::VisibleOnly)
    -> std::uint32_t {
  state.last_sync_stats = {};
  if (state.instances.empty()) {
    state.visible_instances.clear();
    state.spatial_chunks.clear();
    state.instance_count = 0;
    state.cached_visibility_version = 0;
    state.visibility_dirty = false;
    return 0;
  }

  const std::uint64_t version = snapshot != nullptr ? snapshot->version : 0;
  const bool structure_dirty = state.instances_dirty || state.spatial_chunks.empty();
  const bool visibility_changed =
      state.visibility_dirty || version != state.cached_visibility_version;
  if (!structure_dirty && !visibility_changed) {
    return static_cast<std::uint32_t>(state.instance_count);
  }

  const bool remembered = memory_mode == ScatterMemoryMode::Remembered;
  // What may be shown of remembered land changes only as more of it is found out. An
  // army on the move changes what is in sight ten times a second, and going through
  // every blade of grass each time made those frames half as long again.
  const std::uint64_t land_stamp =
      remembered && snapshot != nullptr ? snapshot->newest_land_stamp : 0U;
  const bool sorted_before = !structure_dirty && !state.visibility_dirty;
  if (sorted_before && land_stamp != 0U && land_stamp == state.cached_land_stamp) {
    state.cached_visibility_version = version;
    return static_cast<std::uint32_t>(state.instance_count);
  }

  ++state.last_sync_stats.visibility_rebuilds;
  if (structure_dirty) {
    rebuild_spatial_partition(state.instances,
                              state.spatial_chunks,
                              position_accessor,
                              &state.retired_blocks);
  }

  const auto accepts = [snapshot, remembered](float world_x, float world_z) -> bool {
    if (snapshot == nullptr) {
      return true;
    }
    const auto visibility =
        Game::Map::classify_world_visibility(*snapshot, world_x, world_z);
    return remembered ? visibility != Game::Map::RenderVisibilityState::Hidden
                      : visibility == Game::Map::RenderVisibilityState::Visible;
  };

  std::vector<std::uint8_t> flags;
  std::vector<Instance> packed;
  std::size_t total_visible = 0;
  bool any_chunk_changed = false;

  for (auto& chunk : state.spatial_chunks) {

    if (remembered && chunk.all_accepted && chunk.block != nullptr) {
      total_visible += chunk.visible_count;
      continue;
    }

    const std::uint64_t chunk_stamp =
        land_stamp != 0U ? snapshot->land_stamp_within(chunk.land_min.x(),
                                                       chunk.land_min.y(),
                                                       chunk.land_max.x(),
                                                       chunk.land_max.y())
                         : 0U;
    if (sorted_before && chunk_stamp != 0U && chunk_stamp == chunk.land_stamp) {
      total_visible += chunk.visible_count;
      continue;
    }
    chunk.land_stamp = chunk_stamp;

    ++state.last_sync_stats.chunks_rescanned;
    const bool changed = refresh_chunk_acceptance(
        state.instances, chunk, position_accessor, accepts, flags, packed);
    total_visible += chunk.visible_count;
    if (!changed && chunk.block != nullptr) {
      continue;
    }
    any_chunk_changed = true;

    if (chunk.visible_count == 0) {

      continue;
    }
    if (!chunk.block) {
      chunk.block = state.take_retired_block();
    }
    if (!chunk.block) {
      chunk.block = std::make_unique<Render::GL::InstanceBlock>();
    }
    chunk.block->reserve_bytes(chunk.count * sizeof(Instance));
    chunk.block->assign(packed);
    ++state.last_sync_stats.buffer_uploads;
  }

  if (state.track_visible_instances && (any_chunk_changed || structure_dirty)) {
    state.visible_instances.clear();
    state.visible_instances.reserve(total_visible);
    for (const auto& chunk : state.spatial_chunks) {
      for (std::size_t i = 0; i < chunk.count; ++i) {
        if (chunk.accepted[i] != 0U) {
          state.visible_instances.push_back(state.instances[chunk.first + i]);
        }
      }
    }
  }

  state.instance_count = total_visible;
  state.instances_dirty = false;
  state.visibility_dirty = false;
  state.cached_visibility_version = version;
  state.cached_land_stamp = land_stamp;
  return static_cast<std::uint32_t>(state.instance_count);
}

} // namespace Render::Ground::Scatter
