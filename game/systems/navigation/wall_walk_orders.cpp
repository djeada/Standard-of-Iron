#include "wall_walk_orders.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

#include "core/ambient_session.h"
#include "core/component_core.h"
#include "core/component_gameplay.h"
#include "core/wall_walk_geometry.h"
#include "core/world.h"
#include "systems/owner_registry.h"
#include "units/spawn_type.h"

namespace Game::Systems::WallWalk {

namespace {

constexpr float k_tower_bridge_reach = 30.0F;
constexpr float k_wall_link_reach = 2.7F;
// A company files along the deck single file, about six metres of it; posts
// any closer put two companies on the same planks.
constexpr float k_post_spacing = 6.0F;
constexpr float k_foot_reach = k_deck_outer_edge + k_stair_run + 1.5F;

struct BridgeHead {
  int wall_owner{0};
  float x{0.0F};
  float z{0.0F};
};

struct DeckNode {
  float x{0.0F};
  float z{0.0F};
  std::int8_t inner_x{0};
  std::int8_t inner_z{0};
  bool access{false};
};

auto bridge_heads(Engine::Core::World& world, int owner_id) -> std::vector<BridgeHead> {
  std::vector<BridgeHead> heads;
  auto const* services = Game::Session::services_for_or_null(world);
  auto allied = [&](int a, int b) {
    return a == b || (services != nullptr && services->owners != nullptr &&
                      services->owners->are_allies(a, b));
  };
  for (auto [id, tower, unit, transform] :
       world.view<const Engine::Core::SiegeTowerComponent,
                  const Engine::Core::UnitComponent,
                  const Engine::Core::TransformComponent>()) {
    (void)id;
    if (unit.health <= 0 || !allied(unit.owner_id, owner_id) ||
        tower.state != Engine::Core::SiegeTowerComponent::State::Docked ||
        tower.ramp < 1.0F) {
      continue;
    }
    auto const* wall_unit =
        world.try_get<Engine::Core::UnitComponent>(tower.docked_wall_id);
    if (wall_unit == nullptr || wall_unit->health <= 0 ||
        allied(wall_unit->owner_id, owner_id)) {
      continue;
    }
    heads.push_back({wall_unit->owner_id, transform.position.x, transform.position.z});
  }
  return heads;
}

auto deck_nodes(Engine::Core::World& world, int wall_owner) -> std::vector<DeckNode> {
  std::vector<DeckNode> nodes;
  for (auto [id, unit, transform, wall] :
       world.view<const Engine::Core::UnitComponent,
                  const Engine::Core::TransformComponent,
                  const Engine::Core::WallSegmentComponent>()) {
    if (unit.owner_id != wall_owner || unit.health <= 0 ||
        unit.spawn_type != Game::Units::SpawnType::WallSegment ||
        world.has<Engine::Core::PendingRemovalComponent>(id) ||
        (wall.inner_x == 0 && wall.inner_z == 0)) {
      continue;
    }
    nodes.push_back({transform.position.x,
                     transform.position.z,
                     wall.inner_x,
                     wall.inner_z,
                     wall.has_access()});
  }
  return nodes;
}

auto connected_run(const std::vector<DeckNode>& nodes,
                   std::size_t from) -> std::vector<DeckNode> {
  std::vector<bool> taken(nodes.size(), false);
  std::vector<std::size_t> open{from};
  taken[from] = true;
  std::vector<DeckNode> run;
  while (!open.empty()) {
    auto const at = open.back();
    open.pop_back();
    run.push_back(nodes[at]);
    for (std::size_t i = 0; i < nodes.size(); ++i) {
      if (!taken[i] && std::hypot(nodes[i].x - nodes[at].x, nodes[i].z - nodes[at].z) <=
                           k_wall_link_reach) {
        taken[i] = true;
        open.push_back(i);
      }
    }
  }
  return run;
}

auto has_access(const std::vector<DeckNode>& run) -> bool {
  return std::any_of(
      run.begin(), run.end(), [](const DeckNode& node) { return node.access; });
}

auto nearest_ordered_node(const std::vector<DeckNode>& nodes,
                          float x,
                          float z) -> std::optional<std::size_t> {
  std::optional<std::size_t> best;
  float best_distance = std::numeric_limits<float>::max();
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    auto const& node = nodes[i];
    if (!is_wall_walk_order(node.x, node.z, node.inner_x, node.inner_z, x, z)) {
      continue;
    }
    float const distance = std::hypot(node.x - x, node.z - z);
    if (distance < best_distance) {
      best_distance = distance;
      best = i;
    }
  }
  return best;
}

auto order_on(const DeckNode& node, float x, float z) -> WallWalkOrder {
  auto const lane = lane_point(node.x, node.z, node.inner_x, node.inner_z);
  bool const runs_x = node.inner_z != 0;
  WallWalkOrder order;
  order.along_x = runs_x ? 1.0F : 0.0F;
  order.along_z = runs_x ? 0.0F : 1.0F;
  order.x = runs_x ? x : lane.x;
  order.z = runs_x ? lane.z : z;
  order.inner_x = static_cast<float>(node.inner_x);
  order.inner_z = static_cast<float>(node.inner_z);
  return order;
}

struct DeckTarget {
  WallWalkOrder order;
  std::vector<DeckNode> run;
};

auto deck_target_at(Engine::Core::World& world,
                    int owner_id,
                    float x,
                    float z) -> std::optional<DeckTarget> {
  std::optional<DeckTarget> best;
  float best_distance = std::numeric_limits<float>::max();
  auto consider = [&](std::vector<DeckNode> const& nodes, std::size_t at, auto usable) {
    auto const& node = nodes[at];
    float const distance = std::hypot(node.x - x, node.z - z);
    if (distance >= best_distance) {
      return;
    }
    auto run = connected_run(nodes, at);
    if (!usable(node, run)) {
      return;
    }
    best_distance = distance;
    best = DeckTarget{order_on(node, x, z), std::move(run)};
  };

  auto const own = deck_nodes(world, owner_id);
  if (auto const at = nearest_ordered_node(own, x, z)) {
    consider(own, *at, [](const DeckNode&, const std::vector<DeckNode>& run) {
      return has_access(run);
    });
  }
  auto const heads = bridge_heads(world, owner_id);
  std::vector<int> visited;
  for (auto const& head : heads) {
    if (std::find(visited.begin(), visited.end(), head.wall_owner) != visited.end()) {
      continue;
    }
    visited.push_back(head.wall_owner);
    auto const hostile = deck_nodes(world, head.wall_owner);
    if (auto const at = nearest_ordered_node(hostile, x, z)) {
      consider(hostile, *at, [&](const DeckNode& node, const std::vector<DeckNode>&) {
        return std::any_of(heads.begin(), heads.end(), [&](const BridgeHead& other) {
          return other.wall_owner == head.wall_owner &&
                 std::hypot(other.x - node.x, other.z - node.z) <= k_tower_bridge_reach;
        });
      });
    }
  }
  return best;
}

auto posts_along(const DeckTarget& target,
                 std::size_t count,
                 const std::vector<WallWalkOrder>& taken)
    -> std::vector<WallWalkOrder> {
  std::vector<WallWalkOrder> posts;
  auto const clear = [&](const WallWalkOrder& post) {
    auto const apart = [&](const WallWalkOrder& other) {
      return std::hypot(other.x - post.x, other.z - post.z) >= k_post_spacing * 0.99F;
    };
    return std::all_of(taken.begin(), taken.end(), apart) &&
           std::all_of(posts.begin(), posts.end(), apart);
  };
  // Walk outwards from the clicked spot both ways, half a file at a time, so a
  // post can slot in beside a company already standing there.
  auto const reach = static_cast<int>(target.run.size()) * 2 + 4;
  for (int step = 0; step <= reach * 2 && posts.size() < count; ++step) {
    int const slot = (step % 2 == 1) ? (step + 1) / 2 : -(step / 2);
    float const offset = static_cast<float>(slot) * k_post_spacing * 0.5F;
    float const x = target.order.x + target.order.along_x * offset;
    float const z = target.order.z + target.order.along_z * offset;
    if (auto const at = nearest_ordered_node(target.run, x, z)) {
      auto const post = order_on(target.run[*at], x, z);
      if (post.along_x == target.order.along_x && clear(post)) {
        posts.push_back(post);
      }
    }
  }
  return posts;
}

// Where companies of `owner_id` already stand on, or are bound for, the walls.
auto companies_on_walls(Engine::Core::World& world,
                        int owner_id,
                        const std::vector<Engine::Core::EntityID>& movers)
    -> std::vector<WallWalkOrder> {
  std::vector<WallWalkOrder> held;
  for (auto [id, walker, unit, transform] :
       world.view<const Engine::Core::WallWalkerComponent,
                  const Engine::Core::UnitComponent,
                  const Engine::Core::TransformComponent>()) {
    if (unit.owner_id != owner_id || unit.health <= 0 ||
        std::find(movers.begin(), movers.end(), id) != movers.end()) {
      continue;
    }
    WallWalkOrder at;
    bool const bound = walker.has_goal && walker.stair_wall_id == 0;
    at.x = bound ? walker.goal_x : transform.position.x;
    at.z = bound ? walker.goal_z : transform.position.z;
    held.push_back(at);
  }
  return held;
}

} // namespace

