#include "combat_action_predicates.h"

#include <algorithm>

#include "../../core/world.h"
#include "../combat_rules.h"
#include "../rpg_combat_system/rpg_bow_draw.h"
#include "combat_utils.h"

namespace Game::Systems::Combat {

auto is_rts_melee_action(Game::Systems::CombatActions::CombatActionId id) -> bool {
  return Game::Systems::CombatActions::is_army_weapon_action(id) ||
         id == Game::Systems::CombatActions::CombatActionId::RtsElephantStomp ||
         id == Game::Systems::CombatActions::CombatActionId::RtsCommanderThrust ||
         id == Game::Systems::CombatActions::CombatActionId::RtsCommanderCut;
}

auto is_rts_attack_action(Game::Systems::CombatActions::CombatActionId id) -> bool {
  return is_rts_melee_action(id) ||
         id == Game::Systems::CombatActions::CombatActionId::RtsBowShot ||
         id == Game::Systems::CombatActions::CombatActionId::RtsCommanderShot;
}

auto is_advanced_rts_commander_melee(
    const Engine::Core::Entity& attacker,
    const Game::Systems::CombatActions::CombatActionDefinition& definition) -> bool {
  auto const* commander = attacker.get_component<Engine::Core::CommanderComponent>();
  return commander != nullptr && !commander->fpv_controlled &&
         commander->advanced_combat_enabled && definition.commander_only &&
         definition.melee_weapon();
}

auto target_uses_rpg_combat(Engine::Core::World& world,
                            Engine::Core::EntityID target_id) -> bool {
  auto* target = world.get_entity(target_id);
  return target != nullptr && Game::Systems::CombatRules::uses_rpg_combat_rules(target);
}

auto rts_melee_reach(
    const Engine::Core::AttackComponent* attack,
    const Engine::Core::CommanderComponent* commander,
    const Game::Systems::CombatActions::CombatActionDefinition& definition,
    bool advanced_commander_melee) -> float {
  float const weapon_reach =
      advanced_commander_melee
          ? std::max(attack != nullptr ? attack->melee_range : 0.0F,
                     definition.hit_shape.reach)
          : (attack != nullptr ? attack->melee_range : definition.hit_shape.reach);
  bool const signature_strike =
      commander != nullptr && CombatActions::is_commander_signature(definition.id);
  return weapon_reach +
         (signature_strike ? std::max(0.0F, commander->signature_bonus_reach) : 0.0F);
}

auto is_off_balance(const Engine::Core::Entity& fighter) -> bool {
  auto const* registry = fighter.registry();
  auto const* stagger =
      registry != nullptr
          ? registry->try_get<Engine::Core::StaggerComponent>(fighter.get_id())
          : nullptr;
  return stagger != nullptr && stagger->off_balance();
}

auto is_thrown_back(const Engine::Core::Entity& fighter) -> bool {
  auto const* registry = fighter.registry();
  if (registry == nullptr) {
    return false;
  }
  auto const id = fighter.get_id();
  auto const* action = registry->try_get<Engine::Core::RpgCommanderActionComponent>(id);
  return action != nullptr && action->turned_aside() &&
         registry->has<Engine::Core::StaggerComponent>(id);
}

auto lies_open(const Engine::Core::Entity& fighter) -> bool {
  auto const* registry = fighter.registry();
  if (registry == nullptr) {
    return false;
  }
  auto const id = fighter.get_id();
  auto const* guard = registry->try_get<Engine::Core::CommanderGuardComponent>(id);
  return is_off_balance(fighter) || is_thrown_back(fighter) ||
         (guard != nullptr && guard->guard_break_remaining > 0.0F) ||
         CombatActions::is_blow_spent(
             registry->try_get<Engine::Core::RpgCommanderActionComponent>(id));
}

void halt_action(Engine::Core::RpgCommanderActionComponent& action) {
  action.action_running = false;
  action.action_completed = true;
}

void abandon_blow(Engine::Core::Entity& fighter) {
  auto* registry = fighter.registry();
  if (registry == nullptr) {
    return;
  }
  auto const id = fighter.get_id();
  if (auto* aim = registry->try_get<Engine::Core::RpgCommanderAimComponent>(id)) {
    RpgCombat::clear_bow_draw(*aim);
  }
  auto* action = registry->try_get<Engine::Core::RpgCommanderActionComponent>(id);
  if (action != nullptr && action->action_running) {
    halt_action(*action);
    action->phase = Engine::Core::RpgCommanderActionPhase::None;
  }
  if (auto* combat = registry->try_get<Engine::Core::CombatStateComponent>(id)) {
    combat->animation_state = Engine::Core::CombatAnimationState::Idle;
    combat->state_time = 0.0F;
    combat->state_duration = 0.0F;
  }
}

void break_off_blow(Engine::Core::Entity& fighter) {
  if (auto* commander = fighter.get_component<Engine::Core::CommanderComponent>()) {
    commander->break_combo();
  }
  abandon_blow(fighter);
}

auto rts_melee_target_still_stands(
    Engine::Core::World& world,
    const Engine::Core::Entity& attacker,
    const Engine::Core::RpgCommanderActionComponent& action) -> bool {
  auto const* attacker_unit = attacker.get_component<Engine::Core::UnitComponent>();
  auto* target = world.get_entity(action.active_target_id);
  auto const* target_unit = target != nullptr
                                ? target->get_component<Engine::Core::UnitComponent>()
                                : nullptr;
  return attacker_unit != nullptr && attacker_unit->health > 0 && target != nullptr &&
         target_unit != nullptr && target_unit->health > 0 &&
         target_unit->owner_id != attacker_unit->owner_id &&
         target->get_component<Engine::Core::TransformComponent>() != nullptr &&
         !target->has_component<Engine::Core::PendingRemovalComponent>();
}

auto melee_contact_comes_from_the_sweep(
    Engine::Core::World& world,
    const Engine::Core::Entity& attacker,
    const Game::Systems::CombatActions::CombatActionDefinition& definition,
    const Engine::Core::RpgCommanderActionComponent& action) -> bool {
  return definition.melee_weapon() &&
         CombatRules::blow_is_seen_from_the_ground(
             &attacker, world.get_entity(action.active_target_id));
}

} // namespace Game::Systems::Combat
