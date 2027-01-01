#pragma once

#include <QVector3D>

#include <cstdint>

#include "animation/action_manifest.h"
#include "animation/clip_manifest.h"
#include "animation/guard_manifest.h"
#include "animation/individuality_manifest.h"
#include "animation/locomotion_manifest.h"
#include "animation/playback_manifest.h"
#include "game/core/component_combat.h"
#include "render/creature/combat_visual_state.h"
#include "render/creature/movement_state.h"

namespace Render::GL {

using AmbientIdleType = Animation::HumanoidAmbientIdle;

[[nodiscard]] inline auto
ambient_idle_clip_variant(AmbientIdleType t) noexcept -> std::uint8_t {
  return Animation::humanoid_ambient_idle_clip_variant(t);
}

using CastVisualKind = Animation::CastVisualKind;

using CombatAnimPhase = Engine::Core::CombatAnimationState;

using ConstructionRole = Animation::HumanoidConstructionRole;

using ShieldFormationPose = Animation::ShieldFormationPose;

struct VisualMovementState {
  bool is_authoritative{false};
  Render::Creature::MovementAnimationState movement_state{
      Render::Creature::MovementAnimationState::Idle};
  bool has_velocity{false};
  bool has_navigation_intent{false};
  bool has_chase_intent{false};
  bool forced_displacement{false};

  bool measured_from_ground{false};

  bool facing_independent_of_travel{false};
  bool attack_target_in_range{false};
  bool has_movement_target{false};
  QVector3D locomotion_direction{0.0F, 0.0F, 1.0F};
  QVector3D movement_target{0.0F, 0.0F, 0.0F};
  float speed_hint{0.0F};
};

struct AnimationInputs {
  float time{0.0F};
  Render::Creature::MovementAnimationState movement_state{
      Render::Creature::MovementAnimationState::Idle};
  VisualMovementState visual_movement{};

  float action_link_weight{0.0F};
  bool is_mounted{false};
  bool is_attacking{false};
  bool is_melee{false};
  bool is_in_hold_mode{false};

  bool hold_attack_preserves_pose{false};
  bool is_exiting_hold{false};
  float hold_exit_progress{0.0F};
  float hold_entry_progress{0.0F};
  CombatAnimPhase combat_phase{CombatAnimPhase::Idle};
  float combat_phase_progress{0.0F};

  Animation::MeleeIntent melee_intent{};
  bool melee_intent_valid{false};
  Animation::MeleeRestDirection melee_rest{};
  bool melee_rest_valid{false};
  Engine::Core::CombatAttackFamily attack_family{
      Engine::Core::CombatAttackFamily::None};
  std::uint8_t attack_variant{0};
  bool has_sword_attack_animation{false};
  Animation::SwordAttackAnimation sword_attack_animation{
      Animation::SwordAttackAnimation::InfantrySlashA};
  // A clip that has the whole body, whatever his legs would do by themselves: a
  // showcase routine, or a commander on his way over, up or through the air.
  std::uint16_t body_clip{Animation::k_unmapped_clip};
  float body_clip_phase{0.0F};
  // How far he opens his mouth with the word he is saying, from 0 to 1.
  float mouth_open{0.0F};
  // No ground under his feet to walk on, even while he strikes.
  bool off_his_feet{false};
  // A saddle has his hips and his legs. The rest of him is as free as on foot.
  bool astride{false};
  bool weapons_slung{false};
  bool has_authored_action_clip{false};
  std::uint16_t authored_action_clip{Animation::k_unmapped_clip};
  float authored_action_phase{0.0F};
  bool has_authored_action_phase{false};
  // Where in it a shield or a blade threw the weapon back. Nought: nothing did.
  float authored_action_turned_at{0.0F};
  bool simulation_owns_root_motion{false};
  // How far up a commander aims his bow. His whole upper body leans with it.
  float bow_pitch_degrees{0.0F};

  [[nodiscard]] auto has_body_clip() const noexcept -> bool {
    return body_clip != Animation::k_unmapped_clip;
  }

