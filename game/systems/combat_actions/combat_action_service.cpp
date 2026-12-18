#include "combat_action_service.h"

#include <algorithm>
#include <cmath>

#include "../../audio/cue_ids.h"
#include "../../core/component.h"
#include "../../core/event_manager.h"
#include "../../core/world.h"
#include "../../units/spawn_type.h"
#include "../rpg_combat_system/rpg_bow_draw.h"
#include "combat_action_events.h"
#include "commander_combo.h"
#include "melee_intent_solver.h"

namespace Game::Systems::CombatActions {

namespace {

constexpr float k_heavy_minimum_charge = 0.60F;
constexpr float k_heavy_maximum_swing_speed = 1.0F;
constexpr float k_heavy_follow_through = 0.78F;

[[nodiscard]] auto should_request_ranged_action(
    const Engine::Core::AttackComponent* attack,
    const Engine::Core::RpgCommanderAimComponent* aim) -> bool {
  if (attack == nullptr || !attack->can_ranged) {
    return false;
  }

  if (aim != nullptr) {
    return aim->stance == Engine::Core::FpvWeaponStance::Bow;
  }
  return !attack->can_melee ||
         attack->preferred_mode == Engine::Core::AttackComponent::CombatMode::Ranged;
}

[[nodiscard]] auto is_mounted_unit(const Engine::Core::UnitComponent* unit) -> bool {
  return unit != nullptr && Game::Units::is_cavalry(unit->spawn_type);
}

[[nodiscard]] auto target_outside_normal_reach(Engine::Core::World& world,
                                               const Engine::Core::Entity& attacker,
                                               Engine::Core::EntityID target_id,
                                               float normal_reach) -> bool {
  auto const* attacker_transform =
      attacker.get_component<Engine::Core::TransformComponent>();
  auto const* target = world.get_entity(target_id);
  auto const* target_transform =
      target != nullptr ? target->get_component<Engine::Core::TransformComponent>()
                        : nullptr;
  if (attacker_transform == nullptr || target_transform == nullptr) {
    return false;
  }
  float const dx = target_transform->position.x - attacker_transform->position.x;
  float const dz = target_transform->position.z - attacker_transform->position.z;
  return std::hypot(dx, dz) > std::max(0.1F, normal_reach);
}

[[nodiscard]] auto
requested_swing(const AttackRequest& request,
                const Engine::Core::CommanderBodyControlComponent* body,
                WeaponFamily weapon,
                float reach) -> Engine::Core::MeleeIntent {
  using Intent = Engine::Core::CommanderCombatIntentType;
  bool const heavy = request.intent_type == Intent::Heavy;
  auto swing = request.has_swing ? request.swing
               : body != nullptr
                   ? body->steered_intent
                   : resolve_melee_intent({
                         .move_right_axis = request.move_right_axis,
                         .move_forward_axis = request.move_forward_axis,
                         .held_duration = heavy ? request.primary_held_duration : 0.0F,
                         .reach = reach,
                         .prefer_thrust = weapon == WeaponFamily::Spear,
                     });
  if (heavy) {
    swing.charge =
        std::max(swing.charge,
                 std::clamp(request.primary_held_duration / k_melee_full_charge_seconds,
                            k_heavy_minimum_charge,
                            1.0F));
    swing.swing_speed = std::min(swing.swing_speed, k_heavy_maximum_swing_speed);
    swing.follow_through = std::max(swing.follow_through, k_heavy_follow_through);
    Engine::Core::complete_melee_intent(swing, reach);
  }
  return swing;
}

void record_outcome(Engine::Core::Entity& attacker,
                    Engine::Core::CombatIntentOutcome outcome) {
  if (auto* queue =
          attacker.get_component<Engine::Core::CombatIntentQueueComponent>()) {
    queue->record(outcome);
  }
}

} // namespace

void expire_stale_intents(Engine::Core::CombatIntentQueueComponent& queue,
                          float delta_time) {
  queue.clock += delta_time;
  queue.last_outcome_age += delta_time;
  std::uint8_t kept = 0;
  for (std::uint8_t i = 0; i < queue.count; ++i) {
    if (queue.clock - queue.entries[i].pressed_at <=
        Engine::Core::CombatIntentQueueComponent::k_intent_lifetime) {
      queue.entries[kept++] = queue.entries[i];
    }
  }
  if (kept < queue.count) {
    queue.count = kept;
    queue.record(Engine::Core::CombatIntentOutcome::Expired);
    return;
  }
  queue.count = kept;
}

auto CombatActionService::request_attack(
    Engine::Core::World& world, const AttackRequest& request) -> AttackRequestResult {
  AttackRequestResult result;
  auto* attacker = world.get_entity(request.attacker_id);
  if (attacker == nullptr) {
    result.outcome = Engine::Core::CombatIntentOutcome::NoFighter;
    return result;
  }

  auto* combat_state = attacker->get_component<Engine::Core::CombatStateComponent>();
  auto* active_action =
      attacker->get_component<Engine::Core::RpgCommanderActionComponent>();
  auto* commander = attacker->get_component<Engine::Core::CommanderComponent>();

  bool const chained_from_running = active_action != nullptr &&
                                    active_action->action_running &&
                                    active_action->combat_action_id != 0U;

  MeleeInterruption interruption;
  if (chained_from_running) {
    auto const* running = find_combat_action_definition(
        static_cast<CombatActionId>(active_action->combat_action_id));
    if (running != nullptr) {
      interruption =
          melee_interruption_at(*running, active_action->normalized_action_time);
    }
  }

  if (active_action != nullptr && active_action->action_running &&
      !interruption.accepts_attack) {
    result.buffered = true;
    result.accepted = true;
    switch (interruption.phase) {
    case MeleePhase::CommittedStrike:
      result.outcome = Engine::Core::CombatIntentOutcome::Committed;
      break;
    case MeleePhase::EarlyStrike:
    case MeleePhase::FollowThrough:
      result.outcome = Engine::Core::CombatIntentOutcome::Recovering;
      break;
    default:
      result.outcome = Engine::Core::CombatIntentOutcome::Buffered;
      break;
    }
    record_outcome(*attacker, result.outcome);
    return result;
  }
  if (combat_state != nullptr && !interruption.accepts_attack &&
      combat_state->animation_state != Engine::Core::CombatAnimationState::Idle) {
    result.accepted = true;
    result.buffered = true;
    result.outcome = Engine::Core::CombatIntentOutcome::Recovering;
    record_outcome(*attacker, result.outcome);
    return result;
  }

  if (auto const* guard =
          attacker->get_component<Engine::Core::CommanderGuardComponent>();
      guard != nullptr && guard->guard_break_remaining > 0.0F) {
    result.outcome = Engine::Core::CombatIntentOutcome::GuardBroken;
    record_outcome(*attacker, result.outcome);
    return result;
  }
  if (auto const* stagger = attacker->get_component<Engine::Core::StaggerComponent>();
      stagger != nullptr && stagger->remaining > 0.0F) {
    result.outcome = Engine::Core::CombatIntentOutcome::Staggered;
    record_outcome(*attacker, result.outcome);
    return result;
  }

  auto* unit = attacker->get_component<Engine::Core::UnitComponent>();
  auto* attack = attacker->get_component<Engine::Core::AttackComponent>();
  auto* aim = attacker->get_component<Engine::Core::RpgCommanderAimComponent>();
  using Mode = Engine::Core::AttackComponent::CombatMode;
  auto const mode =
      should_request_ranged_action(attack, aim) ? Mode::Ranged : Mode::Melee;
  if (commander == nullptr || !commander->advanced_combat_enabled || unit == nullptr ||
      attack == nullptr || (mode == Mode::Melee && !attack->can_melee)) {
    result.outcome = Engine::Core::CombatIntentOutcome::NoFighter;
    record_outcome(*attacker, result.outcome);
    return result;
  }

  auto const attack_family =
      Engine::Core::attack_family_of(*attacker, unit->spawn_type, mode);
  auto const weapon = weapon_family_of(attack_family);
  bool const melee = weapon == WeaponFamily::Sword || weapon == WeaponFamily::Spear;
  Engine::Core::MeleeIntent swing{};
  CombatActionId opener = CombatActionId::None;
  if (melee) {
    swing = requested_swing(
        request,
        attacker->get_component<Engine::Core::CommanderBodyControlComponent>(),
        weapon,
        attack->melee_range);
    opener = select_melee_action(swing, attack_family, is_mounted_unit(unit), false);
  }
  bool const outside =
      melee && target_outside_normal_reach(
                   world, *attacker, request.target_hint_id, attack->melee_range);
  auto const blow =
      melee && is_mounted_unit(unit)
          ? CommanderBlow{.id = opener,
                          .heavy = request.intent_type ==
                                   Engine::Core::CommanderCombatIntentType::Heavy}
          : plan_commander_blow(*commander,
                                active_action,
                                weapon,
                                request.intent_type,
                                outside,
                                opener);
  auto const* definition = find_combat_action_definition(blow.id);
  if (definition == nullptr) {
    result.outcome = Engine::Core::CombatIntentOutcome::NoFighter;
    record_outcome(*attacker, result.outcome);
    return result;
  }

  auto* stamina = attacker->get_component<Engine::Core::StaminaComponent>();
  auto const* weapon_effect = melee ? Engine::Core::melee_weapon_effect(attacker)
                                    : Engine::Core::ranged_weapon_effect(attacker);
  float const weapon_speed =
      weapon_effect != nullptr ? std::max(0.1F, weapon_effect->speed) : 1.0F;
  float const stamina_cost =
      attack_stamina_cost(*definition, weapon_effect, blow.heavy);
  bool tired_swing = false;
  if (stamina != nullptr) {
    if (stamina->stamina < stamina_cost) {

      auto const* queue =
          attacker->get_component<Engine::Core::CombatIntentQueueComponent>();
      bool const already_refused =
          queue != nullptr &&
          queue->last_outcome == Engine::Core::CombatIntentOutcome::InsufficientStamina;
      result.outcome = Engine::Core::CombatIntentOutcome::InsufficientStamina;
      record_outcome(*attacker, result.outcome);
      if (!already_refused) {
        Engine::Core::EventManager::instance().publish(
            Engine::Core::AudioCueEvent::for_owner(
                Engine::Core::owner_id_of(attacker),
                Game::Audio::Cue::k_combat_ability_refused));
      }
      return result;
    }
    tired_swing =
        stamina->stamina <
        Engine::Core::CombatStateComponent::k_low_stamina_threshold + stamina_cost;
  }

  if (tired_swing && melee) {

    swing.swing_speed = std::max(0.45F, swing.swing_speed * 0.72F);
    swing.follow_through = std::max(0.0F, swing.follow_through * 0.55F);
    Engine::Core::complete_melee_intent(swing, attack->melee_range);
  }

  // Everything below commits together. A refused press leaves the previous
  // contact, weapon, guard and animation alone.
  attack->current_mode = mode;
  commit_commander_blow(*commander, blow, *definition);
  if (auto* guard = attacker->get_component<Engine::Core::CommanderGuardComponent>()) {
    guard->active = false;
    guard->perfect_guard_remaining = 0.0F;
  }

  if (combat_state == nullptr) {
    combat_state = attacker->add_component<Engine::Core::CombatStateComponent>();
  }
  combat_state->tired_swing = tired_swing;
  combat_state->animation_state = Engine::Core::CombatAnimationState::Advance;
  combat_state->state_time = 0.0F;
  combat_state->state_duration =
      authored_phase_duration(*definition, Engine::Core::CombatAnimationState::Advance);
  combat_state->attack_family = attack_family;
  combat_state->finisher_attack =
      blow.step > 0 && (definition->role == CommanderActionRole::Finisher ||
                        definition->role == CommanderActionRole::Dive);
  combat_state->attack_variant = 0U;
  combat_state->damage_dealt_this_swing = false;
  if (melee) {
    combat_state->intent = swing;
  }

  if (aim != nullptr) {
    Game::Systems::RpgCombat::clear_bow_draw(*aim);
    if (blow.id == CombatActionId::RpgBowShot) {
      aim->draw_stage = Engine::Core::BowDrawStage::Drawing;
    }
    aim->relaxed_from_overhold = false;
  }

  auto* action =
      Engine::Core::get_or_add_component<Engine::Core::RpgCommanderActionComponent>(
          attacker);
  action->phase = Engine::Core::RpgCommanderActionPhase::Strike;
  action->combat_action_id = static_cast<std::uint8_t>(blow.id);
  action->active_target_id = request.target_hint_id;
  action->active_target_soldier_slot = request.target_soldier_slot;
  float const speed_floor =
      definition->locomotion == ActionLocomotionRequirement::Airborne ? 1.0F : 0.55F;
  float const swing_speed =
      melee ? std::clamp(swing.swing_speed, speed_floor, 1.85F) : 1.0F;
  action->action_duration = definition->duration_seconds / (swing_speed * weapon_speed);
  float const entry = chained_from_running && blow.step > 0
                          ? action_event_normalized_time(
                                *definition, CombatActionEventType::WindupStart, 0.0F)
                          : 0.0F;
  reset_combat_action_event_runtime(*action, entry);
  action->melee_attack_sequence =
      static_cast<std::uint8_t>((action->melee_attack_sequence + 1U) % 5U);

  if (stamina != nullptr) {
    stamina->spend(
        stamina_cost,
        !blow.heavy && definition->commander_only
            ? Engine::Core::CombatStateComponent::k_light_attack_regen_delay_seconds
            : Engine::Core::StaminaComponent::k_regen_delay_seconds);
  }

  result.accepted = true;
  result.outcome = Engine::Core::CombatIntentOutcome::Accepted;
  record_outcome(*attacker, result.outcome);
  result.action_id = blow.id;
  result.definition = definition;
  return result;
}

} // namespace Game::Systems::CombatActions
