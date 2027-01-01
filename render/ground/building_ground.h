#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

namespace Render::Ground {

struct BuildingGroundFootprint {
  float x = 0.0F;
  float z = 0.0F;
  float half_width = 3.0F;
  float half_depth = 3.0F;
  float yaw_degrees = 0.0F;
  // It gives way while they build, from nothing to all of it.
  float settled = 1.0F;
  // People live there: a yard, a path to the road, and a town where many stand
  // together. Round stakes and traps it is only trodden down at their foot.
  bool dwelling = true;
};

struct ShrineCorruptionCircle {
  float x = 0.0F;
  float z = 0.0F;
  float radius = 16.0F;
  std::uint32_t seed = 0U;
};

struct ShrinePulseWave {
  float x = 0.0F;
  float y = 0.0F;
  float z = 0.0F;
  float radius = 16.0F;
  float progress = 0.0F;
  bool purifying = true;
  std::uint32_t seed = 0U;
};

struct BuildingGroundSet {
  std::vector<BuildingGroundFootprint> footprints;
  std::vector<ShrineCorruptionCircle> shrine_corruptions;
  std::vector<ShrinePulseWave> shrine_pulses;
  std::uint64_t revision = 0U;
  std::uint64_t corruption_revision = 0U;
  bool has_sepulcher_shrines = false;
};

[[nodiscard]] inline auto next_building_ground_revision() -> std::uint64_t {
  static std::atomic<std::uint64_t> counter{0U};
  return counter.fetch_add(1U, std::memory_order_relaxed) + 1U;
}

} // namespace Render::Ground
