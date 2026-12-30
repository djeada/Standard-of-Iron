#include "game/commander/wagon_hail.h"

#include <array>
#include <utility>

#include "game/core/component_commander.h"
#include "game/core/component_core.h"
#include "game/core/component_economy.h"
#include "game/core/world.h"

namespace Game::Commander {

using Engine::Core::WagonPace;

auto drivers_can_hear(Engine::Core::World& world,
                      const Engine::Core::Entity& commander) -> bool {
  constexpr float k_earshot = 26.0F;
  const auto* at = commander.get_component<Engine::Core::TransformComponent>();
  const auto* self = commander.get_component<Engine::Core::UnitComponent>();
  if (at == nullptr || self == nullptr) {
    return false;
  }
  for (auto [id, unit, transform] :
       world.view<const Engine::Core::UnitComponent,
                  const Engine::Core::TransformComponent>()) {
    // A cart with reserves for a barracks goes at its own pace.
    if (world.has<Engine::Core::CivilianDeliveryComponent>(id)) {
      continue;
    }
    const float dx = transform.position.x - at->position.x;
    const float dz = transform.position.z - at->position.z;
    if (unit.spawn_type == Game::Units::SpawnType::SupplyWagon &&
        unit.owner_id == self->owner_id && unit.health > 0 &&
        dx * dx + dz * dz <= k_earshot * k_earshot) {
      return true;
    }
  }
  return false;
}

auto hail_wagons(Engine::Core::World& world,
                 Engine::Core::Entity& commander,
                 std::string_view pace) -> bool {
  constexpr std::array<std::pair<std::string_view, WagonPace>, 3> k_calls{
      {{"walk", WagonPace::Walk},
       {"halt", WagonPace::Halt},
       {"hurry", WagonPace::Hurry}}};
  auto* leader = commander.get_component<Engine::Core::CommanderComponent>();
  if (leader == nullptr || !drivers_can_hear(world, commander)) {
    return false;
  }
  for (const auto& [word, meaning] : k_calls) {
    if (word == pace) {
      leader->wagon_pace = meaning;
      return true;
    }
  }
  return false;
}

} // namespace Game::Commander
