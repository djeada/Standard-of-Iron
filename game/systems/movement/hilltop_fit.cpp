#include "hilltop_fit.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <vector>

#include "core/component_core.h"
#include "systems/navigation/pathfinding.h"

namespace Game::Systems {
namespace {

constexpr float k_hill_separation = 0.6F;
constexpr float k_hill_body_spacing = 1.6F;

constexpr int k_scale_steps = 3;
constexpr int k_shift_rings = 6;
constexpr int k_shift_bearings = 8;
constexpr float k_shift_ring_width = 0.75F;
constexpr float k_tightening_cost = 6.0F;
constexpr float k_lip_margin = 0.6F;

struct Candidate {
  float tightening{0.0F};
  float shift_x{0.0F};
  float shift_z{0.0F};
  float cost{0.0F};
};

auto clear_of_the_lip(const HilltopBlock& block, float world_x, float world_z) -> bool {
  auto const cell = block.pathfinder.world_to_grid(world_x, world_z);
  return block.pathfinder.is_terrain_walkable(cell.x, cell.y) &&
         block.footing.holds(world_x, world_z) &&
         block.footing.holds(world_x + k_lip_margin, world_z) &&
         block.footing.holds(world_x - k_lip_margin, world_z) &&
         block.footing.holds(world_x, world_z + k_lip_margin) &&
         block.footing.holds(world_x, world_z - k_lip_margin);
}

auto build_candidates() -> std::vector<Candidate> {
  std::vector<Candidate> candidates;
  for (int step = 0; step <= k_scale_steps; ++step) {
    float const tightening =
        static_cast<float>(step) / static_cast<float>(k_scale_steps);
    float const tightening_cost = tightening * k_tightening_cost * 0.5F;
    candidates.push_back({tightening, 0.0F, 0.0F, tightening_cost});
    for (int ring = 1; ring <= k_shift_rings; ++ring) {
      float const reach = static_cast<float>(ring) * k_shift_ring_width;
      for (int bearing = 0; bearing < k_shift_bearings; ++bearing) {
        float const angle = static_cast<float>(bearing) * 2.0F *
                            std::numbers::pi_v<float> /
                            static_cast<float>(k_shift_bearings);
        candidates.push_back({tightening,
                              std::cos(angle) * reach,
                              std::sin(angle) * reach,
                              tightening_cost + reach});
      }
    }
  }
  std::stable_sort(candidates.begin(),
                   candidates.end(),
                   [](auto const& a, auto const& b) { return a.cost < b.cost; });
  return candidates;
}

auto men_off(const HilltopBlock& block,
             const HilltopFit& fit,
             std::size_t limit) -> std::size_t {
  float const yaw = block.transform.rotation.y * std::numbers::pi_v<float> / 180.0F;
  float const sin_yaw = std::sin(yaw);
  float const cos_yaw = std::cos(yaw);
  std::size_t off = 0U;
  for (auto const& slot : block.layout.live_slots) {
    float const x = block.frame_sign * slot.local_x * fit.scale;
    float const z = block.frame_sign * slot.local_z * fit.scale;
    float const world_x =
        block.transform.position.x + cos_yaw * x + sin_yaw * z + fit.shift_x;
    float const world_z =
        block.transform.position.z - sin_yaw * x + cos_yaw * z + fit.shift_z;
    if (!clear_of_the_lip(block, world_x, world_z)) {
      if (++off >= limit) {
        break;
      }
    }
  }
  return off;
}

} // namespace

auto tightest_hilltop_scale(const FormationCombat::FormationLayout& layout) -> float {
  float nearest = std::numeric_limits<float>::infinity();
  for (std::size_t first = 0; first < layout.all_slots.size(); ++first) {
    for (std::size_t second = first + 1; second < layout.all_slots.size(); ++second) {
      nearest = std::min(
          nearest,
          std::hypot(layout.all_slots[first].local_x - layout.all_slots[second].local_x,
                     layout.all_slots[first].local_z -
                         layout.all_slots[second].local_z));
    }
  }
  float const tightest =
      std::max(k_hill_separation, layout.body_radius * k_hill_body_spacing);
  return std::isfinite(nearest) && nearest > tightest ? tightest / nearest : 1.0F;
}

auto stands_whole(const HilltopBlock& block, const HilltopFit& fit) -> bool {
  return men_off(block, fit, 1U) == 0U;
}

auto search_hilltop_fit(const HilltopBlock& block, float tightest) -> HilltopFit {
  static const std::vector<Candidate> candidates = build_candidates();
  HilltopFit best{.scale = tightest};
  std::size_t fewest = block.layout.live_slots.size() + 1U;
  for (auto const& candidate : candidates) {
    HilltopFit const fit{.scale = 1.0F - (1.0F - tightest) * candidate.tightening,
                         .shift_x = candidate.shift_x,
                         .shift_z = candidate.shift_z};
    std::size_t const off = men_off(block, fit, fewest);
    if (off < fewest) {
      best = fit;
      fewest = off;
      if (off == 0U) {
        break;
      }
    }
  }
  return best;
}

} // namespace Game::Systems
