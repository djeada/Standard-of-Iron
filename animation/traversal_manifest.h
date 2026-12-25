#pragma once

#include <cstdint>
#include <span>

#include "animation/pose_manifest.h"

namespace Animation {

enum class TraversalLimb : std::uint8_t {
  HandL,
  HandR,
  FootL,
  FootR
};

// A hand or a foot that rests on something from one phase to another. `at` is
// measured from the edge the move is about, like the path of the body.
struct TraversalHold {
  TraversalLimb limb{};
  float from{0.0F};
  float to{0.0F};
  PoseVec3 at{};
  float toe{0.0F};
};

// Moves in which the hands do the work and the stone is in front of him.
[[nodiscard]] constexpr auto traversal_is_on_wall(TraversalMove move) noexcept -> bool {
  return move == TraversalMove::WallRun || move == TraversalMove::Climb ||
         move == TraversalMove::Mantle;
}

[[nodiscard]] auto
traversal_holds(TraversalMove move) noexcept -> std::span<const TraversalHold>;

// Where the body stands on its way through a move, in its own metres from the
// edge it is about: the lip of a wall, the top of whatever is vaulted, the hold
// a hand has just taken, the place it stands in astride a horse. Whoever moves the
// body follows this and the hands and feet keep their places on the stone.
[[nodiscard]] auto traversal_path(TraversalMove move, float phase) noexcept -> PoseVec3;

// How many degrees he is turned from the way the thing faces that he moves about.
// Only a horse has a head to turn to.
[[nodiscard]] auto traversal_turn(TraversalMove move, float phase) noexcept -> float;

// How far up a move takes him from beginning to end, in his own metres.
[[nodiscard]] inline auto traversal_rise(TraversalMove move) noexcept -> float {
  return traversal_path(move, 1.0F).y - traversal_path(move, 0.0F).y;
}

[[nodiscard]] auto resolve_traversal_pose(TraversalMove move,
                                          float phase) noexcept -> HumanoidJoints;

} // namespace Animation
