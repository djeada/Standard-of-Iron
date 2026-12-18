#include "commander_combo.h"

#include <algorithm>

namespace Game::Systems::CombatActions {

namespace {
using Intent = Engine::Core::CommanderCombatIntentType;
using Id = CombatActionId;
} // namespace

auto weapon_family_of(Engine::Core::CombatAttackFamily family) noexcept
    -> WeaponFamily {
  using Family = Engine::Core::CombatAttackFamily;
  switch (family) {
  case Family::Sword:
    return WeaponFamily::Sword;
  case Family::Spear:
    return WeaponFamily::Spear;
  case Family::Bow:
    return WeaponFamily::Bow;
  case Family::None:
    return WeaponFamily::None;
  }
  return WeaponFamily::None;
}

auto combo_source(const Engine::Core::CommanderComponent& commander,
                  const Engine::Core::RpgCommanderActionComponent* action) noexcept
    -> const CombatActionDefinition* {
  if (action == nullptr || !commander.has_combo_contact()) {
    return nullptr;
  }
  auto const* move =
      find_combat_action_definition(static_cast<Id>(action->combat_action_id));
  return move != nullptr && move->commander_only && move->melee_weapon() &&
                 move->has_followup()
             ? move
             : nullptr;
}

auto plan_commander_blow(const Engine::Core::CommanderComponent& commander,
                         const Engine::Core::RpgCommanderActionComponent* action,
                         WeaponFamily weapon,
                         Intent intent,
                         bool outside_reach,
                         Id directional_opener) noexcept -> CommanderBlow {
  auto const* source = combo_source(commander, action);
  bool const jump = intent == Intent::Jump;
  bool const chain =
      source != nullptr && source->weapon_family == weapon &&
      (jump || commander.jump_active ==
                   (source->locomotion == ActionLocomotionRequirement::Airborne));
  bool const use_opener = !chain && !commander.jump_active && intent == Intent::Light &&
                          directional_opener != Id::None;
  auto const id = use_opener ? directional_opener
                             : resolve_commander_action(chain ? source->id : Id::None,
                                                        intent,
                                                        weapon,
                                                        commander.jump_active || jump,
                                                        outside_reach);
  // A fallback opener (including repeating the same sweep) starts afresh.
  bool const link = chain && (id == source->next_light || id == source->next_heavy ||
                              id == source->next_jump ||
                              (intent == Intent::Special && id != source->id &&
                               source->role == CommanderActionRole::Routine));
  return {.id = id,
          .step = link ? std::min(confirmed_hits(commander), commander.k_max_combo_step)
                       : 0,
          .heavy = intent == Intent::Heavy && id != Id::RpgBowShot};
}

void commit_commander_blow(Engine::Core::CommanderComponent& commander,
                           const CommanderBlow& blow,
                           const CombatActionDefinition& definition) noexcept {
  commander.break_combo();
  commander.dive_attack_active = definition.role == CommanderActionRole::Dive;
  if (!definition.commander_only) {
    return;
  }
  commander.power_strike_active = blow.heavy;
  if (definition.melee_weapon()) {
    commander.combo_step = blow.step;
  }
}

void advance_combo(Engine::Core::CommanderComponent& commander,
                   const Engine::Core::RpgCommanderActionComponent* action,
                   float dt) noexcept {
  // Pauses and slow weapons must never eat the time available after recovery.
  if (action != nullptr && action->action_running) {
    return;
  }
  if (commander.combo_window_remaining > dt) {
    commander.combo_window_remaining -= dt;
    return;
  }
  commander.break_combo();
}

} // namespace Game::Systems::CombatActions
