#pragma once

#include <array>
#include <cmath>
#include <cstdint>

#include "game/util/planar_math.h"
#include "game/util/turned_box.h"

// How a town wall is built: its stone, the walk along it, the stair and the ladder that
// lead up to that walk, and the gatehouse. What is drawn, what stops a body and where
// feet go all follow from these measures, in metres.
namespace Game::Systems::WallWalk {

// A wall is as tall as its walk lies high. The parapet before a man stays as high as he
// needs it, however tall the wall.
inline constexpr float k_deck_height = 3.60F;
inline constexpr float k_crest_height = k_deck_height + 0.95F;
// The stone to either side of its middle line, and how far a piece reaches along it.
inline constexpr float k_half_thickness = 0.48F;
inline constexpr float k_piece_half_length = 1.0F;

// The walk lies on the town side, so far out from the middle of the wall.
inline constexpr float k_deck_inner_edge = 0.26F;
inline constexpr float k_deck_outer_edge = 1.30F;
inline constexpr float k_deck_lane = 0.78F;
// Its boards, how far down the beams under them reach, and where the struts that carry
// them spring from the wall, over the head of any man beneath.
inline constexpr float k_deck_thickness = 0.06F;
inline constexpr float k_deck_underside = k_deck_height - 0.16F;
inline constexpr float k_strut_foot = k_deck_height - 1.15F;

// Which way the town lies from a piece of wall: one step square to a straight piece,
// one along either arm of a corner.
struct Inward {
  float x{0.0F};
  float z{0.0F};

  [[nodiscard]] constexpr auto none() const noexcept -> bool {
    return x == 0.0F && z == 0.0F;
  }
  [[nodiscard]] constexpr auto corner() const noexcept -> bool {
    return (x * x) + (z * z) > 1.5F;
  }
  [[nodiscard]] constexpr auto way() const noexcept -> PlanarPoint {
    return {.x = x, .z = z};
  }
  auto operator==(const Inward&) const -> bool = default;
};

// A spot seen from a piece of wall: so far along it, to the right of a man who looks
// out of the town, and so far in towards the town.
[[nodiscard]] constexpr auto beside(PlanarPoint wall,
                                    Inward inward,
                                    float along,
                                    float across) noexcept -> PlanarPoint {
  return {.x = wall.x + (inward.z * along) + (inward.x * across),
          .z = wall.z - (inward.x * along) + (inward.z * across)};
}

// Where men walk before a piece of wall, at a corner as well.
[[nodiscard]] constexpr auto lane_point(PlanarPoint wall,
                                        Inward inward) noexcept -> PlanarPoint {
  return beside(wall, inward, 0.0F, k_deck_lane);
}

// The four ways a wall can go on from a piece of it, as its connections name them.
struct Arm {
  std::uint8_t bit;
  PlanarPoint run;
};
inline constexpr std::array<Arm, 4> k_arms{Arm{1U << 0U, {0.0F, -1.0F}},
                                           Arm{1U << 1U, {1.0F, 0.0F}},
                                           Arm{1U << 2U, {0.0F, 1.0F}},
                                           Arm{1U << 3U, {-1.0F, 0.0F}}};

// One piece of a wall as it stands: which ways it goes on, which way its town lies, and
// whether it has a walk there and something that leads up to it. A stair goes down on
// one hand of a man who looks out of the town: the right (1) or the left (-1).
struct WallPiece {
  std::uint8_t connections{0};
  Inward inward;
  bool walk{false};
  std::int8_t stair{0};
  bool ladder{false};

