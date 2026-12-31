#include "render/creature/humanoid/animation/animation_inputs.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "animation/action_manifest.h"
#include "animation/attack_pose_manifest.h"
#include "animation/pose_curve.h"
#include "animation/state_manifest.h"
#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/core/world.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/rpg_combat_system/rpg_bow_aim.h"
#include "render/creature/combat_animation_diagnostics.h"
#include "render/creature/humanoid/humanoid_animation_state.h"
#include "render/creature/humanoid/humanoid_constants.h"
#include "render/creature/humanoid/rider_seat.h"
#include "render/creature/movement_animation.h"
#include "render/frame/draw_context.h"
#include "render/profiling/frame_profile.h"

namespace Render::GL {

namespace {

void reset_humanoid_locomotion_state(
    Render::Creature::HumanoidAnimationStateComponent& state) {
  state.locomotion = {};
}

void reset_humanoid_animation_state(
    Render::Creature::HumanoidAnimationStateComponent& state) {
  state.idle_duration = 0.0F;
  state.ambient_idle = {};
  state.last_sample_time = 0.0F;
  state.initialized = false;
  state.guard_pose_progress = 0.0F;
  state.hold_pose_progress = 0.0F;
  state.shell_pose_progress = 0.0F;
  state.combat_visual = {};
  reset_humanoid_locomotion_state(state);
}

[[nodiscard]] constexpr auto motion_presentation_to_animation_state(
    Engine::Core::MotionPresentationState state) noexcept
    -> Render::Creature::MovementAnimationState {
  switch (state) {
  case Engine::Core::MotionPresentationState::Run:
    return Render::Creature::MovementAnimationState::Run;
  case Engine::Core::MotionPresentationState::Walk:
  case Engine::Core::MotionPresentationState::ForcedDisplacement:
    return Render::Creature::MovementAnimationState::Walk;
  case Engine::Core::MotionPresentationState::Turning:
  case Engine::Core::MotionPresentationState::Yielding:
  case Engine::Core::MotionPresentationState::Recovering:
  case Engine::Core::MotionPresentationState::Idle:
    return Render::Creature::MovementAnimationState::Idle;
  }
  return Render::Creature::MovementAnimationState::Idle;
}

[[nodiscard]] auto synthesize_visual_movement_from_inputs(
    const DrawContext&, const AnimationInputs& anim) -> VisualMovementState {
  VisualMovementState state{};
  state.is_authoritative = true;
  state.movement_state = anim.movement_state;

  state.locomotion_direction = QVector3D(0.0F, 0.0F, 1.0F);
  state.has_navigation_intent =
      Render::Creature::is_moving_animation(state.movement_state);

  if (!Render::Creature::is_moving_animation(state.movement_state)) {
    return state;
  }

  state.speed_hint = Render::Creature::is_running_animation(state.movement_state)
                         ? k_reference_run_speed
                         : k_reference_walk_speed;

  return state;
}

[[nodiscard]] auto visual_movement_from_motion_snapshot(
    const DrawContext&,
    const Engine::Core::MotionPresentationComponent& motion) -> VisualMovementState {
  VisualMovementState state{};
  state.is_authoritative = true;
  state.has_velocity = motion.has_velocity;
  state.has_navigation_intent = motion.has_navigation_intent;
  state.has_chase_intent = motion.has_chase_intent;
  state.forced_displacement =
      motion.source == Engine::Core::MotionPresentationSource::ForcedDisplacement;
  state.facing_independent_of_travel =
      motion.source == Engine::Core::MotionPresentationSource::DirectControl;
  state.attack_target_in_range = motion.attack_target_in_range;
  state.movement_state = motion_presentation_to_animation_state(motion.state);
  state.has_movement_target = motion.has_movement_target;
  state.movement_target =
      motion.has_movement_target
          ? QVector3D(motion.movement_target_x, 0.0F, motion.movement_target_z)
          : QVector3D(0.0F, 0.0F, 0.0F);
  state.locomotion_direction = QVector3D(motion.direction_x, 0.0F, motion.direction_z);
  if (state.locomotion_direction.lengthSquared() <= 1.0e-6F) {
    state.locomotion_direction = QVector3D(0.0F, 0.0F, 1.0F);
  } else {
    state.locomotion_direction.normalize();
  }
  state.speed_hint = motion.speed;
  if (Render::Creature::is_moving_animation(state.movement_state) &&
      state.speed_hint <= 0.0F) {
    state.speed_hint = Render::Creature::is_running_animation(state.movement_state)
                           ? k_reference_run_speed
                           : k_reference_walk_speed;
  }
  return state;
}

[[nodiscard]] auto humanoid_action_flags(const AnimationInputs& anim,
                                         bool stands_for_melee) noexcept
    -> Animation::HumanoidActionBlockInputs {
  return {
      .is_attacking = anim.is_attacking || stands_for_melee,
      .is_melee = anim.is_melee || stands_for_melee,
      .preserves_hold_pose = anim.hold_attack_preserves_pose && !stands_for_melee,
      .is_hit_reacting = anim.is_hit_reacting,
      .is_constructing = anim.is_constructing,
      .is_healing = anim.is_healing,
      .is_dying = anim.is_dying,
      .is_dead = anim.is_dead,
  };
}

[[nodiscard]] auto resolve_stance_targets(
    const Engine::Core::CreaturePresentationComponent& presentation,
    const Render::Creature::HumanoidAnimationStateComponent* humanoid_state,
    const AnimationInputs& anim,
    bool stands_for_melee) noexcept -> Animation::HumanoidStanceTargets {
  return Animation::resolve_humanoid_stance_targets({
      .hold_requested = presentation.hold_requested,
      .hold_exit_requested = presentation.hold_exit_requested,
      .raw_guard_requested = presentation.guard_requested,
      .defensive_layout_locked = presentation.defensive_layout_locked,
      .defensive_layout_amount = presentation.defensive_layout_amount,
      .hold_entry_progress = presentation.hold_entry_progress,
      .hold_exit_progress = presentation.hold_exit_progress,
      .previous_hold_pose_progress =
          humanoid_state != nullptr ? humanoid_state->hold_pose_progress : 0.0F,
      .action = humanoid_action_flags(anim, stands_for_melee),
  });
}

void apply_presentation_sample(
    AnimationInputs& anim,
    const Engine::Core::CreaturePresentationComponent& presentation) noexcept {
  anim.is_attacking = presentation.is_attacking;
  anim.is_melee = presentation.is_melee;
  anim.is_in_melee_lock = presentation.is_in_melee_lock;
  anim.in_direct_fight = presentation.in_direct_fight;
  anim.visual_movement.facing_independent_of_travel |= presentation.in_direct_fight;
  anim.combat_phase = presentation.combat_phase;
  anim.combat_phase_progress = presentation.combat_phase_progress;
  anim.melee_intent = presentation.melee_intent;
  anim.melee_intent_valid = presentation.melee_intent_valid;
  anim.melee_rest = {presentation.melee_rest_x, presentation.melee_rest_y};
  anim.melee_rest_valid = presentation.melee_rest_valid;
  anim.attack_family = presentation.attack_family;
  anim.attack_variant = presentation.attack_variant;
  anim.finisher_attack = presentation.finisher_attack;
  anim.attack_offset = presentation.attack_offset;
  anim.has_attack_offset = presentation.has_attack_offset;
  anim.is_casting = presentation.is_casting;
  switch (presentation.cast) {
  case Engine::Core::CreatureCastPresentation::Fireball:
    anim.cast_kind = CastVisualKind::Fireball;
    break;
  case Engine::Core::CreatureCastPresentation::Thunderbolt:
    anim.cast_kind = CastVisualKind::Thunderbolt;
    break;
  case Engine::Core::CreatureCastPresentation::None:
    anim.cast_kind = CastVisualKind::None;
    break;
  }
  anim.is_hit_reacting = presentation.is_hit_reacting;
  anim.hit_reaction_intensity = presentation.hit_reaction_intensity;
  anim.hit_reaction_progress = presentation.hit_reaction_progress;
  anim.hit_reaction_kind = presentation.hit_reaction_kind;
  anim.hit_recoil_x = presentation.hit_recoil_x;
  anim.hit_recoil_z = presentation.hit_recoil_z;
  anim.hit_twist = presentation.hit_twist;
  anim.gesture_bow = presentation.gesture_bow;
  anim.attack_from_melee_lock = presentation.attack_from_melee_lock;
  anim.attack_exchange_outcome = presentation.authored_action_exchange_outcome;
  anim.authored_action_turned_at = presentation.authored_action_turned_at;
  anim.is_healing = presentation.is_healing;
  anim.healing_target_dx = presentation.healing_target_dx;
  anim.healing_target_dz = presentation.healing_target_dz;
  anim.is_constructing = presentation.is_constructing;
  anim.construction_progress = presentation.construction_progress;
  anim.construction_job = presentation.construction_job;
  anim.is_dying = presentation.is_dying;
  anim.is_dead = presentation.is_dead;
  anim.death_progress = presentation.death_progress;
  anim.death_variant = presentation.death_variant;
  anim.death_sink_progress = presentation.death_sink_progress;
}

namespace Actions = Game::Systems::CombatActions;

// In an army exchange, damage is dealt at ActiveStart and the next blow
// may start as soon as the trace closes. Lead with the body, accelerate
// the weapon into contact, then get it back to guard within that short beat.
// Longer beats leave room for the wrist and shoulders to settle.
[[nodiscard]] auto army_swing_phase(const Actions::CombatActionTiming& timing,
                                    Animation::CombatAttackFamily family,
                                    float time) noexcept -> float {
  float const hit = timing.active;
  float const end = timing.strike_end;
  float const follow = end - hit;
  if (hit <= 0.0F || follow <= 0.0F || end >= 1.0F) {
    return time;
  }
  float const contact = Animation::weapon_contact_phase(family);
  struct Key {
    float phase;
    float pose;
  };
  std::array const keys{
      Key{0.0F, 0.0F},
      Key{hit * 0.46F, 0.20F},
      Key{hit * 0.73F, 0.31F},
      Key{hit, contact},
      Key{hit + follow * 0.24F, 0.57F},
      Key{hit + follow * 0.54F, 0.69F},
      Key{end, 0.92F},
      Key{std::lerp(end, 1.0F, 0.34F), 0.985F},
      Key{1.0F, 1.0F},
  };
  return Animation::sample_pose_channel(
      keys, time, [](const Key& key) { return key.pose; });
}

[[nodiscard]] auto bow_draw_phase(const Actions::CombatActionDefinition& action,
                                  float time) noexcept -> float {
  // The string reaches its anchor halfway through the bow clip.
  constexpr float k_anchor = Animation::k_bow_anchor_phase;
  float const release = Actions::action_event_normalized_time(
      action, Actions::CombatActionEventType::ProjectileRelease, k_anchor);
  if (release <= 0.0F || release >= 1.0F) {
    return time;
  }
  return time <= release
             ? k_anchor * time / release
             : std::lerp(k_anchor, 1.0F, (time - release) / (1.0F - release));
}

// On his way over, up or through the air a move has his whole body, unless he
// strikes or is struck in it. Out of a landing he simply walks on.
void apply_traversal(
    AnimationInputs& anim,
    const Engine::Core::CreaturePresentationComponent& presentation) noexcept {
  using Animation::TraversalMove;
  auto const move = presentation.traversal;
  bool const landing = move == TraversalMove::Land;
  anim.off_his_feet = move != TraversalMove::None && !landing;
  anim.weapons_slung = presentation.weapons_slung;
  bool const walks_on =
      landing && Render::Creature::is_moving_animation(anim.movement_state);
  if (walks_on || anim.has_body_clip() || anim.is_attacking || anim.is_hit_reacting) {
    return;
  }
  anim.body_clip = Animation::humanoid_traversal_clip(move);
  anim.body_clip_phase = presentation.traversal_phase;
}

void apply_authored_action_presentation(
    AnimationInputs& anim,
    const Engine::Core::CreaturePresentationComponent& presentation,
    const Engine::Core::RpgCommanderAimComponent* aim) noexcept {
  using Id = Actions::CombatActionId;
  auto const id = static_cast<Id>(presentation.authored_action_id);
  if (id == Id::None) {
    return;
  }
  auto const* action = Actions::find_combat_action_definition(id);
  if (action == nullptr) {
    return;
  }

  // A traced weapon uses the exact clip and clock used by collision.
  // Army gestures keep their equipment, hold stance and mounted variants.
  bool const traced = presentation.fpv_controlled || action->commander_only ||
                      (action->melee_weapon() && Actions::is_commander_signature(id)) ||
                      presentation.authored_action_seen_from_the_ground;
  if (traced && action->weapon_family == Actions::WeaponFamily::Sword) {
    anim.has_sword_attack_animation = true;
    anim.sword_attack_animation = action->sword_clip;
  }
  // The strike can be published before its timer starts. Select the correct
  // weapon clip immediately, but leave the current combat phase intact.
  if (!presentation.authored_action_running && anim.is_attacking) {
    return;
  }

  float const time = std::clamp(presentation.authored_action_phase, 0.0F, 1.0F);
  auto const timing = Actions::action_timing(*action);
  auto const phase = timing.phase_at(time);
  anim.combat_phase = phase.state;
  anim.combat_phase_progress = phase.progress(time);
  anim.is_attacking = presentation.authored_action_running;
  anim.is_melee = action->weapon_family != Actions::WeaponFamily::Bow;
  anim.attack_family = action->attack_family;
  anim.finisher_attack = id == Id::RpgSwordFinisher;
  anim.authored_action_phase = time;

  if (!traced && anim.is_attacking && Actions::is_army_weapon_action(id)) {
    anim.has_authored_action_phase = true;
    anim.authored_action_phase = army_swing_phase(timing, action->attack_family, time);
    return;
  }

  anim.has_authored_action_phase =
      traced &&
      (anim.is_attacking || presentation.combat_phase != CombatAnimPhase::Idle);
  if (action->weapon_family == Actions::WeaponFamily::Bow && anim.is_attacking) {
    anim.has_authored_action_phase = true;
    anim.authored_action_phase = bow_draw_phase(*action, time);
    if (id == Id::RpgBowShot && aim != nullptr && aim->shot_power > 0.0F &&
        anim.authored_action_phase >= Animation::k_bow_anchor_phase) {
      // The second half of the clip retraces the draw. Join it at the
      // same arm extension, leaving a small follow-through even on a tap.
      float const draw = std::clamp(aim->draw_progress, 0.20F, 1.0F);
      anim.authored_action_phase = std::lerp(1.0F, anim.authored_action_phase, draw);
    }
  }
  anim.authored_action_clip =
      traced ? Actions::drawn_clip(*action) : action->authored_clip_id;
  anim.has_authored_action_clip =
      anim.authored_action_clip != Animation::k_unmapped_clip;
}

void apply_persistent_stance(
    const DrawContext& ctx,
    Render::Creature::HumanoidAnimationStateComponent* humanoid_state,
    const Animation::HumanoidStanceTargets& stance,
    const Engine::Core::CreaturePresentationComponent& presentation,
    AnimationInputs& anim) {
  anim.is_commander = presentation.has_commander;
  anim.is_in_hold_mode = stance.hold;
  anim.is_exiting_hold = stance.exiting_hold;
  anim.hold_entry_progress = stance.hold_entry_progress;
  anim.hold_exit_progress = stance.hold_exit_progress;

  bool const has_guard_pose =
      stance.guard || stance.shell > 0.0F ||
      (humanoid_state != nullptr && (humanoid_state->guard_pose_progress > 1.0e-4F ||
                                     humanoid_state->shell_pose_progress > 1.0e-4F));
  bool const is_active =
      Render::Creature::is_moving_animation(anim.movement_state) || anim.is_attacking ||
      anim.is_constructing || anim.is_healing || anim.is_hit_reacting ||
      anim.is_dying || anim.is_dead || anim.is_in_hold_mode || anim.is_exiting_hold ||
      anim.keeps_weapon_ready() || has_guard_pose || anim.is_casting ||
      anim.is_routing || anim.is_carrying_load || anim.has_body_clip() ||
      presentation.formation_guard_active ||
      presentation.activity.kind != Game::Systems::ActivityKind::Idle;

  if (humanoid_state == nullptr) {
    anim.is_guarding = stance.guard;
    anim.is_exiting_guard = false;
    anim.guard_pose_progress = stance.guard ? 1.0F : 0.0F;
    anim.defensive_layout_amount = stance.shell;
    anim.idle_duration = 0.0F;
    return;
  }

  bool const should_persist = should_persist_animation_state(ctx);
  bool previous_initialized = humanoid_state->initialized;
  float previous_sample_time = humanoid_state->last_sample_time;
  float previous_idle_duration = humanoid_state->idle_duration;
  float previous_guard_pose_progress = humanoid_state->guard_pose_progress;
  float previous_hold_pose_progress = humanoid_state->hold_pose_progress;
  float const previous_shell_pose_progress = humanoid_state->shell_pose_progress;
  if (previous_initialized && anim.time < previous_sample_time) {
    if (should_persist) {

      auto const carried_locomotion = humanoid_state->locomotion;
      reset_humanoid_animation_state(*humanoid_state);
      humanoid_state->locomotion = carried_locomotion;
      previous_initialized = false;
      previous_sample_time = 0.0F;
      previous_idle_duration = 0.0F;
      previous_guard_pose_progress = 0.0F;
      previous_hold_pose_progress = 0.0F;
    } else {
      previous_sample_time = anim.time;
    }
  }

  // A rank closes its wall at its own pace. The arm of a man who fights for himself is
  // up as soon as he wants it, and one pose passes into the next as it always does.
  bool const at_his_word = presentation.has_commander;
  auto const persistent_stance = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = anim.time,
      .previous_initialized = previous_initialized,
      .previous_sample_time = previous_sample_time,
      .previous_idle_duration = previous_idle_duration,
      .previous_guard_pose_progress = previous_guard_pose_progress,
      .previous_hold_pose_progress = previous_hold_pose_progress,
      .previous_shell_pose_progress = previous_shell_pose_progress,
      .is_active = is_active,
      .stance = stance,
      .guard_enter_duration =
          at_his_word ? 0.0F : Engine::Core::Defaults::k_guard_enter_duration,
      .guard_exit_duration =
          at_his_word ? 0.0F : Engine::Core::Defaults::k_guard_exit_duration,
      .shell_raise_duration = Engine::Core::Defaults::k_shell_raise_duration,
      .shell_lower_duration = Engine::Core::Defaults::k_shell_lower_duration,
      .hold_enter_duration = presentation.hold_enter_duration,
      .hold_exit_duration = presentation.hold_exit_duration,
  });

