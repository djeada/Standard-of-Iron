#include "wall_walk_network.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <ranges>
#include <set>
#include <utility>

#include "led_ground.h"

namespace Game::Systems {

namespace {

namespace WW = WallWalk;
using Index = WallWalkNetwork::Index;

constexpr std::uint32_t k_no_walk = std::numeric_limits<std::uint32_t>::max();

auto stone_between(const BoxField& stones, PlanarPoint from, PlanarPoint to) -> bool {
  auto const way = to - from;
  bool stopped = false;
  stones.for_each_within(from + way * 0.5F,
                         std::abs(way.x) * 0.5F,
                         std::abs(way.z) * 0.5F,
                         [&](Index index) {
                           auto const& stone = stones.boxes()[index];
                           stopped = stopped || segment_box_entry(stone.local(from),
                                                                  stone.local(to),
                                                                  stone.half_x,
                                                                  stone.half_z);
                         });
  return stopped;
}

auto meets_stone(const BoxField& stones, const TurnedBox& ground) -> bool {
  bool met = false;
  stones.for_each_within(
      {.x = ground.center_x, .z = ground.center_z},
      ground.bounds_half_x(),
      ground.bounds_half_z(),
      [&](Index index) { met = met || overlap(ground, stones.boxes()[index]); });
  return met;
}

// Some maps lay two pieces of wall on one another where two runs of it meet. One of
// them is enough to stand on.
void keep_one_to_a_spot(std::vector<WallWalkNetwork::Place>& places) {
  constexpr float k_per_metre = 10.0F;
  std::set<std::pair<long, long>> taken;
  std::erase_if(places, [&taken](const WallWalkNetwork::Place& place) {
    return !taken
                .emplace(std::lround(place.middle.x * k_per_metre),
                         std::lround(place.middle.z * k_per_metre))
                .second;
  });
}

} // namespace

void WallWalkNetwork::lay(std::vector<Place> places,
                          std::vector<TurnedBox> stones,
                          const std::vector<Ladder>& ladders) {
  constexpr float k_place_cell = 4.0F;
  keep_one_to_a_spot(places);
  auto const before = std::exchange(m_places, std::move(places));
  std::vector<TurnedBox> middles;
  middles.reserve(m_places.size());
  for (auto const& place : m_places) {
    middles.push_back({.center_x = place.middle.x, .center_z = place.middle.z});
  }
  m_field.build(std::move(middles), k_place_cell);
  BoxField stone_field;
  stone_field.build(std::move(stones), k_place_cell);
  join_places(stone_field);
  number_walks();
  build_stairs(stone_field);
  hang_ladders(ladders);
  auto const same = [](const Place& one, const Place& other) {
    return one.wall == other.wall && one.owner_id == other.owner_id &&
           one.middle == other.middle && one.piece == other.piece &&
           one.next == other.next;
  };
  m_revision += std::ranges::equal(before, m_places, same) ? 0U : 1U;
}

void WallWalkNetwork::join_places(const BoxField& stones) {
  constexpr float k_highest_step = 0.7F;
  for (Index from = 0; from < m_places.size(); ++from) {
    auto& place = m_places[from];
    m_field.for_each_within(place.middle, k_step_reach, k_step_reach, [&](Index to) {
      auto const& other = m_places[to];
      if (to != from && other.owner_id == place.owner_id &&
          std::abs(other.foot - place.foot) <= k_highest_step &&
          planar_length(other.middle - place.middle) <= k_step_reach &&
          !stone_between(stones, place.lane(), other.lane())) {
        place.next.push_back(to);
      }
    });
  }
}

void WallWalkNetwork::number_walks() {
  for (auto& place : m_places) {
    place.walk = k_no_walk;
  }
  m_walk_has_access.clear();
  std::vector<Index> open;
  for (Index start = 0; start < m_places.size(); ++start) {
    if (m_places[start].walk != k_no_walk) {
      continue;
    }
    auto const walk = static_cast<std::uint32_t>(m_walk_has_access.size());
    m_walk_has_access.push_back(false);
    m_places[start].walk = walk;
    open.assign(1U, start);
    while (!open.empty()) {
      auto const at = open.back();
      open.pop_back();
      for (Index const next : m_places[at].next) {
        if (m_places[next].walk == k_no_walk) {
          m_places[next].walk = walk;
          open.push_back(next);
        }
      }
    }
  }
}

// A stair is solid and may stand free. Where the ground rises, its lowest steps lie in
// it. Nothing may be in its way or stand before it: no stone, no house, no tree, and no
// walk or stair of another piece.
auto WallWalkNetwork::fits_a_stair(Index at,
                                   int hand,
                                   const BoxField& stones) const -> bool {
  constexpr float k_ground_falls = 0.25F;
  constexpr float k_ground_rises = 1.20F;
  constexpr float k_a_pace_before = WW::k_stair_foot + 0.8F;
  constexpr float k_touching = 0.02F;
  auto const& host = m_places[at];
  auto const inward = host.piece.inward;
  auto const steps = WW::stair_ground(host.middle, inward, hand).grown(-k_touching);
  auto const before = WW::stair_approach(host.middle, inward, hand).grown(-k_touching);
  if (!host.is_straight() || meets_stone(stones, steps) ||
      meets_stone(stones, before)) {
    return false;
  }
  for (float const along : {0.0F, WW::k_stair_foot * 0.5F, k_a_pace_before}) {
    auto const spot = WW::beside(
        host.middle, inward, along * static_cast<float>(hand), WW::k_stair_lane);
    float const ground_there = LedGround::surface_height(spot.x, spot.z) - host.foot;
    if (ground_there < -k_ground_falls || ground_there > k_ground_rises) {
      return false;
    }
  }
  constexpr float k_about = 2.0F * WW::k_stair_foot;
  bool in_the_way = false;
  m_field.for_each_within(
      {.x = steps.center_x, .z = steps.center_z}, k_about, k_about, [&](Index other) {
        auto const& place = m_places[other];
        WW::for_each_mass(place.piece, [&](const Mass& mass) {
          auto const ground = mass.ground.moved(place.middle);
          in_the_way = in_the_way || overlap(steps, ground) || overlap(before, ground);
        });
      });
  return !in_the_way;
}

auto WallWalkNetwork::stair_hand(Index at,
                                 const BoxField& stones) const -> std::int8_t {
  for (std::int8_t const hand : {std::int8_t{1}, std::int8_t{-1}}) {
    if (fits_a_stair(at, hand, stones)) {
      return hand;
    }
  }
  return 0;
}

void WallWalkNetwork::build_stair(Index at, const BoxField& stones) {
  m_places[at].piece.stair = stair_hand(at, stones);
  m_walk_has_access[m_places[at].walk] = true;
}

// One stair to so much wall, always at the same spots of it. A walk that none of those
// falls on gets its stair at its oldest piece with room for one.
void WallWalkNetwork::build_stairs(const BoxField& stones) {
  constexpr float k_one_stair_every = 16.0F;
  std::vector<std::optional<Index>> oldest(m_walk_has_access.size());
  for (Index at = 0; at < m_places.size(); ++at) {
    auto& place = m_places[at];
    if (stair_hand(at, stones) == 0) {
      continue;
    }
    auto const run = WW::beside({}, place.piece.inward, 1.0F, 0.0F);
    float const along = planar_dot(place.middle, run);
    float const past =
        along - (std::floor(along / k_one_stair_every) * k_one_stair_every);
    float to_its_end = 2.0F * WW::k_piece_half_length;
    for (Index const next : place.next) {
      float const ahead = planar_dot(m_places[next].middle - place.middle, run);
      if (ahead > 0.0F) {
        to_its_end = std::min(to_its_end, ahead);
      }
    }
    if (past < to_its_end) {
      build_stair(at, stones);
    }
    auto& first = oldest[place.walk];
    if (!first || place.wall < m_places[*first].wall) {
      first = at;
    }
  }
  for (auto const& first : oldest) {
    if (first && !m_walk_has_access[m_places[*first].walk]) {
      build_stair(*first, stones);
    }
  }
}

void WallWalkNetwork::hang_ladders(const std::vector<Ladder>& ladders) {
  constexpr float k_town_side = 0.2F;
  for (auto const& ladder : ladders) {
    auto const host = ladder_host(ladder.owner_id, ladder.at);
    if (!host || host->across < k_town_side) {
      continue;
    }
    auto& place = m_places[host->place];
    if (place.piece.ladder && !ladder.standing) {
      continue;
    }
    place.ladder = ladder.id;
    place.piece.ladder = ladder.standing;
    m_walk_has_access[place.walk] = m_walk_has_access[place.walk] || ladder.standing;
  }
}

auto WallWalkNetwork::distances_from(Index from) const -> std::vector<float> {
  constexpr float k_nowhere = -1.0F;
  std::vector<float> distances(m_places.size(), k_nowhere);
  std::deque<Index> open{from};
  distances[from] = 0.0F;
  while (!open.empty()) {
    auto const at = open.front();
    open.pop_front();
    for (Index const next : m_places[at].next) {
      if (distances[next] < 0.0F) {
        distances[next] =
            distances[at] + planar_length(m_places[next].lane() - m_places[at].lane());
        open.push_back(next);
      }
    }
  }
  return distances;
}

auto WallWalkNetwork::way_between(Index from, Index to) const -> std::vector<Index> {
  auto const left = distances_from(to);
  std::vector<Index> way;
  if (left[from] < 0.0F) {
    return way;
  }
  way.push_back(from);
  while (way.back() != to) {
    auto const& next = m_places[way.back()].next;
    way.push_back(
        *std::ranges::min_element(next, {}, [&](Index index) { return left[index]; }));
  }
  return way;
}

auto WallWalkNetwork::access_between(PlanarPoint ground,
                                     Index place,
                                     std::span<const PlanarPoint> taken) const
    -> std::optional<Access> {
  // Nobody goes over a ladder who is as soon up a stair.
  constexpr float k_ladder_detour = 4.0F;
  auto const distances = distances_from(place);
  std::optional<Access> best;
  for (Index at = 0; at < m_places.size(); ++at) {
    auto const& access = m_places[at];
    if (distances[at] < 0.0F || !access.piece.has_access()) {
      continue;
    }
    auto const foot = foot_of(at);
    float const effort = distances[at] + planar_length(foot - ground) +
                         (access.piece.stair != 0 ? 0.0F : k_ladder_detour) +
                         WW::wait_at(foot, taken);
    if (!best || effort < best->effort) {
      best = {.place = at, .effort = effort};
    }
  }
  return best;
}

auto WallWalkNetwork::access_before(PlanarPoint here,
                                    float reach,
                                    std::uint32_t walk) const -> std::optional<Index> {
  std::optional<Index> best;
  float const about = reach + WW::k_stair_foot + k_step_reach;
  m_field.for_each_within(here, about, about, [&](Index at) {
    auto const& access = m_places[at];
    if (access.walk != walk || !access.piece.has_access()) {
      return;
    }
    float const off = planar_length(foot_of(at) - here);
    if (off <= reach) {
      reach = off;
      best = at;
    }
  });
  return best;
}

auto WallWalkNetwork::foot_of(Index access) const -> PlanarPoint {
  constexpr float k_before_a_ladder = WW::k_deck_outer_edge + 1.4F;
  auto const& place = m_places[access];
  if (place.piece.stair == 0) {
    return WW::beside(place.middle, place.piece.inward, 0.0F, k_before_a_ladder);
  }
  auto const ground =
      WW::stair_approach(place.middle, place.piece.inward, place.piece.stair);
  return {.x = ground.center_x, .z = ground.center_z};
}

auto WallWalkNetwork::way_up(Index access) const -> std::vector<WW::WaySpot> {
  auto const& place = m_places[access];
  constexpr float k_on_the_ground = Mass::k_to_its_foot;
  // Nobody sinks into ground that rises over a step.
  auto const standing_at = [](PlanarPoint at, float y) {
    return WW::WaySpot{
        .x = at.x, .y = std::max(y, LedGround::surface_height(at.x, at.z)), .z = at.z};
  };
  auto const hand = static_cast<float>(place.piece.stair);
  auto const spot = [&](float along, float across, float y) {
    return standing_at(
        WW::beside(place.middle, place.piece.inward, along * hand, across), y);
  };
  std::vector<WW::WaySpot> way{standing_at(foot_of(access), k_on_the_ground)};
  if (place.piece.stair == 0) {
    // His feet are on the rungs before it, and it leans on the edge of the walk.
    way.push_back(spot(0.0F, WW::k_ladder_lane + WW::k_ladder_run, k_on_the_ground));
    way.push_back(spot(0.0F, WW::k_ladder_lane, place.deck()));
    return way;
  }
  // His foot is on its way up before he is at the edge of a step, so that he never
  // walks through one.
  constexpr float k_lift_before = 0.20F;
  constexpr float k_before_the_stair = 0.30F;
  way.push_back(
      spot(WW::k_stair_foot + k_before_the_stair, WW::k_stair_lane, k_on_the_ground));
  float below = way.back().y;
  for (int step = 0; step < WW::k_stair_steps; ++step) {
    auto const block = WW::stair_block(step);
    way.push_back(spot(block.lower_edge + k_lift_before, WW::k_stair_lane, below));
    below = place.foot + block.top;
    way.push_back(spot(block.lower_edge, WW::k_stair_lane, below));
  }
  way.push_back(spot(0.0F, WW::k_stair_lane, place.deck()));
  return way;
}

auto WallWalkNetwork::ladder_host(int owner_id,
                                  PlanarPoint at) const -> std::optional<Host> {
  constexpr float k_beside = 1.10F;
  constexpr float k_outside = -3.0F;
  constexpr float k_inside = 3.5F;
  // From the town, somebody means the edge of the walk.
  constexpr float k_meant = 1.2F;
  std::optional<Host> best;
  float least = std::numeric_limits<float>::max();
  m_field.for_each_within(at, k_inside, k_inside, [&](Index index) {
    auto const& place = m_places[index];
    if (place.owner_id != owner_id || !place.is_straight()) {
      return;
    }
    auto const from_the_wall = at - place.middle;
    auto const inward = place.piece.inward.way();
    float const along =
        std::abs((from_the_wall.x * inward.z) - (from_the_wall.z * inward.x));
    float const across = planar_dot(from_the_wall, inward);
    float const off = along + (std::abs(across - k_meant) * 0.5F);
    if (along <= k_beside && across >= k_outside && across <= k_inside && off < least) {
      least = off;
      best = Host{.place = index, .across = across};
    }
  });
  return best;
}

auto WallWalkNetwork::beside_a_stair(Index at) const -> bool {
  auto const& place = m_places[at];
  auto const ladder = WW::ladder_ground(place.middle, place.piece.inward);
  return near(place.middle,
              WW::k_stair_foot + WW::k_piece_half_length,
              [&](const Place& other) {
                return other.piece.stair != 0 &&
                       overlap(ladder,
                               WW::stair_ground(other.middle,
                                                other.piece.inward,
                                                other.piece.stair));
              })
      .has_value();
}

} // namespace Game::Systems
