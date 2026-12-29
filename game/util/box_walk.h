#pragma once

#include <optional>
#include <span>

#include "turned_box.h"

// How somebody on foot gets past boxes that stand in his way.
namespace Game::Systems {

using Boxes = std::span<const TurnedBox>;

// How far a circle of `radius` reaches into the deepest of them; 0 or less when it
// stands clear.
[[nodiscard]] auto deepest_overlap(Boxes boxes, PlanarPoint at, float radius) -> float;

// The nearest place `berth` away from them all, or nothing for one who has that.
[[nodiscard]] auto
clear_place(Boxes boxes, PlanarPoint at, float berth) -> std::optional<PlanarPoint>;

// How far one who heads along `heading` steps aside for what lies ahead, sooner and
// further the nearer it is.
[[nodiscard]] auto side_step(Boxes boxes,
                             PlanarPoint at,
                             PlanarPoint heading,
                             float berth,
                             float lookahead) -> PlanarPoint;

// The share of the way that is open before this box, grown by `berth`, stops him. One
// he already stands in does not.
[[nodiscard]] auto open_share(const TurnedBox& box,
                              PlanarPoint from,
                              PlanarPoint to,
                              float berth = 0.0F) -> float;

// Fraction of a disc's step before it enters the box. A tangent step is clear,
// as is moving out of an overlap left by a newly placed building.
[[nodiscard]] auto open_disc_share(const TurnedBox& box,
                                   PlanarPoint from,
                                   PlanarPoint to,
                                   float radius) -> float;

struct Blockage {
  const TurnedBox* box{nullptr};
  float open{1.0F};
};

// The first of them in his way.
[[nodiscard]] auto first_blockage(Boxes boxes,
                                  PlanarPoint from,
                                  PlanarPoint to,
                                  float radius = 0.0F) -> Blockage;

// Keep the part of a step along the first face or rounded corner it meets.
[[nodiscard]] auto slide_disc(Boxes boxes,
                              PlanarPoint from,
                              PlanarPoint step,
                              float radius) -> PlanarPoint;

// The corner by which he gets round the first box in his way: `berth` from its faces
// and `margin` more. Only corners he `may_use` count. A box that holds his goal within
// that berth is not gone round: reaching one corner would only make the next look
// better, for ever.
template <typename MayUse>
[[nodiscard]] auto way_round(Boxes boxes,
                             PlanarPoint from,
                             PlanarPoint to,
                             float berth,
                             float margin,
                             MayUse&& may_use) -> std::optional<PlanarPoint> {
  constexpr float k_skin = 0.02F;
  Blockage first;
  for (auto const& box : boxes) {
    float const open = open_share(box, from, to, berth - k_skin);
    if (open < first.open && !box.holds(to, berth - k_skin)) {
      first = {.box = &box, .open = open};
    }
  }
  if (first.box == nullptr) {
    return std::nullopt;
  }
  auto const& box = *first.box;
  auto const corner =
      box_detour_corner(box.local(from),
                        box.local(to),
                        box.half_x + berth,
                        box.half_z + berth,
                        margin,
                        [&](PlanarPoint at) { return may_use(box.world(at)); });
  return corner.has_value() ? std::optional(box.world(*corner)) : std::nullopt;
}

} // namespace Game::Systems
