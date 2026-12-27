#include "wall_walk_system.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

#include "../core/ambient_session.h"
#include "../core/component_core.h"
#include "../core/component_gameplay.h"
#include "../core/component_presentation.h"
#include "../core/entity.h"
#include "../core/world.h"
#include "../util/planar_vector.h"
#include "formation_combat_geometry.h"
#include "movement/movement_orders_assignment.h"
#include "movement/order_service.h"
#include "navigation/led_ground.h"
#include "navigation/nav_grid.h"
#include "navigation/navigation_service.h"
#include "navigation/wall_walk_file.h"
#include "navigation/wall_walk_layer.h"
#include "navigation/wall_walk_orders.h"
#include "wall_garrison.h"

namespace Game::Systems {

namespace {

using Engine::Core::EntityID;
using Engine::Core::FormationPresentationComponent;
using Engine::Core::MovementComponent;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;
using Engine::Core::WallWalkerComponent;
using Engine::Core::World;
using Index = WallWalkNetwork::Index;
using WallWalk::FileMan;
using WallWalk::Hold;
using WallWalk::Way;
using WallWalk::WaySpot;
using WallWalk::WayUp;

// So near to its end a road has done its part.
constexpr float k_end_of_the_road = 5.0F;

struct Company {
  World& world;
  Engine::Core::Entity& entity;
  const UnitComponent& unit;
  TransformComponent& transform;
  MovementComponent& movement;

  [[nodiscard]] auto id() const -> EntityID { return entity.get_id(); }
  [[nodiscard]] auto place() const -> PlanarPoint {
    return {.x = transform.position.x, .z = transform.position.z};
  }
  // Where it is sent.
  [[nodiscard]] auto order() const -> const std::optional<PlanarPoint>& {
    return movement.get_sent_to();
  }
};

auto company_at(World& world, EntityID id) -> std::optional<Company> {
  auto* entity = world.get_entity(id);
  auto const* unit = world.try_get<UnitComponent>(id);
  auto* transform = world.try_get<TransformComponent>(id);
  auto* movement = world.try_get<MovementComponent>(id);
  if (entity == nullptr || unit == nullptr || transform == nullptr ||
      movement == nullptr || unit->health <= 0 ||
      world.has<Engine::Core::PendingRemovalComponent>(id)) {
    return std::nullopt;
  }
  return Company{world, *entity, *unit, *transform, *movement};
}

auto walks_of(const World& world) -> const WallWalkNetwork& {
  return Game::Session::services_for(world).navigation->wall_walks();
}

auto layer_for(const Company& company) -> WallWalk::WayLayer {
  auto const men = FormationCombat::resolve_layout(company.entity).live_count;
  return {walks_of(company.world),
          company.unit.owner_id,
          static_cast<std::size_t>(std::max(1, men))};
}

auto goes_alone(const Company& company) -> bool {
  return !FormationCombat::has_formation_slots(company.entity);
}

// Everybody who is alive, where he is. Nobody has drawn up yet right after a start.
auto men_of(const Company& company,
            const WallWalkerComponent& walker) -> std::vector<FileMan> {
  if (goes_alone(company)) {
    auto const [x, z] = company.place();
    float const ground = LedGround::surface_height(x, z);
    return {{.feet = {.x = x, .y = ground + walker.elevation, .z = z},
             .elevation = walker.elevation,
             .yaw = company.transform.rotation.y}};
  }
  std::vector<FileMan> men;
  if (auto const* drawn_up =
          company.world.try_get<FormationPresentationComponent>(company.id())) {
    for (auto const& soldier : drawn_up->soldiers) {
      if (soldier.alive) {
        men.push_back(WallWalk::file_man(soldier));
      }
    }
  }
  return men;
}

auto stands_on_the_walk(const WaySpot& spot) -> bool {
  return spot.look != PlanarPoint{};
}

auto place_beside(const WallWalkNetwork& walks,
                  const WaySpot& spot,
                  float reach) -> std::optional<Index> {
  return walks.near({.x = spot.x, .z = spot.z}, reach);
}

// Where a way touches the ground, if it does.
auto foot_of(const Way& way) -> std::optional<PlanarPoint> {
  bool const begins = WallWalk::begins_on_the_ground(way);
  if (!begins && !WallWalk::ends_on_the_ground(way)) {
    return std::nullopt;
  }
  auto const& spot = begins ? way.spots().front() : way.spots().back();
  return PlanarPoint{.x = spot.x, .z = spot.z};
}

// The place on the walk that one comes to first along these spots.
template <typename Spots>
auto first_place(const WallWalkNetwork& walks, Spots&& spots) -> std::optional<Index> {
  constexpr float k_same_place = 0.5F;
  auto const board = std::ranges::find_if(spots, stands_on_the_walk);
  return board != std::ranges::end(spots) ? place_beside(walks, *board, k_same_place)
                                          : std::nullopt;
}

// The stair, ladder or bridge at the end of a way that lies on the ground, as long as
// it stands.
auto way_up_at_its_end(const Company& company, const Way& way) -> std::optional<WayUp> {
  constexpr float k_same_foot = 0.5F;
  auto const foot = foot_of(way);
  if (!foot) {
    return std::nullopt;
  }
  auto const& walks = walks_of(company.world);
  auto const top = WallWalk::begins_on_the_ground(way)
                       ? first_place(walks, way.spots())
                       : first_place(walks, way.spots() | std::views::reverse);
  return top ? WallWalk::way_up_from(
                   company.world, company.unit.owner_id, *foot, k_same_foot, *top)
             : std::nullopt;
}

auto anybody_is_up(const std::vector<FileMan>& men) -> bool {
  return std::ranges::any_of(men,
                             [](const FileMan& man) { return man.elevation > 0.0F; });
}

auto anybody_is_down(const std::vector<FileMan>& men) -> bool {
  return std::ranges::any_of(men,
                             [](const FileMan& man) { return man.elevation <= 0.0F; });
}

// The stairs, ladders and bridges that companies need for themselves: until the last
// man who goes up is off the ground, or until all of those who come down are.
class StairsInUse {
public:
  void take(const Company& company, const WallWalkerComponent& walker) {
    auto const foot = foot_of(walker.way);
    if (foot && (WallWalk::ends_on_the_ground(walker.way) ||
                 anybody_is_down(men_of(company, walker)))) {
      m_stairs.push_back({company.id(), *foot});
    }
  }

