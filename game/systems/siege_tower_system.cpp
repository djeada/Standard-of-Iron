#include "siege_tower_system.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

#include "../core/ambient_session.h"
#include "../core/component_core.h"
#include "../core/component_gameplay.h"
#include "../core/world.h"
#include "../util/planar_math.h"
#include "movement/command_service.h"
#include "navigation/navigation_service.h"
#include "navigation/wall_walk_network.h"
#include "navigation/wall_walk_orders.h"
#include "owner_registry.h"

namespace Game::Systems {

namespace {

using Engine::Core::EntityID;
using Engine::Core::MovementComponent;
using Engine::Core::SiegeTowerComponent;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;
using Engine::Core::World;
using State = SiegeTowerComponent::State;
using Index = WallWalkNetwork::Index;

struct Tower {
  EntityID id;
  const UnitComponent& unit;
  TransformComponent& transform;
  MovementComponent& movement;
  SiegeTowerComponent& state;

  [[nodiscard]] auto at() const -> PlanarPoint {
    return {.x = transform.position.x, .z = transform.position.z};
  }
  [[nodiscard]] auto dock() const -> PlanarPoint {
    return {.x = state.dock_x, .z = state.dock_z};
  }
  void drive_to_its_dock(World& world) const {
    CommandService::move_unit(world, id, QVector3D(state.dock_x, 0.0F, state.dock_z));
  }
};

auto is_dead(const World& world, EntityID id) -> bool {
  auto const* unit = world.try_get<UnitComponent>(id);
  return unit == nullptr || unit->health <= 0 ||
         world.has<Engine::Core::PendingRemovalComponent>(id);
}

// Between two neighbouring pieces of a wall, so that no merlon is in its way, a tower
// lays its bridge.
struct Dock {
  EntityID wall{0};
  PlanarPoint crest;
  PlanarPoint out;

