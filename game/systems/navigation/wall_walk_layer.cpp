#include "wall_walk_layer.h"

#include <algorithm>
#include <cmath>
#include <ranges>
#include <utility>

#include "util/planar_math.h"
#include "wall_walk_file.h"

namespace Game::Systems::WallWalk {

auto WayLayer::lane_spot(Index at) const -> WaySpot {
  auto const& place = m_walks[at];
  auto const lane = place.lane();
  auto const inward = place.piece.inward.way();
  return {.x = lane.x,
          .y = place.deck(),
          .z = lane.z,
          // Out from a wall of their own, and into the town of another.
          .look = place.owner_id == m_owner_id ? inward * -1.0F : inward};
}

void WayLayer::go_on_to(Way& way, Index next) const {
  constexpr float k_level = 0.05F;
  auto const there = lane_spot(next);
  auto const here = way.spots().empty() ? there : way.spots().back();
  float const rise = there.y - here.y;
  if (std::abs(rise) > k_level) {
    // Whoever goes up lifts his feet before the edge, and whoever comes down sets them
    // down behind it.
    auto const& high = rise > 0.0F ? there : here;
    auto const& low = rise > 0.0F ? here : there;
    PlanarPoint const half{.x = (high.x - low.x) * 0.5F, .z = (high.z - low.z) * 0.5F};
    float const share = std::min(1.0F, std::abs(rise) / planar_length(half));
    WaySpot edge{
        .x = low.x + half.x, .y = high.y, .z = low.z + half.z, .look = low.look};
    WaySpot lift{.x = edge.x - (half.x * share),
                 .y = low.y,
                 .z = edge.z - (half.z * share),
                 .look = low.look};
    if (rise < 0.0F) {
      std::swap(edge, lift);
    }
    way.add(lift);
    way.add(edge);
  }
  way.add(there);
}

void WayLayer::follow(Way& way, const std::vector<Index>& places) const {
  auto const lane = [this](Index place) {
    return m_walks[place].lane();
  };
  for (std::size_t i = 0; i < places.size(); ++i) {
    // The bridge of a siege tower ends between two places.
    if (!way.spots().empty() && i + 1U < places.size()) {
      auto const& spot = way.spots().back();
      auto const next = lane(places[i + 1U]);
      if (planar_length(next - PlanarPoint{.x = spot.x, .z = spot.z}) <
          planar_length(next - lane(places[i]))) {
        continue;
      }
    }
    go_on_to(way, places[i]);
  }
}

auto WayLayer::onward(Index came_from,
                      Index at,
                      float metres) const -> std::vector<Index> {
  std::vector<Index> been{came_from, at};
  while (metres > 0.0F) {
    auto const here = m_walks[been.back()].lane();
    auto const heading = here - m_walks[been[been.size() - 2U]].lane();
    auto next = m_walks[been.back()].next | std::views::filter([&](Index index) {
                  return std::ranges::find(been, index) == been.end();
                });
    if (next.empty()) {
      break;
    }
    Index const straightest = *std::ranges::max_element(next, {}, [&](Index index) {
      return planar_dot(m_walks[index].lane() - here, heading);
    });
    metres -= planar_length(m_walks[straightest].lane() - here);
    been.push_back(straightest);
  }
  return {been.begin() + 2, been.end()};
}

void WayLayer::go_to(Way& way, Index from, Index to) const {
  float const edge = way.length();
  auto const places = m_walks.way_between(from, to);
  follow(way, places);
  float const file = File::length_of(m_men);
  float const beyond = std::max(file * 0.5F, file - (way.length() - edge));
  float const end = way.length() + beyond;
  follow(way, onward(places.size() > 1U ? places[places.size() - 2U] : to, to, beyond));
  way.keep(0.0F, end);
}

auto WayLayer::at(Index place) const -> Way {
  float const file = File::length_of(m_men);
  auto const ahead = onward(place, place, file);
  auto behind = onward(ahead.empty() ? place : ahead.front(), place, file);
  std::ranges::reverse(behind);
  Way way;
  follow(way, behind);
  go_on_to(way, place);
  float const middle = way.length();
  follow(way, ahead);
  float const end = std::min(way.length(), std::max(file, middle + (file * 0.5F)));
  way.keep(end - file, end);
  return way;
}

auto WayLayer::along(Index from, Index to) const -> Way {
  Way way;
  go_to(way, from, to);
  return way;
}

auto WayLayer::up(const WayUp& way_up, Index to) const -> Way {
  Way way(way_up.spots);
  float const file = File::length_of(m_men);
  float const for_all = way.length() + file;
  go_to(way, way_up.top, to);
  if (way.length() >= for_all) {
    return way;
  }
  for (Index const next : m_walks[way_up.top].next) {
    Way other(way_up.spots);
    follow(other, {way_up.top, next});
    follow(other, onward(way_up.top, next, file));
    if (other.length() >= for_all) {
      other.keep(0.0F, for_all);
      return other;
    }
  }
  return way;
}

auto WayLayer::down(Index from, const WayUp& way_up) const -> Way {
  Way way;
  for (Index const place : m_walks.way_between(from, way_up.top)) {
    go_on_to(way, place);
  }
  for (auto const& spot : way_up.spots | std::views::reverse) {
    way.add(spot);
  }
  return way;
}

} // namespace Game::Systems::WallWalk
