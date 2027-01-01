#include "combat_action_definition.h"

#include <algorithm>

#include "combat_action_catalog.h"

namespace Game::Systems::CombatActions {
namespace {

using Action = CombatActionId;
using Intent = Engine::Core::CommanderCombatIntentType;

auto followup(Action current, Intent intent, WeaponFamily weapon) -> Action {
  const auto* action = Catalog::find(current);
  if (action == nullptr || action->weapon_family != weapon) {
    return Action::None;
  }
  switch (intent) {
  case Intent::Light:
    return action->next_light;
  case Intent::Heavy:
    return action->next_heavy;
  case Intent::Jump:
    return action->next_jump;
  default:
    return Action::None;
  }
}

struct Openers {
  Action light = Action::None;
  Action heavy = Action::None;
  Action closing = Action::None;
  Action special = Action::None;
  // Legacy fallbacks also apply when no melee weapon is equipped.
  Action aerial = Action::RpgBowShot;
  Action dive = Action::CommanderSwordDive;
};

constexpr auto openers(WeaponFamily weapon) -> Openers {
  switch (weapon) {
  case WeaponFamily::Sword:
    return {.light = Action::RpgSwordSlashLeft,
            .heavy = Action::RpgSwordOverhead,
            .closing = Action::CommanderSwordGapCloser,
            .special = Action::CommanderSwordSpin,
            .aerial = Action::CommanderSwordAirLight};
  case WeaponFamily::Spear:
    return {.light = Action::RpgSpearThrust,
            .heavy = Action::RpgSpearFinisher,
            .closing = Action::CommanderSpearGapCloser,
            .special = Action::RpgSpearSweep,
            .aerial = Action::CommanderSpearAirThrust,
            .dive = Action::CommanderSpearDive};
  case WeaponFamily::Bow:
    return {.light = Action::RpgBowShot,
            .heavy = Action::CommanderBowPowerShot,
            .closing = Action::CommanderBowPowerShot,
            .special = Action::CommanderBowEvasiveShot};
  default:
    return {};
  }
}

} // namespace

auto resolve_commander_action(CombatActionId current_action,
                              Engine::Core::CommanderCombatIntentType intent,
                              WeaponFamily weapon,
                              bool airborne,
                              bool target_outside_normal_reach) noexcept
    -> CombatActionId {
  const auto branch = followup(current_action, intent, weapon);
  if (branch != Action::None) {
    return branch;
  }
  const auto moves = openers(weapon);
  switch (intent) {
  case Intent::Light:
    return airborne ? moves.aerial : moves.light;
  case Intent::Heavy:
    if (airborne) {
      return moves.dive;
    }
    return target_outside_normal_reach ? moves.closing : moves.heavy;
  case Intent::Special:
  case Intent::WeaponSwitch:
    return moves.special;
  default:
    return moves.light;
  }
}

auto all_combat_action_definitions() -> std::span<const CombatActionDefinition> {
  return Catalog::k_definitions;
}

auto opening_blow(WeaponFamily weapon, bool commander) noexcept -> CombatActionId {
  if (commander) {
    return openers(weapon).light;
  }
  return weapon == WeaponFamily::Spear ? Action::RtsSpearThrust
                                       : Action::RtsSwordStrike;
}

auto find_combat_action_definition(CombatActionId id) -> const CombatActionDefinition* {
  return Catalog::find(id);
}

auto blow_of(const Engine::Core::RpgCommanderActionComponent* action)
    -> const CombatActionDefinition* {
  return action != nullptr ? find_combat_action_definition(
                                 static_cast<CombatActionId>(action->combat_action_id))
                           : nullptr;
}

auto running_blow(const Engine::Core::RpgCommanderActionComponent* action)
    -> const CombatActionDefinition* {
  return action != nullptr && action->action_running ? blow_of(action) : nullptr;
}

auto running_signature(const Engine::Core::RpgCommanderActionComponent* action)
    -> bool {
  auto const* blow = running_blow(action);
  return blow != nullptr && is_commander_signature(blow->id);
}

auto interruption_now(const Engine::Core::RpgCommanderActionComponent* action)
    -> MeleeInterruption {
  auto const* blow = running_blow(action);
  if (blow == nullptr) {
    return {};
  }
  auto free = melee_interruption_at(*blow, action->normalized_action_time);
  if (action->turned_aside()) {
    // Nothing more comes of it. He can cover himself, or get out of the way.
    free.accepts_guard = true;
    free.accepts_dodge = true;
    free.dodge_wait_fraction = 0.0F;
  }
  return free;
}

auto weapon_on_its_way(const Engine::Core::RpgCommanderActionComponent* action)
    -> bool {
  auto const* blow = running_blow(action);
  if (blow == nullptr) {
    return false;
  }
  auto const timing = action_timing(*blow);
  return action->normalized_action_time >= timing.strike &&
         action->normalized_action_time < timing.strike_end;
}

auto is_blow_spent(const Engine::Core::RpgCommanderActionComponent* action) -> bool {
  auto const* blow = running_blow(action);
  if (blow == nullptr || !blow->melee_weapon()) {
    return false;
  }
  auto const timing = action_timing(*blow);
  return action->normalized_action_time >= timing.strike_end &&
         action->normalized_action_time < timing.exit_safe;
}

auto drawn_clip(const CombatActionDefinition& definition) -> std::uint16_t {
  if (definition.authored_clip_id != Animation::k_unmapped_clip) {
    return definition.authored_clip_id;
  }
  switch (definition.weapon_family) {
  case WeaponFamily::Sword:
    return Animation::humanoid_sword_attack_clip(definition.sword_clip);
  case WeaponFamily::Spear:
    return Animation::k_humanoid_attack_spear_a_clip;
  case WeaponFamily::None:
  case WeaponFamily::Bow:
  case WeaponFamily::Shield:
  case WeaponFamily::Mount:
  case WeaponFamily::Body:
    break;
  }
  return Animation::k_unmapped_clip;
}

auto action_event_normalized_time(const CombatActionDefinition& definition,
                                  CombatActionEventType type,
                                  float fallback) -> float {
  for (auto const& event : definition.events) {
    if (event.type == type) {
      return event.normalized_time;
    }
  }
  return fallback;
}

auto action_timing(const CombatActionDefinition& definition) noexcept
    -> CombatActionTiming {
  float const windup = action_event_normalized_time(
      definition, CombatActionEventType::WindupStart, 0.08F);
  float const active = action_event_normalized_time(
      definition, CombatActionEventType::ActiveStart, 0.35F);
  float const strike = action_event_normalized_time(
      definition, CombatActionEventType::WeaponTraceStart, active);
  float const strike_end = action_event_normalized_time(
      definition, CombatActionEventType::WeaponTraceEnd, strike);
  float const recovery = action_event_normalized_time(
      definition, CombatActionEventType::RecoveryStart, 0.75F);
  float const exit_safe =
      action_event_normalized_time(definition, CombatActionEventType::ExitSafe, 0.92F);

  return {windup, active, strike, strike_end, recovery, exit_safe};
}

auto ActionPhaseWindow::progress(float normalized_time) const noexcept -> float {
  return std::clamp(
      (normalized_time - start) / std::max(1.0e-4F, end - start), 0.0F, 1.0F);
}

auto CombatActionTiming::window(Engine::Core::CombatAnimationState state) const noexcept
    -> ActionPhaseWindow {
  using State = Engine::Core::CombatAnimationState;
  switch (state) {
  case State::Advance:
    return {state, 0.0F, windup};
  case State::WindUp:
    return {state, windup, strike};
  case State::Strike:
    return {state, strike, strike_end};
  case State::Impact:
    return {state, strike_end, recovery};
  case State::Recover:
    return {state, recovery, exit_safe};
  case State::Reposition:
    return {state, exit_safe, 1.0F};
  case State::Idle:
    break;
  }
  return {State::Idle, 0.0F, 0.0F};
}

auto CombatActionTiming::phase_at(float normalized_time) const noexcept
    -> ActionPhaseWindow {
  using State = Engine::Core::CombatAnimationState;
  for (auto state :
       {State::Advance, State::WindUp, State::Strike, State::Impact, State::Recover}) {
    auto phase = window(state);
    if (normalized_time < phase.end) {
      // A projectile release has no swept interval. Its gesture stays in
      // the strike until recovery instead of entering a melee impact.
      if (state == State::Impact && !has_trace()) {
        phase.state = State::Strike;
      }
      return phase;
    }
  }
  return window(State::Reposition);
}

auto authored_phase_duration(const CombatActionDefinition& definition,
                             Engine::Core::CombatAnimationState state) -> float {
  if (definition.duration_seconds <= 0.0F || definition.events.empty()) {
    return 0.0F;
  }

  auto const phase = action_timing(definition).window(state);
  if (phase.state == Engine::Core::CombatAnimationState::Idle) {
    return 0.0F;
  }
  constexpr float k_min_phase_span = 0.01F;
  return std::max(phase.end - phase.start, k_min_phase_span) *
         definition.duration_seconds;
}

auto blow_weight(const CombatActionDefinition& definition) noexcept -> float {
  switch (definition.role) {
  case CommanderActionRole::Dive:
    return 2.0F;
  case CommanderActionRole::Finisher:
    return 1.7F;
  case CommanderActionRole::Special:
  case CommanderActionRole::Launcher:
    return 1.4F;
  case CommanderActionRole::GapCloser:
  case CommanderActionRole::Aerial:
    return 1.2F;
  case CommanderActionRole::Routine:
    break;
  }
  return 1.0F;
}

auto is_heavy_blow(const CombatActionDefinition& definition) noexcept -> bool {
  constexpr float k_heavy = 1.4F;
  return blow_weight(definition) >= k_heavy;
}

auto hit_stop_seconds(const CombatActionDefinition& definition) noexcept -> float {
  constexpr float k_ordinary_blow_seconds = 0.085F;
  return k_ordinary_blow_seconds * blow_weight(definition);
}

auto melee_interruption_at(const CombatActionDefinition& definition,
                           float normalized_time) noexcept -> MeleeInterruption {
  auto const timing = action_timing(definition);
  float const t = std::clamp(normalized_time, 0.0F, 1.0F);
  if (t >= timing.exit_safe) {
    return {.phase = MeleePhase::Ready};
  }

  // A held arrow can still be lowered until it actually leaves the string.
  float const commitment =
      definition.id == Action::RpgBowShot
          ? action_event_normalized_time(
                definition, CombatActionEventType::ProjectileRelease, timing.strike)
          : timing.strike;
  if (t < commitment) {
    bool const settling_into_windup = t < timing.windup;
    return {.phase = settling_into_windup ? MeleePhase::Ready : MeleePhase::Windup,
            .accepts_attack = false,
            .accepts_guard = true,
            .accepts_dodge = true,
            .redirect_authority = 1.0F};
  }

  float const recall_end =
      timing.strike + ((timing.strike_end - timing.strike) * k_melee_recall_share);
  if (t < recall_end) {

    return {.phase = MeleePhase::EarlyStrike,
            .accepts_attack = false,
            .accepts_guard = false,
            .accepts_dodge = true,
            .redirect_authority = 0.35F};
  }

  if (t < timing.strike_end) {
    return {.phase = MeleePhase::CommittedStrike,
            .accepts_attack = false,
            .accepts_guard = false,
            .accepts_dodge = false,
            .dodge_wait_fraction = timing.strike_end - t,
            .redirect_authority = 0.0F};
  }

  bool const settled = t >= timing.recovery;
  return {.phase = MeleePhase::FollowThrough,
          .accepts_attack = settled,
          .accepts_guard = settled,
          .accepts_dodge = true,
          .redirect_authority = 0.0F};
}

} // namespace Game::Systems::CombatActions
