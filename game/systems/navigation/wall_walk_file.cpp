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
constexpr float k_marching = 0.36F;
constexpr float k_on_stairs = 0.42F;
constexpr float k_climbing = 0.70F;

auto stands_on_the_ground(const WaySpot& spot) -> bool {
  constexpr float k_level = 0.05F;
  return spot.y - LedGround::surface_height(spot.x, spot.z) < k_level;
}

auto speed_on(const Way::Leg& leg) -> float {
  constexpr float k_walks = 4.0F;
  constexpr float k_on_steps = 3.6F;
  constexpr float k_on_rungs = 2.0F;
  if (leg.is_level()) {
    return k_walks;
  }
  return leg.is_steep() ? k_on_rungs : k_on_steps;
}

auto gap_on(const Way::Leg& leg) -> float {
  return leg.is_level() ? k_marching : (leg.is_steep() ? k_climbing : k_on_stairs);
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

} // namespace

auto file_man(const Engine::Core::FormationSoldierPresentation& soldier) -> FileMan {
  return {
      .slot = soldier.slot_index,
      .feet = {.x = soldier.world_x,
               .y = LedGround::surface_height(soldier.world_x, soldier.world_z) +
                    soldier.elevation,
               .z = soldier.world_z},
      .elevation = soldier.on_building_floor ? 0.0F : soldier.elevation,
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
  if (!m_leads_down && m_men.size() > 1U) {
    auto const deck = way.walk();
    m_spacing = std::min(k_shoulders,
                         (deck.to - deck.from) / static_cast<float>(m_men.size() - 1U));
  }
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
  float const distance = apart(man.feet, man.steps_to) + apart(man.steps_to, spot);
  // When the line shifts back along the wall, men beyond its far end
  // walk back in from that end, keeping their order on the boards.
  bool const beyond = is_up && !m_leads_down && nearest.along == m_way.length();
  man.along = nearest.along + (beyond ? distance : -distance);
}

auto File::leads_anybody() const -> bool {
  return std::ranges::any_of(m_men, [](const FileMan& man) {
    return man.hold != Hold::Free && man.hold != Hold::Falling;
  });
}

auto File::has_arrived() const -> bool {
  constexpr float k_nearly = 0.025F;
  if (m_leads_down || m_men.empty() || middle().hold != Hold::Led) {
    return false;
  }
  float post = m_way.length();
  for (auto const& man : m_men) {
    if (man.hold != Hold::Led || std::abs(man.along - post) > k_nearly) {
      return false;
    }
    post -= m_spacing;
  }
  return true;
}

void File::lead(
    FileMan& man, std::size_t index, float post, float room, float seconds) const {
  constexpr float k_there = 0.001F;
  // Whoever walks a little beside the way comes nearer to it as he goes.
  constexpr float k_draws_in = 1.5F;
  auto const before = man.feet;
  float const came = man.along;
  auto const here = m_way.at(std::max(came, man.gets_on));
  float const reach = speed_on(here.leg) * seconds;
  bool const gets_on = !man.fresh && std::abs(man.gets_on - came) > k_there;
  float const end = gets_on ? man.gets_on : post;
  if (man.fresh) {
    man.along = post;
  } else if (came > end) {
    man.along = std::max(end, came - reach);
  } else if (!(man.fights && here.leg.is_level())) {
    man.along = std::max(came, std::min({end, room, came + reach}));
  }
  auto [spot, leg] = m_way.at(man.along);
  // On very short stretches give alternating men a second or third rank
  // across the boards. Keep the centre lane clear for walking.
  if (!m_leads_down && !m_leads_up && m_spacing < 0.20F && man.along >= post) {
    float const across = m_spacing < 0.12F
                             ? (static_cast<float>(index % 3U) - 1.0F) * 0.24F
                             : (index % 2U == 0U ? -0.16F : 0.16F);
    auto const step = no_longer_than(spot.look, 1.0F) * across;
    spot.x += step.x;
    spot.z += step.z;
  }
  if (gets_on) {
    man.feet = towards(before, man.steps_to, std::abs(man.along - came));
    if (m_leads_up && man.gets_on == 0.0F) {
      man.feet.y = LedGround::surface_height(man.feet.x, man.feet.z);
    }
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
  std::size_t index = 0;
  for (auto& man : m_men) {
    if (man.hold == Hold::Waiting) {
      // The ground route ends at the stair. A queue projected backwards
      // from it can send the last ranks into a wall or off a ridge.
      if (man.along < -k_open_ground) {
        man.hold = Hold::Queueing;
        man.feet = man.steps_to;
        continue;
      }
      // Close the gap as the man ahead moves, even before he clears the
      // first step. The same spacing rule works on both sides of the foot.
      man.hold = Hold::Led;
    }
    if (man.hold != Hold::Led) {
      continue;
    }
    lead(man, index++, post, room, seconds);
    bool const stands = man.along >= post;
    room = man.along - (stands ? m_spacing : gap_on(m_way.at(man.along).leg));
    post -= m_leads_down ? 0.0F : m_spacing;
  }
}

} // namespace Game::Systems::WallWalk
