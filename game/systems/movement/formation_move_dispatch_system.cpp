#include "formation_move_dispatch_system.h"

#include <cmath>

#include "command_service.h"
#include "core/component_combat.h"
#include "core/component_gameplay.h"
#include "core/world.h"
#include "formation/army_formation_march.h"
#include "formation/army_formation_registry.h"
#include "util/planar_math.h"

namespace Game::Systems {

namespace {

constexpr float k_in_place_metres = 0.5F;
constexpr float k_dressed_degrees = 1.5F;

void turn_to(Engine::Core::World& world, const Game::Formation::March::Step& step) {
  auto* transform = world.try_get<Engine::Core::TransformComponent>(step.troop);
  if (std::abs(signed_yaw_delta(transform->rotation.y, step.facing)) >
      k_dressed_degrees) {
    transform->desired_yaw = step.facing;
    transform->has_desired_yaw = true;
  }
}

// An army sent to attack-move keeps that order when its troops fall back in.
auto order_kind(Engine::Core::World& world,
                Engine::Core::EntityID troop) -> MoveOrderKind {
  const auto* intent = world.try_get<Engine::Core::PlayerOrderIntentComponent>(troop);
  return intent != nullptr &&
                 intent->kind == Engine::Core::PlayerOrderIntentKind::AttackMove
             ? MoveOrderKind::AttackMove
             : MoveOrderKind::FormationMove;
}

} // namespace

void FormationMoveDispatchSystem::update(Engine::Core::World* world, float) {
  if (world == nullptr) {
    return;
  }
  auto& registry = Game::Formation::ArmyFormationRegistry::for_world(*world);
  for (auto const id : registry.group_ids()) {
    for (const auto& step : Game::Formation::March::steps(*world, *registry.find(id))) {
      turn_to(*world, step);
      if (step.distance <= k_in_place_metres) {
        continue;
      }
      CommandService::move_units(*world,
                                 {{.unit_id = step.troop,
                                   .target = step.target,
                                   .facing_angle = step.facing,
                                   .pace = step.pace}},
                                 {.kind = order_kind(*world, step.troop),
                                  .preserve_formation_mode = true,
                                  .follow_formation_slots = true});
    }
  }
}

auto FormationMoveDispatchSystem::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;
  return SystemAccess::declare(
      Reads<UnitComponent,
            BuilderProductionComponent,
            BuildingComponent,
            PendingRemovalComponent,
            AttackTargetComponent>{},
      Writes<MovementComponent, TransformComponent, AttackComponent>{});
}

} // namespace Game::Systems
