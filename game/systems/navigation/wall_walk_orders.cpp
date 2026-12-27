#include "wall_walk_orders.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <utility>

#include "core/ambient_session.h"
#include "core/component_core.h"
#include "core/component_gameplay.h"
#include "core/wall_walk_geometry.h"
#include "core/world.h"
#include "led_ground.h"
#include "navigation_service.h"
#include "systems/owner_registry.h"
#include "wall_walk_file.h"
#include "wall_walk_layer.h"

namespace Game::Systems::WallWalk {

namespace {

using Engine::Core::EntityID;
using Engine::Core::World;
using Index = WallWalkNetwork::Index;

auto walks_of(const World& world) -> const WallWalkNetwork& {
  return Game::Session::services_for(world).navigation->wall_walks();
}

auto allied(const World& world, int one, int other) -> bool {
  auto const* owners = Game::Session::services_for(world).owners;
  return one == other || (owners != nullptr && owners->are_allies(one, other));
}

// A siege tower whose bridge lies on a wall.
struct Bridge {
  PlanarPoint middle;
  PlanarPoint heading;
  // The place on the walk beside its end.
  Index landing{0};

  [[nodiscard]] auto ahead(float reach) const -> PlanarPoint {
    return middle + heading * reach;
  }
};

auto bridge_of(const World& world,
               const Engine::Core::SiegeTowerComponent& tower,
               const Engine::Core::TransformComponent& transform)
    -> std::optional<Bridge> {
  auto const* wall =
      world.try_get<Engine::Core::TransformComponent>(tower.docked_wall_id);
  if (!tower.bridge_is_down() || wall == nullptr) {
    return std::nullopt;
  }
  auto const landing = walks_of(world).near(
      {.x = wall->position.x, .z = wall->position.z},
      k_piece_half_length,
      [&](const auto& place) { return place.wall == tower.docked_wall_id; });
  if (!landing) {
    return std::nullopt;
  }
  return Bridge{.middle = {.x = transform.position.x, .z = transform.position.z},
                .heading = direction_from_yaw_degrees(transform.rotation.y),
                .landing = *landing};
}

// The bridges that troops of this owner may cross.
auto bridges_for(const World& world, int owner_id) -> std::vector<Bridge> {
  std::vector<Bridge> bridges;
  for (auto [id, tower, unit, transform] :
       world.view<const Engine::Core::SiegeTowerComponent,
                  const Engine::Core::UnitComponent,
                  const Engine::Core::TransformComponent>()) {
    if (unit.health <= 0 || !allied(world, unit.owner_id, owner_id)) {
      continue;
    }
    if (auto const bridge = bridge_of(world, tower, transform)) {
      bridges.push_back(*bridge);
    }
  }
  return bridges;
}

// In at the back of the tower, up the ladder inside it, over the bridge to the crest of
// the wall and down on the walk behind.
auto over(const WallWalkNetwork& walks, const Bridge& bridge) -> WayUp {
  constexpr float k_open_ground = -3.5F;
  constexpr float k_rear = -2.1F;
  constexpr float k_ladder = -0.45F;
  constexpr float k_door = 0.20F;
  constexpr float k_lip = 0.80F;
  constexpr float k_crest = Engine::Core::SiegeTowerComponent::k_standoff;
  auto const& landing = walks[bridge.landing];
  float const boards = landing.foot + k_siege_bridge_height;
  auto const on_the_ground = [&](float reach) {
    auto const at = bridge.ahead(reach);
    return WaySpot{.x = at.x, .y = LedGround::surface_height(at.x, at.z), .z = at.z};
  };
  auto const aloft = [&](float reach, float y) {
    auto const at = bridge.ahead(reach);
    return WaySpot{.x = at.x, .y = y, .z = at.z};
  };
  auto const lane = lane_point(bridge.ahead(k_crest), landing.piece.inward);
  return {.spots = {on_the_ground(k_open_ground),
                    on_the_ground(k_rear),
                    on_the_ground(k_ladder),
                    aloft(k_door, boards),
                    aloft(k_lip, boards),
                    aloft(k_crest, landing.foot + k_crest_height),
                    {.x = lane.x, .y = landing.deck(), .z = lane.z}},
          .top = bridge.landing};
}

struct Choice {
  std::optional<WayUp> way;
  float effort{std::numeric_limits<float>::max()};
};

// The bridge over which it is shortest between a place on the wall and one on the
// ground.
auto best_bridge(const World& world,
                 int owner_id,
                 Index place,
                 PlanarPoint ground,
                 std::span<const PlanarPoint> taken) -> Choice {
  Choice best;
  auto const& walks = walks_of(world);
  auto const bridges = bridges_for(world, owner_id);
  if (bridges.empty()) {
    return best;
  }
  auto const distances = walks.distances_from(place);
  for (auto const& bridge : bridges) {
    auto way = over(walks, bridge);
    float const along_the_wall = distances[bridge.landing];
    float const effort = along_the_wall + planar_length(way.foot() - ground) +
                         wait_at(way.foot(), taken);
    if (along_the_wall >= 0.0F && effort < best.effort) {
      best = {.way = std::move(way), .effort = effort};
    }
  }
  return best;
}

auto best_stair(const World& world,
                Index place,
                PlanarPoint ground,
                std::span<const PlanarPoint> taken) -> Choice {
  auto const& walks = walks_of(world);
  auto const access = walks.access_between(ground, place, taken);
  if (!access) {
    return {};
  }
  return {.way = WayUp{.spots = walks.way_up(access->place), .top = access->place},
          .effort = access->effort};
}

// A company stands shoulder to shoulder on some six metres of a wall. Any closer, and
// two of them would share the same boards.
constexpr float k_posts_apart = 6.0F;

auto post_at(const WallWalkNetwork& walks, Index place) -> Post {
  return {.place = place, .at = walks[place].lane()};
}

// At the ends of a short wall two different clicks can lay claim to the
// same boards. Reserve where the file will actually stand.
auto occupied_centre(const WallWalkNetwork& walks, const Post& post) -> PlanarPoint {
  constexpr auto k_file =
      static_cast<std::size_t>(k_posts_apart / File::k_shoulders) + 1U;
  auto const line =
      WayLayer(walks, walks[post.place].owner_id, k_file).at(post.place, post.at);
  auto const centre = line.at(line.length() * 0.5F).spot;
  return {.x = centre.x, .z = centre.z};
}

} // namespace

auto can_climb_walls(Game::Units::SpawnType type) -> bool {
  return Game::Units::is_troop_spawn(type) &&
         !Game::Units::is_siege_engine_spawn(type) && !Game::Units::is_cavalry(type) &&
         type != Game::Units::SpawnType::Elephant &&
         type != Game::Units::SpawnType::Builder;
}

auto any_can_climb_walls(const World& world,
                         const std::vector<EntityID>& units) -> bool {
  return std::ranges::any_of(units, [&world](EntityID id) {
    auto const* unit = world.try_get<Engine::Core::UnitComponent>(id);
    return unit != nullptr && unit->health > 0 && can_climb_walls(unit->spawn_type);
  });
}

auto wall_walk_order_at(const World& world,
                        int owner_id,
                        PlanarPoint at) -> std::optional<Post> {
  constexpr float k_at_a_tower = 2.6F;
  auto const& walks = walks_of(world);
  auto const own = walks.pointed_at(at, [&](const WallWalkNetwork::Place& place) {
    return place.owner_id == owner_id && walks.has_access(place);
  });
  if (own) {
    return post_at(walks, *own);
  }
  auto const bridges = bridges_for(world, owner_id);
  auto const beyond_a_bridge =
      walks.pointed_at(at, [&](const WallWalkNetwork::Place& place) {
        return std::ranges::any_of(bridges, [&](const Bridge& bridge) {
          return walks[bridge.landing].walk == place.walk;
        });
      });
  if (beyond_a_bridge) {
    return post_at(walks, *beyond_a_bridge);
  }
  auto const tower = std::ranges::find_if(bridges, [&](const Bridge& bridge) {
    return planar_length(bridge.middle - at) < k_at_a_tower;
  });
  return tower != bridges.end() ? std::optional(post_at(walks, tower->landing))
                                : std::nullopt;
}

auto is_wall_walk_without_access(const World& world,
                                 int owner_id,
                                 PlanarPoint at) -> bool {
  auto const own =
      walks_of(world).pointed_at(at, [&](const WallWalkNetwork::Place& place) {
        return place.owner_id == owner_id;
      });
  return own.has_value() && !wall_walk_order_at(world, owner_id, at).has_value();
}

auto wall_walk_posts(const World& world,
                     int owner_id,
                     PlanarPoint at,
                     std::size_t count,
                     const std::vector<EntityID>& movers) -> std::vector<Post> {
  auto const middle = wall_walk_order_at(world, owner_id, at);
  std::vector<Post> posts;
  if (!middle) {
    return posts;
  }
  auto const& walks = walks_of(world);
  auto const distances = walks.distances_from(middle->place);
  std::vector<Index> nearest_first;
  for (Index place = 0; place < distances.size(); ++place) {
    if (distances[place] >= 0.0F) {
      nearest_first.push_back(place);
    }
  }
  std::ranges::stable_sort(nearest_first, {}, [&](Index i) { return distances[i]; });

  auto held = companies_on_walls(world, movers);
  for (Index const place : nearest_first) {
    if (posts.size() >= count) {
      break;
    }
    auto post = post_at(walks, place);
    auto const inward = walks[place].piece.inward;
    if (place == middle->place && !inward.corner()) {
      auto const along = beside({}, inward, 1.0F, 0.0F);
      float const offset = planar_dot(at - post.at, along);
      if (std::abs(offset) <= k_piece_half_length) {
        post.at = post.at + along * offset;
      }
    }
    auto const centre = occupied_centre(walks, post);
    bool const free = std::ranges::none_of(held, [&](PlanarPoint other) {
      return planar_length(other - centre) < k_posts_apart * 0.99F;
    });
    if (free) {
      posts.push_back(post);
      held.push_back(centre);
    }
  }
  auto const inward = walks[middle->place].piece.inward;
  std::ranges::stable_sort(posts, {}, [&](const Post& post) {
    return planar_dot(post.at, beside({}, inward, 1.0F, 0.0F));
  });
  return posts;
}

auto companies_on_walls(const World& world,
                        const std::vector<EntityID>& but) -> std::vector<PlanarPoint> {
  std::vector<PlanarPoint> held;
  auto const& walks = walks_of(world);
  for (auto [id, unit, movement, transform] :
       world.view<const Engine::Core::UnitComponent,
                  const Engine::Core::MovementComponent,
                  const Engine::Core::TransformComponent>()) {
    bool const on_wall = world.has<Engine::Core::WallWalkerComponent>(id);
    auto const& order = movement.get_sent_to();
    if ((!order && !on_wall) || unit.health <= 0 ||
        std::ranges::find(but, id) != but.end()) {
      continue;
    }
    if (!order) {
      held.push_back({.x = transform.position.x, .z = transform.position.z});
    } else if (can_climb_walls(unit.spawn_type)) {
      // Include a company still on its way to the stair. A second order
      // issued now must not send both companies to the same post.
      auto const at = walks.pointed_at(*order, [&](auto const& place) {
        return on_wall || place.owner_id == unit.owner_id;
      });
      if (at) {
        held.push_back(occupied_centre(walks, {.place = *at, .at = *order}));
      }
    }
  }
  return held;
}

auto foot_of_wall(const World& world, int owner_id, const Post& post) -> PlanarPoint {
  constexpr float k_clear_of_the_stair = k_stair_lane + k_stair_half_width + 2.5F;
  auto const& place = walks_of(world)[post.place];
  bool const their_own = place.owner_id == owner_id;
  return beside(place.middle,
                place.piece.inward,
                0.0F,
                their_own ? k_clear_of_the_stair : -k_clear_of_the_stair);
}

auto way_up_to(const World& world,
               int owner_id,
               PlanarPoint from,
               Index place) -> std::optional<WayUp> {
  return walks_of(world)[place].owner_id == owner_id
             ? best_stair(world, place, from, {}).way
             : best_bridge(world, owner_id, place, from, {}).way;
}

auto way_down_from(const World& world,
                   int owner_id,
                   Index place,
                   PlanarPoint to,
                   std::span<const PlanarPoint> taken) -> std::optional<WayUp> {
  auto stair = best_stair(world, place, to, taken);
  auto bridge = best_bridge(world, owner_id, place, to, taken);
  return stair.effort <= bridge.effort ? std::move(stair.way) : std::move(bridge.way);
}

auto way_up_from(const World& world,
                 int owner_id,
                 PlanarPoint here,
                 float reach,
                 Index place) -> std::optional<WayUp> {
  auto const& walks = walks_of(world);
  if (auto const access = walks.access_before(here, reach, walks[place].walk)) {
    return WayUp{.spots = walks.way_up(*access), .top = *access};
  }
  for (auto const& bridge : bridges_for(world, owner_id)) {
    auto way = over(walks, bridge);
    if (walks[bridge.landing].walk == walks[place].walk &&
        planar_length(way.foot() - here) <= reach) {
      return way;
    }
  }
  return std::nullopt;
}

} // namespace Game::Systems::WallWalk
