#pragma once

#include "../core/commander_ride.h"
#include "../core/component_combat.h"
#include "../core/component_commander.h"
#include "../core/component_core.h"
#include "../core/component_presentation.h"
#include "../core/duellist.h"
#include "../core/world.h"
#include "../units/spawn_type.h"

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

// A man on foot, hand to hand in the fight round a commander whom a player drives: as
// that commander, or as one of the ring about him. He looks at his opponent whichever
// way he steps, and between blows his weapon stays up. A company draws up its own men.
// A champion on his guard does the same, whatever he fights with and however far off.
[[nodiscard]] inline auto
fights_in_the_ring(const Engine::Core::World& world,
                   const Engine::Core::Entity& fighter) -> bool {
  using namespace Engine::Core;
  if (auto const* duellist = world.try_get<DuellistComponent>(fighter.get_id())) {
    return duellist->on_guard();
  }
  auto const* attack = fighter.get_component<AttackComponent>();
  auto const* unit = fighter.get_component<UnitComponent>();
  if (attack == nullptr || unit == nullptr ||
      attack->current_mode != AttackComponent::CombatMode::Melee ||
      is_on_horseback(fighter) ||
      Game::Units::heading_locked_locomotion(unit->spawn_type) ||
      fighter.has_component<FormationPresentationComponent>()) {
    return false;
  }
  for (auto const [leader, ring] : world.entity_view<RpgEngagementComponent>()) {
    bool const in_it = leader.get_id() == fighter.get_id()
                           ? ring.fight_context != FightContext::None
                           : ring.slot_of(fighter.get_id()) != nullptr;
    if (in_it && is_player_driven(&leader)) {
      return true;
    }
  }
  return false;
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

// A commander's own blow at one body, seen from the ground by either of the two. It is
// the only kind that can hold a commander where he stands, shove him or knock a stroke
// out of his hands: a crowd hacking at him must never be able to stall him.
[[nodiscard]] inline auto is_personal_blow(const Engine::Core::Entity* attacker,
                                           const Engine::Core::Entity* struck) -> bool {
  return attacker != nullptr &&
         attacker->has_component<Engine::Core::CommanderComponent>() &&
         (uses_rpg_combat_rules(attacker) || uses_rpg_combat_rules(struck));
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
