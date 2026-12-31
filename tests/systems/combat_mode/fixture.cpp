#include "tests/systems/combat_mode/fixture.h"

#include <algorithm>
#include <cstdint>
#include <gtest/gtest.h>
#include <initializer_list>
#include <memory>

#include "core/component.h"
#include "core/entity.h"
#include "core/world.h"
#include "formation/army_formation_registry.h"
#include "systems/combat_actions/combat_action_definition.h"
#include "systems/combat_actions/combat_action_events.h"
#include "systems/combat_system/combat_action_processor.h"
#include "systems/combat_system/combat_status_effect_processor.h"
#include "systems/navigation/nav_grid.h"
#include "systems/owner_registry.h"
#include "systems/projectile_system.h"
#include "units/spawn_type.h"

namespace Tests::CombatMode {

using namespace Engine::Core;
using namespace Game::Systems;

void CombatModeTest::SetUp() {
  world = std::make_unique<World>();
  OwnerRegistry::instance().clear();
  NavGrid::initialize(64, 64);
}

void CombatModeTest::TearDown() {
  Game::Formation::ArmyFormationRegistry::for_world(*world).clear();
  world.reset();
}

void advance_projectiles(World& world, float total_time, float step) {
  auto* projectile_system = world.get_system<Game::Systems::ProjectileSystem>();
  ASSERT_NE(projectile_system, nullptr);
  for (float elapsed = 0.0F; elapsed < total_time; elapsed += step) {
    (void)Game::Systems::Combat::process_combat_status_effects(&world, step);
    projectile_system->update(&world, step);
  }
}

void complete_authored_action(World& world, Entity& attacker) {
  auto* action = attacker.get_component<RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  Game::Systems::Combat::process_authored_combat_action(
      &world, attacker, std::max(0.01F, action->action_duration));
}

void use_single_body_combat_geometry(std::initializer_list<Entity*> entities) {
  for (auto* entity : entities) {
    if (entity != nullptr) {
      if (auto* unit = entity->get_component<UnitComponent>()) {
        unit->render_individuals_per_unit_override = 1;
      }
    }
  }
}

auto make_fpv_commander(World& world, float x, float z) -> Entity* {
  auto* commander = world.create_entity();
  commander->add_component<TransformComponent>(x, 0.0F, z);
  auto* unit = commander->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  unit->owner_id = 1;
  unit->render_individuals_per_unit_override = 1;
  auto* commander_data = commander->add_component<CommanderComponent>();
  commander_data->fpv_controlled = true;
  auto* attack = commander->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->preferred_mode = AttackComponent::CombatMode::Melee;
  attack->current_mode = AttackComponent::CombatMode::Melee;
  attack->melee_range = 1.8F;
  attack->melee_damage = 10;
  return commander;
}

auto make_fpv_spear_commander(World& world, float x, float z) -> Entity* {
  auto* commander = make_fpv_commander(world, x, z);
  auto* unit = commander->get_component<UnitComponent>();
  auto* attack = commander->get_component<AttackComponent>();
  if (unit != nullptr) {
    unit->spawn_type = Game::Units::SpawnType::Spearman;
  }
  if (attack != nullptr) {
    attack->melee_range = 2.6F;
    attack->melee_damage = 10;
  }
  return commander;
}

auto make_fpv_bow_commander(World& world, float x, float z) -> Entity* {
  auto* commander = make_fpv_commander(world, x, z);
  auto* unit = commander->get_component<UnitComponent>();
  auto* attack = commander->get_component<AttackComponent>();
  if (unit != nullptr) {
    unit->spawn_type = Game::Units::SpawnType::Archer;
  }
  if (attack != nullptr) {
    attack->can_ranged = true;
    attack->preferred_mode = AttackComponent::CombatMode::Ranged;
    attack->current_mode = AttackComponent::CombatMode::Ranged;
    attack->range = 8.0F;
    attack->damage = 13;
  }
  return commander;
}

auto begin_commander_strike(Entity* commander,
                            EntityID locked_target_id) -> CombatStateComponent* {
  auto* combat_state = commander->add_component<CombatStateComponent>();
  combat_state->animation_state = CombatAnimationState::Strike;
  combat_state->state_time = 0.0F;
  combat_state->state_duration = 0.01F;
  auto* action = commander->add_component<RpgCommanderActionComponent>();
  action->active_target_id = locked_target_id;
  return combat_state;
}

auto start_authored_action_at(Entity* entity,
                              Game::Systems::CombatActions::CombatActionId id,
                              float normalized_time) -> RpgCommanderActionComponent* {
  auto* action = entity->get_component<RpgCommanderActionComponent>();
  if (action == nullptr) {
    action = entity->add_component<RpgCommanderActionComponent>();
  }
  auto const* definition =
      Game::Systems::CombatActions::find_combat_action_definition(id);
  if (action == nullptr || definition == nullptr) {
    return action;
  }
  action->phase = RpgCommanderActionPhase::Strike;
  action->combat_action_id = static_cast<std::uint8_t>(id);
  action->action_duration = definition->duration_seconds;
  Game::Systems::CombatActions::reset_combat_action_event_runtime(*action);
  (void)Game::Systems::CombatActions::advance_combat_action_events(
      *action,
      std::clamp(normalized_time, 0.0F, 1.0F) * definition->duration_seconds,
      *definition);
  return action;
}

auto action_seconds(Game::Systems::CombatActions::CombatActionId id,
                    float normalized_delta) -> float {
  auto const* definition =
      Game::Systems::CombatActions::find_combat_action_definition(id);
  return definition != nullptr ? normalized_delta * definition->duration_seconds
                               : normalized_delta;
}

auto make_enemy_soldier(World& world, float x, float z) -> Entity* {
  auto* enemy = world.create_entity();
  enemy->add_component<TransformComponent>(x, 0.0F, z);
  auto* unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  unit->render_individuals_per_unit_override = 1;
  unit->owner_id = 2;
  return enemy;
}

auto make_enemy_cavalry(World& world, float x, float z) -> Entity* {
  auto* enemy = make_enemy_soldier(world, x, z);
  auto* unit = enemy != nullptr ? enemy->get_component<UnitComponent>() : nullptr;
  if (unit != nullptr) {
    unit->spawn_type = Game::Units::SpawnType::MountedSwordsman;
    unit->speed = 7.0F;
  }
  return enemy;
}

auto make_mounted_attacker(World& world, float x, float z) -> Entity* {
  auto* attacker = world.create_entity();
  attacker->add_component<TransformComponent>(x, 0.0F, z);
  auto* unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::MountedSwordsman;
  unit->speed = 7.0F;
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->current_mode = AttackComponent::CombatMode::Melee;
  attack->melee_damage = 18;
  return attacker;
}

auto make_fpv_mounted_sword_commander(World& world, float x, float z) -> Entity* {
  auto* attacker = make_mounted_attacker(world, x, z);
  if (attacker == nullptr) {
    return nullptr;
  }
  auto* commander = attacker->add_component<CommanderComponent>();
  if (commander != nullptr) {
    commander->fpv_controlled = true;
  }
  auto* attack = attacker->get_component<AttackComponent>();
  if (attack != nullptr) {
    attack->melee_range = 2.4F;
    attack->melee_damage = 18;
  }
  return attacker;
}

auto make_fpv_mounted_spear_commander(World& world, float x, float z) -> Entity* {
  auto* attacker = make_fpv_mounted_sword_commander(world, x, z);
  if (attacker == nullptr) {
    return nullptr;
  }
  auto* unit = attacker->get_component<UnitComponent>();
  if (unit != nullptr) {
    unit->spawn_type = Game::Units::SpawnType::HorseSpearman;
  }
  auto* attack = attacker->get_component<AttackComponent>();
  if (attack != nullptr) {
    attack->melee_range = 3.2F;
    attack->melee_damage = 20;
  }
  return attacker;
}

} // namespace Tests::CombatMode
