#include "queued_move_system.h"

#include "../../core/component_combat.h"
#include "../../core/component_core.h"
#include "../../core/component_gameplay.h"
#include "../../core/death_sequence.h"
#include "../../core/system_context.h"
#include "../../core/world.h"
#include "command_service.h"

namespace Game::Systems {

namespace {

auto engaged(Engine::Core::SystemContext& context, Engine::Core::EntityID id) -> bool {
  if (const auto* target = context.try_get<Engine::Core::AttackTargetComponent>(id);
      target != nullptr && target->target_id != 0) {
    return true;
  }
  const auto* attack = context.try_get<Engine::Core::AttackComponent>(id);
  return attack != nullptr && attack->in_melee_lock;
}

} // namespace

void QueuedMoveSystem::run(Engine::Core::SystemContext& context) {
  auto& world = context.world();
  for (auto [id, queued, movement] :
       context.view<Engine::Core::QueuedMovesComponent,
                    const Engine::Core::MovementComponent>()) {
    if (queued.legs.empty() || movement.get_has_target()) {
      continue;
    }
    auto* entity = world.get_entity(id);
    if (entity == nullptr || !Engine::Core::is_live_entity(*entity)) {
      queued.legs.clear();
      continue;
    }
    if (const auto* intent =
            context.try_get<Engine::Core::PlayerOrderIntentComponent>(id);
        intent != nullptr && intent->has_resume_goal) {
      continue;
    }
    if (engaged(context, id)) {
      continue;
    }
    if (const auto* hold = context.try_get<Engine::Core::HoldModeComponent>(id);
        hold != nullptr && hold->active) {
      queued.legs.clear();
      continue;
    }
    const auto leg = queued.legs.front();
    queued.legs.erase(queued.legs.begin());
    CommandService::MoveOptions options;
    options.kind =
        leg.attack_move ? MoveOrderKind::AttackMove : MoveOrderKind::PlayerMove;
    options.preserve_formation_mode = true;
    options.prefer_own_routes = !leg.attack_move;
    CommandService::move_unit(world, id, QVector3D(leg.x, leg.y, leg.z), options);
  }
}

auto QueuedMoveSystem::is_marching(const Engine::Core::World& world,
                                   Engine::Core::EntityID id) -> bool {
  // A patrol never stops walking, so a leg queued behind it would never start;
  // Shift on a patrolling troop gives an ordinary order that ends the patrol.
  if (const auto* patrol = world.try_get<Engine::Core::PatrolComponent>(id);
      patrol != nullptr && patrol->patrolling) {
    return false;
  }
  if (const auto* queued = world.try_get<Engine::Core::QueuedMovesComponent>(id);
      queued != nullptr && !queued->legs.empty()) {
    return true;
  }
  const auto* movement = world.try_get<Engine::Core::MovementComponent>(id);
  return movement != nullptr && movement->get_has_target();
}

void QueuedMoveSystem::enqueue(Engine::Core::World& world,
                               Engine::Core::EntityID id,
                               const QVector3D& target,
                               bool attack_move) {
  auto* entity = world.get_entity(id);
  if (entity == nullptr) {
    return;
  }
  auto* queued = entity->get_component<Engine::Core::QueuedMovesComponent>();
  if (queued == nullptr) {
    queued = entity->add_component<Engine::Core::QueuedMovesComponent>();
  }
  if (queued == nullptr ||
      queued->legs.size() >= Engine::Core::QueuedMovesComponent::k_max_legs) {
    return;
  }
  queued->legs.push_back(
      {.x = target.x(), .y = target.y(), .z = target.z(), .attack_move = attack_move});
}

void QueuedMoveSystem::clear(Engine::Core::World& world,
                             std::span<const Engine::Core::EntityID> units) {
  for (const auto id : units) {
    if (auto* queued = world.try_get<Engine::Core::QueuedMovesComponent>(id)) {
      queued->legs.clear();
    }
  }
}

auto QueuedMoveSystem::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;
  return SystemAccess::declare(Reads<UnitComponent,
                                     TransformComponent,
                                     AttackTargetComponent,
                                     AttackComponent,
                                     HoldModeComponent,
                                     PlayerOrderIntentComponent,
                                     PendingRemovalComponent>{},
                               Writes<QueuedMovesComponent, MovementComponent>{});
}

} // namespace Game::Systems
