#include "game/commander/commander_strike.h"

#include <QVector3D>

#include <algorithm>
#include <utility>

#include "game/commander/commander_entity_access.h"
#include "game/commander/commander_heading.h"
#include "game/core/component.h"
#include "game/core/world.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/combat_actions/combat_action_service.h"
#include "game/systems/combat_actions/commander_combo.h"
#include "game/systems/combat_actions/melee_intent_solver.h"
#include "game/systems/combat_system/damage_application.h"
#include "game/systems/combat_system/damage_processor.h"
#include "game/systems/duel_spacing.h"
#include "game/systems/rpg_combat_system/rpg_bow_aim.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"

namespace Game::Commander {

namespace {

constexpr float k_held_restart_interval = 0.12F;
constexpr float k_strike_acquisition_bonus = 0.55F;
constexpr float k_heavy_acquisition_bonus = 3.0F;
constexpr float k_special_acquisition_bonus = 1.2F;

auto acquisition_bonus(Engine::Core::CommanderCombatIntentType intent) -> float {
  using Intent = Engine::Core::CommanderCombatIntentType;
  switch (intent) {
  case Intent::Heavy:
    return k_heavy_acquisition_bonus;
  case Intent::Special:
    return k_special_acquisition_bonus;
  default:
    return k_strike_acquisition_bonus;
  }
}

auto pressed_intent_type(const CommanderInputSnapshot& tick, bool jump_followup)
    -> Engine::Core::CommanderCombatIntentType {
  if (jump_followup) {
    return Engine::Core::CommanderCombatIntentType::Jump;
  }
  if (tick.special_pressed) {
    return Engine::Core::CommanderCombatIntentType::Special;
  }
  return tick.heavy_pressed ? Engine::Core::CommanderCombatIntentType::Heavy
                            : Engine::Core::CommanderCombatIntentType::Light;
}

auto hit_role_boost(const Engine::Core::RpgCommanderActionComponent& struck) -> float {
  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      static_cast<Game::Systems::CombatActions::CombatActionId>(
          struck.combat_action_id));
  if (definition == nullptr) {
    return 1.0F;
  }
  using Game::Systems::CombatActions::CommanderActionRole;
  if (definition->role == CommanderActionRole::Dive ||
      definition->role == CommanderActionRole::Finisher) {
    return 1.55F;
  }
  if (definition->role == CommanderActionRole::Launcher ||
      definition->role == CommanderActionRole::Special) {
    return 1.3F;
  }
  return 1.0F;
}

} // namespace

void CommanderStrike::reset() {
  m_primary_held_duration = 0.0F;
  m_held_restart_delay = 0.0F;
}

void CommanderStrike::advance_hold_timers(bool primary_held, float dt) {
  m_primary_held_duration = primary_held ? m_primary_held_duration + dt : 0.0F;
  m_held_restart_delay =
      primary_held ? std::max(0.0F, m_held_restart_delay - dt) : 0.0F;
}

auto CommanderStrike::open_queue(Engine::Core::Entity& commander, float dt)
    -> Engine::Core::CombatIntentQueueComponent* {
  auto* intents =
      Engine::Core::get_or_add_component<Engine::Core::CombatIntentQueueComponent>(
          &commander);
  if (intents != nullptr) {
    Game::Systems::CombatActions::expire_stale_intents(*intents, dt);
  }
  return intents;
}

void CommanderStrike::queue_held_continuation(
    Engine::Core::Entity& commander,
    Engine::Core::CombatIntentQueueComponent& intents,
    const CommanderInputSnapshot& tick,
    const IntentGate& gate) {
  if (!tick.primary_held || m_held_restart_delay > 0.0F || !intents.empty() ||
      gate.guarding || gate.bow_stance || !gate.dodge_clear) {
    return;
  }
  namespace CA = Game::Systems::CombatActions;
  auto const* action =
      commander.get_component<Engine::Core::RpgCommanderActionComponent>();
  if (action != nullptr && action->action_running) {
    auto const* swing = CA::find_combat_action_definition(
        static_cast<CA::CombatActionId>(action->combat_action_id));
    if (swing == nullptr || !swing->melee_weapon()) {
      return;
    }
    // A held button links on a hit. Misses, blocks and the last blow
    // of a route must recover before the next automatic opener.
    auto const* fighter = commander.get_component<Engine::Core::CommanderComponent>();
    bool const link = fighter != nullptr && fighter->has_combo_contact() &&
                      swing->next_light != CA::CombatActionId::None;
    auto const event = link ? CA::CombatActionEventType::RecoveryStart
                            : CA::CombatActionEventType::ExitSafe;
    if (action->normalized_action_time <
        CA::action_event_normalized_time(*swing, event, 1.0F)) {
      return;
    }
  }

  auto const* body =
      commander.get_component<Engine::Core::CommanderBodyControlComponent>();
  Engine::Core::CombatActionIntent continuation;
  continuation.type = Engine::Core::CommanderCombatIntentType::Light;
  continuation.has_swing = body != nullptr;
  if (body != nullptr) {
    continuation.swing = body->steered_intent;
    continuation.swing.charge = 0.0F;
  }
  continuation.pressed_at = intents.clock;
  intents.push(continuation);
  m_held_restart_delay = k_held_restart_interval;
}

