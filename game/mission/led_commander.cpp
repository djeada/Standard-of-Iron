#include "game/mission/led_commander.h"

#include "game/core/commander_flight.h"
#include "game/core/component_commander.h"
#include "game/core/component_core.h"
#include "game/core/world.h"
#include "game/systems/combat_rules.h"

namespace Game::Mission {

auto led_commander(Engine::Core::World& world,
                   int owner_id) -> std::optional<LedCommander> {
  using namespace Engine::Core;
  for (auto [id, commander, unit, transform] : world.view<const CommanderComponent,
                                                          const UnitComponent,
                                                          const TransformComponent>()) {
    if (Game::Systems::CombatRules::is_player_driven(&commander) &&
        unit.owner_id == owner_id && unit.health > 0) {
      return LedCommander{.id = id,
                          .feet = {transform.position.x,
                                   Game::Commander::feet_height(&commander, transform),
                                   transform.position.z}};
    }
  }
  return std::nullopt;
}

} // namespace Game::Mission
