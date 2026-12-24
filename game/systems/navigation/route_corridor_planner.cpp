#include "route_corridor_planner.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <numeric>
#include <optional>
#include <ranges>
#include <utility>

#include "game/core/nav_profile.h"
#include "nav_grid.h"
#include "walkability.h"

namespace Game::Systems {

namespace {

// Nobody stands further than this from open ground, short of being walled in.
constexpr float k_way_off_metres = 8.0F;
constexpr float k_look_step = 0.25F;
constexpr float k_at_ease = 1.25F;
// A road is not bent for less than this.
constexpr float k_slack = 0.35F;
// A company has depth. Its road points where the next few steps lead, and heeds what
// lies beside the next few as well as beside the last.
constexpr std::size_t k_steps_deep = 2U;

auto one_man(const Traveller& traveller) -> BodyProfile {
  return {.radius = k_person_body_radius,
          .passability = traveller.passability,
          .stops_at_building_facade = true};
}

// With this much on either side a company need not close up, and nobody brushes along
// the wall.
auto room_wanted(const Traveller& traveller) -> float {
  return (traveller.clearance * k_at_ease) + k_person_body_radius;
}

auto stands_open(const Pathfinding& pathfinder,
                 const QVector3D& place,
                 const Traveller& traveller) -> bool {
  Point const cell = pathfinder.world_to_grid(place.x(), place.z());
  return pathfinder.is_walkable(cell.x, cell.y, traveller.passability);
}

// Whether one man gets there in a straight line. He may start where something drawn
// closes the cell about him, and goes by its shape until he is out of there.
auto walks_to(const Pathfinding& pathfinder,
              const QVector3D& from,
              const QVector3D& to,
              const Traveller& traveller) -> bool {
  return stands_open(pathfinder, from, traveller)
             ? pathfinder.is_world_segment_walkable(
                   from,
                   to,
                   traveller.passability,
                   Pathfinding::routing_clearance(traveller.clearance))
             : Walkability::can_traverse(from, to, one_man(traveller));
}

// The search starts on the nearest open ground he can walk to, never on the far side of
// whatever he stands in.
auto starting_cell(const Pathfinding& pathfinder,
                   const QVector3D& start,
                   const Traveller& traveller) -> Point {
  auto const in_reach = [&](const QVector3D& place) {
    return Walkability::can_traverse(start, place, one_man(traveller));
  };
  QVector3D const open =
      stands_open(pathfinder, start, traveller)
          ? start
          : Walkability::nearest_standable(start,
                                           {.passability = traveller.passability},
                                           k_way_off_metres,
                                           std::nullopt,
                                           in_reach)
                .value_or(start);
  return pathfinder.world_to_grid(open.x(), open.z());
}

auto straight_way(const QVector3D& start,
                  const QVector3D& destination,
                  float step) -> std::vector<QVector3D> {
  QVector3D const line = destination - start;
  auto const steps = std::max(1, static_cast<int>(std::ceil(line.length() / step)));
  std::vector<QVector3D> way;
  for (int taken = 0; taken < steps; ++taken) {
    way.push_back(start +
                  (line * (static_cast<float>(taken) / static_cast<float>(steps))));
  }
  way.push_back(destination);
  return way;
}

// It may end short of the destination, at the nearest place that can be reached.
auto way_found(Pathfinding& pathfinder,
               const QVector3D& start,
               const QVector3D& destination,
               const Traveller& traveller) -> std::vector<QVector3D> {
  auto const cells =
      pathfinder.find_path(starting_cell(pathfinder, start, traveller),
                           pathfinder.world_to_grid(destination.x(), destination.z()),
                           traveller.passability,
                           traveller.clearance,
                           traveller.doors_of);
  if (cells.empty()) {
    return {};
  }
  std::vector<QVector3D> way{start};
  std::ranges::transform(cells, std::back_inserter(way), [&](const Point& cell) {
    return pathfinder.path_waypoint_world_position(cell);
  });
  if (walks_to(pathfinder, way.back(), destination, traveller)) {
    way.push_back(destination);
  }
  return way;
}

// How far it is from the road to ground that is closed, looking to one side. A tree or
// a boulder does not close it: men walk round those.
auto room_towards(const Pathfinding& pathfinder,
                  const QVector3D& place,
                  const QVector3D& side,
                  float reach,
                  const Traveller& traveller) -> float {
  for (float far = k_look_step; far <= reach; far += k_look_step) {
    QVector3D const there = place + (side * far);
    Point const cell = pathfinder.world_to_grid(there.x(), there.z());
    if (!pathfinder.is_walkable(cell.x, cell.y, traveller.passability) &&
        !Pathfinding::is_resource(pathfinder.cell_value(cell.x, cell.y))) {
      return far - k_look_step;
    }
  }
  return Waymark::k_open;
}

// The places a company covers while its middle is at this one: from the first to the
// last.
auto steps_about(std::size_t index,
                 std::size_t count) -> std::pair<std::size_t, std::size_t> {
  return {index - std::min(index, k_steps_deep),
          std::min(index + k_steps_deep, count - 1U)};
}

auto right_of_the_way(const std::vector<QVector3D>& way,
                      std::size_t index) -> QVector3D {
  auto const [first, last] = steps_about(index, way.size());
  QVector3D const along = way[last] - way[first];
  return QVector3D(along.z(), 0.0F, -along.x()).normalized();
}

// How much room there is on either side of the way that was found.
struct Room {
  float left{Waymark::k_open};
  float right{Waymark::k_open};
};

auto room_at(const Pathfinding& pathfinder,
             const std::vector<QVector3D>& way,
             std::size_t index,
             const Traveller& traveller) -> Room {
  float const reach = 2.0F * room_wanted(traveller);
  if (pathfinder.is_open_ground_around(way[index], reach)) {
    return {};
  }
  QVector3D const right = right_of_the_way(way, index);
  return {.left = room_towards(pathfinder, way[index], -right, reach, traveller),
          .right = room_towards(pathfinder, way[index], right, reach, traveller)};
}

auto room_for_all(const std::vector<Room>& rooms, std::size_t index) -> Room {
  auto const [first, last] = steps_about(index, rooms.size());
  Room all;
  for (std::size_t step = first; step <= last; ++step) {
    all.left = std::min(all.left, rooms[step].left);
    all.right = std::min(all.right, rooms[step].right);
  }
  return all;
}

// How far to the right of the way a road has to run, and how far it may, for those who
// take up so much on either side of it. Down the middle where there is less.
struct Berth {
  float least;
  float most;
};

auto berth_in(const Room& room, float half_width) -> Berth {
  float const least = half_width - room.left;
  float const most = room.right - half_width;
  float const middle = std::midpoint(least, most);
  return least <= most ? Berth{least, most} : Berth{middle, middle};
}

auto mark_at(const std::vector<QVector3D>& way,
             const std::vector<Room>& rooms,
             std::size_t index,
             const Traveller& traveller) -> Waymark {
  Waymark const on_the_way{.place = way[index], .right = right_of_the_way(way, index)};
  float const to_an_end =
      std::min((way[index] - way.front()).length(), (way[index] - way.back()).length());
  if (to_an_end <= 0.0F) {
    return on_the_way;
  }
  float const wanted = room_wanted(traveller);
  Berth const berth = berth_in(room_for_all(rooms, index), wanted);
  // A company sets out from where it stands and ends where it is sent. The road closes
  // in on its line over the first and the last few metres.
  float const loose = std::max(0.0F, wanted - to_an_end);
  return Waymark{.place = on_the_way.place,
                 .right = on_the_way.right,
                 .spare_left = loose - berth.least,
                 .spare_right = loose + berth.most}
      .moved_right(std::clamp(0.0F, berth.least, berth.most));
}

// Something may stand between two places with room. There the road runs nearer to the
// way that was found, as near as it has to.
void join_up(const Pathfinding& pathfinder,
             const std::vector<QVector3D>& way,
             const Traveller& traveller,
             Road& road) {
  auto const joins = [&](std::size_t to) {
    bool const as_found =
        road[to - 1U].place == way[to - 1U] && road[to].place == way[to];
    return as_found ||
           walks_to(pathfinder, road[to - 1U].place, road[to].place, traveller);
  };
  auto const put_back = [&](std::size_t index) {
    road[index] = {.place = way[index], .right = road[index].right};
  };
  for (std::size_t index = 1U; index < road.size(); ++index) {
    for (int halvings = 0; halvings < 3 && !joins(index); ++halvings) {
      float const shift =
          QVector3D::dotProduct(road[index].place - way[index], road[index].right);
      road[index] = road[index].moved_right(-0.5F * shift);
    }
    if (joins(index)) {
      continue;
    }
    put_back(index);
    for (std::size_t before = index; before > 0U && !joins(before); --before) {
      put_back(before - 1U);
    }
  }
}

auto goes_by(const QVector3D& from, const QVector3D& to, const Waymark& mark) -> bool {
  QVector3D const line = to - from;
  float const along = QVector3D::dotProduct(mark.place - from, line) /
                      std::max(line.lengthSquared(), 1.0e-6F);
  QVector3D const nearest = from + (line * std::clamp(along, 0.0F, 1.0F));
  float const beside = QVector3D::dotProduct(nearest - mark.place, mark.right);
  return -beside <= mark.spare_left + k_slack && beside <= mark.spare_right + k_slack;
}

// Leaves out every place the road can go by in a straight line.
auto corners_of(const Pathfinding& pathfinder,
                const Road& road,
                const Traveller& traveller) -> std::vector<QVector3D> {
  auto const straight = [&](std::size_t from, std::size_t to) {
    QVector3D const& here = road[from].place;
    QVector3D const& there = road[to].place;
    return std::all_of(
               road.begin() + static_cast<std::ptrdiff_t>(from) + 1,
               road.begin() + static_cast<std::ptrdiff_t>(to),
               [&](const Waymark& mark) { return goes_by(here, there, mark); }) &&
           walks_to(pathfinder, here, there, traveller);
  };
  std::vector<QVector3D> corners;
  for (std::size_t here = 0; here + 1U < road.size();) {
    // The next place can always be walked to. From there on in leaps twice as long each
    // time, then between the last that was good and the first that was not.
    std::size_t good = here + 1U;
    std::size_t bad = road.size();
    while (bad - good > 1U) {
      std::size_t const next = std::min(good + (good - here), std::midpoint(good, bad));
      (straight(here, next) ? good : bad) = next;
    }
    corners.push_back(road[good].place);
    here = good;
  }
  return corners;
}

} // namespace

auto RouteCorridorPlanner::lay(Pathfinding& pathfinder,
                               const QVector3D& start,
                               const QVector3D& destination,
                               const Traveller& traveller) -> Road {
  Engine::Core::NavScope const scope(Engine::Core::NavCounter::GroupRoutes);
  pathfinder.update_navigation_grid();
  auto const way = walks_to(pathfinder, start, destination, traveller)
                       ? straight_way(start, destination, pathfinder.grid_cell_size())
                       : way_found(pathfinder, start, destination, traveller);
  std::vector<Room> rooms;
  rooms.reserve(way.size());
  for (std::size_t index = 0; index < way.size(); ++index) {
    rooms.push_back(room_at(pathfinder, way, index, traveller));
  }
  Road road;
  road.reserve(way.size());
  for (std::size_t index = 0; index < way.size(); ++index) {
    road.push_back(mark_at(way, rooms, index, traveller));
  }
  join_up(pathfinder, way, traveller, road);
  return road;
}

auto RouteCorridorPlanner::plan(Pathfinding& pathfinder,
                                const QVector3D& start,
                                const QVector3D& destination,
                                const Traveller& traveller) -> std::vector<QVector3D> {
  pathfinder.update_navigation_grid();
  bool const nothing_near = pathfinder.is_world_segment_walkable(
      start, destination, traveller.passability, room_wanted(traveller));
  return nothing_near ? std::vector{destination}
                      : corners_of(pathfinder,
                                   lay(pathfinder, start, destination, traveller),
                                   traveller);
}

auto RouteCorridorPlanner::plan_beside(Pathfinding& pathfinder,
                                       const Road& common,
                                       const QVector3D& start,
                                       const QVector3D& destination,
                                       float offset,
                                       const Traveller& traveller)
    -> std::vector<QVector3D> {
  if (common.empty()) {
    return {};
  }
  // How much of his offset he keeps, and how fast he takes it up again.
  constexpr std::array k_shares{1.0F, 0.75F, 0.5F, 0.3F, 0.16F, 0.0F};
  constexpr float k_wider_by = 0.251F;

  Road road{{.place = start}};
  auto const go_on = [&](const QVector3D& place) {
    auto const link = lay(pathfinder, road.back().place, place, traveller);
    road.insert(road.end(), link.begin() + (link.empty() ? 0 : 1), link.end());
    return !link.empty();
  };
  float share = 1.0F;
  auto const joined = std::ranges::min_element(
      common.begin(), std::prev(common.end()), {}, [&](const Waymark& mark) {
        return (mark.place - start).lengthSquared();
      });
  for (auto mark = joined; mark != common.end(); ++mark) {
    auto const beside = [&](float kept) {
      return mark->place + (mark->right * (offset * kept));
    };
    auto const widest = std::ranges::find_if(k_shares, [&](float kept) {
      return kept <= share + k_wider_by &&
             pathfinder.is_world_segment_walkable(road.back().place,
                                                  beside(kept),
                                                  traveller.passability,
                                                  traveller.clearance);
    });
    share = widest != k_shares.end() ? *widest : 0.0F;
    if (widest != k_shares.end()) {
      road.push_back(mark->moved_right(offset * share));
    } else if (!go_on(mark->place)) {
      return {};
    }
  }
  return go_on(destination) ? corners_of(pathfinder, road, traveller)
                            : std::vector<QVector3D>{};
}

} // namespace Game::Systems
