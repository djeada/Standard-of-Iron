#include <cstddef>
#include <optional>
#include <ranges>
#include <vector>

#include "../commander/commander_handoff.h"
#include "../core/component_economy.h"
#include "../core/component_gameplay.h"
#include "../formation/army_formation_planner.h"
#include "../formation/army_formation_registry.h"
#include "../formation/army_formation_service.h"
#include "../session/session_context.h"
#include "../systems/combat_rules.h"
#include "../systems/combat_system/combat_utils.h"
#include "../systems/combat_system/structure_combat.h"
#include "../systems/combat_system/target_rules.h"
#include "../systems/economy/production_system_builder.h"
#include "../systems/economy/resource_delivery_system.h"
#include "../systems/movement/command_service.h"
#include "../systems/movement/order_service.h"
#include "../systems/movement/queued_move_system.h"
#include "../systems/navigation/gate_service.h"
#include "../systems/navigation/nav_grid.h"
#include "../systems/navigation/pathfinding.h"
#include "../systems/raft_system.h"
#include "../systems/rockfall_system.h"
#include "../systems/siege_tower_system.h"
#include "../systems/squad_service.h"
#include "../systems/troop_count_registry.h"
#include "../systems/troop_profile_service.h"
#include "../units/spawn_type.h"
#include "../units/troop_type.h"
#include "command_handlers.h"

