#include "box_walk.h"

#include <algorithm>
#include <cmath>

namespace Game::Systems {

namespace {

// Companies share a list of nearby obstacles. Most are out of reach of any
// one soldier's step. The sum of the half extents bounds both axes at every
// rotation, so distant boxes need no transformation into local coordinates.
auto within_reach(const TurnedBox& box, PlanarPoint at, float x, float z) -> bool {
  float const extent = box.half_x + box.half_z;
  return std::abs(box.center_x - at.x) <= extent + x &&
         std::abs(box.center_z - at.z) <= extent + z;
}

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
    if (within_reach(box, at, radius, radius)) {
      deepest = std::max(deepest, radius - box.distance_to(at));
    }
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
      if (within_reach(box, at, berth, berth) &&
          box.distance_to(at) < berth - k_rounding) {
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

auto open_disc_share(const TurnedBox& box,
                     PlanarPoint from,
                     PlanarPoint to,
                     float radius) -> float {
  auto const start = box.local(from);
  auto const end = box.local(to);
  // Projecting two points on a turned face back into its frame can put
  // either one a few ulps inside. Let a tangent pass without shortening
  // the measured distance to a face we actually cross.
  constexpr float k_rounding = 5.0e-5F;
  float const half_x = box.half_x + radius;
  float const half_z = box.half_z + radius;
  if (std::max(start.x, end.x) <= -half_x + k_rounding ||
      std::min(start.x, end.x) >= half_x - k_rounding ||
      std::max(start.z, end.z) <= -half_z + k_rounding ||
      std::min(start.z, end.z) >= half_z - k_rounding) {
    return 1.0F;
  }
  auto const entry = segment_box_entry(start, end, half_x, half_z);
  if (!entry) {
    return 1.0F;
  }
  auto const step = end - start;
  auto const hit = start + step * *entry;
  auto const across = std::abs(hit.x) - box.half_x;
  auto const along = std::abs(hit.z) - box.half_z;
  if (across <= 0.0F || along <= 0.0F) {
    // At a face the expanded rectangle is exact. If already inside, allow
    // motion away from the nearest face, never a shortcut through the box.
    if (*entry == 0.0F) {
      bool const away_x = across >= along && hit.x * step.x >= 0.0F;
      bool const away_z = along >= across && hit.z * step.z >= 0.0F;
      return away_x || away_z ? 1.0F : 0.0F;
    }
    return *entry;
  }

  // In a corner of that rectangle only the quarter circle is solid.
  // Solve the ray/circle intersection from the rectangle entry to avoid
  // subtracting large world coordinates in the quadratic.
  PlanarPoint const off{.x = std::copysign(across, hit.x),
                        .z = std::copysign(along, hit.z)};
  float const toward = -planar_dot(off, step);
  if (toward <= 0.0F) {
    return 1.0F;
  }
  float const gap = planar_dot(off, off) - radius * radius;
  float const discriminant = toward * toward - planar_dot(step, step) * gap;
  if (discriminant <= 0.0F) {
    return 1.0F;
  }
  float const inside = std::max(gap, 0.0F) / (toward + std::sqrt(discriminant));
  return std::min(1.0F, *entry + inside);
}

auto first_blockage(Boxes boxes,
                    PlanarPoint from,
                    PlanarPoint to,
                    float radius) -> Blockage {
  Blockage first;
  float const reach_x = radius + std::abs(to.x - from.x);
  float const reach_z = radius + std::abs(to.z - from.z);
  for (auto const& box : boxes) {
    if (!within_reach(box, from, reach_x, reach_z)) {
      continue;
    }
    float const open = radius > 0.0F ? open_disc_share(box, from, to, radius)
                                     : open_share(box, from, to);
    if (open < first.open) {
      first = {.box = &box, .open = open};
    }
  }
  return first;
}

auto slide_disc(Boxes boxes,
                PlanarPoint from,
                PlanarPoint step,
                float radius) -> PlanarPoint {
  auto const hit = first_blockage(boxes, from, from + step, radius);
  if (hit.box == nullptr) {
    return step;
  }
  auto const& box = *hit.box;
  auto const at = box.local(from + step * hit.open);
  PlanarPoint const off{.x = at.x - std::clamp(at.x, -box.half_x, box.half_x),
                        .z = at.z - std::clamp(at.z, -box.half_z, box.half_z)};
  float const length = planar_length(off);
  if (length < 1.0e-6F) {
    return step * hit.open;
  }
  auto const normal = box.out_of_body(off.x, off.z) * (1.0F / length);
  // Leave enough room for roundoff on a turned face. Check the actual
  // displacement again: sliding along one box can enter its neighbour.
  constexpr float k_skin = 1.0e-4F;
  float const inward = std::max(0.0F, -planar_dot(step, normal));
  auto const slide =
      step + normal * (inward * (1.0F - hit.open) + std::min(inward, k_skin));
  return slide * first_blockage(boxes, from, from + slide, radius).open;
}

} // namespace Game::Systems
