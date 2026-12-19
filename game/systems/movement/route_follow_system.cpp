#include "route_follow_system.h"

#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "body_profile.h"
#include "core/entity.h"
#include "game/util/checkpoint_values.h"
#include "movement_system.h"
#include "route_follow_system_arrival.h"
#include "route_follow_system_progress.h"
#include "route_follow_system_stall.h"
#include "route_follow_system_steering.h"
#include "systems/formation_combat_geometry.h"
#include "systems/navigation/walkability.h"
#include "util/planar_math.h"

namespace Game::Systems {

namespace {

constexpr float k_clearance_repath_threshold = 0.25F;
constexpr std::uint64_t k_route_prune_interval_ticks = 600U;

void rest_under_gate(FollowFrame& frame, MovementGate gate) {
  auto* facts = &frame.facts;
  if (gate == MovementGate::Dead) {
    facts->progress.state = Engine::Core::MovementOrderState::Idle;
  } else if (gate == MovementGate::DirectControl) {
    RouteFollowSystem::Steering::publish_direct_control_intent(
        frame.entity, frame.transform, *facts);
  }

  if (gate == MovementGate::InvalidGround &&
      facts->progress.invalid_ground_seconds > 0.0F) {
    return;
  }
  ObjectiveStall::reset(facts->progress.stall);
  facts->progress.blocked_steps = 0;
  facts->progress.invalid_ground_seconds = 0.0F;
}

} // namespace

auto RouteFollowSystem::remaining_route_length(
    const Engine::Core::MovementComponent& movement,
    float position_x,
    float position_z) -> float {
  if (!movement.get_has_target()) {
    return 0.0F;
  }
  if (!movement.has_waypoints()) {
    return Game::Systems::planar_length(movement.get_target_x() - position_x,
                                        movement.get_target_y() - position_z);
  }

  auto const& path = movement.get_path();
  std::size_t const index = movement.get_path_index();
  float total = Game::Systems::planar_length(path[index].first - position_x,
                                             path[index].second - position_z);
  for (std::size_t step = index + 1U; step < path.size(); ++step) {
    total += Game::Systems::planar_length(path[step].first - path[step - 1U].first,
                                          path[step].second - path[step - 1U].second);
  }
  return total;
}

void RouteFollowSystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr) {
    return;
  }
  if (auto* motor = world->get_system<MovementSystem>()) {
    // Resolve queued orders before publishing this tick's desired velocity.
    motor->prepare_routes(*world);
  }
  world->each<Engine::Core::MovementComponent>(
      [this, world, delta_time](Engine::Core::EntityID id,
                                Engine::Core::MovementComponent&) {
        auto* entity = world->get_entity(id);
        if (entity != nullptr) {
          follow(*entity, *world, delta_time);
        }
      });

  if (world->tick_id() - m_prune_tick >= k_route_prune_interval_ticks) {
    m_prune_tick = world->tick_id();
    std::erase_if(m_routes, [world](auto const& entry) {
      return world->get_entity(entry.first) == nullptr;
    });
  }
}

void RouteFollowSystem::follow(Engine::Core::Entity& entity,
                               Engine::Core::World& world,
                               float delta_time) {
  Engine::Core::EntityID const id = entity.get_id();
  auto* transform = world.try_get<Engine::Core::TransformComponent>(id);
  auto* movement = world.try_get<Engine::Core::MovementComponent>(id);
  auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
  if (transform == nullptr || movement == nullptr || unit == nullptr) {
    return;
  }

  auto* facts =
      Engine::Core::get_or_add_component<Engine::Core::MovementFactsComponent>(&entity);
  if (facts == nullptr) {
    return;
  }
  facts->begin_tick();
  facts->previous_root.valid = true;
  facts->previous_root.x = transform->position.x;
  facts->previous_root.z = transform->position.z;
  facts->previous_root.yaw = transform->rotation.y;

  FollowFrame frame{world, entity, *transform, *movement, *unit, *facts, delta_time};

  MovementGate const gate = classify_movement_gate(entity);
  if (gate != MovementGate::RouteFollowing) {
    rest_under_gate(frame, gate);
    return;
  }
  auto const* previous = route_for(id);
  if (previous == nullptr ||
      previous->route_revision() != movement->get_route_revision()) {
    facts->progress.blocked_steps = 0;
  }
  follow_route(frame);
  Steering::publish_route_facts(frame);
}

