#include "order_service.h"

#include "core/ambient_session.h"
#include "core/component_economy.h"
#include "core/entity.h"
#include "core/world.h"
#include "map/terrain_service.h"
#include "systems/defensive_unit_layout_service.h"

namespace Game::Systems {

namespace {

using Intent = Engine::Core::PlayerOrderIntentKind;

// What a move says about the player's mind, None if it is not his doing.
auto intent_of(MoveOrderKind kind) -> Intent {
  switch (kind) {
  case MoveOrderKind::PlayerMove:
  case MoveOrderKind::FormationMove:
    return Intent::ManualMove;
  case MoveOrderKind::AttackMove:
    return Intent::AttackMove;
  default:
    return Intent::None;
  }
}

void prepare_guard(Engine::Core::Entity& entity, MoveOrderKind kind) {
  auto* guard = entity.get_component<Engine::Core::GuardModeComponent>();
  if (guard == nullptr || !guard->active) {
    return;
  }
  if (intent_of(kind) == Intent::ManualMove && guard->guarded_entity_id == 0 &&
      guard->has_guard_target && DefensiveUnitLayoutService::profile_for(entity)) {
    guard->returning_to_guard_position = false;
    return;
  }
  OrderService::set_guard_mode_active(&entity, false);
}

void set_intent(Engine::Core::Entity* entity, Intent kind) {
  auto* intent =
      Engine::Core::get_or_add_component<Engine::Core::PlayerOrderIntentComponent>(
          entity);
  if (intent != nullptr) {
    *intent = {.kind = kind};
  }
}

} // namespace

void OrderService::reset_movement(Engine::Core::Entity* entity) {
  if (entity == nullptr) {
    return;
  }

  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  if (movement == nullptr) {
    return;
  }
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  movement->stop();
  if (transform != nullptr) {
    movement->set_rest_position(transform->position.x, transform->position.z);
  } else {
    movement->set_rest_position(0.0F, 0.0F);
  }
}

void OrderService::clear_civilian_delivery(Engine::Core::Entity* entity) {
  if (entity == nullptr) {
    return;
  }

  auto* unit = entity->get_component<Engine::Core::UnitComponent>();
  if (unit == nullptr || unit->spawn_type != Game::Units::SpawnType::Civilian) {
    return;
  }

  entity->remove_component<Engine::Core::CivilianDeliveryComponent>();
}

void OrderService::release_settlement_resident(Engine::Core::Entity* entity) {
  if (entity == nullptr) {
    return;
  }

  auto const* unit = entity->get_component<Engine::Core::UnitComponent>();
  if (unit == nullptr || unit->spawn_type != Game::Units::SpawnType::Civilian) {
    return;
  }

  auto* resident =
      Engine::Core::get_or_add_component<Engine::Core::SettlementResidentComponent>(
          entity);
  if (resident == nullptr) {
    return;
  }

  resident->released = true;
  resident->errand = Engine::Core::SettlementErrand::Settling;
  resident->role = Engine::Core::SettlementErrandRole::Loiter;
  resident->focus_id = 0;
  resident->work_elapsed = 0.0F;
}

void OrderService::clear_builder_gather_order(Engine::Core::Entity* entity) {
  if (entity == nullptr) {
    return;
  }

  if (auto* builder =
          entity->get_component<Engine::Core::BuilderProductionComponent>()) {
    builder->clear_gather_order();
    builder->clear_auto_gather();
    builder->clear_resume();
  }
}

auto OrderService::move_ends_builder_job(MoveOrderKind kind) -> bool {
  return intent_of(kind) != Intent::None;
}

void OrderService::clear_builder_task(Engine::Core::World& world,
                                      Engine::Core::Entity* entity) {
  if (entity == nullptr) {
    return;
  }

  auto* builder = entity->get_component<Engine::Core::BuilderProductionComponent>();
  if (builder == nullptr) {
    return;
  }

  if (builder->task_target_reserved) {
    Game::Session::services_for(world).terrain->release_world_prop(
        builder->task_target_id);
  }
  builder->in_progress = false;
  builder->time_remaining = 0.0F;
  builder->construction_complete = false;
  builder->has_construction_site = false;
  builder->at_construction_site = false;
  builder->bypass_movement_active = false;
  builder->construction_site_entity_id = 0;
  builder->structure_task_entity_id = 0;
  builder->queued_construction_site_ids.clear();
  builder->queued_structure_sites.clear();
  builder->site_approach_seconds = 0.0F;
  builder->site_closest_approach = 0.0F;
  builder->site_settle_seconds = 0.0F;
  builder->work_animation_seconds = 0.0F;
  builder->has_site_approach = false;
  builder->has_task_target = false;
  builder->task_target_id = 0;
  builder->task_target_x = 0.0F;
  builder->task_target_z = 0.0F;
  builder->task_target_reserved = false;
  builder->product_type.clear();
  builder->clear_fault();
}

void OrderService::clear_patrol(Engine::Core::Entity* entity) {
  if (entity == nullptr) {
    return;
  }

  auto* patrol = entity->get_component<Engine::Core::PatrolComponent>();
  if (patrol == nullptr) {
    return;
  }

  patrol->patrolling = false;
  patrol->waypoints.clear();
}

void OrderService::clear_attack_target(Engine::Core::Entity* entity) {
  if (entity == nullptr) {
    return;
  }
  entity->remove_component<Engine::Core::AttackTargetComponent>();
}

void OrderService::clear_player_order_intent(Engine::Core::Entity* entity) {
  if (entity == nullptr) {
    return;
  }
  entity->remove_component<Engine::Core::PlayerOrderIntentComponent>();
}

void OrderService::pause_for_fight(Engine::Core::Entity* entity) {
  auto* order = entity != nullptr
                    ? entity->get_component<Engine::Core::PlayerOrderIntentComponent>()
                    : nullptr;
  if (order != nullptr && order->keeps_to_the_walk()) {
    order->kind = Intent::None;
  }
}

void OrderService::wait_out_fight(Engine::Core::Entity* entity, MoveOrderKind kind) {
  if (entity != nullptr && intent_of(kind) != Intent::None) {
    set_intent(entity, intent_of(kind));
    pause_for_fight(entity);
  }
}

void OrderService::finish_walk(Engine::Core::Entity* entity) {
  if (entity != nullptr &&
      !entity->has_component<Engine::Core::AttackTargetComponent>()) {
    clear_player_order_intent(entity);
  }
}

void OrderService::exit_hold_mode(Engine::Core::Entity* entity) {
  if (entity == nullptr) {
    return;
  }

  auto* hold_mode = entity->get_component<Engine::Core::HoldModeComponent>();
  if ((hold_mode != nullptr) && hold_mode->active) {
    hold_mode->begin_exit();
  }
}

void OrderService::set_guard_mode_active(Engine::Core::Entity* entity, bool active) {
  if (entity == nullptr) {
    return;
  }

  auto* guard_mode = entity->get_component<Engine::Core::GuardModeComponent>();
  if (guard_mode == nullptr) {
    return;
  }

  guard_mode->active = active;
  if (!active) {
    guard_mode->returning_to_guard_position = false;
    guard_mode->guarded_entity_id = 0;
    guard_mode->has_guard_target = false;
    guard_mode->guard_position_x = 0.0F;
    guard_mode->guard_position_z = 0.0F;
  }
}

void OrderService::set_formation_mode_active(Engine::Core::Entity* entity,
                                             bool active) {
  if (entity == nullptr) {
    return;
  }

  auto* formation_mode = entity->get_component<Engine::Core::FormationModeComponent>();
  if (formation_mode == nullptr) {
    return;
  }
  formation_mode->active = active;
}

void OrderService::prepare_for_move(Engine::Core::Entity* entity,
                                    MoveOrderKind kind,
                                    bool preserve_formation_mode) {
  if (entity == nullptr || kind == MoveOrderKind::RecoveryMove) {
    return;
  }
  bool const player_move = intent_of(kind) != Intent::None;
  if (player_move) {
    clear_civilian_delivery(entity);
    clear_builder_gather_order(entity);
    release_settlement_resident(entity);
    clear_patrol(entity);
  }
  if (player_move || kind == MoveOrderKind::PlannerMove) {
    clear_attack_target(entity);
  }
  exit_hold_mode(entity);
  if (player_move || kind == MoveOrderKind::ScriptedMove ||
      kind == MoveOrderKind::PlannerMove) {
    prepare_guard(*entity, kind);
  }
  if (!preserve_formation_mode) {
    set_formation_mode_active(entity, false);
  }
  if (player_move) {
    set_intent(entity, intent_of(kind));
  } else if (kind == MoveOrderKind::AttackChase) {
    pause_for_fight(entity);
  } else {
    clear_player_order_intent(entity);
  }
}

void OrderService::prepare_for_attack(Engine::Core::Entity* entity) {
  if (entity == nullptr) {
    return;
  }

  clear_player_order_intent(entity);
  clear_civilian_delivery(entity);
  clear_patrol(entity);
  exit_hold_mode(entity);
  set_guard_mode_active(entity, false);
  set_formation_mode_active(entity, false);
}

void OrderService::apply_stop(Engine::Core::Entity* entity) {
  if (entity == nullptr) {
    return;
  }

  reset_movement(entity);
  clear_attack_target(entity);
  clear_player_order_intent(entity);
  clear_builder_gather_order(entity);
  release_settlement_resident(entity);
  clear_patrol(entity);
  exit_hold_mode(entity);
  set_formation_mode_active(entity, false);
}

auto move_kind_of(const Engine::Core::PlayerOrderIntentComponent& order)
    -> MoveOrderKind {
  return order.kind == Intent::AttackMove ? MoveOrderKind::AttackMove
                                          : MoveOrderKind::PlayerMove;
}

auto move_order_kind_name(MoveOrderKind kind) -> const char* {
  switch (kind) {
  case MoveOrderKind::PlayerMove:
    return "player";
  case MoveOrderKind::FormationMove:
    return "formation";
  case MoveOrderKind::AttackMove:
    return "attack-move";
  case MoveOrderKind::AttackChase:
    return "attack-chase";
  case MoveOrderKind::GuardReturn:
    return "guard-return";
  case MoveOrderKind::RecoveryMove:
    return "recovery";
  case MoveOrderKind::ScriptedMove:
    return "scripted";
  case MoveOrderKind::PlannerMove:
    return "planner";
  }
  return "unknown";
}

} // namespace Game::Systems
