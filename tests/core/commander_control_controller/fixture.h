#pragma once

#include "app/commander/commander_control_controller.h"
#include "game/systems/combat_system/combat_action_processor.h"
#include "tests/core/commander/commander_field.h"

namespace TestSupport::Commander {

class CommanderControlControllerTest : public CommanderField {
protected:
  CommanderControlControllerTest()
      : CommanderField(32) {}

  static auto
  create_bow_commander(Engine::Core::World& world) -> Engine::Core::Entity* {
    auto* commander = create_commander(world, 0.0F, 0.0F);
    commander->get_component<Engine::Core::UnitComponent>()->spawn_type =
        Game::Units::SpawnType::RomanFieldCommander;
    commander->get_component<Engine::Core::CommanderComponent>()->fpv_controlled = true;
    auto* attack = commander->add_component<Engine::Core::AttackComponent>();
    attack->can_melee = true;
    attack->can_ranged = true;
    attack->damage = 40;
    attack->melee_damage = 12;
    return commander;
  }

  static void advance_bow(CommanderControlController& controller,
                          Engine::Core::World& world,
                          Engine::Core::Entity& commander,
                          int frames) {
    constexpr float step = 1.0F / 60.0F;
    for (int i = 0; i < frames; ++i) {
      ASSERT_TRUE(controller.update_simulation(world, commander.get_id(), 1, step));
      Game::Systems::Combat::process_authored_combat_action(&world, commander, step);
    }
  }

  [[nodiscard]] static auto press_primary(CommanderControlController& controller,
                                          Engine::Core::World& world,
                                          Engine::Core::EntityID commander_id) -> bool {
    controller.primary_action_down();
    controller.primary_action_up();
    return controller.update_simulation(world, commander_id, 1, 0.016F);
  }

  static auto
  create_enemy(Engine::Core::World& world, float x, float z) -> Engine::Core::Entity* {
    return create_swordsman(world, x, z, 2);
  }

  static auto create_solo_enemy(Engine::Core::World& world,
                                float x,
                                float z) -> Engine::Core::Entity* {
    auto* enemy = create_enemy(world, x, z);
    enemy->get_component<Engine::Core::UnitComponent>()
        ->render_individuals_per_unit_override = 1;
    return enemy;
  }
};

} // namespace TestSupport::Commander