  [[nodiscard]] auto before_it(float reach) const -> PlanarPoint {
    return crest + out * reach;
  }
};

template <typename Visit>
void for_each_dock(
    const World& world, int owner_id, PlanarPoint about, float reach, Visit&& visit) {
  auto const& services = Game::Session::services_for(world);
  auto const& walks = services.navigation->wall_walks();
  walks.for_each_near(about, reach, [&](Index index, float) {
    auto const& place = walks[index];
    bool const friendly = place.owner_id == owner_id ||
                          (services.owners != nullptr &&
                           services.owners->are_allies(place.owner_id, owner_id));
    if (friendly || !place.is_straight()) {
      return;
    }
    for (Index const next : place.next) {
      auto const& neighbour = walks[next];
      if (neighbour.piece.inward == place.piece.inward) {
        visit(Dock{.wall = place.wall,
                   .crest = (place.middle + neighbour.middle) * 0.5F,
                   .out = place.piece.inward.way() * -1.0F});
      }
    }
  });
}

void look_for_a_dock(World& world, Tower& tower) {
  constexpr float k_reach = 5.0F;
  constexpr float k_outside = 0.4F;
  std::optional<Dock> best;
  float nearest = k_reach;
  for_each_dock(world, tower.unit.owner_id, tower.at(), k_reach, [&](const Dock& dock) {
    auto const off = tower.at() - dock.crest;
    if (planar_dot(off, dock.out) >= k_outside && planar_length(off) < nearest) {
      nearest = planar_length(off);
      best = dock;
    }
  });
  if (!best) {
    return;
  }
  auto const stand = best->before_it(SiegeTowerComponent::k_standoff);
  tower.state = {.state = State::Approaching,
                 .docked_wall_id = best->wall,
                 .dock_x = stand.x,
                 .dock_z = stand.z,
                 .dock_yaw = yaw_degrees_from_direction(-best->out.x, -best->out.z)};
  tower.drive_to_its_dock(world);
}

void approach(World& world, Tower& tower, float seconds) {
  constexpr float k_there = 0.35F;
  constexpr float k_near_enough = 2.0F;
  constexpr float k_near_enough_at_last = 3.0F;
  constexpr float k_patience_seconds = 14.0F;
  constexpr float k_sent_elsewhere = 9.0F;
  float const off = planar_length(tower.dock() - tower.at());
  if (off > k_sent_elsewhere) {
    tower.state = {};
    return;
  }
  bool const idle = !tower.movement.get_has_target();
  tower.state.approach_seconds += seconds;
  bool const lost_patience = tower.state.approach_seconds > k_patience_seconds;
  if (off < k_there || (idle && off < k_near_enough) ||
      (lost_patience && off < k_near_enough_at_last)) {
    tower.state.state = State::Docked;
    tower.movement.stop();
  } else if (idle) {
    tower.drive_to_its_dock(world);
  }
}

// Troops about here that have nothing else to do climb the tower.
void call_up(World& world, const Tower& tower, PlanarPoint about, float reach) {
  constexpr float k_bound_for_the_tower = 10.0F;
  auto const* owners = Game::Session::services_for(world).owners;
  int const wall_owner =
      world.try_get<UnitComponent>(tower.state.docked_wall_id)->owner_id;
  auto const allied = [&](int one, int other) {
    return one == other || (owners != nullptr && owners->are_allies(one, other));
  };
  auto const has_nothing_else_to_do = [&](const MovementComponent& movement) {
    auto const& road = movement.get_route();
    return road.is_laid()
               ? planar_length(road.end() - tower.at()) < k_bound_for_the_tower
               : !movement.get_sent_to();
  };
  std::vector<EntityID> called;
  for (auto [id, unit, transform, movement] : world.view<const UnitComponent,
                                                         const TransformComponent,
                                                         const MovementComponent>()) {
    PlanarPoint const at{.x = transform.position.x, .z = transform.position.z};
    if (planar_length(at - about) <= reach && has_nothing_else_to_do(movement) &&
        WallWalk::can_climb_walls(unit.spawn_type) &&
        allied(unit.owner_id, tower.unit.owner_id) &&
        !allied(unit.owner_id, wall_owner) && !is_dead(world, id) &&
        !world.has<Engine::Core::WallWalkerComponent>(id)) {
      called.push_back(id);
    }
  }
  auto const posts = WallWalk::wall_walk_posts(
      world, tower.unit.owner_id, tower.at(), called.size(), called);
  for (std::size_t i = 0; i < posts.size(); ++i) {
    CommandService::move_unit(
        world, called[i], QVector3D(posts[i].at.x, 0.0F, posts[i].at.z));
  }
}

// Draws up square to the wall, and only then lets the bridge down.
void lay_the_bridge(World& world, Tower& tower, float seconds) {
  constexpr float k_settles = 0.8F;
  constexpr float k_degrees_per_second = 70.0F;
  constexpr float k_square_degrees = 0.5F;
  constexpr float k_square = 0.02F;
  if (tower.movement.is_under_way()) {
    tower.movement.stop();
  }
  auto& position = tower.transform.position;
  float& yaw = tower.transform.rotation.y;
  float const wanted_yaw = tower.state.dock_yaw;
  auto const way = no_longer_than(tower.dock() - tower.at(), k_settles * seconds);
  position.x += way.x;
  position.z += way.z;
  yaw = turn_yaw_toward(yaw, wanted_yaw, k_degrees_per_second * seconds);
  bool const square = std::abs(signed_yaw_delta(wanted_yaw, yaw)) < k_square_degrees &&
                      planar_length(tower.dock() - tower.at()) < k_square;
  if (square || tower.state.ramp > 0.0F) {
    tower.state.ramp = std::min(
        1.0F, tower.state.ramp + (seconds / SiegeTowerComponent::k_ramp_drop_seconds));
  }
}

// The troops that came with it go up as soon as the bridge is down, and later whoever
// waits behind it. It looks round for them once a second.
void fill_the_wall(World& world, const Tower& tower, bool just_down) {
  constexpr float k_escort = 14.0F;
  constexpr float k_behind_it = 3.2F;
  constexpr float k_rear = 2.1F;
  constexpr std::uint64_t k_ticks_between_looks = 20;
  if (just_down) {
    call_up(world, tower, tower.at(), k_escort);
  } else if (world.tick_id() % k_ticks_between_looks ==
             tower.id % k_ticks_between_looks) {
    auto const ahead = direction_from_yaw_degrees(tower.transform.rotation.y);
    call_up(world, tower, tower.at() - ahead * k_rear, k_behind_it);
  }
}

} // namespace

auto siege_tower_dock_approach(const World& world,
                               EntityID tower,
                               EntityID wall_id) -> std::optional<QVector3D> {
  constexpr float k_along_the_wall = 9.0F;
  constexpr float k_clear_of_the_dock = 0.3F;
  auto const* unit = world.try_get<UnitComponent>(tower);
  auto const* transform = world.try_get<TransformComponent>(tower);
  auto const* wall = world.try_get<TransformComponent>(wall_id);
  if (unit == nullptr || transform == nullptr || wall == nullptr) {
    return std::nullopt;
  }
  PlanarPoint const from{.x = transform->position.x, .z = transform->position.z};
  PlanarPoint const to{.x = wall->position.x, .z = wall->position.z};
  std::optional<QVector3D> best;
  float least = std::numeric_limits<float>::max();
  for_each_dock(world, unit->owner_id, to, k_along_the_wall, [&](const Dock& dock) {
    auto const spot =
        dock.before_it(SiegeTowerComponent::k_standoff + k_clear_of_the_dock);
    float const effort =
        (planar_length(spot - to) * 2.0F) + (planar_length(spot - from) * 0.1F);
    if (effort < least) {
      least = effort;
      best = QVector3D(spot.x, 0.0F, spot.z);
    }
  });
  return best;
}

void SiegeTowerSystem::update(World* world, float delta_time) {
  if (world == nullptr) {
    return;
  }
  std::vector<EntityID> ids;
  for (auto [id, state] : world->view<const SiegeTowerComponent>()) {
    ids.push_back(id);
  }
  for (EntityID const id : ids) {
    auto* transform = world->try_get<TransformComponent>(id);
    auto* movement = world->try_get<MovementComponent>(id);
    if (is_dead(*world, id) || transform == nullptr || movement == nullptr) {
      continue;
    }
    Tower tower{.id = id,
                .unit = *world->try_get<UnitComponent>(id),
                .transform = *transform,
                .movement = *movement,
                .state = *world->try_get<SiegeTowerComponent>(id)};
    if (tower.state.state != State::Rolling &&
        is_dead(*world, tower.state.docked_wall_id)) {
      tower.state = {};
      continue;
    }
    switch (tower.state.state) {
    case State::Rolling:
      look_for_a_dock(*world, tower);
      break;
    case State::Approaching:
      approach(*world, tower, delta_time);
      break;
    case State::Docked:
      bool const was_down = tower.state.bridge_is_down();
      lay_the_bridge(*world, tower, delta_time);
      if (tower.state.bridge_is_down()) {
        fill_the_wall(*world, tower, !was_down);
      }
      break;
    }
  }
}

} // namespace Game::Systems
