#include "route_follow_system.h"

#include <QVector3D>

#include <cmath>

#include "core/component_gameplay.h"
#include "core/component_structures.h"
#include "core/duellist.h"
#include "movement_system.h"
#include "route_follow_system_arrival.h"
#include "route_follow_system_frame.h"
#include "route_follow_system_gate.h"
#include "route_follow_system_progress.h"
#include "route_follow_system_stall.h"
#include "route_follow_system_steering.h"
#include "systems/formation_combat_geometry.h"
#include "util/planar_vector.h"

namespace Game::Systems {

namespace {

using Engine::Core::MovementOrderState;
using Engine::Core::MovementRepathReason;

constexpr float k_clearance_repath_threshold = 0.25F;

void rest_under_gate(FollowFrame& frame, MovementGate gate) {
  auto& facts = frame.facts;
  ObjectiveStall::forget(facts.progress);
  switch (gate) {
  case MovementGate::InvalidGround:
    // The motor walks it off and keeps the time.
    return;
  case MovementGate::Dead:
    facts.progress.enter(MovementOrderState::Idle);
    break;
  case MovementGate::DirectControl:
    RouteSteering::publish_direct_control_intent(frame.entity, frame.transform, facts);
    break;
  default:
    break;
  }
  facts.progress.off_ground = {};
}

// It takes more or less room than when its road was laid, or was off the ground.
void refresh_road(FollowFrame& frame) {
  auto& movement = frame.movement;
  auto& progress = frame.facts.progress;
  float const previous = movement.get_navigation_clearance();
  movement.set_navigation_clearance(
      FormationCombat::formation_navigation_clearance(frame.entity));
  bool const recovered = progress.off_ground.seconds > 0.0F;
  if (recovered) {
    progress.off_ground = {};
    ObjectiveStall::forget(progress);
    progress.enter(MovementOrderState::Idle);
    progress.repath_reason = MovementRepathReason::None;
  }
  bool const resized = movement.get_sent_to() &&
                       std::abs(previous - movement.get_navigation_clearance()) >
                           k_clearance_repath_threshold;
  if (movement.get_has_target() && (recovered || resized)) {
    RouteProgress::repath_to(frame,
                             level(movement.get_destination()),
                             recovered ? MovementRepathReason::RecoveryEscalation
                                       : MovementRepathReason::ClearanceChanged);
  }
}

// The planner owns goal resolution, including approach side and passability. Where even
// that finds no place to stand, the order is given up.
void plan_again_for_a_closed_goal(FollowFrame& frame) {
  auto const wanted = level(frame.movement.get_destination());
  RouteProgress::repath_to(frame, wanted, MovementRepathReason::GoalChanged);
  if (!is_movement_point_allowed(level(frame.movement.get_route().end()),
                                 frame.entity)) {
    ObjectiveStall::abandon(frame.entity, frame.movement, frame.facts, wanted);
  }
}

void rest_without_a_road(Engine::Core::MovementProgressFacts& progress) {
  if (Engine::Core::is_active_movement_state(progress.state)) {
    progress.enter(MovementOrderState::Cancelled);
  }
  progress.holding_seconds = 0.0F;
}

void follow_road(FollowFrame& frame) {
  auto& movement = frame.movement;
  auto& progress = frame.facts.progress;
  auto const& route = movement.get_route();

  RouteProgress::note_road(progress, route);
  refresh_road(frame);

  auto const* stamina =
      frame.world.try_get<Engine::Core::StaminaComponent>(frame.entity.get_id());
  float const max_speed = formation_navigation_speed(frame.entity, frame.unit, stamina);
  if (ObjectiveStall::track(frame, max_speed)) {
    return;
  }
  if (!route.is_laid()) {
    rest_without_a_road(progress);
    return;
  }

  QVector3D const here(frame.transform.position.x, 0.0F, frame.transform.position.z);
  bool const may_stand_here =
      !route.is_breaking_out() || is_movement_point_allowed(here, frame.entity);
  if (may_stand_here && !is_movement_point_allowed(level(route.end()), frame.entity)) {
    plan_again_for_a_closed_goal(frame);
    return;
  }

  // What is tried for a troop that is stuck may have been another road.
  RouteProgress::note_road(progress, route);
  float const arrive_radius = RouteSteering::arrive_radius_for(frame, max_speed);
  auto const aim = RouteSteering::aim_along_road(frame, max_speed);
  RouteProgress::note_progress(progress, route.remaining(), frame.delta_time);
  if (!may_stand_here || !RouteArrival::resolve(frame, arrive_radius)) {
    RouteSteering::publish_desired_motion(frame, aim, arrive_radius, max_speed);
  }
}

void follow(Engine::Core::Entity& entity,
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
  facts->previous_root = {.valid = true,
                          .x = transform->position.x,
                          .z = transform->position.z,
                          .yaw = transform->rotation.y};

  FollowFrame frame{world, entity, *transform, *movement, *unit, *facts, delta_time};
  MovementGate const gate = classify_movement_gate(entity);
  if (gate == MovementGate::RouteFollowing) {
    follow_road(frame);
  } else {
    rest_under_gate(frame, gate);
  }
}

} // namespace

void RouteFollowSystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr) {
    return;
  }
  if (auto* motor = world->get_system<MovementSystem>()) {
    // Resolve queued orders before publishing this tick's desired velocity.
    motor->prepare_routes(*world);
  }
  world->each<Engine::Core::MovementComponent>(
      [world, delta_time](Engine::Core::EntityID id, Engine::Core::MovementComponent&) {
        auto* entity = world->get_entity(id);
        if (entity != nullptr) {
          follow(*entity, *world, delta_time);
        }
      });
}

auto RouteFollowSystem::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;
  return SystemAccess::declare(
      Reads<UnitComponent,
            TransformComponent,
            BuildingComponent,
            AttackComponent,
            StaminaComponent,
            UndeadComponent,
            CommanderComponent,
            HoldModeComponent,
            BuilderProductionComponent,
            WallWalkerComponent,
            RaftRiderComponent,
            DuellistComponent,
            PendingRemovalComponent>{},
      Writes<MovementComponent, MovementFactsComponent, GuardModeComponent>{});
}

} // namespace Game::Systems
