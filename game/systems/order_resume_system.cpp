#include "order_resume_system.h"

#include <QVector3D>

#include <cmath>
#include <optional>

#include "../core/component_combat.h"
#include "../core/component_core.h"
#include "../core/component_gameplay.h"
#include "../core/death_sequence.h"
#include "../core/system_context.h"
#include "../core/world.h"
#include "movement/command_service.h"
#include "movement/order_service.h"

namespace Game::Systems {

namespace {

// Long enough to look around for the next enemy.
constexpr float k_breather_seconds = 1.0F;

auto is_fighting(Engine::Core::SystemContext& context,
                 Engine::Core::EntityID id) -> bool {
  const auto* target = context.try_get<Engine::Core::AttackTargetComponent>(id);
  const auto* attack = context.try_get<Engine::Core::AttackComponent>(id);
  return (target != nullptr && target->target_id != 0) ||
         (attack != nullptr &&
          (attack->in_melee_lock || attack->time_since_last < k_breather_seconds));
}

auto is_holding(Engine::Core::SystemContext& context,
                Engine::Core::EntityID id) -> bool {
  const auto* hold = context.try_get<Engine::Core::HoldModeComponent>(id);
  return hold != nullptr && hold->active;
}

// Getting there ends an order, so a walk that is over and left one was cut short. A
// troop on a ladder is still on its way.
auto was_cut_short(Engine::Core::SystemContext& context,
                   Engine::Core::EntityID id) -> bool {
  const auto* facts = context.try_get<Engine::Core::MovementFactsComponent>(id);
  return facts != nullptr &&
         !Engine::Core::is_active_movement_state(facts->progress.state);
}

} // namespace

void OrderResumeSystem::run(Engine::Core::SystemContext& context) {
  auto& world = context.world();
  for (auto [id, order, movement, transform] :
       context.view<Engine::Core::PlayerOrderIntentComponent,
                    const Engine::Core::MovementComponent,
                    const Engine::Core::TransformComponent>()) {
    const auto* entity = world.get_entity(id);
    if (!order.destination || movement.get_has_target() || is_fighting(context, id) ||
        CommandService::awaits_route(world, id) || entity == nullptr ||
        !Engine::Core::is_live_entity(*entity)) {
      continue;
    }
    auto const [x, z, shared] = *order.destination;
    float const remaining =
        std::hypot(x - transform.position.x, z - transform.position.z);
    if (is_holding(context, id) || !was_cut_short(context, id) ||
        remaining <= k_resume_distance) {
      order.destination.reset();
      continue;
    }
    QVector3D const goal(x, 0.0F, z);
    CommandService::MoveOptions options;
    options.kind = move_kind_of(order);
    options.prefer_own_routes = true;
    options.company_spot = shared ? std::optional(goal) : std::nullopt;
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