  // The feet of those that others need.
  [[nodiscard]] auto by_others(EntityID company) const -> std::vector<PlanarPoint> {
    std::vector<PlanarPoint> feet;
    for (auto const& stair : m_stairs) {
      if (stair.company != company) {
        feet.push_back(stair.foot);
      }
    }
    return feet;
  }

private:
  struct Stair {
    EntityID company;
    PlanarPoint foot;
  };
  std::vector<Stair> m_stairs;
};

// Whether all the boards of a way are still there.
auto lies_on_walls(const Company& company, const Way& way) -> bool {
  auto const& walks = walks_of(company.world);
  return std::ranges::all_of(way.spots(), [&](const WaySpot& spot) {
    return !stands_on_the_walk(spot) || walks.under(spot);
  });
}

// Whether the stair, ladder or bridge of a way still stands.
auto keeps_its_foot(const Company& company, const Way& way) -> bool {
  return !foot_of(way) || way_up_at_its_end(company, way);
}

// Whether a company that goes this way to its end does what it was told.
auto leads_there(const Company& company,
                 const Way& way,
                 const std::optional<WallWalk::Post>& post) -> bool {
  constexpr float k_beside = 0.5F;
  constexpr float k_too_far = 1.0F;
  if (!company.order()) {
    return true;
  }
  if (!post) {
    return WallWalk::ends_on_the_ground(way);
  }
  auto const near = way.nearest({.x = post->at.x,
                                 .y = walks_of(company.world)[post->place].deck(),
                                 .z = post->at.z});
  auto const men = static_cast<std::size_t>(
      std::max(1, FormationCombat::resolve_layout(company.entity).total_count));
  return near.off <= k_beside &&
         way.length() - near.along <= WallWalk::File::length_of(men) + k_too_far;
}

// The place on the walk of the man who has it farthest from there.
auto farthest_from(const WallWalkNetwork& walks,
                   Index there,
                   const std::vector<FileMan>& men) -> Index {
  auto const distances = walks.distances_from(there);
  Index farthest = there;
  for (auto const& man : men) {
    if (auto const at = walks.under(man.feet);
        at && distances[*at] > distances[farthest]) {
      farthest = *at;
    }
  }
  return farthest;
}

// A way for a company that is up on a wall, from where its men are to where its order
// sends it. Without one it stays where it is, and so it does while others need the
// stair it would go down. Nothing if nobody is up, if the wall is gone, or if none
// leads down from it.
auto lay_way(const Company& company,
             const Way& old_way,
             const std::vector<FileMan>& men,
             const std::optional<WallWalk::Post>& post,
             const std::vector<PlanarPoint>& taken) -> Way {
  constexpr float k_beside_the_wall = 3.0F;
  if (!anybody_is_up(men)) {
    return {};
  }
  auto const& walks = walks_of(company.world);
  auto const layer = layer_for(company);
  auto const on_his_way = std::ranges::find_if(
      men, [&](const FileMan& man) { return !walks.under(man.feet); });
  // As long as somebody is on it, or before it, they go by the stair they were on.
  auto const stair =
      on_his_way != men.end() ? way_up_at_its_end(company, old_way) : std::nullopt;
  auto const here =
      stair ? std::optional(stair->top)
            : place_beside(walks, men[men.size() / 2U].feet, k_beside_the_wall);
  if (!here) {
    return {};
  }
  Index const there = post ? post->place : *here;
  if (company.order() && !post) {
    auto const exit =
        stair
            ? stair
            : WallWalk::way_down_from(
                  company.world, company.unit.owner_id, *here, *company.order(), taken);
    if (!exit) {
      return {};
    }
    if (WallWalk::wait_at(exit->foot(), taken) == 0.0F) {
      return layer.down(farthest_from(walks, exit->top, men), *exit);
    }
  }
  if (on_his_way == men.end()) {
    return post ? layer.along(farthest_from(walks, there, men), there)
                : layer.at(there);
  }
  auto const way_up =
      stair ? stair
            : WallWalk::way_up_to(company.world,
                                  company.unit.owner_id,
                                  {.x = on_his_way->feet.x, .z = on_his_way->feet.z},
                                  there);
  return way_up ? layer.up(*way_up, there) : layer.at(there);
}

// Down from the wall, it goes on by road to wherever it is sent.
void go_on_by_road(Company& company) {
  auto const& order = company.order();
  if (order && !company.movement.get_has_target()) {
    MovementSystem::Assignment::send(company.world, company.entity, level(*order));
  }
}

void leave_the_wall(Company& company) {
  company.world.remove<WallWalkerComponent>(company.id());
  go_on_by_road(company);
}

struct Station {
  PlanarPoint at;
  float elevation{0.0F};
  float yaw{0.0F};
};

// Follow the middle of the file up the stair. Keep the entrance as the
// rally point while the middle rank is still approaching on the ground.
auto station_of(const Company& company,
                const Way& way,
                const WallWalk::File& file) -> Station {
  auto const looks_along = [&company](PlanarPoint towards) {
    return planar_length(towards) > 0.0F
               ? yaw_degrees_from_direction(towards.x, towards.z)
               : company.transform.rotation.y;
  };
  auto const& man = file.middle();
  PlanarPoint const his{.x = man.feet.x, .z = man.feet.z};
  auto const foot = foot_of(way);
  if (!goes_alone(company) && foot && man.elevation <= 0.0F) {
    return {.at = *foot, .yaw = looks_along(company.order().value_or(*foot) - *foot)};
  }
  return {.at = his,
          .elevation = man.elevation,
          .yaw = man.hold == Hold::Led ? man.yaw : looks_along(his - company.place())};
}

void go_to(Company& company,
           WallWalkerComponent& walker,
           const Station& station,
           float seconds) {
  constexpr float k_walks = 2.2F;
  constexpr float k_runs = 4.0F;
  constexpr float k_degrees_per_second = 360.0F;
  float const reach = (goes_alone(company) ? k_walks : k_runs) * seconds;
  auto const step = no_longer_than(station.at - company.place(), reach);
  auto& transform = company.transform;
  transform.position.x += step.x;
  transform.position.z += step.z;
  transform.rotation.y = turn_yaw_toward(
      transform.rotation.y, station.yaw, k_degrees_per_second * seconds);
  walker.elevation += std::clamp(station.elevation - walker.elevation, -reach, reach);
}

// Takes away what nobody needs any more: the stair once all of them are up and, without
// an order, whatever lies further on than it takes for all of them to stand there.
void shorten(Way& way, const std::vector<FileMan>& file, bool goes_on) {
  // A soldier starts turning to face out halfway across the landing.
  // His facing alone does not mean he has cleared the stairs.
  auto const deck = way.walk();
  auto const is_up = [deck](const FileMan& man) {
    constexpr float k_step = 0.001F;
    return man.hold == Hold::Led && man.along >= deck.from - k_step &&
           man.along <= deck.to + k_step;
  };
  if (!is_up(file.front())) {
    return;
  }
  float const room_for_all = deck.from + WallWalk::File::length_of(file.size());
  way.keep(is_up(file.back()) ? deck.from : 0.0F,
           goes_on ? way.length() : std::max(file.front().along, room_for_all));
}

// The place on this wall that the company is sent to. None if it has to go down first.
auto post_on_this_wall(const Company& company,
                       const Way& way) -> std::optional<WallWalk::Post> {
  auto const order = company.order();
  if (!order) {
    return std::nullopt;
  }
  auto const& walks = walks_of(company.world);
  auto const post =
      WallWalk::wall_walk_order_at(company.world, company.unit.owner_id, *order);
  auto const here = first_place(walks, way.spots());
  bool const same_walk =
      post && (!here || walks[*here].walk == walks[post->place].walk);
  return same_walk ? post : std::nullopt;
}

// Whether the way it is on still does: there, whole, and leading where it is sent.
auto still_does(const Company& company,
                const Way& way,
                const std::optional<WallWalk::Post>& post,
                bool walls_changed) -> bool {
  return (!walls_changed || lies_on_walls(company, way)) &&
         keeps_its_foot(company, way) && leads_there(company, way, post);
}

void tend(Company& company,
          WallWalkerComponent& walker,
          float seconds,
          bool walls_changed,
          StairsInUse& stairs) {
  auto men = men_of(company, walker);
  if (men.empty()) {
    return;
  }
  auto const post = post_on_this_wall(company, walker.way);
  if (!still_does(company, walker.way, post, walls_changed)) {
    walker.way =
        lay_way(company, walker.way, men, post, stairs.by_others(company.id()));
    stairs.take(company, walker);
  }
  bool const called_off = !company.order() && !anybody_is_up(men);
  if (walker.way.spots().empty() || called_off) {
    leave_the_wall(company);
    return;
  }
  WallWalk::File file(walker.way, walks_of(company.world), std::move(men));
  if (goes_alone(company)) {
    // The men of a company are led where it draws up.
    file.advance(seconds);
  }
  if (!file.leads_anybody()) {
    leave_the_wall(company);
    return;
  }
  company.movement.leave_road();
  go_to(company, walker, station_of(company, walker.way, file), seconds);
  if (post && leads_there(company, walker.way, post) && file.has_arrived() &&
      !anybody_is_down(file.men())) {
    // At a stair in the middle of a wall the arriving file has only
    // walked in one direction. Now it can cover both sides of the post.
    auto line = layer_for(company).at(post->place, company.order());
    auto const centre = line.at(line.length() * 0.5F).spot;
    float const half_file =
        std::min(line.length(), walker.way.length() - walker.way.walk().from) * 0.5F;
    auto const here = walker.way.at(walker.way.length() - half_file).spot;
    if (apart(here, centre) > 0.2F) {
      walker.way = std::move(line);
      return;
    }
    company.movement.stop();
    OrderService::finish_walk(&company.entity);
  }
  shorten(walker.way, file.men(), company.order().has_value());
}

// A company that was put on a wall takes the nearest free place there.
void take_a_place(Company& company, WallWalkerComponent& walker) {
  constexpr float k_apart = 6.0F;
  constexpr float k_anywhere_near = 60.0F;
  auto const& walks = walks_of(company.world);
  auto const held = WallWalk::companies_on_walls(company.world, {company.id()});
  auto const own = [&](const WallWalkNetwork::Place& place) {
    return place.owner_id == company.unit.owner_id;
  };
  auto const free = walks.near(
      company.place(), k_anywhere_near, [&](const WallWalkNetwork::Place& place) {
        return own(place) && std::ranges::none_of(held, [&](PlanarPoint other) {
                 return planar_length(other - place.lane()) < k_apart;
               });
      });
  auto const place = free ? free : walks.near(company.place(), k_anywhere_near, own);
  if (!place) {
    leave_the_wall(company);
    return;
  }
  auto const lane = walks[*place].lane();
  auto const inward = walks[*place].piece.inward;
  walker.way = layer_for(company).at(*place);
  walker.elevation = walks[*place].deck() - LedGround::surface_height(lane.x, lane.z);
  company.movement.stop();
  company.transform.position.x = lane.x;
  company.transform.position.z = lane.z;
  company.transform.rotation.y = yaw_degrees_from_direction(-inward.x, -inward.z);
  if (auto* drawn_up =
          company.world.try_get<FormationPresentationComponent>(company.id())) {
    drawn_up->soldiers.clear();
  }
}

auto nothing_is_between(const Company& company, PlanarPoint there) -> bool {
  auto const* grid = NavGrid::get_pathfinder();
  auto const here = company.place();
  return grid == nullptr || grid->is_world_segment_walkable({here.x, 0.0F, here.z},
                                                            {there.x, 0.0F, there.z});
}

// Whoever is ordered onto a wall waits at the end of his road, before the foot of a
// stair, until nobody else is on it, and goes up.
void go_up(Company& company, StairsInUse& stairs) {
  auto const post = WallWalk::wall_walk_order_at(
      company.world, company.unit.owner_id, *company.order());
  auto const way_up = post ? WallWalk::way_up_from(company.world,
                                                   company.unit.owner_id,
                                                   company.place(),
                                                   k_end_of_the_road,
                                                   post->place)
                           : std::nullopt;
  if (!way_up || !nothing_is_between(company, way_up->foot())) {
    // Not there yet, shoved away from it, or it is gone.
    go_on_by_road(company);
    return;
  }
  company.movement.leave_road();
  if (WallWalk::wait_at(way_up->foot(), stairs.by_others(company.id())) > 0.0F) {
    return;
  }
  auto& walker = *company.world.emplace<WallWalkerComponent>(company.id());
  walker.way = layer_for(company).up(*way_up, post->place);
  stairs.take(company, walker);
}

// Troops with an order that are about to come to the end of the road it gave them, or
// have left it already to wait for a stair.
auto those_at_the_end_of_their_road(const World& world) -> std::vector<EntityID> {
  std::vector<EntityID> there;
  for (auto [id, movement, unit, transform] : world.view<const MovementComponent,
                                                         const UnitComponent,
                                                         const TransformComponent>()) {
    PlanarPoint const here{.x = transform.position.x, .z = transform.position.z};
    auto const& road = movement.get_route();
    bool const near =
        !road.is_laid() || planar_length(road.end() - here) <= k_end_of_the_road;
    if (movement.get_sent_to() && near && WallWalk::can_climb_walls(unit.spawn_type) &&
        !world.has<WallWalkerComponent>(id)) {
      there.push_back(id);
    }
  }
  return there;
}

} // namespace

void WallWalkSystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr) {
    return;
  }
  m_garrison_timer += delta_time;
  if (m_garrison_timer >= k_garrison_check_seconds) {
    m_garrison_timer = 0.0F;
    man_threatened_walls(*world);
  }
  auto const walks_now = walks_of(*world).revision();
  bool const walls_changed = std::exchange(m_walks_seen, walks_now) != walks_now;
  StairsInUse stairs;
  std::vector<EntityID> walkers;
  for (auto [id, walker] : world->view<const WallWalkerComponent>()) {
    walkers.push_back(id);
    if (auto const company = company_at(*world, id)) {
      stairs.take(*company, walker);
    }
  }
  for (EntityID const id : walkers) {
    auto company = company_at(*world, id);
    if (!company) {
      world->remove<WallWalkerComponent>(id);
      continue;
    }
    auto& walker = *world->try_get<WallWalkerComponent>(id);
    if (walker.way.spots().empty()) {
      take_a_place(*company, walker);
    } else {
      tend(*company, walker, delta_time, walls_changed, stairs);
    }
  }
  for (EntityID const id : those_at_the_end_of_their_road(*world)) {
    if (auto company = company_at(*world, id)) {
      go_up(*company, stairs);
    }
  }
}

} // namespace Game::Systems