void RouteFollowSystem::follow_route(FollowFrame& frame) {
  auto& world = frame.world;
  auto& entity = frame.entity;
  auto* transform = &frame.transform;
  auto* movement = &frame.movement;
  auto* unit = &frame.unit;
  auto* facts = &frame.facts;
  float const delta_time = frame.delta_time;
  Engine::Core::EntityID const id = entity.get_id();

  refresh_route(frame);

  auto const* stamina = world.try_get<Engine::Core::StaminaComponent>(id);
  float const max_speed = formation_navigation_speed(entity, *unit, stamina);

  if (ObjectiveStall::track(frame, max_speed)) {
    m_routes.erase(id);
    return;
  }

  QVector3D const current_pos(transform->position.x, 0.0F, transform->position.z);
  bool const current_position_allowed =
      !movement->get_escape_active() || is_movement_point_allowed(current_pos, entity);

  switch (check_goal(frame, current_position_allowed)) {
  case GoalCheck::Handled:
    return;
  case GoalCheck::Abandoned:
    m_routes.erase(id);
    return;
  case GoalCheck::Fine:
    break;
  }

  if (!movement->get_has_target()) {
    if (Engine::Core::is_active_movement_state(facts->progress.state)) {
      facts->progress.state = Engine::Core::MovementOrderState::Cancelled;
    }
    facts->progress.holding_at_obstruction = false;
    return;
  }

  auto& route = m_routes[id];
  bool const route_changed = sync_route(frame, route);

  float const arrive_radius = Steering::arrive_radius_for(frame, max_speed);
  auto const aim = Steering::aim_along_route(frame, route, max_speed);

  if (!RouteProgress::update_progress(
          *movement, *facts, aim.remaining, route_changed, delta_time)) {
    return;
  }
  if (RouteArrival::resolve(
          frame, route, aim, arrive_radius, current_position_allowed)) {
    return;
  }
  Steering::publish_desired_motion(frame, aim, arrive_radius, max_speed);
}

void RouteFollowSystem::refresh_route(FollowFrame& frame) {
  using Engine::Core::MovementRepathReason;
  auto& movement = frame.movement;
  auto& progress = frame.facts.progress;
  float const previous = movement.get_navigation_clearance();
  movement.set_navigation_clearance(
      FormationCombat::formation_navigation_clearance(frame.entity));
  bool const recovered = progress.invalid_ground_seconds > 0.0F;
  if (recovered) {
    progress.invalid_ground_seconds = 0.0F;
    ObjectiveStall::reset(progress.stall);
    progress.state = Engine::Core::MovementOrderState::Idle;
    progress.repath_reason = MovementRepathReason::None;
  }
  if (!movement.get_has_target()) {
    return;
  }
  bool const resized = movement.get_has_requested_goal() &&
                       std::abs(previous - movement.get_navigation_clearance()) >
                           k_clearance_repath_threshold;
  if (recovered || resized) {
    RouteProgress::repath_to(frame,
                             RouteProgress::order_goal_of(movement),
                             recovered ? MovementRepathReason::RecoveryEscalation
                                       : MovementRepathReason::ClearanceChanged);
  }
}

auto RouteFollowSystem::check_goal(FollowFrame& frame,
                                   bool current_position_allowed) -> GoalCheck {
  auto& movement = frame.movement;
  QVector3D const goal(movement.get_goal_x(), 0.0F, movement.get_goal_y());
  if (!movement.get_has_target() || !current_position_allowed ||
      is_movement_point_allowed(goal, frame.entity)) {
    return GoalCheck::Fine;
  }
  // The planner owns goal resolution, including approach side and passability.
  auto const requested = RouteProgress::order_goal_of(movement);
  RouteProgress::repath_to(
      frame, requested, Engine::Core::MovementRepathReason::GoalChanged);
  QVector3D const resolved(movement.get_goal_x(), 0.0F, movement.get_goal_y());
  if (is_movement_point_allowed(resolved, frame.entity)) {
    return GoalCheck::Handled;
  }
  ObjectiveStall::abandon(frame.entity, movement, frame.facts, requested);
  return GoalCheck::Abandoned;
}

