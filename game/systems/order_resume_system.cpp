#include "order_resume_system.h"

#include <QVector3D>

#include <cmath>

#include "../core/component_combat.h"
#include "../core/component_core.h"
#include "../core/component_gameplay.h"
#include "../core/death_sequence.h"
#include "../core/system_context.h"
#include "../core/world.h"
#include "movement/command_service.h"

namespace Game::Systems {

void OrderResumeSystem::run(Engine::Core::SystemContext& context) {
  auto& world = context.world();
  for (auto [id, intent, movement, transform] :
       context.view<Engine::Core::PlayerOrderIntentComponent,
                    const Engine::Core::MovementComponent,
                    const Engine::Core::TransformComponent>()) {
    if (movement.get_has_target()) {
      if (intent.kind == Engine::Core::PlayerOrderIntentKind::ManualMove) {
        intent.has_resume_goal = true;
        intent.resume_x = movement.get_has_requested_goal()
                              ? movement.get_requested_goal_x()
                              : movement.get_goal_x();
        intent.resume_z = movement.get_has_requested_goal()
                              ? movement.get_requested_goal_z()
                              : movement.get_goal_y();
      }
      continue;
    }
    if (!intent.has_resume_goal) {
      continue;
    }
    auto* entity = world.get_entity(id);
    if (entity == nullptr || !Engine::Core::is_live_entity(*entity)) {
      continue;
    }
    if (const auto* target = context.try_get<Engine::Core::AttackTargetComponent>(id);
        target != nullptr && target->target_id != 0) {
      continue;
    }
    if (const auto* attack = context.try_get<Engine::Core::AttackComponent>(id);
        attack != nullptr && attack->in_melee_lock) {
      continue;
    }
    if (const auto* hold = context.try_get<Engine::Core::HoldModeComponent>(id);
        hold != nullptr && hold->active) {
      intent.has_resume_goal = false;
      continue;
    }
    float const remaining = std::hypot(intent.resume_x - transform.position.x,
                                       intent.resume_z - transform.position.z);
    if (remaining <= k_resume_distance) {
      intent.has_resume_goal = false;
      continue;
    }
    // A walk that ended on its own (arrived, or stopped short in a crowd) is
    // finished; only one that a fight cancelled is picked up again.
    const auto* facts = context.try_get<Engine::Core::MovementFactsComponent>(id);
    bool const cut_short =
        facts != nullptr &&
        (facts->progress.state == Engine::Core::MovementOrderState::Cancelled ||
         facts->progress.state == Engine::Core::MovementOrderState::Superseded ||
         facts->progress.state == Engine::Core::MovementOrderState::Idle);
    if (!cut_short) {
      intent.has_resume_goal = false;
      continue;
    }
    QVector3D const goal(intent.resume_x, 0.0F, intent.resume_z);
    CommandService::MoveOptions options;
    options.kind = MoveOrderKind::PlayerMove;
    options.prefer_own_routes = true;
    CommandService::move_unit(world, id, goal, options);
  }
}

auto OrderResumeSystem::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;
  return SystemAccess::declare(Reads<UnitComponent,
                                     TransformComponent,
                                     AttackTargetComponent,
                                     AttackComponent,
                                     HoldModeComponent,
                                     MovementFactsComponent,
                                     PendingRemovalComponent>{},
                               Writes<PlayerOrderIntentComponent, MovementComponent>{});
}

} // namespace Game::Systems
