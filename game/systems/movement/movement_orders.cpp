#include <QVector3D>

#include <algorithm>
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
#include "units/spawn_type.h"
#include "util/planar_vector.h"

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

auto arrives_precisely(MoveOrderKind kind) -> bool {
  return kind == MoveOrderKind::AttackChase || kind == MoveOrderKind::FormationMove;
}

auto issuer_retargets(MoveOrderKind kind) -> bool {
  return kind == MoveOrderKind::AttackChase || kind == MoveOrderKind::ScriptedMove ||
         kind == MoveOrderKind::GuardReturn || kind == MoveOrderKind::RecoveryMove;
}

} // namespace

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

  movement->begin_order(arrives_precisely(options.kind),
                        issuer_retargets(options.kind));
  return {.entity = entity,
          .transform = transform,
          .movement = movement,
          .traveller = traveller_for(*movement, doors_of(*entity))};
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
  if (!prepared.is_ready()) {
    return;
  }
  prepared.movement->declared_group_pace = std::max(0.0F, options.pace);
  Assignment::send(world, *prepared.entity, target);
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
  GroupIssue::issue(world, units, targets, options);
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
  auto* transform = world.try_get<Engine::Core::TransformComponent>(intent.unit_id);
  if (transform == nullptr) {
    return;
  }
  auto* movement = world.try_get<Engine::Core::MovementComponent>(intent.unit_id);
  if (movement == nullptr || !movement->following_formation_slot) {
    movement = prepare_move(world, intent.unit_id, intent.target, options).movement;
  }
  if (movement == nullptr) {
    return;
  }
  if (intent.facing_angle.has_value()) {
    transform->desired_yaw = *intent.facing_angle;
    transform->has_desired_yaw = true;
  }
  movement->following_formation_slot = true;
  movement->issuer_retargets = true;
  movement->precise_arrival = true;
  movement->declared_group_pace = intent.pace;

  auto& entity = *world.get_entity(intent.unit_id);
  auto const* unit = world.try_get<Engine::Core::UnitComponent>(intent.unit_id);
  bool const airborne = unit != nullptr && Game::Units::is_flying(unit->spawn_type);
  auto const slot =
      on_the_ground(airborne ? resolve_flight_target(intent.target) : intent.target);
  PlanarPoint const here{.x = transform->position.x, .z = transform->position.z};
  bool const is_direct =
      airborne || (!Assignment::goes_over_a_wall(world, entity, intent.target) &&
                   is_direct_path_walkable(level(here),
                                           intent.target,
                                           passability_for(*movement),
                                           movement->get_navigation_clearance()));
  auto const& detour_to = movement->sent_to;
  if (is_direct) {
    // Refreshing pace or facing must not erase what was tried at the same slot.
    bool const walks_there =
        !detour_to && movement->route.is_laid() && movement->route.end() == slot;
    if (!walks_there) {
      movement->walk_straight(here, slot);
    }
    return;
  }

  // Keep the detour until the slot has moved far enough to matter.
  float const tolerance =
      movement->route.is_laid() ? k_repath_metres : k_reached_metres;
  if (!detour_to || planar_length(slot - *detour_to) > tolerance) {
    Assignment::send(world, entity, intent.target);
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
