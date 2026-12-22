#include "terrain_erosion.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <numeric>

#include "terrain_noise.h"

namespace Game::Map::Erosion {

namespace {

constexpr float k_gully_finest_cells = 5.0F;
constexpr float k_gully_octave_gain = 0.42F;
constexpr float k_gully_side_slope = 0.75F;
constexpr float k_gully_full_slope = 0.55F;
constexpr float k_gully_detail = 1.6F;
constexpr float k_gully_waves_per_patch = 1.4F;
constexpr float k_gully_patch_reach = 1.1F;
constexpr float k_gully_patch_jitter = 0.8F;

constexpr int k_slump_passes = 3;
constexpr float k_talus_height_per_cell = 0.62F;
constexpr float k_slump_rate = 0.04F;
constexpr float k_needle_height = 0.25F;
constexpr float k_knife_height = 0.6F;
constexpr float k_knife_wear = 0.5F;
constexpr int k_frost_passes = 3;
constexpr float k_channel_depth = 0.025F;
constexpr float k_channel_depth_limit = 0.22F;

struct Direction {
  float x;
  float z;
};

struct Wave {
  float crest;
  float side;
};

auto ease_out(float t) -> float {
  const float rest = 1.0F - std::clamp(t, 0.0F, 1.0F);
  return 1.0F - rest * rest;
}

// Stripes across one direction. The direction turns from point to point, so the
// stripes are anchored patch by patch and neighbouring patches are blended.
auto stripes_across(float x, float z, Direction across, std::uint32_t seed) -> Wave {
  const int cell_x = static_cast<int>(std::floor(x));
  const int cell_z = static_cast<int>(std::floor(z));
  const auto anchor = [](int cell, std::uint32_t hash) {
    return static_cast<float>(cell) + 0.5F +
           (hash_to_unit_float(hash) - 0.5F) * k_gully_patch_jitter;
  };
  constexpr float k_waves = k_gully_waves_per_patch * 2.0F * std::numbers::pi_v<float>;
  Wave sum{0.0F, 0.0F};
  float total = 0.0F;
  for (int iz = cell_z - 1; iz <= cell_z + 1; ++iz) {
    for (int ix = cell_x - 1; ix <= cell_x + 1; ++ix) {
      const float dx = x - anchor(ix, hash_noise_coords(ix, iz, seed));
      const float dz = z - anchor(iz, hash_noise_coords(ix, iz, seed + 1U));
      const float falloff =
          1.0F - (dx * dx + dz * dz) / (k_gully_patch_reach * k_gully_patch_reach);
      if (falloff <= 0.0F) {
        continue;
      }
      const float weight = falloff * falloff;
      const float phase = (dx * across.x + dz * across.z) * k_waves;
      sum.crest += std::cos(phase) * weight;
      sum.side += std::sin(phase) * weight;
      total += weight;
    }
  }
  // Patches that disagree cancel out; restore the lost height unless nothing is left.
  const float strength = std::hypot(sum.crest, sum.side);
  const float scale = 1.0F / std::max({strength, total * 0.5F, 1.0e-6F});
  return {sum.crest * scale, sum.side * scale};
}

struct Neighbour {
  int x;
  int z;
  float distance;
};

constexpr float k_diagonal = std::numbers::sqrt2_v<float>;
constexpr std::array<Neighbour, 8> k_neighbours = {{{1, 0, 1.0F},
                                                    {-1, 0, 1.0F},
                                                    {0, 1, 1.0F},
                                                    {0, -1, 1.0F},
                                                    {1, 1, k_diagonal},
                                                    {1, -1, k_diagonal},
                                                    {-1, 1, k_diagonal},
                                                    {-1, -1, k_diagonal}}};

auto erodes(const SettleField& field, int idx) -> bool {
  return field.strength[idx] > 0.0F && field.protected_cells[idx] == 0;
}

template <typename Visit>
void for_each_eroding_inner_cell(const SettleField& field, const Visit& visit) {
  for (int z = 1; z < field.height - 1; ++z) {
    for (int x = 1; x < field.width - 1; ++x) {
      if (const int idx = z * field.width + x; erodes(field, idx)) {
        visit(idx);
      }
    }
  }
}

void carve_channels(const SettleField& field) {
  const std::vector<float>& heights = field.heights;
  std::vector<int> downstream(heights.size(), -1);
  std::vector<float> flow(heights.size(), 0.0F);
  std::vector<int> wet;
  for_each_eroding_inner_cell(field, [&](int idx) {
    flow[idx] = 1.0F;
    wet.push_back(idx);
    float lowest = heights[idx];
    for (const Neighbour& step : k_neighbours) {
      const int neighbour = idx + step.z * field.width + step.x;
      if (heights[neighbour] < lowest) {
        lowest = heights[neighbour];
        downstream[idx] = neighbour;
      }
    }
  });

  std::sort(wet.begin(), wet.end(), [&](int lhs, int rhs) {
    return heights[lhs] != heights[rhs] ? heights[lhs] > heights[rhs] : lhs < rhs;
  });
  for (const int idx : wet) {
    if (downstream[idx] >= 0) {
      flow[downstream[idx]] += flow[idx];
    }
  }
  // Water also leaves through the map's edge cells, which gather but never feed.
  for (std::size_t idx = 0; idx < flow.size(); ++idx) {
    if (flow[idx] > 1.5F && erodes(field, int(idx))) {
      const float depth =
          std::min(k_channel_depth * std::log2(flow[idx]), k_channel_depth_limit);
      field.heights[idx] = std::max(0.0F, heights[idx] - depth * field.strength[idx]);
    }
  }
}

void slump(const SettleField& field, std::vector<float>& moved) {
  const float talus = std::max(field.tile_size, 0.001F) * k_talus_height_per_cell;
  std::fill(moved.begin(), moved.end(), 0.0F);
  for_each_eroding_inner_cell(field, [&](int idx) {
    int target = -1;
    float largest_excess = 0.0F;
    for (const Neighbour& step : k_neighbours) {
      const int neighbour = idx + step.z * field.width + step.x;
      const float excess =
          field.heights[idx] - field.heights[neighbour] - talus * step.distance;
      if (excess > largest_excess && erodes(field, neighbour)) {
        largest_excess = excess;
        target = neighbour;
      }
    }
    if (target >= 0) {
      const float amount = largest_excess * k_slump_rate * field.strength[idx];
      moved[idx] -= amount;
      moved[target] += amount;
    }
  });
  for (std::size_t idx = 0; idx < moved.size(); ++idx) {
    field.heights[idx] = std::max(0.0F, field.heights[idx] + moved[idx]);
  }
}

// Frost wears down what stands too sharp for the grid to draw: needles, which
// rise above their shoulders in every direction, and knife edges, which do so
// steeply in one.
void blunt_crests(const SettleField& field, std::vector<float>& settled) {
  settled = field.heights;
  for_each_eroding_inner_cell(field, [&](int idx) {
    float bluntest = std::numeric_limits<float>::max();
    float sharpest = 0.0F;
    for (const Neighbour& step : k_neighbours) {
      const int offset = step.z * field.width + step.x;
      const float shoulders =
          (field.heights[idx + offset] + field.heights[idx - offset]) * 0.5F;
      const float prominence = field.heights[idx] - shoulders;
      bluntest = std::min(bluntest, prominence);
      sharpest = std::max(sharpest, prominence / step.distance);
    }
    const float knife_excess = (sharpest - k_knife_height) * k_knife_wear;
    settled[idx] -= std::max({0.0F, bluntest - k_needle_height, knife_excess});
  });
  field.heights = settled;
}

} // namespace

auto gully_relief(const GullySlope& slope, const GullyPattern& pattern) -> float {
  const float steepness = std::hypot(slope.gradient_x, slope.gradient_z);
  if (steepness < 1.0e-5F) {
    return slope.prominence;
  }
  Direction uphill{slope.gradient_x / steepness, slope.gradient_z / steepness};
  float presence = ease_out(steepness / k_gully_full_slope);
  float relief = slope.prominence;
  float height = 0.0F;
  float reach = 0.0F;
  float amplitude = 1.0F;
  std::uint32_t seed = pattern.seed;
  for (float width = pattern.widest_cells; width >= k_gully_finest_cells;
       width *= 0.5F) {
    const float length = std::max(std::hypot(uphill.x, uphill.z), 1.0e-5F);
    const Direction across{-uphill.z / length, uphill.x / length};
    const float patch = 1.0F / (width * k_gully_waves_per_patch);
    const Wave wave = stripes_across(slope.x * patch, slope.z * patch, across, seed);

    relief += (wave.crest - relief) * presence;
    height += relief * amplitude;
    reach += amplitude;

    const float tilt = std::copysign(k_gully_side_slope, -wave.side);
    uphill = {uphill.x + across.x * tilt, uphill.z + across.z * tilt};
    presence = (1.0F - std::pow(1.0F - presence, k_gully_detail)) *
               ease_out(std::abs(wave.side));
    amplitude *= k_gully_octave_gain;
    seed += 2U;
  }
  return reach > 0.0F ? height / reach : 0.0F;
}

void settle(const SettleField& field) {
  if (field.width < 3 || field.height < 3) {
    return;
  }
  carve_channels(field);
  std::vector<float> scratch(field.heights.size());
  for (int pass = 0; pass < k_slump_passes; ++pass) {
    slump(field, scratch);
  }
  for (int pass = 0; pass < k_frost_passes; ++pass) {
    blunt_crests(field, scratch);
  }
}

} // namespace Game::Map::Erosion