  if (should_persist) {
    humanoid_state->initialized = persistent_stance.initialized;
    humanoid_state->last_sample_time = persistent_stance.last_sample_time;
    humanoid_state->idle_duration = persistent_stance.idle_duration;
    humanoid_state->guard_pose_progress = persistent_stance.guard_pose_progress;
    humanoid_state->hold_pose_progress = persistent_stance.hold_pose_progress;
    humanoid_state->shell_pose_progress = persistent_stance.shell_pose_progress;
  }

  anim.is_guarding = persistent_stance.is_guarding;
  anim.is_exiting_guard = persistent_stance.is_exiting_guard;
  anim.guard_pose_progress = persistent_stance.guard_pose_progress;
  anim.defensive_layout_amount = persistent_stance.shell_pose_progress;
  anim.is_in_hold_mode = persistent_stance.is_in_hold_mode;
  anim.is_exiting_hold = persistent_stance.is_exiting_hold;
  anim.hold_entry_progress = persistent_stance.hold_entry_progress;
  anim.hold_exit_progress = persistent_stance.hold_exit_progress;
  anim.idle_duration = persistent_stance.idle_duration;
}

} // namespace

auto resolve_visual_movement_state(const DrawContext& ctx) -> VisualMovementState {
  VisualMovementState state{};
  state.is_authoritative = true;
  if (ctx.entity == nullptr) {
    return state;
  }

  if (auto* motion =
          ctx.entity->get_component<Engine::Core::MotionPresentationComponent>();
      motion != nullptr) {
    return visual_movement_from_motion_snapshot(ctx, *motion);
  }

  state.locomotion_direction = QVector3D(0.0F, 0.0F, 1.0F);
  return state;
}