  [[nodiscard]] constexpr auto has_access() const noexcept -> bool {
    return stair != 0 || ladder;
  }
  auto operator==(const WallPiece&) const -> bool = default;
};

// The boards of the walk lie in stretches, one beside either half of a straight piece
// and one beside each arm of a corner. Each is told by the middle of its half of the
// wall, seen from the middle of the piece, and by the way the town lies there.
inline constexpr float k_stretch_half_length = k_piece_half_length * 0.5F;
template <typename Visit>
constexpr void for_each_stretch(const WallPiece& piece, Visit&& visit) {
  if (!piece.walk) {
    return;
  }
  if (!piece.inward.corner()) {
    visit(beside({}, piece.inward, -k_stretch_half_length, 0.0F), piece.inward);
    visit(beside({}, piece.inward, k_stretch_half_length, 0.0F), piece.inward);
    return;
  }
  for (Arm const& arm : k_arms) {
    if ((piece.connections & arm.bit) != 0U) {
      visit(arm.run * k_stretch_half_length,
            arm.run.x != 0.0F ? Inward{0.0F, piece.inward.z}
                              : Inward{piece.inward.x, 0.0F});
    }
  }
}

// Round a corner one square plate covers the walk, laid from the middle of the wall out
// to the edge of the boards. It looks along the arm whose right hand is the other one.
inline constexpr float k_corner_plate = k_deck_outer_edge;
[[nodiscard]] constexpr auto corner_plate_facing(Inward corner) noexcept -> Inward {
  return {(corner.x - corner.z) * 0.5F, (corner.x + corner.z) * 0.5F};
}

// The stair stands against the edge of the walk and runs along the wall, over the next
// two pieces of it. It is solid down to the ground, and ends on a landing.
inline constexpr float k_stair_half_width = 0.42F;
inline constexpr float k_stair_lane = k_deck_outer_edge + k_stair_half_width;
inline constexpr float k_landing_from = -0.50F;
inline constexpr float k_landing_to = 0.42F;
inline constexpr float k_stair_foot = 4.82F;
inline constexpr int k_stair_steps = 16;
inline constexpr float k_tread_depth =
    (k_stair_foot - k_landing_to) / static_cast<float>(k_stair_steps);
inline constexpr float k_tread_rise = k_deck_height / static_cast<float>(k_stair_steps);

// One block of it, along the wall from its lower to its upper edge. The steps count
// from the ground, and the landing is the last.
struct StairBlock {
  float lower_edge;
  float upper_edge;
  float top;

