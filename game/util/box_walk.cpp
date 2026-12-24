#include "box_walk.h"

#include <algorithm>
#include <cmath>

namespace Game::Systems {

namespace {

// The nearest place `berth` away from this one box, for one who is nearer.
auto clear_of_box(const TurnedBox& box, PlanarPoint at, float berth) -> PlanarPoint {
  PlanarPoint const within = box.local(at);
  PlanarPoint const face{.x = std::clamp(within.x, -box.half_x, box.half_x),
                         .z = std::clamp(within.z, -box.half_z, box.half_z)};
  PlanarPoint const off = within - face;
  float const distance = planar_length(off);
  return distance > 1.0e-6F ? box.world(face + (off * (berth / distance)))
                            : at + box.way_out(at, berth);
}

} // namespace

auto deepest_overlap(Boxes boxes, PlanarPoint at, float radius) -> float {
  float deepest = 0.0F;
  for (auto const& box : boxes) {
    deepest = std::max(deepest, radius - box.distance_to(at));
  }
  return deepest;
}

auto clear_place(Boxes boxes,
                 PlanarPoint at,
                 float berth) -> std::optional<PlanarPoint> {
  // Clear of one, he may stand in the next.
  constexpr int k_passes = 4;
  // Whoever was sent to the very edge of his berth has it, however that was rounded.
  constexpr float k_rounding = 1.0e-3F;
  bool moved = false;
  bool still_moving = true;
  for (int pass = 0; pass < k_passes && still_moving; ++pass) {
    still_moving = false;
    for (auto const& box : boxes) {
      if (box.distance_to(at) < berth - k_rounding) {
        at = clear_of_box(box, at, berth);
        still_moving = true;
      }
    }
    moved = moved || still_moving;
  }
  return moved ? std::optional(at) : std::nullopt;
}

auto side_step(Boxes boxes,
               PlanarPoint at,
               PlanarPoint heading,
               float berth,
               float lookahead) -> PlanarPoint {
  // This far beyond its edge a box still draws the files in a little.
  constexpr float k_band = 1.2F;
  float const pace = planar_length(heading.x, heading.z);
  if (pace < 1.0e-4F) {
    return {};
  }
  PlanarPoint const along{.x = heading.x / pace, .z = heading.z / pace};
  PlanarPoint const across{.x = along.z, .z = -along.x};
  float shift = 0.0F;
  for (auto const& box : boxes) {
    PlanarPoint const his_along = box.into_body(along.x, along.z);
    PlanarPoint const his_across = box.into_body(across.x, across.z);
    float const half_along = (box.half_x * std::abs(his_along.x)) +
                             (box.half_z * std::abs(his_along.z)) + berth;
    float const half_across = (box.half_x * std::abs(his_across.x)) +
                              (box.half_z * std::abs(his_across.z)) + berth;
    PlanarPoint const to_box{.x = box.center_x - at.x, .z = box.center_z - at.z};
    float const ahead = (to_box.x * along.x) + (to_box.z * along.z);
    float const beside = -((to_box.x * across.x) + (to_box.z * across.z));
    float const gap = std::abs(ahead) - half_along;
    float const reach = half_across + k_band;
    if (gap >= lookahead || std::abs(beside) >= reach) {
      continue;
    }
    float const nearness = std::clamp(1.0F - (gap / lookahead), 0.0F, 1.0F);
    float const ease = nearness * nearness * (3.0F - (2.0F * nearness));
    float const squeezed = half_across + (std::abs(beside) * k_band / reach);
    float const wanted = ((beside < 0.0F ? -squeezed : squeezed) - beside) * ease;
    if (std::abs(wanted) > std::abs(shift)) {
      shift = wanted;
    }
  }
  return {.x = across.x * shift, .z = across.z * shift};
}

auto open_share(const TurnedBox& box,
                PlanarPoint from,
                PlanarPoint to,
                float berth) -> float {
  float const half_x = box.half_x + berth;
  float const half_z = box.half_z + berth;
  PlanarPoint const start = box.local(from);
  PlanarPoint const end = box.local(to);
  bool const passes_by =
      std::max(start.x, end.x) <= -half_x || std::min(start.x, end.x) >= half_x ||
      std::max(start.z, end.z) <= -half_z || std::min(start.z, end.z) >= half_z;
  bool const stands_in_it = std::abs(start.x) < half_x && std::abs(start.z) < half_z;
  return passes_by || stands_in_it
             ? 1.0F
             : segment_box_entry(start, end, half_x, half_z).value_or(1.0F);
}

auto first_blockage(Boxes boxes, PlanarPoint from, PlanarPoint to) -> Blockage {
  Blockage first;
  for (auto const& box : boxes) {
    float const open = open_share(box, from, to);
    if (open < first.open) {
      first = {.box = &box, .open = open};
    }
  }
  return first;
}

} // namespace Game::Systems