  // The simulation runs this body's blow on the action's own clock and traces
  // it from the action's clip. The root, pelvis and upper body stay on
  // that path even when a stride drives the joints below the pelvis.
  [[nodiscard]] auto action_owns_the_body() const noexcept -> bool {
    return is_attacking && has_authored_action_phase && has_authored_action_clip;
  }

  // The simulation supplies this soldier's beat. The equipment and stance
  // still choose the motion that plays over the feet.
  [[nodiscard]] auto timed_melee_gesture() const noexcept -> bool {
    return is_attacking && is_melee && has_authored_action_phase &&
           !has_authored_action_clip;
  }

  // Between blows his weapon stays up.
  [[nodiscard]] auto keeps_weapon_ready() const noexcept -> bool {
    return is_in_melee_lock || in_direct_fight;
  }
  bool finisher_attack{false};
  float attack_offset{0.0F};
  bool has_attack_offset{false};
  bool is_in_melee_lock{false};
  bool in_direct_fight{false};
  bool attack_from_melee_lock{false};
  Animation::MeleeExchangeOutcome attack_exchange_outcome{
      Animation::MeleeExchangeOutcome::Clean};
  bool is_casting{false};
  CastVisualKind cast_kind{CastVisualKind::None};
  bool is_hit_reacting{false};
  float hit_reaction_intensity{0.0F};
  float hit_reaction_progress{0.0F};
  Engine::Core::HitReactionKind hit_reaction_kind{
      Engine::Core::HitReactionKind::Flinch};

  float hit_recoil_x{0.0F};
  float hit_recoil_z{0.0F};
  float hit_twist{0.0F};
  // Degrees his trunk goes forward over his hips of his own will.
  float gesture_bow{0.0F};
  bool is_healing{false};
  bool is_routing{false};

  bool is_wading{false};
  float wade_amount{0.0F};
  float healing_target_dx{0.0F};
  float healing_target_dz{0.0F};
  bool is_constructing{false};
  bool is_carrying_load{false};
  float construction_progress{0.0F};
  std::uint8_t construction_job{0};
  bool is_dying{false};
  bool is_dead{false};
  float death_progress{0.0F};
  std::uint8_t death_variant{0};
  float death_sink_progress{0.0F};
  float idle_duration{0.0F};
  bool is_guarding{false};
  // He fights for himself and not as one of a rank.
  bool is_commander{false};
  // How far this body has raised its place in the unit's defensive shell, from
  // 0 to 1. A formed shell is 1; it rises and falls rank by rank.
  float defensive_layout_amount{0.0F};
  bool is_exiting_guard{false};
  float guard_pose_progress{0.0F};
  ShieldFormationPose shield_formation_pose{ShieldFormationPose::None};
  Render::Creature::CombatVisualResolvedState combat_visual{};
};

inline auto hold_transition_amount(const AnimationInputs& inputs) -> float {
  return Animation::humanoid_hold_transition_amount({
      .is_in_hold_mode = inputs.is_in_hold_mode,
      .is_exiting_hold = inputs.is_exiting_hold,
      .hold_entry_progress = inputs.hold_entry_progress,
      .hold_exit_progress = inputs.hold_exit_progress,
  });
}

// A body belongs to its unit's defensive shell from the moment its shield starts
// up until it is back down. Nothing else may claim its stance in between.
inline auto in_defensive_shell(const AnimationInputs& inputs) -> bool {
  return inputs.defensive_layout_amount > 0.0F;
}

// Shield up and low on his feet, for one man alone. A rank closes its wall instead.
inline auto on_his_own_guard(const AnimationInputs& inputs) -> bool {
  return inputs.is_commander && (inputs.is_guarding || inputs.is_exiting_guard) &&
         !inputs.is_mounted && !inputs.is_in_hold_mode && !inputs.is_exiting_hold &&
         !in_defensive_shell(inputs);
}

inline auto guard_pose_amount(const AnimationInputs& inputs) -> float {
  return Animation::humanoid_guard_pose_amount({
      .is_guarding = inputs.is_guarding,
      .is_exiting_guard = inputs.is_exiting_guard,
      .guard_pose_progress = inputs.guard_pose_progress,
  });
}

using HumanoidMotionState = Animation::HumanoidMotionState;

} // namespace Render::GL
