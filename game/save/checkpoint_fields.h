#pragma once

#include <concepts>
#include <tuple>
#include <type_traits>

#include "../core/component.h"

namespace Engine::Core::EntityCodec::Checkpoint {

// Tuple order is part of the replay format. Each overload binds both const
// components for capture and mutable components for restore to the same fields.
template <typename T, typename Kind>
concept Record = std::same_as<std::remove_const_t<T>, Kind>;

template <typename Intent>
auto swing_fields(Intent& swing) {
  return std::tie(swing.windup_dir_x,
                  swing.windup_dir_y,
                  swing.strike_dir_x,
                  swing.strike_dir_y,
                  swing.thrust_amount,
                  swing.elevation,
                  swing.charge,
                  swing.swing_speed,
                  swing.follow_through,
                  swing.weapon_target_x,
                  swing.weapon_target_y,
                  swing.weapon_target_z,
                  swing.blade_dir_x,
                  swing.blade_dir_y,
                  swing.blade_dir_z);
}

inline auto fields(Record<CommanderComponent> auto& component) {
  return std::tie(component.signature_move,
                  component.signature_cooldown,
                  component.signature_cooldown_remaining,
                  component.signature_damage_multiplier,
                  component.signature_bonus_reach,
                  component.signature_stagger_seconds,
                  component.signature_max_targets,
                  component.advanced_combat_enabled,
                  component.combo_step,
                  component.combo_window_remaining,
                  component.power_strike_active,
                  component.shield_bash_cooldown_remaining,
                  component.vanguard_rush_cooldown_remaining,
                  component.second_wind_cooldown_remaining,
                  component.jump_active,
                  component.air_clearance,
                  component.jump_height_offset,
                  component.airborne_velocity,
                  component.dodge_active,
                  component.dodge_phase,
                  component.dodge_dir_x,
                  component.dodge_dir_z,
                  component.dive_attack_active,
                  component.fpv_motion_vx,
                  component.fpv_motion_vz,
                  component.fpv_motion_requested,
                  component.posture,
                  component.posture_max,
                  component.punish_window_remaining,
                  component.riposte_window_remaining,
                  component.riposte_target_id,
                  component.close_camera_mode,
                  component.landing_left,
                  component.tumbling);
}

inline auto fields(Record<CommanderBodyControlComponent> auto& component) {
  return std::tuple_cat(swing_fields(component.steered_intent),
                        std::tie(component.steer_x,
                                 component.steer_y,
                                 component.steer_rate,
                                 component.swing_in_flight,
                                 component.rest_dir_x,
                                 component.rest_dir_y));
}

inline auto fields(Record<CommanderGuardComponent> auto& component) {
  return std::tie(component.guard_dir_x,
                  component.guard_dir_y,
                  component.guard_turn_rate,
                  component.active,
                  component.frontal_arc_dot,
                  component.damage_multiplier,
                  component.perfect_guard_remaining,
                  component.guard_break_remaining,
                  component.rearm_requires_release);
}

inline auto fields(Record<RpgHealthComponent> auto& component) {
  return std::tie(component.active,
                  component.dodge_grace_remaining,
                  component.dodge_dir_x,
                  component.dodge_dir_z,
                  component.contacts[0],
                  component.contacts[1],
                  component.contacts[2],
                  component.contacts[3],
                  component.contacts[4],
                  component.last_blow.sequence,
                  component.last_blow.outcome,
                  component.last_blow.region,
                  component.last_blow.bearing_degrees,
                  component.last_blow.severity,
                  component.region_damage[0],
                  component.region_damage[1],
                  component.region_damage[2],
                  component.region_damage[3]);
}

inline auto fields(Record<RpgCommanderAimComponent> auto& component) {
  return std::tie(component.view_yaw_degrees,
                  component.view_pitch_degrees,
                  component.eye_height,
                  component.move_speed,
                  component.running,
                  component.camera_origin_x,
                  component.camera_origin_y,
                  component.camera_origin_z,
                  component.camera_origin_valid,
                  component.camera_forward_x,
                  component.camera_forward_y,
                  component.camera_forward_z,
                  component.camera_forward_valid,
                  component.camera_fov_degrees,
                  component.stance,
                  component.stance_resolved,
                  component.draw_held,
                  component.draw_stage,
                  component.draw_progress,
                  component.full_draw_hold,
                  component.spread_degrees,
                  component.shot_power,
                  component.relaxed_from_overhold,
                  component.shot_sequence);
}

inline auto fields(Record<RpgCommanderTargetComponent> auto& component) {
  return std::tie(component.explicit_lock_target_id,
                  component.explicit_lock_soldier_slot,
                  component.aim_candidate_id,
                  component.aim_candidate_soldier_slot,
                  component.aim_candidate_in_range,
                  component.recent_hit_target_id,
                  component.recent_hit_soldier_slot,
                  component.recent_hit_timer,
                  component.hit_confirm_sequence,
                  component.recent_hit_killed,
                  component.recent_hit_blocked);
}

inline auto fields(Record<EngagementSlotComponent> auto& component) {
  return std::tie(component.target_id,
                  component.slot_index,
                  component.max_slots,
                  component.anchor_offset_x,
                  component.anchor_offset_z,
                  component.valid,
                  component.lease_remaining);
}

inline auto fields(Record<TargetCommitmentComponent> auto& component) {
  return std::tie(component.committed_target_id,
                  component.cooldown_remaining,
                  component.in_committed_phase);
}

inline auto fields(Record<CohortMembershipComponent> auto& component) {
  return std::tie(component.cohort_id, component.cohort_activated);
}

inline auto fields(Record<DeathAnimationComponent> auto& component) {
  return std::tie(component.profile,
                  component.state,
                  component.state_time,
                  component.state_duration,
                  component.dead_hold_duration,
                  component.sink_duration,
                  component.sequence_variant);
}

inline auto fields(Record<BloodStainComponent> auto& component) {
  return std::tie(component.radius,
                  component.elapsed_time,
                  component.lifetime,
                  component.rotation,
                  component.aspect_ratio,
                  component.seed);
}

inline auto fields(Record<CombatLaunchComponent> auto& component) {
  return std::tie(component.velocity_y,
                  component.velocity_x,
                  component.velocity_z,
                  component.ground_y);
}

inline auto fields(Record<AttackComponent> auto& component) {
  return std::tie(component.min_range,
                  component.melee_lock_separation_time,
                  component.melee_footwork_offset);
}

inline auto fields(Record<CombatStateComponent> auto& component) {
  return std::tuple_cat(swing_fields(component.intent),
                        std::tie(component.input_buffered,
                                 component.telegraph_intensity,
                                 component.telegraph_cue));
}

inline auto fields(Record<StaminaComponent> auto& component) {
  return std::tie(component.regen_delay_remaining);
}

inline auto fields(Record<WildlifeComponent> auto& component) {
  return std::tie(component.flinch_timer,
                  component.held_timer,
                  component.dazed_timer,
                  component.watched_health,
                  component.stall_timer,
                  component.last_x,
                  component.last_z,
                  component.stalled,
                  component.orbit);
}

inline auto fields(Record<ForestCoverComponent> auto& component) {
  return std::tie(
      component.in_forest, component.concealed, component.seen_by, component.kin);
}

inline auto fields(Record<BuilderProductionComponent> auto& component) {
  return std::tie(component.site_approach_seconds,
                  component.site_closest_approach,
                  component.site_settle_seconds,
                  component.work_animation_seconds,
                  component.has_site_approach,
                  component.site_approach_x,
                  component.site_approach_z,
                  component.fault,
                  component.fault_display_remaining);
}

inline auto fields(Record<CaptureComponent> auto& component) {
  return std::tie(component.capture_blocked);
}

inline auto fields(Record<WallSegmentComponent> auto& component) {
  auto& piece = component.piece;
  return std::tie(piece.connections,
                  piece.inward.x,
                  piece.inward.z,
                  piece.walk,
                  piece.stair,
                  piece.ladder);
}

inline auto fields(Record<ConstructionPreviewComponent> auto& component) {
  return std::tie(component.owner_id,
                  component.nation_id,
                  component.grid_x,
                  component.grid_z,
                  component.valid,
                  component.site_ghost,
                  component.progress);
}

inline auto fields(Record<UnitComponent> auto& component) {
  return std::tie(component.formation_files_override);
}

inline auto fields(Record<UnitLayoutStateComponent> auto& component) {
  return std::tie(component.transition_seconds, component.previous_layout_id);
}

inline auto fields(Record<UnitTraversalLayoutStateComponent> auto& component) {
  return std::tie(component.portal_id,
                  component.normal_layout_id,
                  component.mode,
                  component.target_mode,
                  component.normal_files,
                  component.current_files,
                  component.target_files,
                  component.slot_states_revision,
                  component.about_faced,
                  component.about_face_cooldown_seconds,
                  component.entry_progress,
                  component.exit_progress,
                  component.transition_progress,
                  component.transition_curve,
                  component.transition_seconds,
                  component.transition_total_distance,
                  component.transition_remaining_distance,
                  component.mode_dwell_seconds,
                  component.tail_clear_seconds,
                  component.blocked_slot_count,
                  component.lateral_scale,
                  component.target_lateral_scale,
                  component.available_half_width,
                  component.desired_half_width,
                  component.constriction_distance,
                  component.soldier_body_radius,
                  component.file_spacing,
                  component.rank_spacing,
                  component.authored_file_spacing,
                  component.minimum_lateral_scale,
                  component.active);
}

inline auto fields(Record<UnitTraversalSlotState> auto& component) {
  return std::tie(component.slot_index,
                  component.row,
                  component.col,
                  component.start_local_x,
                  component.start_local_z,
                  component.previous_local_x,
                  component.previous_local_z,
                  component.current_local_x,
                  component.current_local_z,
                  component.target_local_x,
                  component.target_local_z,
                  component.velocity_x,
                  component.velocity_z,
                  component.blocked_seconds,
                  component.alive,
                  component.blocked);
}

inline auto fields(Record<FormationContactComponent> auto& component) {
  return std::tie(component.target_id,
                  component.surface_gap,
                  component.in_contact,
                  component.revision);
}

inline auto fields(Record<FormationContactFront> auto& component) {
  return std::tie(component.opponent_id,
                  component.surface_gap,
                  component.in_contact,
                  component.outgoing);
}

inline auto fields(Record<FormationEngagementPair> auto& component) {
  return std::tie(component.attacker_slot,
                  component.target_slot,
                  component.root_distance,
                  component.surface_gap);
}

inline auto fields(Record<FormationPresentationComponent> auto& component) {
  return std::tie(component.formation_seed,
                  component.rows,
                  component.cols,
                  component.spacing,
                  component.target_id,
                  component.target_alive,
                  component.melee_ordered,
                  component.allow_full_body_hit_reaction,
                  component.combat_motion_time,
                  component.motion_root_x,
                  component.motion_root_z,
                  component.motion_root_yaw,
                  component.motion_root_valid,
                  component.revision);
}

inline auto fields(Record<FormationSoldierPresentation> auto& component) {
  return std::tie(component.slot_index,
                  component.row,
                  component.col,
                  component.local_x,
                  component.local_z,
                  component.previous_local_x,
                  component.previous_local_z,
                  component.relocation_velocity_x,
                  component.relocation_velocity_z,
                  component.relocation_blocked,
                  component.local_yaw,
                  component.contact_offset_x,
                  component.contact_offset_z,
                  component.target_held_seconds,
                  component.alive,
                  component.action,
                  component.combat_role,
                  component.opponent_id,
                  component.target_slot,
                  component.engagement_surface_gap,
                  component.combat_phase_bias,
                  component.combat_speed_scale,
                  component.damage_carrier,
                  component.unassigned_seconds,
                  component.world_x,
                  component.world_z,
                  component.world_yaw,
                  component.world_velocity_x,
                  component.world_velocity_z,
                  component.angular_speed,
                  component.turn_response_remaining,
                  component.world_motion_valid,
                  component.turning,
                  component.reforming,
                  component.carried,
                  component.crowd_offset_x,
                  component.crowd_offset_z,
                  component.elevation,
                  component.climbing,
                  component.held_seconds,
                  component.rejoining,
                  component.route_x,
                  component.route_z,
                  component.route_hold,
                  component.goal_x,
                  component.goal_z,
                  component.goal_valid,
                  component.strike_phase,
                  component.incoming_progress,
                  component.incoming_kind,
                  component.incoming_dir_x,
                  component.incoming_dir_z);
}

inline auto fields(Record<FormationRosterPresentationComponent> auto& component) {
  return std::tie(component.total_count, component.live_count, component.revision);
}

inline auto fields(Record<SoldierCasualtyAnimationComponent::Entry> auto& component) {
  return std::tie(component.slot_index,
                  component.has_local_anchor,
                  component.local_x,
                  component.local_z,
                  component.local_yaw,
                  component.profile,
                  component.state,
                  component.state_time,
                  component.state_duration,
                  component.dead_hold_duration,
                  component.sink_duration,
                  component.sequence_variant,
                  component.launched,
                  component.launch_velocity_x,
                  component.launch_velocity_y,
                  component.launch_velocity_z,
                  component.launch_pitch_speed,
                  component.launch_roll_speed);
}

inline auto fields(Record<SquadReformComponent> auto& component) {
  return std::tie(component.remaining_seconds);
}

inline auto fields(Record<SquadReformSoldier> auto& component) {
  return std::tie(component.slot_index, component.world_x, component.world_z);
}

inline auto fields(Record<RpgEngagementComponent> auto& component) {
  return std::tie(
      component.pressure_clock, component.fight_context, component.swing_ready_at);
}

inline auto fields(Record<RpgEngagementComponent::Slot> auto& component) {
  return std::tie(component.entity_id,
                  component.distance,
                  component.signed_angle_degrees,
                  component.obstructed,
                  component.pressing,
                  component.pressing_since);
}

inline auto fields(Record<ThreatAlertComponent> auto& component) {
  return std::tie(component.aggressor_id, component.kind, component.cooldown);
}

inline auto fields(Record<FormationHitPresentationComponent::SlotHit> auto& component) {
  return std::tie(component.attacker_id,
                  component.soldier_slot,
                  component.remaining,
                  component.duration,
                  component.intensity,
                  component.reaction_kind,
                  component.hit_direction_x,
                  component.hit_direction_z);
}

inline auto fields(Record<MotionPresentationComponent> auto& component) {
  return std::tie(component.snapshot_valid,
                  component.initialized,
                  component.classified,
                  component.previous_x,
                  component.previous_y,
                  component.previous_z,
                  component.previous_rotation_y,
                  component.displacement_x,
                  component.displacement_z,
                  component.velocity_x,
                  component.velocity_z,
                  component.speed,
                  component.direction_x,
                  component.direction_z,
                  component.has_velocity,
                  component.has_navigation_intent,
                  component.has_chase_intent,
                  component.attack_target_in_range,
                  component.has_movement_target,
                  component.movement_target_x,
                  component.movement_target_z,
                  component.source,
                  component.state,
                  component.state_changed);
}

inline auto fields(Record<AssaultWaveComponent> auto& component) {
  return std::tie(component.active,
                  component.wave_phase,
                  component.has_march_target,
                  component.march_target_x,
                  component.march_target_z);
}

template <typename Action>
auto action_fields(Action& action) {
  return std::tie(action.phase,
                  action.combat_action_id,
                  action.melee_attack_sequence,
                  action.exchange_outcome,
                  action.active_target_id,
                  action.active_target_soldier_slot,
                  action.last_hit_target_id,
                  action.last_hit_soldier_slot,
                  action.hit_target_count,
                  action.last_damage,
                  action.requested_damage,
                  action.pending_impact_speed,
                  action.action_elapsed_time,
                  action.action_duration,
                  action.previous_normalized_action_time,
                  action.normalized_action_time,
                  action.contact_normalized_time,
                  action.next_event_index,
                  action.action_running,
                  action.action_completed);
}

template <typename Queue>
auto queue_fields(Queue& queue) {
  return std::tie(queue.clock,
                  queue.last_outcome,
                  queue.last_outcome_age,
                  queue.accepted_intents,
                  queue.buffered_intents,
                  queue.refused_intents,
                  queue.expired_intents,
                  queue.overflow_intents);
}

template <typename Traversal>
auto hilltop_fields(Traversal& traversal) {
  return std::tie(traversal.hill_shift_x,
                  traversal.hill_shift_z,
                  traversal.hill_goal_scale,
                  traversal.hill_goal_shift_x,
                  traversal.hill_goal_shift_z,
                  traversal.hill_searched,
                  traversal.hill_search_x,
                  traversal.hill_search_z,
                  traversal.hill_search_yaw);
}

} // namespace Engine::Core::EntityCodec::Checkpoint
