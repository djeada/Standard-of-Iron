#include "rts_commander_attack.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

#include "../../core/commander_flight.h"
#include "../../core/component.h"
#include "../../core/world.h"
#include "../../units/commander_catalog.h"
#include "../combat_actions/combat_action_definition.h"
#include "../combat_actions/combat_action_events.h"
#include "../combat_actions/commander_combo.h"
#include "../combat_rules.h"
#include "../duel/duel_tactics.h"
#include "../rpg_combat_system/rpg_targeting.h"
#include "attack_control.h"
#include "combat_action_predicates.h"
#include "combat_types.h"
#include "melee_exchange.h"
#include "target_rules.h"

namespace Game::Systems::Combat {

namespace {

namespace CA = Game::Systems::CombatActions;
using Intent = Engine::Core::CommanderCombatIntentType;
using Role = CA::CommanderActionRole;
using Id = CA::CombatActionId;

[[nodiscard]] auto
throws_telegraphed_heavy(Engine::Core::Entity& attacker,
                         const Engine::Core::Entity& target,
                         Engine::Core::CombatAttackFamily family) -> bool {

  if (family != Engine::Core::CombatAttackFamily::Sword ||
      !Game::Systems::CombatRules::uses_rpg_combat_rules(&target)) {
    return false;
  }

  auto* action = attacker.get_component<Engine::Core::RpgCommanderActionComponent>();
  if (action == nullptr) {
    return false;
  }

  constexpr std::uint32_t k_heavy_every = 4U;
  std::uint32_t const seed =
      static_cast<std::uint32_t>(attacker.get_id() * 2654435761U) ^ 0x85EBCA6BU;
  std::uint32_t const swing = action->melee_attack_sequence + (seed % k_heavy_every);
  return (swing % k_heavy_every) == 0U;
}

auto claim_commander_signature(Engine::Core::Entity* attacker, int& damage)
    -> std::optional<Game::Systems::CombatActions::CombatActionId> {
  auto* commander = attacker->get_component<Engine::Core::CommanderComponent>();
  if (commander == nullptr || commander->fpv_controlled ||
      commander->signature_move ==
          static_cast<std::uint8_t>(Game::Units::CommanderSignatureMove::None) ||
      commander->signature_cooldown_remaining > 0.0F || commander->wounded) {
    return std::nullopt;
  }

  auto const move =
      static_cast<Game::Units::CommanderSignatureMove>(commander->signature_move);
  std::optional<Game::Systems::CombatActions::CombatActionId> action_id;
  switch (move) {
  case Game::Units::CommanderSignatureMove::BracingThrust:
  case Game::Units::CommanderSignatureMove::PhalanxSweep:
    action_id = Game::Systems::CombatActions::CombatActionId::RtsCommanderThrust;
    break;
  case Game::Units::CommanderSignatureMove::ConsularRiposte:
  case Game::Units::CommanderSignatureMove::EncirclingCut:
    action_id = Game::Systems::CombatActions::CombatActionId::RtsCommanderCut;
    break;
  case Game::Units::CommanderSignatureMove::PointBlankVolley:
  case Game::Units::CommanderSignatureMove::HuntingShot:

    action_id = Game::Systems::CombatActions::CombatActionId::RtsCommanderShot;
    break;
  case Game::Units::CommanderSignatureMove::None:
    return std::nullopt;
  }

  commander->signature_cooldown_remaining = commander->signature_cooldown;
  damage = std::max(
      1,
      static_cast<int>(static_cast<float>(damage) *
                       std::max(1.0F, commander->signature_damage_multiplier)));
  return action_id;
}

auto choose_commander_intent(Engine::Core::World& world,
                             Engine::Core::Entity& attacker,
                             Engine::Core::Entity& target,
                             const Engine::Core::CommanderComponent& commander,
                             const CA::CombatActionDefinition* previous,
                             const QVector3D& origin,
                             bool outside_reach) -> Intent {
  if (commander.jump_active) {
    return previous != nullptr && previous->role == Role::Aerial ? Intent::Heavy
                                                                 : Intent::Light;
  }
  if (previous != nullptr && previous->role == Role::Launcher) {
    return Intent::Jump;
  }
  auto const* guard = target.get_component<Engine::Core::CommanderGuardComponent>();
  auto const* opponent = target.get_component<Engine::Core::CommanderComponent>();
  bool const punish = opponent != nullptr && opponent->punish_window_remaining > 0.0F;
  if (outside_reach || punish || (guard != nullptr && guard->active)) {
    return Intent::Heavy;
  }
  if (previous == nullptr) {
    return Intent::Light;
  }
  auto const* heavy = CA::find_combat_action_definition(previous->next_heavy);
  // A clean hit gives a choice. Clear space in a press, drive a lone
  // opponent up, or commit to the closing blow once the route reaches it.
  if (previous->next_light == previous->next_heavy && heavy != nullptr) {
    return Intent::Heavy;
  }
  if (RpgCombat::nearby_melee_foes(world, attacker, origin, 3.2F).size() >= 3U) {
    return Intent::Special;
  }
  if (heavy != nullptr && heavy->role == Role::Finisher) {
    return Intent::Heavy;
  }
  if (heavy != nullptr && heavy->role == Role::Launcher && opponent != nullptr &&
      !is_off_balance(target)) {
    return Intent::Heavy;
  }
  return Intent::Light;
}

auto choose_bow_intent(const Engine::Core::Entity& target,
                       float distance,
                       float melee_reach) -> Intent {
  // Make space before a pursuer can lock the bow in melee. Reserve a
  // long draw for a target unlikely to move before the shot arrives.
  if (distance < melee_reach + 1.8F) {
    return Intent::Special;
  }
  auto const* motion = target.get_component<Engine::Core::MovementComponent>();
  auto const* fighter = target.get_component<Engine::Core::CommanderComponent>();
  bool const moving =
      (motion != nullptr && motion->get_has_target()) ||
      (fighter != nullptr && (fighter->fpv_motion_requested || fighter->jump_active ||
                              fighter->dodge_active));
  return !moving && (fighter != nullptr || is_off_balance(target)) ? Intent::Heavy
                                                                   : Intent::Light;
}

auto rts_commander_blow(Engine::Core::World& world,
                        Engine::Core::Entity& attacker,
                        Engine::Core::Entity& target,
                        Engine::Core::CombatAttackFamily family) -> CA::CommanderBlow {
  auto const* commander = attacker.get_component<Engine::Core::CommanderComponent>();
  auto const* from = attacker.get_component<Engine::Core::TransformComponent>();
  auto const* to = target.get_component<Engine::Core::TransformComponent>();
  auto const* attack = attacker.get_component<Engine::Core::AttackComponent>();
  if (commander == nullptr || commander->fpv_controlled ||
      !commander->advanced_combat_enabled || from == nullptr || to == nullptr ||
      family == Engine::Core::CombatAttackFamily::None) {
    return {};
  }
  auto const* action =
      attacker.get_component<Engine::Core::RpgCommanderActionComponent>();
  auto const weapon = CA::weapon_family_of(family);
  bool const ranged = weapon == CA::WeaponFamily::Bow;
  float const reach = attack != nullptr ? attack->melee_range : 2.0F;
  float const distance =
      std::hypot(to->position.x - from->position.x, to->position.z - from->position.z);
  bool const outside = !ranged && distance > reach * 1.05F;
  auto const intent = ranged
                          ? choose_bow_intent(target, distance, reach)
                          : choose_commander_intent(
                                world,
                                attacker,
                                target,
                                *commander,
                                CA::combo_source(*commander, action),
                                {from->position.x, from->position.y, from->position.z},
                                outside);
  return CA::plan_commander_blow(*commander, action, weapon, intent, outside);
}

auto routine_melee_action(Engine::Core::Entity* attacker,
                          Engine::Core::Entity* target,
                          Engine::Core::CombatAttackFamily family)
    -> Game::Systems::CombatActions::CombatActionId {
  using Game::Systems::CombatActions::CombatActionId;
  if (attacker->has_component<Engine::Core::ElephantComponent>()) {
    return CombatActionId::RtsElephantStomp;
  }
  using Game::Systems::CombatActions::WeaponFamily;
  if (family == Engine::Core::CombatAttackFamily::Spear) {
    return Game::Systems::CombatActions::opening_blow(WeaponFamily::Spear, false);
  }
  return throws_telegraphed_heavy(*attacker, *target, family)
             ? CombatActionId::RtsHeavyOverhead
             : Game::Systems::CombatActions::opening_blow(WeaponFamily::Sword, false);
}

auto running_commander_move(const Engine::Core::RpgCommanderActionComponent& action)
    -> const CA::CombatActionDefinition* {
  auto const* move = CA::running_blow(&action);
  return move != nullptr && move->commander_only ? move : nullptr;
}

[[nodiscard]] auto
follows_a_hit(const Engine::Core::CommanderComponent* commander,
              const Engine::Core::RpgCommanderActionComponent& action) -> bool {
  return commander != nullptr && CA::combo_source(*commander, &action) != nullptr;
}

// Sets a blow going. The link of a combo comes in where its own wind-up starts.
void launch_melee_blow(Engine::Core::EntityID target,
                       Engine::Core::CommanderComponent* commander,
                       Engine::Core::RpgCommanderActionComponent& action,
                       const CA::CommanderBlow& blow,
                       Id id,
                       int damage) {
  auto const* definition = CA::find_combat_action_definition(id);
  bool const links = definition != nullptr && definition->commander_only &&
                     running_commander_move(action) != nullptr &&
                     follows_a_hit(commander, action);
  action.phase = Engine::Core::RpgCommanderActionPhase::Strike;
  action.combat_action_id = static_cast<std::uint8_t>(id);
  action.active_target_id = target;
  action.active_target_soldier_slot =
      Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot;
  action.requested_damage = damage;
  action.action_duration =
      definition != nullptr ? std::max(0.001F, definition->duration_seconds) : 1.0F;
  action.melee_attack_sequence =
      static_cast<std::uint8_t>((action.melee_attack_sequence + 1U) % 250U);
  if (commander != nullptr && definition != nullptr) {
    CA::commit_commander_blow(*commander, blow, *definition);
    if (definition->role == Role::Aerial && !commander->jump_active) {
      Game::Commander::begin_flight(*commander);
    }
  }
  CA::reset_combat_action_event_runtime(
      action,
      links ? CA::action_event_normalized_time(
                  *definition, CA::CombatActionEventType::WindupStart, 0.0F)
            : 0.0F);
}

} // namespace

auto commander_link_still_swinging(Engine::Core::Entity* attacker) -> bool {
  auto const* commander = attacker->get_component<Engine::Core::CommanderComponent>();
  auto const* action =
      attacker->get_component<Engine::Core::RpgCommanderActionComponent>();
  if (commander == nullptr || commander->fpv_controlled ||
      !commander->advanced_combat_enabled || action == nullptr) {
    return false;
  }
  auto const* move = running_commander_move(*action);
  if (move == nullptr) {
    return false;
  }
  return action->normalized_action_time <
         CA::action_event_normalized_time(
             *move, CA::CombatActionEventType::ExitSafe, 0.92F);
}

void begin_rts_melee_action(Engine::Core::World& world,
                            Engine::Core::Entity* attacker,
                            Engine::Core::Entity* target,
                            int damage) {
  auto* unit = attacker->get_component<Engine::Core::UnitComponent>();
  auto* action =
      Engine::Core::get_or_add_component<Engine::Core::RpgCommanderActionComponent>(
          attacker);
  if (unit == nullptr || action == nullptr) {
    return;
  }
  auto const family = Engine::Core::attack_family_of(
      *attacker, unit->spawn_type, Engine::Core::AttackComponent::CombatMode::Melee);
  auto* commander = world.try_get<Engine::Core::CommanderComponent>(attacker->get_id());
  // A signature may open an exchange. Never replace a live follow-up or
  // start jump motion while a different attack is being played.
  auto const signature = follows_a_hit(commander, *action)
                             ? std::nullopt
                             : claim_commander_signature(attacker, damage);
  auto const blow = signature ? CA::CommanderBlow{.id = *signature}
                              : rts_commander_blow(world, *attacker, *target, family);
  auto const id =
      blow.id == Id::None ? routine_melee_action(attacker, target, family) : blow.id;
  launch_melee_blow(target->get_id(), commander, *action, blow, id, damage);

  bool const exchange_applies =
      blow.id == Id::None &&
      !attacker->has_component<Engine::Core::ElephantComponent>();
  auto const beat =
      exchange_applies
          ? resolve_melee_exchange_beat(attacker->get_id(),
                                        target->get_id(),
                                        action->melee_attack_sequence,
                                        melee_target_can_defend(attacker, target))
          : MeleeExchangeBeat{};
  action->exchange_outcome = beat.outcome;
}

auto resolve_melee_swing_cadence(Engine::Core::Entity* attacker,
                                 Engine::Core::Entity* target,
                                 float cooldown) -> float {
  float const base_delay =
      deterministic_attack_delay(attacker->get_id(), target->get_id(), cooldown);
  auto const* action =
      attacker->get_component<Engine::Core::RpgCommanderActionComponent>();
  if (action == nullptr) {
    return -base_delay;
  }

  using Game::Systems::CombatActions::CombatActionEventType;
  auto const* definition = CA::blow_of(action);
  auto const blow_time_at = [&](CombatActionEventType event, float fallback) {
    return definition != nullptr
               ? action->action_duration *
                     Game::Systems::CombatActions::action_event_normalized_time(
                         *definition, event, fallback)
               : 0.0F;
  };
  // A blow that has begun is thrown. The next one starts the action again, so
  // one that came before the weapon had passed would turn a telegraphed
  // overhead into a quick cut half way down.
  float const thrown_by = blow_time_at(CombatActionEventType::WeaponTraceEnd, 0.0F);

  if (definition != nullptr &&
      is_advanced_rts_commander_melee(*attacker, *definition)) {
    // Match the authored recovery. The swing slot in a crowd still belongs
    // to the engagement ring. Terminal moves leave a punishable opening.
    float const delay = definition->has_followup()
                            ? blow_time_at(CombatActionEventType::ExitSafe, 0.92F)
                            : action->action_duration + 0.45F;
    return cooldown - std::max(delay, thrown_by);
  }
  float until_next = cooldown + base_delay;
  if (!attacker->has_component<Engine::Core::ElephantComponent>() &&
      melee_target_can_defend(attacker, target)) {
    auto const next_beat = resolve_melee_exchange_beat(
        attacker->get_id(),
        target->get_id(),
        static_cast<std::uint8_t>((action->melee_attack_sequence + 1U) % 250U),
        true);
    until_next =
        cooldown * next_beat.interval_weight + base_delay * next_beat.delay_weight;
  }
  return cooldown - std::max(until_next, thrown_by);
}

void begin_rts_bow_action(Engine::Core::World& world,
                          Engine::Core::Entity* attacker,
                          Engine::Core::Entity* target,
                          int damage,
                          float duration) {
  auto* action =
      Engine::Core::get_or_add_component<Engine::Core::RpgCommanderActionComponent>(
          attacker);
  if (action == nullptr) {
    return;
  }
  action->phase = Engine::Core::RpgCommanderActionPhase::Strike;
  int authored_damage = damage;
  auto const signature = claim_commander_signature(attacker, authored_damage);
  auto const blow =
      signature ? CA::CommanderBlow{.id = *signature}
                : rts_commander_blow(
                      world, *attacker, *target, Engine::Core::CombatAttackFamily::Bow);
  auto const id = blow.id == Id::None ? Id::RtsBowShot : blow.id;
  action->combat_action_id = static_cast<std::uint8_t>(id);
  action->active_target_id = target->get_id();
  action->active_target_soldier_slot =
      Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot;
  action->requested_damage = authored_damage;
  auto const* definition =
      Game::Systems::CombatActions::find_combat_action_definition(id);
  action->action_duration = definition != nullptr
                                ? std::max(0.001F, definition->duration_seconds)
                                : std::max(0.001F, duration);
  if (auto* commander = attacker->get_component<Engine::Core::CommanderComponent>();
      commander != nullptr && definition != nullptr) {
    CA::commit_commander_blow(*commander, blow, *definition);
  }
  Game::Systems::CombatActions::reset_combat_action_event_runtime(*action);
}

void begin_duel_blow(Engine::Core::World& world,
                     Engine::Core::Entity& attacker,
                     Engine::Core::Entity& target,
                     Intent intent,
                     bool outside_reach) {
  auto const id = attacker.get_id();
  auto const* unit = world.try_get<Engine::Core::UnitComponent>(id);
  auto const* attack = world.try_get<Engine::Core::AttackComponent>(id);
  auto* commander = world.try_get<Engine::Core::CommanderComponent>(id);
  auto* action =
      Engine::Core::get_or_add_component<Engine::Core::RpgCommanderActionComponent>(
          &attacker);
  if (unit == nullptr || attack == nullptr || commander == nullptr ||
      action == nullptr) {
    return;
  }
  begin_attack_animation(&attacker);
  int damage = static_cast<int>(std::lround(
      static_cast<float>(attack->get_current_damage()) * Duel::force_of(attacker)));
  if (!attack->attacks_in_melee()) {
    begin_rts_bow_action(
        world, &attacker, &target, damage, attack->get_current_cooldown());
    return;
  }
  // An archer's own move is a shot, and here he has the blade in his hand.
  auto const signature =
      outside_reach || attack->can_ranged || follows_a_hit(commander, *action)
          ? std::nullopt
          : claim_commander_signature(&attacker, damage);
  auto const blow = signature
                        ? CA::CommanderBlow{.id = *signature}
                        : CA::plan_commander_blow(
                              *commander,
                              action,
                              CA::weapon_family_of(Engine::Core::attack_family_of(
                                  attacker, unit->spawn_type, attack->current_mode)),
                              intent,
                              outside_reach);
  if (blow.id != Id::None) {
    launch_melee_blow(target.get_id(), commander, *action, blow, blow.id, damage);
  }
}

void begin_blow_at_the_people(Engine::Core::World& world,
                              Engine::Core::Entity& attacker) {
  auto* attack = world.try_get<Engine::Core::AttackComponent>(attacker.get_id());
  auto* action =
      Engine::Core::get_or_add_component<Engine::Core::RpgCommanderActionComponent>(
          &attacker);
  if (attack == nullptr || action == nullptr) {
    return;
  }
  // An archer has no time to draw here.
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->time_since_last = 0.0F;
  begin_attack_animation(&attacker);
  launch_melee_blow(
      0, nullptr, *action, {}, CA::opening_blow(CA::WeaponFamily::Sword, false), 0);
}

} // namespace Game::Systems::Combat
