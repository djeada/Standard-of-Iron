#include <QVector3D>

#include <utility>
#include <vector>

#include "command_service.h"
#include "core/component_gameplay.h"
#include "core/world.h"
#include "movement_orders_assignment.h"
#include "movement_orders_group.h"
#include "movement_orders_prepared.h"
#include "movement_orders_targets.h"
#include "movement_system.h"
#include "order_service.h"
#include "systems/combat_rules.h"
#include "systems/formation_combat_geometry.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"
#include "systems/navigation/route_corridor_planner.h"

namespace Game::Systems {

using namespace MovementTargeting;

namespace {

constexpr float k_repath_metres = 3.0F;
constexpr float k_reached_metres = 0.1F;

// A chase, a sidestep around somebody and a place in a formation on the march are not
// where the player sent the troop.
void record_destination(Engine::Core::World& world,
                        Engine::Core::EntityID unit_id,
                        const QVector3D& target,
                        const CommandService::MoveOptions& options) {
  auto* order = world.try_get<Engine::Core::PlayerOrderIntentComponent>(unit_id);
  if (order == nullptr || options.follow_formation_slots ||
      options.kind == MoveOrderKind::RecoveryMove ||
      options.kind == MoveOrderKind::AttackChase) {
    return;
  }
  auto const& spot = options.company_spot.value_or(target);
  order->destination = {
      .x = spot.x(), .z = spot.z(), .shared = options.company_spot.has_value()};
}

} // namespace

auto issuer_retargets(MoveOrderKind kind) -> bool {
  return kind == MoveOrderKind::AttackChase || kind == MoveOrderKind::ScriptedMove ||
         kind == MoveOrderKind::GuardReturn || kind == MoveOrderKind::RecoveryMove;
}

auto prepare_move(Engine::Core::World& world,
                  Engine::Core::EntityID unit_id,
                  const QVector3D& target,
                  const CommandService::MoveOptions& options) -> PreparedMove {
  auto* entity = world.get_entity(unit_id);
  if (entity == nullptr || world.has<Engine::Core::BuildingComponent>(unit_id)) {
    return {};
  }

  auto* attack = world.try_get<Engine::Core::AttackComponent>(unit_id);
  if (attack != nullptr && attack->in_melee_lock &&
      CombatRules::participates_in_rts_melee_lock(entity)) {
    Engine::Core::EntityID const locked = attack->melee_lock_target_id;
    auto const* locked_unit = world.try_get<Engine::Core::UnitComponent>(locked);
    bool const locked_to_structure = world.has<Engine::Core::BuildingComponent>(locked);
    bool const opponent_alive =
        locked_unit != nullptr && locked_unit->health > 0 &&
        !world.has<Engine::Core::PendingRemovalComponent>(locked);
    if (opponent_alive && !locked_to_structure) {
      OrderService::wait_out_fight(entity, options.kind);
      record_destination(world, unit_id, target, options);
      return {};
    }
    CombatRules::clear_rts_melee_lock(entity);
  }

  OrderService::prepare_for_move(entity, options.kind, options.preserve_formation_mode);
  record_destination(world, unit_id, target, options);
  auto* transform = world.try_get<Engine::Core::TransformComponent>(unit_id);
  if (transform == nullptr) {
    return {};
  }
  // A facing belongs to the order that asked for it. Left over from a spawn, a
  // fight or an earlier formation, it would bend this order's heading for its
  // last metres (aligned_with_slot) and make the troop crab sideways at half
  // pace, then turn to an arbitrary old direction on arrival. A recovery
  // sidestep is part of the same order and keeps it.
  if (options.kind != MoveOrderKind::RecoveryMove) {
    transform->has_desired_yaw = false;
  }
  auto* movement =
      Engine::Core::get_or_add_component<Engine::Core::MovementComponent>(entity);
  if (movement == nullptr) {
    return {};
  }
  movement->set_navigation_clearance(
      FormationCombat::formation_navigation_clearance(*entity));

  movement->begin_order();

  PreparedMove result;
  result.entity = entity;
  result.transform = transform;
  result.movement = movement;
  result.traveller = traveller_for(*movement, doors_of(*entity));
  result.previous_vx = movement->get_vx();
  result.previous_vz = movement->get_vz();
  result.preserve_velocity = (options.kind == MoveOrderKind::AttackChase ||
                              options.kind == MoveOrderKind::GuardReturn) &&
                             movement->get_has_target();
  return result;
}

auto MovementSystem::path_requests_of(Engine::Core::World& world) -> PathRequestQueue* {
  auto* system = world.get_system<MovementSystem>();
  return system != nullptr ? &system->m_path_requests : nullptr;
}

void MovementSystem::issue_move(Engine::Core::World& world,
                                Engine::Core::EntityID unit_id,
                                const QVector3D& target) {
  issue_move(world, unit_id, target, MoveOptions{});
}

void MovementSystem::issue_move(Engine::Core::World& world,
                                Engine::Core::EntityID unit_id,
                                const QVector3D& target,
                                const MoveOptions& options) {
  PreparedMove const prepared = prepare_move(world, unit_id, target, options);
  if (auto* requests = path_requests_of(world)) {
    requests->cancel(unit_id);
  }
  if (prepared.movement == nullptr || prepared.transform == nullptr) {
    return;
  }
  prepared.movement->precise_arrival = options.kind == MoveOrderKind::AttackChase ||
                                       options.kind == MoveOrderKind::FormationMove;
  prepared.movement->issuer_retargets = issuer_retargets(options.kind);
  Assignment::assign_navigation_target(NavGrid::get_pathfinder(),
                                       *prepared.transform,
                                       *prepared.movement,
                                       target,
                                       prepared.traveller.doors_of);
  if (prepared.preserve_velocity && prepared.movement->get_has_target()) {
    prepared.movement->vx = prepared.previous_vx;
    prepared.movement->vz = prepared.previous_vz;
  }
  if (options.pace > 0.0F) {
    prepared.movement->declared_group_pace = options.pace;
  }
}

void MovementSystem::issue_move_units(Engine::Core::World& world,
                                      const std::vector<Engine::Core::EntityID>& units,
                                      const std::vector<QVector3D>& targets) {
  issue_move_units(world, units, targets, MoveOptions{});
}

void MovementSystem::issue_move_units(Engine::Core::World& world,
                                      const std::vector<Engine::Core::EntityID>& units,
                                      const std::vector<QVector3D>& targets,
                                      const MoveOptions& options) {
  GroupIssue::issue(world, units, targets, options, path_requests_of(world));
}

void MovementSystem::issue_move_units(Engine::Core::World& world,
                                      const std::vector<MoveIntent>& intents) {
  issue_move_units(world, intents, MoveOptions{});
}

void MovementSystem::follow_formation_slot(Engine::Core::World& world,
                                           const MoveIntent& intent,
                                           const MoveOptions& options) {
  const auto* attack = world.try_get<Engine::Core::AttackComponent>(intent.unit_id);
  if (attack != nullptr && attack->in_melee_lock) {
    return;
  }
  auto* movement = world.try_get<Engine::Core::MovementComponent>(intent.unit_id);
  auto* transform = world.try_get<Engine::Core::TransformComponent>(intent.unit_id);
  if (transform == nullptr) {
    return;
  }
  bool const continuing = movement != nullptr && movement->following_formation_slot;
  if (!continuing) {
    const auto prepared = prepare_move(world, intent.unit_id, intent.target, options);
    if (prepared.movement == nullptr) {
      return;
    }
    movement = prepared.movement;
    if (auto* requests = path_requests_of(world)) {
      requests->cancel(intent.unit_id);
    }
  }
  if (intent.facing_angle.has_value()) {
    transform->desired_yaw = *intent.facing_angle;
    transform->has_desired_yaw = true;
  }
  movement->following_formation_slot = true;
  movement->issuer_retargets = true;
  movement->precise_arrival = true;
  movement->declared_group_pace = intent.pace;

  const QVector3D current(transform->position.x, 0.0F, transform->position.z);
  auto* pathfinder = NavGrid::get_pathfinder();
  bool const direct = pathfinder == nullptr ||
                      is_direct_path_walkable(current,
                                              intent.target,
                                              passability_for(*movement),
                                              movement->get_navigation_clearance());
  // Refreshing pace or facing must not erase rejected steps at the same slot.
  auto const slot = std::pair{intent.target.x(), intent.target.z()};
  bool const same_slot =
      continuing && movement->has_target && !movement->has_requested_goal &&
      movement->remaining_waypoints() == 1U && movement->current_waypoint() == slot;
  auto const topology = pathfinder != nullptr ? pathfinder->navigation_revision() : 0U;
  if (direct && same_slot && movement->get_topology_revision() == topology) {
    return;
  }
  if (direct) {
    Assignment::stamp_route_revision(*movement);
    movement->path = {slot};
    movement->path_index = 0;
    movement->engage_manual_move(intent.target.x(), intent.target.z());
    return;
  }

  // Keep the detour until the slot has moved far enough to matter.
  float const creep = std::hypot(intent.target.x() - movement->requested_goal_x,
                                 intent.target.z() - movement->requested_goal_z);
  float const tolerance = movement->has_target ? k_repath_metres : k_reached_metres;
  if (!movement->has_requested_goal || creep > tolerance) {
    Assignment::assign_navigation_target(pathfinder,
                                         *transform,
                                         *movement,
                                         intent.target,
                                         doors_of(*world.get_entity(intent.unit_id)));
  }
}

void MovementSystem::issue_move_units(Engine::Core::World& world,
                                      const std::vector<MoveIntent>& intents,
                                      const MoveOptions& options) {
  if (options.follow_formation_slots) {
    for (const auto& intent : intents) {
      follow_formation_slot(world, intent, options);
    }
    return;
  }
  std::vector<Engine::Core::EntityID> units;
  std::vector<QVector3D> targets;
  units.reserve(intents.size());
  targets.reserve(intents.size());
  for (const auto& intent : intents) {
    units.push_back(intent.unit_id);
    targets.push_back(intent.target);
  }
  if (options.kind == MoveOrderKind::AttackChase) {
    for (const auto& intent : intents) {
      issue_move(world, intent.unit_id, intent.target, options);
    }
  } else {
    issue_move_units(world, units, targets, options);
  }
  // Preparing the move dropped every previous arrival facing; the facings this
  // order asks for go on afterwards.
  for (const auto& intent : intents) {
    if (!intent.facing_angle.has_value()) {
      continue;
    }
    auto* transform = world.try_get<Engine::Core::TransformComponent>(intent.unit_id);
    if (transform != nullptr) {
      transform->desired_yaw = *intent.facing_angle;
      transform->has_desired_yaw = true;
    }
  }
}

} // namespace Game::Systems
