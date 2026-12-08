#pragma once

#include "../core/component_commander.h"
#include "../core/entity.h"

namespace Game::Systems::CombatRules {

[[nodiscard]] inline auto
is_player_driven(const Engine::Core::CommanderComponent* commander) -> bool {
  return commander != nullptr && commander->fpv_controlled;
}

[[nodiscard]] inline auto is_player_driven(const Engine::Core::Entity* entity) -> bool {
  return entity != nullptr &&
         is_player_driven(entity->get_component<Engine::Core::CommanderComponent>());
}

// A blow a player sees from the ground, his own or one thrown at him. Such a
// blow lands where its weapon is swept, it is drawn on its own clock with its
// own clip, and a lone man throwing it stands where he threw it, so that the
// weapon swept is the weapon on screen. Everything that has to agree about
// that asks here.
[[nodiscard]] inline auto
blow_is_seen_from_the_ground(const Engine::Core::CommanderComponent* attacker,
                             const Engine::Core::CommanderComponent* target) -> bool {
  return is_player_driven(attacker) || is_player_driven(target);
}

[[nodiscard]] inline auto
blow_is_seen_from_the_ground(const Engine::Core::Entity* attacker,
                             const Engine::Core::Entity* target) -> bool {
  return is_player_driven(attacker) || is_player_driven(target);
}

[[nodiscard]] inline auto
uses_rpg_combat_rules(const Engine::Core::Entity* entity) -> bool {
  if (entity == nullptr) {
    return false;
  }

  auto const* commander = entity->get_component<Engine::Core::CommanderComponent>();
  if (commander != nullptr && commander->fpv_controlled) {
    return true;
  }

  auto const* rpg = entity->get_component<Engine::Core::RpgHealthComponent>();
  return (rpg != nullptr) && rpg->active;
}

[[nodiscard]] inline auto
participates_in_rts_melee_lock(const Engine::Core::Entity* entity) -> bool {
  return !uses_rpg_combat_rules(entity);
}

inline void clear_rts_melee_lock(Engine::Core::Entity* entity) {
  if (entity == nullptr) {
    return;
  }

  auto* attack = entity->get_component<Engine::Core::AttackComponent>();
  if (attack == nullptr) {
    return;
  }

  attack->release_melee_lock();
}

inline void clear_rts_combat_tracking(Engine::Core::Entity* entity) {
  if (entity == nullptr) {
    return;
  }

  clear_rts_melee_lock(entity);
  entity->remove_component<Engine::Core::AttackTargetComponent>();
}

} // namespace Game::Systems::CombatRules