namespace Game::Command::handlers {

using Engine::Core::Entity;
using Engine::Core::EntityID;
using Engine::Core::World;

namespace {

auto owned_subjects(World& world,
                    int owner_id,
                    const std::vector<Engine::Core::EntityID>& units)
    -> std::vector<Engine::Core::EntityID> {
  std::vector<Engine::Core::EntityID> owned;
  owned.reserve(units.size());
  for (const auto id : units) {
    auto* entity = world.get_entity(id);
    const auto* unit = entity != nullptr
                           ? entity->get_component<Engine::Core::UnitComponent>()
                           : nullptr;
    if (unit != nullptr && unit->owner_id == owner_id && unit->health > 0) {
      owned.push_back(id);
    }
  }
  return owned;
}

auto ground_of(World& world, EntityID id) -> QVector3D {
  const auto& at = world.try_get<Engine::Core::TransformComponent>(id)->position;
  return {at.x, 0.0F, at.z};
}

// Where a company has to stand to strike this one hand to hand.
auto striking_place(World& world, EntityID company, EntityID target) -> QVector3D {
  const auto& prey = *world.get_entity(target);
  return Game::Systems::Combat::is_building(&prey)
             ? Game::Systems::Combat::structure_navigation_melee_approach(
                   *world.get_entity(company), prey)
                   .destination
             : ground_of(world, target);
}

// Shots fly over a wall. Whoever fights hand to hand needs an open way.
auto can_get_at(World& world, EntityID company, EntityID target) -> bool {
  using Game::Systems::NavGrid;
  auto* pathfinder = NavGrid::get_pathfinder();
  if (pathfinder == nullptr || world.get_entity(target) == nullptr ||
      !Game::Systems::Combat::fights_hand_to_hand(world.get_entity(company))) {
    return true;
  }
  const auto from = ground_of(world, company);
  const auto to = striking_place(world, company, target);
  return pathfinder->can_walk_to(NavGrid::world_to_grid(from.x(), from.z()),
                                 NavGrid::world_to_grid(to.x(), to.z()));
}

// They break the gate that bars the way and then go for the place where the target
// stood. Where no gate leads in they get as near as they can.
void storm(World& world,
           const std::vector<EntityID>& companies,
           const AttackTarget& attack) {
  const auto place = striking_place(world, companies.front(), attack.target);
  const auto gate = Game::Systems::GateService::gate_between(
      ground_of(world, companies.front()),
      place,
      world.try_get<Engine::Core::UnitComponent>(attack.target)->owner_id);
  if (gate == Engine::Core::NULL_ENTITY) {
    Game::Systems::CommandService::attack_target(
        world, companies, attack.target, attack.should_chase);
    return;
  }
  Game::Systems::CommandService::attack_target(
      world, companies, gate, attack.should_chase);
  for (const auto id : companies) {
    Game::Systems::QueuedMoveSystem::enqueue(world,
                                             id,
                                             {.x = place.x(),
                                              .y = place.y(),
                                              .z = place.z(),
                                              .attack_move = true,
                                              .shared = companies.size() > 1});
  }
}

auto is_siege_tower(World& world, EntityID id) -> bool {
  const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
  return unit != nullptr && unit->spawn_type == Game::Units::SpawnType::SiegeTower;
}

void sally_forth(World& world, EntityID id) {
  if (auto* controlled = world.try_get<Engine::Core::AIControlledComponent>(id)) {
    controlled->sallying = true;
    controlled->leash_half_x = 0.0F;
    controlled->leash_half_z = 0.0F;
  }
}

} // namespace

void apply_attack(World& world, const AttackTarget& attack) {
  Game::Formation::ArmyFormationService::release(world, attack.units);
  std::vector<EntityID> attackers;
  std::vector<EntityID> kept_out;
  for (const auto id : attack.units) {
    if (attack.sally) {
      sally_forth(world, id);
    }
    if (!is_siege_tower(world, id)) {
      (can_get_at(world, id, attack.target) ? attackers : kept_out).push_back(id);
    } else if (const auto spot =
                   Game::Systems::siege_tower_dock_approach(world, id, attack.target)) {
      Game::Systems::CommandService::move_unit(world, id, *spot);
    }
  }
  Game::Systems::CommandService::attack_target(
      world, attackers, attack.target, attack.should_chase);
  if (!kept_out.empty()) {
    storm(world, kept_out, attack);
  }
}

void apply_move(World& world, const Move& move) {
  std::vector<Game::Systems::CommandService::MoveIntent> intents;
  std::vector<Engine::Core::EntityID> moving;
  intents.reserve(move.units.size());
  moving.reserve(move.units.size());
  for (std::size_t i = 0; i < move.units.size(); ++i) {
    auto const& target = move.target_of(i);
    if (move.queue &&
        Game::Systems::QueuedMoveSystem::is_marching(world, move.units[i])) {
      Game::Systems::QueuedMoveSystem::enqueue(
          world,
          move.units[i],
          {.x = target.x(),
           .y = target.y(),
           .z = target.z(),
           .attack_move = move.kind == Game::Systems::MoveOrderKind::AttackMove,
           .shared = move.sends_a_company()});
      continue;
    }
    intents.push_back({.unit_id = move.units[i],
                       .target = target,
                       .facing_angle = i < move.facing_angles.size()
                                           ? std::optional<float>(move.facing_angles[i])
                                           : std::nullopt});
    moving.push_back(move.units[i]);
  }
  if (!move.queue) {
    Game::Systems::QueuedMoveSystem::clear(world, move.units);
  }
  if (intents.empty()) {
    return;
  }

  if (Game::Systems::OrderService::move_ends_builder_job(move.kind)) {
    drop_builder_jobs(world, moving);
  }

  if (move.kind == Game::Systems::MoveOrderKind::PlayerMove ||
      move.kind == Game::Systems::MoveOrderKind::FormationMove ||
      move.kind == Game::Systems::MoveOrderKind::AttackMove) {
    Game::Formation::ArmyFormationService::release(world, moving);
  }

  if (move.sends_a_company()) {
    Game::Systems::CommandService::send_company(
        world, moving, move.targets.front(), move.kind);
    return;
  }
  Game::Systems::CommandService::MoveOptions options;
  options.kind = move.kind;
  options.preserve_formation_mode = move.preserve_formation_mode;
  options.prefer_own_routes = move.kind == Game::Systems::MoveOrderKind::PlayerMove ||
                              move.kind == Game::Systems::MoveOrderKind::FormationMove;
  Game::Systems::CommandService::move_units(world, intents, options);
}
void apply_stop(World& world, const Stop& stop) {
  Game::Formation::ArmyFormationService::release(world, stop.units);
  drop_builder_jobs(world, stop.units);
  for_each_subject(world, stop.units, [](Entity& entity) {
    Game::Systems::OrderService::apply_stop(&entity);

    if (auto* formation =
            entity.get_component<Engine::Core::FormationModeComponent>()) {
      formation->active = false;
    }
  });
}
void apply_roll_stones(World& world, const RollStones& order) {
  auto* rockfall = world.get_system<Game::Systems::RockfallSystem>();
  if (rockfall == nullptr) {
    return;
  }
  for (auto const unit : order.units) {
    (void)rockfall->order_release(world, unit);
  }
}
void apply_cross_by_raft(World& world, const CrossByRaft& order) {
  auto* rafts = world.get_system<Game::Systems::RaftSystem>();
  if (rafts == nullptr) {
    return;
  }
  std::vector<Engine::Core::EntityID> boarding;
  for (auto const unit : order.units) {
    if (rafts->raft_in_reach(world, unit).has_value()) {
      boarding.push_back(unit);
    }
  }
  Game::Formation::ArmyFormationService::release(world, boarding);
  for (auto const unit : boarding) {
    (void)rafts->order_crossing(world, unit);
  }
}
void apply_gate_mode(World& world, const SetGateMode& order) {
  for_each_subject(world, order.units, [&order](Entity& entity) {
    Game::Systems::GateService::set_manual_mode(entity, order.mode);
  });
}
void apply_home_reporting(World& world, const SetHomeReporting& order) {
  for_each_subject(world, order.units, [&order](Entity& entity) {
    if (auto* home = entity.get_component<Engine::Core::HomeComponent>()) {
      home->reports_to_barracks = order.active;
    }
  });
}
void apply_hold(World& world, const SetHold& hold) {
  for_each_subject(world, hold.units, [&world, &hold](Entity& entity) {
    const auto* unit = entity.get_component<Engine::Core::UnitComponent>();
    if (unit == nullptr || !Game::Units::can_use_hold_mode(unit->spawn_type)) {
      return;
    }

    auto* hold_mode = entity.get_component<Engine::Core::HoldModeComponent>();
    if (!hold.active) {
      if (hold_mode != nullptr && hold_mode->active) {
        hold_mode->begin_exit();
      }
      return;
    }

    auto* attack = entity.get_component<Engine::Core::AttackComponent>();
    if (attack != nullptr && attack->in_melee_lock &&
        Game::Systems::CombatRules::participates_in_rts_melee_lock(&entity)) {
      auto* locked_target = world.get_entity(attack->melee_lock_target_id);
      const auto* locked_unit =
          locked_target != nullptr
              ? locked_target->get_component<Engine::Core::UnitComponent>()
              : nullptr;
      const bool locked_opponent_alive =
          locked_unit != nullptr && locked_unit->health > 0 &&
          !locked_target->has_component<Engine::Core::PendingRemovalComponent>();
      if (locked_opponent_alive) {
        return;
      }
      Game::Systems::CombatRules::clear_rts_melee_lock(&entity);
    }

    Game::Systems::OrderService::reset_movement(&entity);
    Game::Systems::OrderService::clear_attack_target(&entity);
    Game::Systems::OrderService::clear_player_order_intent(&entity);
    if (attack != nullptr) {
      Game::Systems::CombatRules::clear_rts_melee_lock(&entity);
    }
    Game::Systems::OrderService::clear_patrol(&entity);

    if (hold_mode == nullptr) {
      hold_mode = entity.add_component<Engine::Core::HoldModeComponent>();
    }
    hold_mode->active = true;
    hold_mode->exit_cooldown = 0.0F;
  });
}
void apply_guard(World& world, const SetGuard& guard) {
  for_each_subject(world, guard.units, [&guard](Entity& entity) {
    const auto* unit = entity.get_component<Engine::Core::UnitComponent>();
    if (unit == nullptr || !Game::Units::can_use_guard_mode(unit->spawn_type)) {
      return;
    }

    auto* guard_mode = entity.get_component<Engine::Core::GuardModeComponent>();
    if (!guard.active) {
      if (guard_mode != nullptr && guard_mode->active) {

        *guard_mode = Engine::Core::GuardModeComponent{};
        guard_mode->active = false;
      }
      return;
    }

    if (guard_mode == nullptr) {
      guard_mode = entity.add_component<Engine::Core::GuardModeComponent>();
    }
    guard_mode->active = true;
    guard_mode->returning_to_guard_position = false;
    guard_mode->guarded_entity_id = 0;

    if (guard.has_anchor) {

      guard_mode->guard_position_x = guard.anchor.x();
      guard_mode->guard_position_z = guard.anchor.z();
      guard_mode->has_guard_target = true;
      Game::Systems::OrderService::reset_movement(&entity);
      Game::Systems::OrderService::clear_attack_target(&entity);
      Game::Systems::OrderService::clear_player_order_intent(&entity);
    } else if (const auto* transform =
                   entity.get_component<Engine::Core::TransformComponent>()) {
      guard_mode->guard_position_x = transform->position.x;
      guard_mode->guard_position_z = transform->position.z;
      guard_mode->has_guard_target = true;
    }

    Game::Systems::OrderService::exit_hold_mode(&entity);
    Game::Systems::OrderService::clear_patrol(&entity);
  });
}
void apply_run_mode(World& world, const SetRunMode& run) {
  for_each_subject(world, run.units, [&run](Entity& entity) {
    const auto* unit = entity.get_component<Engine::Core::UnitComponent>();
    if (unit == nullptr || !Game::Units::can_use_run_mode(unit->spawn_type)) {
      return;
    }

    auto* stamina = entity.get_component<Engine::Core::StaminaComponent>();
    if (!run.active) {
      if (stamina != nullptr) {
        stamina->run_requested = false;
        stamina->is_running = false;
      }
      return;
    }

    if (stamina == nullptr) {
      stamina = entity.add_component<Engine::Core::StaminaComponent>();
      const auto troop_type = Game::Units::spawn_typeToTroopType(unit->spawn_type);
      if (troop_type.has_value()) {
        const auto& profile =
            Game::Systems::TroopProfileService::instance().get_profile_ref(
                unit->nation_id, *troop_type);
        stamina->initialize_from_stats(profile.combat.max_stamina,
                                       profile.combat.stamina_regen_rate,
                                       profile.combat.stamina_depletion_rate);
      }
    }
    stamina->run_requested = true;
  });
}
void apply_patrol(World& world, const Patrol& patrol) {
  Game::Formation::ArmyFormationService::release(world, patrol.units);
  for_each_subject(world, patrol.units, [&patrol](Entity& entity) {
    auto* component = entity.get_component<Engine::Core::PatrolComponent>();
    if (component == nullptr) {
      component = entity.add_component<Engine::Core::PatrolComponent>();
    }
    if (component == nullptr) {
      return;
    }

    component->waypoints.clear();
    component->waypoints.emplace_back(patrol.first_waypoint.x(),
                                      patrol.first_waypoint.z());
    component->waypoints.emplace_back(patrol.second_waypoint.x(),
                                      patrol.second_waypoint.z());
    component->current_waypoint = 0;
    component->patrolling = true;

    Game::Systems::OrderService::reset_movement(&entity);
    Game::Systems::OrderService::clear_attack_target(&entity);
    Game::Systems::OrderService::clear_player_order_intent(&entity);
  });
}
void apply_commander_ability(World& world, const UseCommanderAbility& order) {
  auto* entity = world.get_entity(order.commander);
  auto* commander = entity != nullptr
                        ? entity->get_component<Engine::Core::CommanderComponent>()
                        : nullptr;
  if (commander == nullptr) {
    return;
  }
  switch (order.ability) {
  case CommanderAbility::Aura:
    static_cast<void>(commander->request_aura_ability());
    return;
  case CommanderAbility::Rally:
    commander->rally_requested = true;
    return;
  case CommanderAbility::FlagRally: {
    // A flag order gives the body to the ground motor until it plants.
    if (commander->flag_rally_in_progress ||
        (commander->fpv_controlled &&
         !Game::Commander::stands_on_the_ground(world, order.commander))) {
      return;
    }
    const std::vector<EntityID> subject{order.commander};
    auto const plan =
        Game::Systems::CommandService::plan_ground_move(world, subject, order.target);
    if (!plan.fully_placeable_for(subject)) {
      return;
    }
    commander->fpv_controlled = false;
    commander->begin_flag_rally(
        plan.resolved_target.x(), plan.resolved_target.z(), false);
    if (auto* stamina = entity->get_component<Engine::Core::StaminaComponent>()) {
      stamina->run_requested = false;
      stamina->is_running = false;
    }
    Game::Systems::CommandService::issue_ground_move(world, subject, plan);
    return;
  }
  }
}
void apply_formation_mode(World& world, const SetFormationMode& order) {
  for_each_subject(world, order.units, [&order](Entity& entity) {
    const auto* unit = entity.get_component<Engine::Core::UnitComponent>();
    if (unit == nullptr || !Game::Units::is_troop_spawn(unit->spawn_type)) {
      return;
    }
    auto* formation_mode = entity.get_component<Engine::Core::FormationModeComponent>();
    if (!order.active) {
      if (formation_mode != nullptr) {
        formation_mode->active = false;
      }
      return;
    }
    if (formation_mode == nullptr) {
      formation_mode = entity.add_component<Engine::Core::FormationModeComponent>();
    }
    formation_mode->active = true;
    Game::Systems::OrderService::exit_hold_mode(&entity);
    if (auto* guard = entity.get_component<Engine::Core::GuardModeComponent>();
        guard != nullptr && guard->active) {
      guard->active = false;
    }
    Game::Systems::OrderService::clear_patrol(&entity);
  });
}
void apply_deploy_formation(World& world, const DeployFormation& order) {
  Game::Formation::ArmyFormationRequest request;
  request.members = order.units;
  request.anchor = order.anchor;
  request.facing = order.facing;
  request.frontage = order.frontage;
  request.intent = order.intent;
  request.doctrine = order.doctrine;
  request.options = order.options;
  request.spacing = order.spacing;

  auto const result =
      Game::Formation::ArmyFormationService::commit(world, request, order.queue);
  if (!result.valid) {
    return;
  }

  drop_builder_jobs(world, order.units);
  for (auto const id : order.units) {
    if (auto* entity = world.get_entity(id)) {
      Game::Systems::OrderService::clear_patrol(entity);
    }
  }
  Game::Systems::CommandService::march_into_formation(
      world, order.units, result, order.kind);
}
void apply_release_formation(World& world, const ReleaseFormation& order) {
  for_each_subject(world, order.units, [](Entity& entity) {
    if (auto* formation_mode =
            entity.get_component<Engine::Core::FormationModeComponent>()) {
      formation_mode->active = false;
    }
  });
  Game::Formation::ArmyFormationService::release(world, order.units);
}
void apply_divide_squads(World& world, int owner_id, const DivideSquads& order) {
  const auto divisions = Game::Systems::SquadService::divide_all(
      world, owned_subjects(world, owner_id, order.units));
  if (!divisions.empty()) {

    Game::Session::session_for(world).troop_counts().rebuild_from_world(world);
  }
}
void apply_merge_squads(World& world, int owner_id, const MergeSquads& order) {
  const auto units = owned_subjects(world, owner_id, order.units);
  // A crew that goes up in another hands on its work and what it carries.
  for (const auto& plan : Game::Systems::SquadService::plan_joins(world, units)) {
    const auto kept = static_cast<std::ptrdiff_t>(plan.rosters.size());
    for (const auto id : plan.members | std::views::drop(kept)) {
      Game::Systems::ProductionTasks::leave_jobs(world, *world.get_entity(id));
      Game::Systems::ResourceDeliverySystem::bank_load(world, id);
    }
  }
  const auto merges = Game::Systems::SquadService::merge_all(world, units);
  if (!merges.empty()) {
    Game::Session::session_for(world).troop_counts().rebuild_from_world(world);
  }
}

} // namespace Game::Command::handlers