namespace {

// A planned path starts at the centre of the cell the planner could stand the
// whole company in, which for a unit beside a grove or a wall is a cell behind
// it. Walked literally, every new path began with a step back -- and an escort
// whose post keeps moving is given a new path every couple of seconds, so it
// paced back and forth behind its wagon. The unit starts at the first waypoint
// it cannot simply walk past.
constexpr float k_start_trim_reach = 4.0F;

auto first_waypoint_worth_walking(const Engine::Core::Entity& entity,
                                  const Engine::Core::TransformComponent& transform,
                                  const Engine::Core::MovementComponent& movement)
    -> std::size_t {
  auto const& path = movement.get_path();
  std::size_t first = movement.get_path_index();
  if (first + 1U >= path.size()) {
    return first;
  }
  QVector3D const origin(transform.position.x, 0.0F, transform.position.z);
  auto const profile = body_profile_for(entity);
  while (first + 1U < path.size()) {
    auto const& here = path[first];
    auto const& next = path[first + 1U];
    if (Game::Systems::planar_length(here.first - origin.x(),
                                     here.second - origin.z()) > k_start_trim_reach ||
        !Walkability::can_traverse(
            origin, QVector3D(next.first, 0.0F, next.second), profile)) {
      break;
    }
    ++first;
  }
  return first;
}

} // namespace

auto RouteFollowSystem::sync_route(FollowFrame& frame, MovementRoute& route) -> bool {
  auto* movement = &frame.movement;
  auto* transform = &frame.transform;
  auto* facts = &frame.facts;
  bool const route_changed =
      !route.valid() || route.route_revision() != movement->get_route_revision();
  if (route_changed) {
    facts->progress.holding_at_obstruction = false;
    // A sidestep or an escape is an intentional first leg, even when the
    // planner can see the rest of the route from here.
    bool const required_leg =
        movement->get_escape_active() ||
        facts->progress.state == Engine::Core::MovementOrderState::Recovering;
    auto const first =
        required_leg
            ? movement->get_path_index()
            : first_waypoint_worth_walking(frame.entity, *transform, *movement);
    route.build(movement->get_route_revision(),
                movement->get_topology_revision(),
                transform->position.x,
                transform->position.z,
                movement->get_path(),
                first,
                movement->get_target_x(),
                movement->get_target_y());
  } else if (!movement->get_path().empty()) {
    auto const& last = movement->get_path().back();
    auto const [final_x, final_z] = route.final_point();
    if (Game::Systems::planar_length(last.first - final_x, last.second - final_z) >
        1.0e-4F) {
      route.update_final_point(last.first, last.second);
    }
  }
  return route_changed;
}

auto RouteFollowSystem::route_for(Engine::Core::EntityID entity_id) const
    -> const MovementRoute* {
  auto const found = m_routes.find(entity_id);
  return found == m_routes.end() ? nullptr : &found->second;
}

auto RouteFollowSystem::capture_checkpoint() const -> QJsonObject {
  QJsonObject routes;
  for (const auto& [id, route] : m_routes) {
    routes[QString::number(static_cast<qulonglong>(id))] = route.capture_checkpoint();
  }
  return {{"routes", routes},
          {"prune_tick", Game::CheckpointValues::encode(m_prune_tick)}};
}

auto RouteFollowSystem::restore_checkpoint(const QJsonObject& state) -> bool {
  std::uint64_t prune_tick = 0;
  if (!state.value("routes").isObject() ||
      !Game::CheckpointValues::decode(state.value("prune_tick"), prune_tick)) {
    return false;
  }
  decltype(m_routes) restored;
  const auto routes = state.value("routes").toObject();
  for (auto it = routes.begin(); it != routes.end(); ++it) {
    bool valid = false;
    const auto id = it.key().toULongLong(&valid);
    auto& route = restored[id];
    if (!valid || id == 0 || !route.restore_checkpoint(it.value().toObject())) {
      return false;
    }
  }
  m_routes.swap(restored);
  m_prune_tick = prune_tick;
  return true;
}

auto RouteFollowSystem::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;
  return SystemAccess::declare(
      Reads<UnitComponent,
            TransformComponent,
            BuildingComponent,
            AttackComponent,
            StaminaComponent,
            CommanderComponent,
            HoldModeComponent,
            BuilderProductionComponent,
            WallWalkerComponent,
            RaftRiderComponent,
            PendingRemovalComponent>{},
      Writes<MovementComponent, MovementFactsComponent, GuardModeComponent>{});
}

} // namespace Game::Systems
