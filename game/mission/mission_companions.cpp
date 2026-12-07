#include "game/mission/mission_companions.h"

#include "game/core/component_commander.h"
#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"

namespace Game::Mission {

namespace {

constexpr float k_companion_guard_radius = 11.0F;

} // namespace

auto join_commander(Engine::Core::World& world,
                    Engine::Core::EntityID follower_id,
                    int owner_id) -> bool {
  if (!world.has<Engine::Core::UnitComponent>(follower_id) ||
      world.has<Engine::Core::CommanderComponent>(follower_id)) {
    return false;
  }
  Engine::Core::EntityID commander_id = 0;
  float post_x = 0.0F;
  float post_z = 0.0F;
  for (auto [id, commander, unit, transform] :
       world.view<const Engine::Core::CommanderComponent,
                  const Engine::Core::UnitComponent,
                  const Engine::Core::TransformComponent>()) {
    (void)commander;
    if (unit.owner_id == owner_id && unit.health > 0) {
      commander_id = id;
      post_x = transform.position.x;
      post_z = transform.position.z;
      break;
    }
  }
  if (commander_id == 0) {
    return false;
  }
  auto* guard = world.try_get<Engine::Core::GuardModeComponent>(follower_id);
  if (guard == nullptr) {
    guard = world.emplace<Engine::Core::GuardModeComponent>(follower_id);
  }
  if (guard == nullptr) {
    return false;
  }
  guard->active = true;
  guard->has_guard_target = true;
  guard->returning_to_guard_position = false;
  guard->guarded_entity_id = commander_id;
  guard->guard_position_x = post_x;
  guard->guard_position_z = post_z;
  guard->guard_radius = k_companion_guard_radius;
  return true;
}

} // namespace Game::Mission