auto can_climb_walls(Game::Units::SpawnType type) -> bool {
  return Game::Units::is_troop_spawn(type) &&
         !Game::Units::is_siege_engine_spawn(type) && !Game::Units::is_cavalry(type) &&
         type != Game::Units::SpawnType::Elephant &&
         type != Game::Units::SpawnType::Builder;
}

auto any_can_climb_walls(const Engine::Core::World& world,
                         const std::vector<Engine::Core::EntityID>& units) -> bool {
  return std::any_of(units.begin(), units.end(), [&world](auto id) {
    auto const* unit = world.try_get<Engine::Core::UnitComponent>(id);
    return unit != nullptr && unit->health > 0 && can_climb_walls(unit->spawn_type);
  });
}

auto wall_walk_order_at(Engine::Core::World& world,
                        int owner_id,
                        float x,
                        float z) -> std::optional<WallWalkOrder> {
  auto const target = deck_target_at(world, owner_id, x, z);
  if (!target.has_value()) {
    return std::nullopt;
  }
  return target->order;
}

auto foot_of_wall(const WallWalkOrder& order) -> WallWalkOrder {
  WallWalkOrder foot = order;
  foot.x = order.x + order.inner_x * k_foot_reach;
  foot.z = order.z + order.inner_z * k_foot_reach;
  return foot;
}

auto wall_walk_posts(Engine::Core::World& world,
                     int owner_id,
                     float x,
                     float z,
                     std::size_t count,
                     const std::vector<Engine::Core::EntityID>& movers)
    -> std::vector<WallWalkOrder> {
  auto const target = deck_target_at(world, owner_id, x, z);
  if (!target.has_value() || count == 0U) {
    return {};
  }
  auto posts = posts_along(*target, count, companies_on_walls(world, owner_id, movers));
  std::sort(posts.begin(), posts.end(), [&target](auto const& a, auto const& b) {
    return a.x * target->order.along_x + a.z * target->order.along_z <
           b.x * target->order.along_x + b.z * target->order.along_z;
  });
  return posts;
}

auto is_wall_walk_without_access(Engine::Core::World& world,
                                 int owner_id,
                                 float x,
                                 float z) -> bool {
  auto const own = deck_nodes(world, owner_id);
  auto const at = nearest_ordered_node(own, x, z);
  return at.has_value() && !has_access(connected_run(own, *at)) &&
         !deck_target_at(world, owner_id, x, z).has_value();
}

} // namespace Game::Systems::WallWalk
