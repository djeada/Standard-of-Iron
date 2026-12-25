#include "wall_town_side.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "util/box_field.h"

namespace Game::Systems {

namespace {

using Index = std::uint32_t;
using Neighbours = std::vector<std::vector<Index>>;

// Which pieces stand end to end. Those to either side of a tower do as well.
auto neighbours_of(std::span<const WallLinePiece> pieces,
                   std::span<const TurnedBox> towers) -> Neighbours {
  constexpr float k_cell = 6.0F;
  constexpr float k_seam = 0.5F;
  std::vector<TurnedBox> middles;
  middles.reserve(pieces.size());
  float longest = 0.0F;
  for (auto const& piece : pieces) {
    middles.push_back({.center_x = piece.middle.x, .center_z = piece.middle.z});
    longest = std::max(longest, piece.reach);
  }
  BoxField field;
  field.build(std::move(middles), k_cell);
  auto const for_each_beside = [&](PlanarPoint middle, float reach, auto&& visit) {
    field.for_each_near(middle, reach + longest + k_seam, [&](Index index) {
      auto const& piece = pieces[index];
      if (planar_length(piece.middle - middle) <= reach + piece.reach + k_seam) {
        visit(index);
      }
    });
  };

  Neighbours next(pieces.size());
  auto const link = [&](Index from, Index to) {
    if (from != to && pieces[from].owner_id == pieces[to].owner_id) {
      next[from].push_back(to);
    }
  };
  for (Index from = 0; from < pieces.size(); ++from) {
    for_each_beside(
        pieces[from].middle, pieces[from].reach, [&](Index to) { link(from, to); });
  }
  for (auto const& tower : towers) {
    std::vector<Index> beside;
    for_each_beside({.x = tower.center_x, .z = tower.center_z},
                    std::max(tower.half_x, tower.half_z),
                    [&](Index index) { beside.push_back(index); });
    for (Index const from : beside) {
      for (Index const to : beside) {
        link(from, to);
      }
    }
  }
  return next;
}

// Whether both pieces mean the same hand by `across`, seen along the line (1), or the
// other one (-1). 0 if the line does not lead from one to the other.
auto same_hand(const WallLinePiece& from, const WallLinePiece& to) -> float {
  constexpr float k_aside = 0.1F;
  auto const way = to.middle - from.middle;
  auto const hand = [way](PlanarPoint across) {
    return (way.x * across.z) - (way.z * across.x);
  };
  float const both = hand(from.across) * hand(to.across);
  return std::abs(both) <= k_aside * planar_dot(way, way) ? 0.0F
                                                          : std::copysign(1.0F, both);
}

// How far inside their sides the town lies, on average. A wall that bends has it where
// it bends to, however far off the rest is that its owner built.
auto depth_of_the_town(
    std::span<const WallLinePiece> pieces,
    const std::vector<Index>& line,
    const std::vector<float>& sides,
    const std::function<PlanarPoint(const WallLinePiece&)>& way_to_town) -> float {
  constexpr float k_bends = 1.5F;
  float const share = 1.0F / static_cast<float>(line.size());
  PlanarPoint middle;
  for (Index const index : line) {
    middle = middle + pieces[index].middle * share;
  }
  float within_the_bend = 0.0F;
  float towards_the_rest = 0.0F;
  for (Index const index : line) {
    auto const& piece = pieces[index];
    auto const inward = piece.across * (sides[index] * share);
    within_the_bend += planar_dot(inward, middle - piece.middle);
    towards_the_rest += planar_dot(inward, way_to_town(piece));
  }
  return std::abs(within_the_bend) > k_bends ? within_the_bend : towards_the_rest;
}

} // namespace

auto town_sides(std::span<const WallLinePiece> pieces,
                std::span<const TurnedBox> towers,
                const std::function<PlanarPoint(const WallLinePiece&)>& way_to_town)
    -> std::vector<float> {
  auto const next = neighbours_of(pieces, towers);
  std::vector<float> sides(pieces.size(), 0.0F);
  std::vector<Index> line;
  for (Index start = 0; start < pieces.size(); ++start) {
    if (sides[start] != 0.0F || pieces[start].across == PlanarPoint{}) {
      continue;
    }
    line.assign(1U, start);
    sides[start] = 1.0F;
    for (std::size_t at = 0; at < line.size(); ++at) {
      Index const from = line[at];
      for (Index const to : next[from]) {
        float const hand = same_hand(pieces[from], pieces[to]);
        if (sides[to] == 0.0F && hand != 0.0F) {
          sides[to] = sides[from] * hand;
          line.push_back(to);
        }
      }
    }
    if (depth_of_the_town(pieces, line, sides, way_to_town) < 0.0F) {
      for (Index const index : line) {
        sides[index] = -sides[index];
      }
    }
  }
  return sides;
}

} // namespace Game::Systems