auto visual_movement_for_animation_inputs(
    const DrawContext& ctx, const AnimationInputs& anim) -> VisualMovementState {
  if (anim.visual_movement.is_authoritative) {
    return anim.visual_movement;
  }
  return synthesize_visual_movement_from_inputs(ctx, anim);
}

auto approximate_attack_phase(const AnimationInputs& anim) noexcept -> float {
  if (anim.has_authored_action_phase) {
    return anim.authored_action_phase;
  }
  return Animation::approximate_humanoid_attack_phase({
      .is_attacking = anim.is_attacking,
      .combat_phase = anim.combat_phase,
      .combat_phase_progress = anim.combat_phase_progress,
      .finisher_attack = anim.finisher_attack,
      .sample_time = anim.time,
      .attack_offset = anim.attack_offset,
      .has_attack_offset = anim.has_attack_offset,
  });
}

auto sample_anim_state(const DrawContext& ctx) -> AnimationInputs {
  auto& profile = Render::Profiling::global_profile();
  Render::Profiling::AccumulatorScope const scope(
      ctx.template_prewarm ? nullptr : &profile.animation_input_sampling_us);

  auto finalize_sample = [&](const AnimationInputs& sampled_anim) {
    if (!ctx.template_prewarm && ctx.entity != nullptr) {
      Render::Profiling::UnitAnimationDebugSample debug_sample{};
      debug_sample.entity_id = ctx.entity->get_id();
      debug_sample.sample_time = sampled_anim.time;
      debug_sample.combat_phase = sampled_anim.combat_phase;
      debug_sample.combat_phase_progress = sampled_anim.combat_phase_progress;
      debug_sample.attack_phase = approximate_attack_phase(sampled_anim);
      debug_sample.attack_variant = sampled_anim.attack_variant;
      debug_sample.is_attacking = sampled_anim.is_attacking;
      debug_sample.is_in_melee_lock = sampled_anim.is_in_melee_lock;
      debug_sample.locomotion_state = sampled_anim.movement_state;
      debug_sample.attack_from_melee_lock = sampled_anim.attack_from_melee_lock;
      if (auto const* presentation =
              ctx.entity->get_component<Engine::Core::CreaturePresentationComponent>();
          presentation != nullptr && presentation->snapshot_valid) {
        debug_sample.attack_target_id = presentation->target_id;
        debug_sample.attack_from_combat_state = presentation->attack_from_combat_state;
      }
      Render::Profiling::CombatAnimationDiagnostics::instance().record_unit_sample(
          debug_sample);
    }
    return sampled_anim;
  };

  if (ctx.animation_override != nullptr) {
    AnimationInputs anim = *ctx.animation_override;
    anim.visual_movement = visual_movement_for_animation_inputs(ctx, anim);
    anim.movement_state = anim.visual_movement.movement_state;
    return finalize_sample(anim);
  }
  AnimationInputs anim{};
  anim.time = ctx.animation_time;
  if (ctx.entity == nullptr) {
    anim.visual_movement = visual_movement_for_animation_inputs(ctx, anim);
    anim.movement_state = anim.visual_movement.movement_state;
    return finalize_sample(anim);
  }

  if (const auto* carry =
          ctx.entity->get_component<Engine::Core::ResourceCarryComponent>();
      carry != nullptr && !carry->empty()) {
    anim.is_carrying_load = true;
  }

  bool fights_standing_in_melee = false;
  if (auto const* unit = ctx.entity->get_component<Engine::Core::UnitComponent>();
      unit != nullptr) {
    anim.hold_attack_preserves_pose =
        unit->spawn_type == Game::Units::SpawnType::Spearman ||
        unit->spawn_type == Game::Units::SpawnType::Archer;
    fights_standing_in_melee = unit->spawn_type == Game::Units::SpawnType::Archer;
  }

  if (auto const* morale = ctx.entity->get_component<Engine::Core::MoraleComponent>();
      morale != nullptr) {
    anim.is_routing = morale->routing;
  }

  auto* humanoid_state = Engine::Core::get_or_add_component<
      Render::Creature::HumanoidAnimationStateComponent>(ctx.entity);
  auto* presentation =
      ctx.entity->get_component<Engine::Core::CreaturePresentationComponent>();
  if (ctx.world == nullptr || presentation == nullptr ||
      !presentation->snapshot_valid) {

    presentation = Engine::Core::publish_creature_presentation(ctx.entity, ctx.world);
  }
  anim.visual_movement = resolve_visual_movement_state(ctx);
  anim.movement_state = anim.visual_movement.movement_state;
  if (presentation == nullptr || !presentation->snapshot_valid) {
    return finalize_sample(anim);
  }
  apply_presentation_sample(anim, *presentation);
  // An enemy can enter melee range while an arrow is still on the string.
  // Keep the planted knee until the archer actually changes weapons.
  bool const stands_for_melee =
      fights_standing_in_melee &&
      (anim.is_attacking ? anim.is_melee : anim.is_in_melee_lock);
  if (stands_for_melee) {
    anim.hold_attack_preserves_pose = false;
  }
  if (anim.hold_attack_preserves_pose && presentation->hold_requested) {
    anim.is_hit_reacting = false;
    anim.hit_reaction_intensity = 0.0F;
    anim.hit_recoil_x = 0.0F;
    anim.hit_recoil_z = 0.0F;
    anim.hit_twist = 0.0F;
  }

  if (anim.is_dying || anim.is_dead) {
    if (humanoid_state != nullptr && should_persist_animation_state(ctx)) {
      reset_humanoid_animation_state(*humanoid_state);
    }
    anim.movement_state = Render::Creature::MovementAnimationState::Idle;
    return finalize_sample(anim);
  }

  if (presentation->showcase_active) {
    anim.body_clip = Animation::humanoid_showcase_clip(presentation->showcase_move);
    anim.body_clip_phase = std::clamp(presentation->showcase_phase, 0.0F, 1.0F);
  }
  anim.mouth_open = presentation->mouth_open;

  auto const* registry = ctx.entity->registry();
  auto const* aim = presentation->fpv_controlled && registry != nullptr
                        ? registry->try_get<Engine::Core::RpgCommanderAimComponent>(
                              ctx.entity->get_id())
                        : nullptr;
  if (aim != nullptr) {
    anim.bow_pitch_degrees = Game::Systems::RpgCombat::bow_pitch_degrees(*aim);
  }
  apply_authored_action_presentation(anim, *presentation, aim);
  apply_traversal(anim, *presentation);
  if (auto const* seat = Render::Creature::rider_seat_of(ctx.entity);
      seat != nullptr && seat->astride) {
    anim.astride = true;
    anim.off_his_feet = true;
  }
  anim.simulation_owns_root_motion = presentation->fpv_controlled;

  auto const stance =
      resolve_stance_targets(*presentation, humanoid_state, anim, stands_for_melee);
  apply_persistent_stance(ctx, humanoid_state, stance, *presentation, anim);
  return finalize_sample(anim);
}

} // namespace Render::GL

namespace Render::Creature::Pipeline {

auto resolve_humanoid_animation_state(const Render::GL::DrawContext& ctx)
    -> PreparedAnimationState {
  PreparedAnimationState state;
  state.used_override = (ctx.animation_override != nullptr);
  state.inputs = Render::GL::sample_anim_state(ctx);
  return state;
}

auto resolve_elephant_animation_state(const Render::GL::DrawContext& ctx)
    -> PreparedAnimationState {
  return resolve_humanoid_animation_state(ctx);
}

} // namespace Render::Creature::Pipeline