auto CommanderStrike::queue_intents(Engine::Core::Entity& commander,
                                    Engine::Core::CombatIntentQueueComponent& intents,
                                    const CommanderInputSnapshot& tick,
                                    const IntentGate& gate) -> bool {
  if (!(tick.primary_pressed || tick.heavy_pressed || tick.special_pressed ||
        gate.jump_followup_pending)) {
    queue_held_continuation(commander, intents, tick, gate);
    return false;
  }
  auto const* body =
      commander.get_component<Engine::Core::CommanderBodyControlComponent>();
  Engine::Core::CombatActionIntent intent;
  intent.type = pressed_intent_type(tick, gate.jump_followup_pending);
  intent.has_swing = body != nullptr;
  if (body != nullptr) {
    intent.swing = body->steered_intent;
  }
  intent.pressed_at = intents.clock;
  intents.push(intent);
  return true;
}

auto CommanderStrike::dispatch_pending(
    const PrimaryRequestContext& context,
    CommanderTargeting& targeting,
    Engine::Core::CombatIntentQueueComponent& intents,
    const StrikeSinks& sinks) -> bool {
  using Outcome = Engine::Core::CombatIntentOutcome;
  auto* commander =
      controlled_commander(context.world, context.commander_id, context.local_owner_id);
  auto const* pending = intents.front();
  if (commander == nullptr || pending == nullptr) {
    return false;
  }

  auto const* aim = commander->get_component<Engine::Core::RpgCommanderAimComponent>();
  Engine::Core::EntityID target_id = 0;
  if (aim != nullptr && aim->stance == Engine::Core::FpvWeaponStance::Bow) {
    targeting.clear_primary_slot();
  } else {
    target_id = targeting.find_primary_target(context.world,
                                              context.commander_id,
                                              context.local_owner_id,
                                              context.view_yaw,
                                              acquisition_bonus(pending->type));
  }
  auto const result = Game::Systems::CombatActions::CombatActionService::request_attack(
      context.world,
      {.attacker_id = context.commander_id,
       .target_hint_id = target_id,
       .target_soldier_slot = targeting.primary_slot(),
       .move_right_axis = context.move_right_axis,
       .move_forward_axis = context.move_forward_axis,
       .primary_held_duration = m_primary_held_duration,
       .intent_type = pending->type,
       .has_swing = pending->has_swing,
       .swing = pending->swing});
  if (result.outcome == Outcome::InsufficientStamina ||
      result.outcome == Outcome::NoFighter) {
    // A denied tap must not fire later just because breath returned.
    intents.pop_front();
    m_held_restart_delay = k_held_restart_interval;
    return true;
  }
  if (result.outcome != Outcome::Accepted) {
    return true;
  }

  intents.pop_front();
  if (sinks.feedback != nullptr) {
    Game::Core::PlayerFeedbackEvent event;
    event.type = Game::Core::PlayerFeedbackType::AttackCommitted;
    event.entity = context.commander_id;
    event.has_world_position = true;
    event.world_position = context.commander_position;
    sinks.feedback->publish(std::move(event));
  }
  if (sinks.probe != nullptr) {
    sinks.probe->note_attack_start();
    sinks.probe->note_pose_response();
  }
  return true;
}

void CommanderStrike::advance_melee(Engine::Core::Entity& commander,
                                    const MeleeAdvanceInput& input) {
  Game::Systems::CombatActions::advance_melee_control(
      commander,
      {.aim_delta_x = input.aim_delta_x,
       .aim_delta_y = input.aim_delta_y,
       .view_pitch_degrees = input.view_pitch,
       .move_right_axis = input.move_right_axis,
       .move_forward_axis = input.move_forward_axis,
       .held_duration = m_primary_held_duration,
       .primary_held = input.primary_held,
       .guard_held = input.guard_held,
       .delta_time = input.dt});
}

auto CommanderStrike::take_impact(Engine::Core::Entity& commander) -> float {
  auto* action = commander.get_component<Engine::Core::RpgCommanderActionComponent>();
  if (action == nullptr || action->pending_impact_speed <= 0.0F) {
    return 0.0F;
  }
  // An avoided swing reserves a body slot too. Only physical contact
  // deposits an impulse, consumed exactly once, even on a multi-hit sweep.
  float const speed = std::exchange(action->pending_impact_speed, 0.0F);
  return hit_role_boost(*action) *
         std::clamp(
             speed / Game::Systems::Combat::k_reference_weapon_speed, 0.35F, 1.8F);
}

} // namespace Game::Commander