  [[nodiscard]] constexpr auto middle() const noexcept -> float {
    return (lower_edge + upper_edge) * 0.5F;
  }
  [[nodiscard]] constexpr auto half_depth() const noexcept -> float {
    return (lower_edge - upper_edge) * 0.5F;
  }
};
inline constexpr int k_stair_blocks = k_stair_steps + 1;
[[nodiscard]] constexpr auto stair_block(int step) noexcept -> StairBlock {
  if (step >= k_stair_steps) {
    return {k_landing_to, k_landing_from, k_deck_height};
  }
  auto const below = static_cast<float>(step);
  return {k_stair_foot - (k_tread_depth * below),
          k_stair_foot - (k_tread_depth * (below + 1.0F)),
          k_tread_rise * (below + 1.0F)};
}

// The ground under the whole of it, on the hand it goes down.
[[nodiscard]] constexpr auto
stair_ground(PlanarPoint wall, Inward inward, int hand) noexcept -> TurnedBox {
  float const middle =
      (k_landing_from + k_stair_foot) * 0.5F * static_cast<float>(hand);
  return box_facing(beside(wall, inward, middle, k_stair_lane),
                    inward.way(),
                    (k_stair_foot - k_landing_from) * 0.5F,
                    k_stair_half_width);
}

// The masonry behind it, under the walk and up against the wall.
[[nodiscard]] constexpr auto
stair_pier(PlanarPoint wall, Inward inward, int hand) noexcept -> TurnedBox {
  float const middle =
      (k_landing_from + k_stair_foot) * 0.5F * static_cast<float>(hand);
  return box_facing(
      beside(wall, inward, middle, (k_half_thickness + k_deck_outer_edge) * 0.5F),
      inward.way(),
      (k_stair_foot - k_landing_from) * 0.5F,
      (k_deck_outer_edge - k_half_thickness) * 0.5F);
}

// The open ground before its lowest step. Whoever goes up lines up from its middle, and
// whoever comes down draws up about it.
[[nodiscard]] constexpr auto
stair_approach(PlanarPoint wall, Inward inward, int hand) noexcept -> TurnedBox {
  constexpr float k_half_length = 1.4F;
  constexpr float k_half_width = 1.4F;
  return box_facing(beside(wall,
                           inward,
                           (k_stair_foot + k_half_length) * static_cast<float>(hand),
                           k_deck_outer_edge + k_half_width),
                    inward.way(),
                    k_half_length,
                    k_half_width);
}

// A ladder leans on the edge of the walk, so nearly upright that whoever climbs it has
// every rung before him.
inline constexpr float k_ladder_run = 0.24F;
inline constexpr float k_ladder_half_width = 0.24F;
inline constexpr int k_ladder_rungs = 12;
inline constexpr float k_ladder_lane = k_deck_outer_edge + (k_ladder_run * 0.5F);
[[nodiscard]] constexpr auto ladder_ground(PlanarPoint wall,
                                           Inward inward) noexcept -> TurnedBox {
  return box_facing(beside(wall, inward, 0.0F, k_ladder_lane),
                    inward.way(),
                    k_ladder_half_width + 0.06F,
                    k_ladder_run * 0.5F);
}

// The stone of a piece: one block where it goes straight on. Where it turns, the post
// in the middle and an arm each way it goes.
template <typename Visit>
constexpr void for_each_stone(const WallPiece& piece, Visit&& visit) {
  // Neighbours reach a finger into each other, so that nobody slips between them.
  constexpr float k_reach = k_piece_half_length + 0.01F;
  if (!piece.inward.corner()) {
    visit(box_facing({}, piece.inward.way(), k_reach, k_half_thickness));
    return;
  }
  visit(TurnedBox{.half_x = k_half_thickness, .half_z = k_half_thickness});
  for (Arm const& arm : k_arms) {
    if ((piece.connections & arm.bit) != 0U) {
      visit(box_facing(
          arm.run * (k_reach * 0.5F), arm.run, k_half_thickness, k_reach * 0.5F));
    }
  }
}

// All that a piece of wall is made of, seen from its middle.
template <typename Visit>
constexpr void for_each_mass(const WallPiece& piece, Visit&& visit) {
  constexpr float k_boards_from_the_wall =
      (k_deck_inner_edge + k_deck_outer_edge) * 0.5F;
  constexpr float k_boards_half_width = (k_deck_outer_edge - k_deck_inner_edge) * 0.5F;
  for_each_stone(piece, [&](const TurnedBox& stone) {
    visit(Mass{.ground = stone, .top = k_crest_height});
  });
  for_each_stretch(piece, [&](PlanarPoint middle, Inward inward) {
    visit(
        Mass{.ground = box_facing(beside(middle, inward, 0.0F, k_boards_from_the_wall),
                                  inward.way(),
                                  k_stretch_half_length,
                                  k_boards_half_width),
             .bottom = k_deck_underside,
             .top = k_deck_height});
  });
  if (piece.walk && piece.inward.corner()) {
    constexpr float k_half_plate = k_corner_plate * 0.5F;
    visit(Mass{.ground = {.center_x = piece.inward.x * k_half_plate,
                          .center_z = piece.inward.z * k_half_plate,
                          .half_x = k_half_plate,
                          .half_z = k_half_plate},
               .bottom = k_deck_underside,
               .top = k_deck_height});
  }
  auto const hand = static_cast<float>(piece.stair);
  for (int step = 0; piece.stair != 0 && step < k_stair_blocks; ++step) {
    auto const block = stair_block(step);
    visit(Mass{.ground = box_facing(
                   beside({}, piece.inward, block.middle() * hand, k_stair_lane),
                   piece.inward.way(),
                   block.half_depth(),
                   k_stair_half_width),
               .top = block.top});
  }
  if (piece.stair != 0) {
    visit(Mass{.ground = stair_pier({}, piece.inward, piece.stair),
               .top = k_deck_underside});
  }
  if (piece.ladder) {
    visit(Mass{.ground = ladder_ground({}, piece.inward), .top = k_deck_height});
  }
}

// The bridge of a siege tower comes down on the crest, its boards a hand below.
inline constexpr float k_siege_bridge_height = k_crest_height - 0.04F;

// The gatehouse: two square towers either side of the road and a bridge between them.
// It takes the place of three pieces of wall, and its towers stand on the next two. The
// road must clear the veteran canopy (3.03 m at scale 2.1), with room for its
// stride even as the grates reach the passable threshold.
struct Gatehouse {
  float passage_half;
  float tower_half;
  float tower_top;
  float bridge_half_across;
  float passage_top;
  float bridge_top;

