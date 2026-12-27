#include "rpg_bow_draw.h"

#include <algorithm>
#include <cmath>

#include "../combat_actions/combat_action_definition.h"

namespace Game::Systems::RpgCombat {

namespace {

using Aim = Engine::Core::RpgCommanderAimComponent;

constexpr float k_gate_margin_seconds = 0.001F;

[[nodiscard]] auto release_gate_seconds(
    const Engine::Core::RpgCommanderActionComponent& action,
    const Game::Systems::CombatActions::CombatActionDefinition& definition) -> float {
  float const duration = action.action_duration > 0.0F ? action.action_duration
                                                       : definition.duration_seconds;
  float const normalized = Game::Systems::CombatActions::action_event_normalized_time(
      definition,
      Game::Systems::CombatActions::CombatActionEventType::ProjectileRelease,
      0.46F);
  return std::max(0.01F, duration * normalized);
}

[[nodiscard]] auto fatigue_fraction(float full_draw_hold) -> float {
  if (full_draw_hold <= Aim::k_steady_hold_seconds) {
    return 0.0F;
  }
  float const span =
      std::max(0.01F, Aim::k_max_hold_seconds - Aim::k_steady_hold_seconds);
  return std::clamp((full_draw_hold - Aim::k_steady_hold_seconds) / span, 0.0F, 1.0F);
}

[[nodiscard]] auto shot_power_for(const Aim& aim) -> float {
  float const drawn =
      Aim::k_min_shot_power +
      ((1.0F - Aim::k_min_shot_power) * std::clamp(aim.draw_progress, 0.0F, 1.0F));
  float const tired = 1.0F - ((1.0F - Aim::k_exhausted_shot_power) *
                              fatigue_fraction(aim.full_draw_hold));
  return std::clamp(drawn * tired, 0.0F, 1.0F);
}

} // namespace

void clear_bow_draw(Engine::Core::RpgCommanderAimComponent& aim) {
  aim.draw_stage = Engine::Core::BowDrawStage::None;
  aim.draw_progress = 0.0F;
  aim.full_draw_hold = 0.0F;
  aim.shot_power = 0.0F;
  aim.draw_setbacks = 0;
}

auto unsettle_bow_draw(Aim& aim,
                       Engine::Core::RpgCommanderActionComponent& action,
                       bool heavy_blow) -> bool {
  constexpr float k_draw_kept_after_light_blow = 0.45F;
  // Twice per draw at most: a company hacking at him would otherwise keep a
  // bowman drawing for ever, and he would never loose a shot in his life.
  constexpr std::uint8_t k_setbacks_per_draw = 2;
  bool const drawing = aim.draw_stage == Engine::Core::BowDrawStage::Drawing ||
                       aim.draw_stage == Engine::Core::BowDrawStage::FullDraw;
  if (aim.stance != Engine::Core::FpvWeaponStance::Bow || !drawing ||
      !action.action_running || aim.draw_setbacks >= k_setbacks_per_draw) {
    return false;
  }
  ++aim.draw_setbacks;
  float const kept = heavy_blow ? 0.0F : k_draw_kept_after_light_blow;
  action.action_elapsed_time *= kept;
  aim.draw_progress *= kept;
  aim.full_draw_hold = 0.0F;
  aim.draw_stage = Engine::Core::BowDrawStage::Drawing;
  return true;
}

auto aim_spread_degrees(const Aim& aim, float stamina_ratio) -> float {
  constexpr float k_planted_spread = 0.28F;
  constexpr float k_undrawn_penalty = 3.6F;
  constexpr float k_walk_penalty = 1.3F;
  constexpr float k_run_penalty = 2.0F;
  constexpr float k_fatigue_penalty = 3.2F;
  constexpr float k_winded_penalty = 1.2F;

  // After the loose the reticle previews the next arrow. The previous
  // draw length is still needed for the arm's follow-through.
  bool const recovering =
      aim.draw_stage == Engine::Core::BowDrawStage::None && aim.shot_power > 0.0F;
  float const draw = recovering ? 0.0F : std::clamp(aim.draw_progress, 0.0F, 1.0F);
  float spread = k_planted_spread;
  spread += (1.0F - draw) * k_undrawn_penalty;
  spread += std::clamp(aim.move_speed / 3.0F, 0.0F, 1.0F) * k_walk_penalty;
  if (aim.running && aim.move_speed > 0.05F) {
    spread += k_run_penalty;
  }
  spread += fatigue_fraction(aim.full_draw_hold) * k_fatigue_penalty;
  spread += std::clamp((0.5F - stamina_ratio) * 2.0F, 0.0F, 1.0F) * k_winded_penalty;
  return spread;
}

auto update_bow_draw(
    Aim& aim,
    const Engine::Core::RpgCommanderActionComponent& action,
    const Game::Systems::CombatActions::CombatActionDefinition& definition,
    float stamina_ratio,
    float delta_time) -> BowDrawTick {
  BowDrawTick tick;
  delta_time = std::max(0.0F, delta_time);

  float const gate = release_gate_seconds(action, definition);
  float const hold_limit = std::max(0.0F, gate - k_gate_margin_seconds);
  float const elapsed = std::clamp(action.action_elapsed_time, 0.0F, gate);

  using Action = Game::Systems::CombatActions::CombatActionId;
  if (definition.id == Action::CommanderBowPowerShot ||
      definition.id == Action::CommanderBowEvasiveShot) {
    // These shots complete their own draw, even if primary isn't held.
    // Aim follows that draw without entering the player's hold or fatigue state.
    tick.allowed_delta = delta_time;
    tick.started_draw = elapsed == 0.0F && delta_time > 0.0F;
    tick.loosed = elapsed < gate && elapsed + delta_time >= gate;
    aim.draw_progress =
        elapsed < gate ? std::min((elapsed + delta_time) / gate, 1.0F) : 0.0F;
    aim.spread_degrees = aim_spread_degrees(aim, stamina_ratio);
    if (tick.loosed) {
      aim.shot_power = 1.0F;
      tick.shot_power = aim.shot_power;
    }
    return tick;
  }

  if (aim.relaxed_from_overhold && aim.draw_held) {
    aim.draw_stage = Engine::Core::BowDrawStage::None;
    aim.draw_progress = 0.0F;
    aim.spread_degrees = aim_spread_degrees(aim, stamina_ratio);
    return tick;
  }

  if (elapsed >= gate) {
    // Keep the release length until clear_bow_draw ends this action.
    // Power alone cannot distinguish a short draw from a tired full draw.
    aim.draw_stage = Engine::Core::BowDrawStage::None;
    aim.full_draw_hold = 0.0F;
    aim.spread_degrees = aim_spread_degrees(aim, stamina_ratio);
    tick.allowed_delta = delta_time;
    return tick;
  }

  using Stage = Engine::Core::BowDrawStage;
  bool const was_loosing = aim.draw_stage == Stage::Loosing;

  if (aim.draw_held && !was_loosing) {
    // The intent service enters Drawing before the first simulation tick.
    // A hit can also rewind the clock to zero, but that's the same arrow.
    tick.started_draw = elapsed == 0.0F && aim.draw_setbacks == 0 && delta_time > 0.0F;
    float const remaining = std::max(0.0F, hold_limit - elapsed);
    tick.allowed_delta = std::min(delta_time, remaining);
    if (delta_time >= remaining) {
      float const hold_before = aim.full_draw_hold;
      tick.reached_full_draw = aim.draw_stage != Stage::FullDraw;
      aim.draw_stage = Stage::FullDraw;
      aim.draw_progress = 1.0F;
      aim.full_draw_hold += delta_time - tick.allowed_delta;
      tick.at_full_draw = true;
      tick.started_straining = hold_before < Aim::k_steady_hold_seconds &&
                               aim.full_draw_hold >= Aim::k_steady_hold_seconds;
      if (aim.full_draw_hold >= Aim::k_max_hold_seconds) {

        aim.draw_stage = Engine::Core::BowDrawStage::None;
        aim.draw_progress = 0.0F;
        aim.full_draw_hold = 0.0F;
        aim.relaxed_from_overhold = true;
        tick.relaxed = true;
        tick.at_full_draw = false;
      }
    } else {
      aim.draw_stage = Stage::Drawing;
      aim.draw_progress = std::clamp((elapsed + tick.allowed_delta) / gate, 0.0F, 1.0F);
    }
    aim.spread_degrees = aim_spread_degrees(aim, stamina_ratio);
    return tick;
  }

  if (delta_time == 0.0F) {
    return tick;
  }
  if (!was_loosing) {
    aim.draw_progress = elapsed >= hold_limit ? 1.0F : elapsed / gate;
    aim.shot_power = shot_power_for(aim);
    aim.draw_stage = Engine::Core::BowDrawStage::Loosing;
  }

  // Cross ProjectileRelease on the button-up tick. Waiting out even a
  // shortened windup lets the camera drag a snap shot off its target.
  // Only the real frame time advances recovery.
  tick.allowed_delta = (gate - elapsed) + delta_time;
  tick.shot_power = aim.shot_power;
  tick.loosed = elapsed + tick.allowed_delta >= gate;
  aim.spread_degrees = aim_spread_degrees(aim, stamina_ratio);
  return tick;
}

} // namespace Game::Systems::RpgCombat
