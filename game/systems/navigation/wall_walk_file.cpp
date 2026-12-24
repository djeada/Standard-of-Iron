#include "wall_walk_file.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>
#include <utility>

#include "led_ground.h"
#include "util/planar_math.h"
#include "wall_walk_network.h"

namespace Game::Systems::WallWalk {

namespace {

constexpr float k_on_the_way = 0.30F;
// One behind the other as they walk, and on the steps and rungs, where a man needs the
// room his feet take.
constexpr float k_marching = 0.45F;
constexpr float k_climbing = 0.75F;
// In the line of those who go up next, where each has a place of his own.
constexpr float k_in_line = 0.60F;

auto stands_on_the_ground(const WaySpot& spot) -> bool {
  constexpr float k_level = 0.05F;
  return spot.y - LedGround::surface_height(spot.x, spot.z) < k_level;
}

auto speed_on(const Way::Leg& leg) -> float {
  constexpr float k_walks = 2.2F;
  constexpr float k_on_steps = 1.4F;
  constexpr float k_on_rungs = 0.75F;
  if (leg.is_level()) {
    return k_walks;
  }
  return leg.is_steep() ? k_on_rungs : k_on_steps;
}

auto gap_on(const Way::Leg& leg) -> float {
  return leg.is_level() ? k_marching : k_climbing;
}

auto towards(const WaySpot& from, const WaySpot& to, float reach) -> WaySpot {
  float const distance = apart(from, to);
  if (distance <= reach) {
    return to;
  }
  float const share = reach / distance;
  return {.x = from.x + ((to.x - from.x) * share),
          .y = from.y + ((to.y - from.y) * share),
          .z = from.z + ((to.z - from.z) * share),
          .look = to.look};
}

// Where somebody goes next who wants to get to another spot on the boards: straight
// there or, where the walk bends, to its next place.
auto over_the_boards(const WallWalkNetwork& walks,
                     const WaySpot& from,
                     const WaySpot& to) -> WaySpot {
  if (walks.under(towards(from, to, apart(from, to) * 0.5F))) {
    return to;
  }
  auto const here = walks.under(from);
  auto const there = walks.under(to);
  auto const places = here && there ? walks.way_between(*here, *there)
                                    : std::vector<WallWalkNetwork::Index>{};
  if (places.size() < 2U) {
    return to;
  }
  auto const& next = walks[places[1]];
  auto const lane = next.lane();
  return {.x = lane.x, .y = next.deck(), .z = lane.z};
}

// He looks where he goes, on a ladder at its rungs, and out over the wall when he
// stands there.
void turn(FileMan& man,
          const WaySpot& before,
          PlanarPoint look,
          const Way::Leg& leg,
          float seconds) {
  constexpr float k_degrees_per_second = 360.0F;
  constexpr float k_a_step = 0.0005F;
  PlanarPoint const step{.x = man.feet.x - before.x, .z = man.feet.z - before.z};
  if (man.climbs) {
    look = leg.rise > 0.0F ? leg.heading : leg.heading * -1.0F;
  } else if (!man.fresh && planar_length(step) > k_a_step) {
    look = step;
  }
  if (look == PlanarPoint{}) {
    return;
  }
  float const wanted = yaw_degrees_from_direction(look.x, look.z);
  man.yaw = man.fresh
                ? wanted
                : turn_yaw_toward(man.yaw, wanted, k_degrees_per_second * seconds);
}

// So far before the beginning of the way, in the line of those who go up next.
auto before_the_way(const Way& way, float metres) -> WaySpot {
  auto [place, leg] = way.at(0.0F);
  place.x -= leg.heading.x * metres;
  place.z -= leg.heading.z * metres;
  return place;
}

} // namespace

auto file_man(const Engine::Core::FormationSoldierPresentation& soldier) -> FileMan {
  return {
      .slot = soldier.slot_index,
      .feet = {.x = soldier.world_x,
               .y = LedGround::surface_height(soldier.world_x, soldier.world_z) +
                    soldier.elevation,
               .z = soldier.world_z},
      .elevation = soldier.elevation,
      .yaw = soldier.world_yaw,
      .fights = soldier.opponent_id != 0U,
  };
}

auto begins_on_the_ground(const Way& way) -> bool {
  return !way.spots().empty() && stands_on_the_ground(way.spots().front());
}

auto ends_on_the_ground(const Way& way) -> bool {
  return !way.spots().empty() && stands_on_the_ground(way.spots().back());
}

File::File(const Way& way, const WallWalkNetwork& walks, std::vector<FileMan> men)
    : m_way(way)
    , m_leads_up(begins_on_the_ground(way))
    , m_leads_down(ends_on_the_ground(way))
    , m_men(std::move(men)) {
  for (auto& man : m_men) {
    take_hold_of(man, walks);
  }
  // Whoever is down has it all behind him. Of the others, he goes first who is
  // furthest.
  auto const how_far = [](const FileMan& man) {
    bool const is_down = man.hold == Hold::Free || man.hold == Hold::Falling;
    return std::tuple{!is_down, is_down ? 0.0F : -man.along, man.slot};
  };
  std::ranges::sort(m_men, {}, how_far);
}

void File::take_hold_of(FileMan& man, const WallWalkNetwork& walks) const {
  constexpr float k_off_the_ground = 0.02F;
  if (man.fresh) {
    man.hold = Hold::Led;
    man.along = std::numeric_limits<float>::lowest();
    return;
  }
  bool const is_up = man.elevation > k_off_the_ground;
  auto nearest = m_way.nearest(man.feet);
  bool const has_come_down =
      !is_up && m_leads_down && nearest.along >= m_way.last_leg_begins();
  if (nearest.off <= k_on_the_way && !has_come_down) {
    man.hold = Hold::Led;
    man.along = nearest.along;
    man.gets_on = nearest.along;
    return;
  }
  if (is_up && !walks.under(man.feet)) {
    man.hold = Hold::Falling;
    return;
  }
  if (!is_up && !m_leads_up) {
    man.hold = Hold::Free;
    return;
  }
  // From the ground he gets on where it begins, and from the boards over the boards.
  man.hold = is_up ? Hold::Led : Hold::Waiting;
  nearest = m_way.nearest(man.feet, is_up ? m_way.walk() : Way::Part{});
  auto const spot = m_way.at(nearest.along).spot;
  man.steps_to = is_up ? over_the_boards(walks, man.feet, spot) : spot;
  man.gets_on = nearest.along;
  man.along = nearest.along - apart(man.feet, man.steps_to) - apart(man.steps_to, spot);
}

auto File::leads_anybody() const -> bool {
  return std::ranges::any_of(m_men, [](const FileMan& man) {
    return man.hold != Hold::Free && man.hold != Hold::Falling;
  });
}

auto File::has_arrived() const -> bool {
  constexpr float k_nearly = 0.1F;
  if (m_leads_down || m_men.empty() || middle().hold != Hold::Led) {
    return false;
  }
  float const post = m_way.length() - length_of((m_men.size() / 2U) + 1U);
  return middle().along >= post - k_nearly;
}

void File::lead(FileMan& man, float post, float room, float seconds) const {
  constexpr float k_there = 0.001F;
  // Whoever walks a little beside the way comes nearer to it as he goes.
  constexpr float k_draws_in = 1.5F;
  auto const before = man.feet;
  float const came = man.along;
  auto const here = m_way.at(std::max(came, man.gets_on));
  float const reach = speed_on(here.leg) * seconds;
  bool const gets_on = !man.fresh && man.gets_on - came > k_there;
  float const end = gets_on ? man.gets_on : post;
  if (man.fresh) {
    man.along = post;
  } else if (came > end) {
    man.along = std::max(end, came - reach);
  } else if (!(man.fights && here.leg.is_level())) {
    man.along = std::max(came, std::min({end, room, came + reach}));
  }
  auto const [spot, leg] = m_way.at(man.along);
  if (gets_on) {
    man.feet = towards(before, man.steps_to, man.along - came);
  } else {
    man.feet = man.fresh ? spot : towards(before, spot, k_draws_in * reach);
  }
  man.elevation =
      std::max(0.0F, man.feet.y - LedGround::surface_height(man.feet.x, man.feet.z));
  man.climbs = !gets_on && leg.is_steep() && man.elevation > 0.0F;
  turn(man, before, here.spot.look, leg, seconds);
}

void File::advance(float seconds) {
  // From so far off, nothing lies between the next in the line and the way.
  constexpr float k_open_ground = 1.4F;
  float post = m_way.length();
  float room = post;
  float line = 0.0F;
  for (auto& man : m_men) {
    if (man.hold == Hold::Waiting) {
      float const place = std::min(0.0F, room) - line;
      line += k_in_line;
      if (place == 0.0F && man.along >= -k_open_ground) {
        man.hold = Hold::Led;
      } else if (man.along < place) {
        // Nobody goes back for a place in the line. He stands until it has come to him.
        man.hold = Hold::Queueing;
        man.feet = before_the_way(m_way, -place);
      }
    }
    if (man.hold != Hold::Led) {
      continue;
    }
    lead(man, post, room, seconds);
    bool const stands = man.along >= post;
    room = man.along - (stands ? k_shoulders : gap_on(m_way.at(man.along).leg));
    post -= m_leads_down ? 0.0F : k_shoulders;
  }
}

} // namespace Game::Systems::WallWalk