  [[nodiscard]] constexpr auto tower_offset() const noexcept -> float {
    return passage_half + tower_half;
  }
  [[nodiscard]] constexpr auto half_span() const noexcept -> float {
    return passage_half + (2.0F * tower_half);
  }
  [[nodiscard]] constexpr auto times(float scale) const noexcept -> Gatehouse {
    return {passage_half * scale,
            tower_half * scale,
            tower_top * scale,
            bridge_half_across * scale,
            passage_top * scale,
            bridge_top * scale};
  }
};
// The two half-height grates stack side by side over the open road.
inline constexpr float k_passage_height = 6.90F;
inline constexpr float k_gallery_top = 1.5F * k_passage_height + 0.15F;
inline constexpr Gatehouse k_gatehouse{.passage_half = 3.0F * k_piece_half_length,
                                       .tower_half = 1.20F,
                                       .tower_top = k_gallery_top + 1.95F,
                                       .bridge_half_across = 0.915F,
                                       .passage_top = k_passage_height,
                                       .bridge_top = k_gallery_top};

// Its towers and its bridge, seen from the middle of the road, which goes along `road`.
template <typename Visit>
constexpr void for_each_gate_mass(PlanarPoint road, Visit&& visit) {
  constexpr auto const& gate = k_gatehouse;
  for (float const side : {gate.tower_offset(), -gate.tower_offset()}) {
    visit(Mass{.ground = box_facing({.x = road.z * side, .z = road.x * side},
                                    road,
                                    gate.tower_half,
                                    gate.tower_half),
               .top = gate.tower_top});
  }
  visit(Mass{.ground = box_facing({}, road, gate.passage_half, gate.bridge_half_across),
             .bottom = gate.passage_top,
             .top = gate.bridge_top});
}

// Two grates shut the passage, one above the other. Both run up into the bridge, the
// lower one twice as far. What an open gate leaves free, from the ground up.
[[nodiscard]] constexpr auto portcullis_lift(const Gatehouse& gate,
                                             float open_amount) noexcept -> float {
  return gate.passage_top * open_amount * open_amount * (3.0F - (2.0F * open_amount));
}

// The grates as they hang with so much free below them.
[[nodiscard]] constexpr auto grates(PlanarPoint road, float lift) noexcept -> Mass {
  constexpr float k_half_depth = 0.20F;
  return {.ground = box_facing({}, road, k_gatehouse.passage_half, k_half_depth),
          .bottom = lift > 0.0F ? lift : Mass::k_to_its_foot,
          .top = k_gatehouse.passage_top};
}

// A place somebody points at belongs to the walk if it lies on the wall or its boards.
[[nodiscard]] inline auto
is_wall_walk_order(PlanarPoint wall, Inward inward, PlanarPoint at) noexcept -> bool {
  constexpr float k_lane_reach = 0.8F;
  constexpr float k_line_reach = 0.6F;
  constexpr float k_along_reach = k_piece_half_length + 0.05F;
  constexpr float k_beyond_the_edge = 0.25F;
  auto const from_the_wall = at - wall;
  if (planar_length(at - lane_point(wall, inward)) <= k_lane_reach ||
      planar_length(from_the_wall) <= k_line_reach) {
    return true;
  }
  float const along = (from_the_wall.x * inward.z) - (from_the_wall.z * inward.x);
  float const across = planar_dot(from_the_wall, inward.way());
  return !inward.none() && !inward.corner() && std::abs(along) <= k_along_reach &&
         across >= -k_line_reach && across <= k_deck_outer_edge + k_beyond_the_edge;
}

} // namespace Game::Systems::WallWalk
