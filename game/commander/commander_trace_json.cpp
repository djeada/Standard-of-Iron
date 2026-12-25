#include "game/commander/commander_trace_json.h"

#include <QJsonArray>

#include "game/commander/commander_presentation_trace.h"

namespace Game::Commander {
namespace {

auto json_vector(const QVector3D& value) -> QJsonArray {
  return {value.x(), value.y(), value.z()};
}

auto framing_state_name(Game::Commander::CommanderFramingState state) -> QString {
  switch (state) {
  case Game::Commander::CommanderFramingState::Explore:
    return QStringLiteral("explore");
  case Game::Commander::CommanderFramingState::Melee:
    return QStringLiteral("melee");
  case Game::Commander::CommanderFramingState::DuelLock:
    return QStringLiteral("duel_lock");
  case Game::Commander::CommanderFramingState::BowAim:
    return QStringLiteral("bow_aim");
  case Game::Commander::CommanderFramingState::Climb:
    return QStringLiteral("climb");
  case Game::Commander::CommanderFramingState::Saddle:
    return QStringLiteral("saddle");
  case Game::Commander::CommanderFramingState::Howdah:
    return QStringLiteral("howdah");
  }

  return QStringLiteral("unknown");
}

} // namespace

auto commander_trace_json(const CommanderPresentationTrace& trace) -> QJsonObject {
  auto const& input = trace.input;
  auto const& motor = trace.motor;
  auto const& camera = trace.camera;
  auto const& combat = trace.combat;

  QJsonObject input_json{
      {QStringLiteral("frame_index"), static_cast<qint64>(input.frame_index)},
      {QStringLiteral("primary_press_sequence"),
       static_cast<qint64>(input.primary_press_sequence)},
      {QStringLiteral("primary_release_sequence"),
       static_cast<qint64>(input.primary_release_sequence)},
      {QStringLiteral("primary_consumed_sequence"),
       static_cast<qint64>(input.primary_consumed_sequence)},
      {QStringLiteral("primary_dropped_sequence"),
       static_cast<qint64>(input.primary_dropped_sequence)},
      {QStringLiteral("guard_press_sequence"),
       static_cast<qint64>(input.guard_press_sequence)},
      {QStringLiteral("guard_release_sequence"),
       static_cast<qint64>(input.guard_release_sequence)},
      {QStringLiteral("dodge_request_sequence"),
       static_cast<qint64>(input.dodge_request_sequence)},
      {QStringLiteral("dodge_consumed_sequence"),
       static_cast<qint64>(input.dodge_consumed_sequence)},
      {QStringLiteral("dodge_refused_sequence"),
       static_cast<qint64>(input.dodge_refused_sequence)},
      {QStringLiteral("jump_request_sequence"),
       static_cast<qint64>(input.jump_request_sequence)},
      {QStringLiteral("jump_consumed_sequence"),
       static_cast<qint64>(input.jump_consumed_sequence)},
      {QStringLiteral("jump_refused_sequence"),
       static_cast<qint64>(input.jump_refused_sequence)},
      {QStringLiteral("move_axes"),
       QJsonArray{input.move_forward_axis, input.move_right_axis}},
      {QStringLiteral("run_held"), input.run_held},
      {QStringLiteral("primary_held"), input.primary_held},
      {QStringLiteral("guard_held"), input.guard_held},
      {QStringLiteral("primary_held_duration"), input.primary_held_duration},
      {QStringLiteral("look_delta"),
       QJsonArray{input.look_delta_yaw, input.look_delta_pitch}},
      {QStringLiteral("view_yaw"), input.view_yaw},
      {QStringLiteral("view_pitch"), input.view_pitch}};

  QJsonObject motor_json{
      {QStringLiteral("previous_position"), json_vector(motor.previous_position)},
      {QStringLiteral("position"), json_vector(motor.position)},
      {QStringLiteral("desired_velocity"), json_vector(motor.desired_velocity)},
      {QStringLiteral("actual_velocity"), json_vector(motor.actual_velocity)},
      {QStringLiteral("requested_speed"), motor.requested_speed},
      {QStringLiteral("smoothed_speed"), motor.smoothed_speed},
      {QStringLiteral("speed_error"), motor.speed_error},
      {QStringLiteral("grounded"), motor.grounded},
      {QStringLiteral("blocked"), motor.blocked},
      {QStringLiteral("slid"), motor.slid},
      {QStringLiteral("separation_push"), motor.separation_push},
      {QStringLiteral("movement_mode"),
       QString::fromLatin1(Game::Commander::movement_mode_name(motor.movement_mode))},
      {QStringLiteral("steering_source"), QString::fromLatin1(motor.steering_source)},
      {QStringLiteral("static_walkable"), motor.static_walkable},
      {QStringLiteral("dynamic_push"), json_vector(motor.dynamic_push)},
      {QStringLiteral("dynamic_neighbors"),
       static_cast<qint64>(motor.dynamic_neighbors)},
      {QStringLiteral("dynamic_overlap"), motor.dynamic_overlap},
      {QStringLiteral("accepted_displacement"), motor.accepted_displacement},
      {QStringLiteral("lunge_distance"), motor.lunge_distance},
      {QStringLiteral("snap_back_distance"), motor.snap_back_distance},
      {QStringLiteral("displacement_source"),
       QString::fromLatin1(
           Game::Commander::displacement_source_name(motor.displacement_source))},
      {QStringLiteral("dt"), motor.dt},
      {QStringLiteral("presented_position"), json_vector(motor.presented_position)},
      {QStringLiteral("presented_yaw"), motor.presented_yaw},
      {QStringLiteral("presentation_alpha"), motor.presentation_alpha},
      {QStringLiteral("presentation_extrapolated"), motor.presentation_extrapolated}};

  QJsonObject camera_json{
      {QStringLiteral("valid"), camera.valid},
      {QStringLiteral("commander_position"), json_vector(camera.commander_position)},
      {QStringLiteral("visual_anchor"), json_vector(camera.visual_anchor)},
      {QStringLiteral("anchor_lag"), camera.anchor_lag},
      {QStringLiteral("pivot"), json_vector(camera.pivot)},
      {QStringLiteral("eye_unconstrained"), json_vector(camera.eye_unconstrained)},
      {QStringLiteral("target_unconstrained"),
       json_vector(camera.target_unconstrained)},
      {QStringLiteral("eye_resolved"), json_vector(camera.eye_resolved)},
      {QStringLiteral("target_resolved"), json_vector(camera.target_resolved)},
      {QStringLiteral("boom_unconstrained"), camera.boom_unconstrained},
      {QStringLiteral("boom_resolved"), camera.boom_resolved},
      {QStringLiteral("boom_clear_fraction"), camera.boom_clear_fraction},
      {QStringLiteral("terrain_clear_fraction"), camera.terrain_clear_fraction},
      {QStringLiteral("sight_line_clear"), camera.sight_line_clear},
      {QStringLiteral("occlusion_fraction"), camera.occlusion_fraction},
      {QStringLiteral("eye_lift"), camera.eye_lift},
      {QStringLiteral("eye_clearance"), camera.eye_clearance},
      {QStringLiteral("fov"), camera.fov},
      {QStringLiteral("yaw"), camera.yaw},
      {QStringLiteral("pitch"), camera.pitch},
      {QStringLiteral("yaw_velocity"), camera.yaw_velocity},
      {QStringLiteral("pitch_velocity"), camera.pitch_velocity},
      {QStringLiteral("ground_y"), camera.ground_y},
      {QStringLiteral("framing_state"), framing_state_name(camera.framing_state)},
      {QStringLiteral("framing_changed"), camera.framing_changed},
      {QStringLiteral("dt"), camera.dt}};

  QJsonObject combat_json{
      {QStringLiteral("action_id"), combat.action_id},
      {QStringLiteral("action_phase"), combat.action_phase},
      {QStringLiteral("action_normalized_time"), combat.action_normalized_time},
      {QStringLiteral("action_running"), combat.action_running},
      {QStringLiteral("queued_intents"), combat.queued_intents},
      {QStringLiteral("guard_active"), combat.guard_active},
      {QStringLiteral("perfect_guard_remaining"), combat.perfect_guard_remaining},
      {QStringLiteral("dodge_state"), combat.dodge_state},
      {QStringLiteral("dodge_timer"), combat.dodge_timer},
      {QStringLiteral("dodge_grace_remaining"), combat.dodge_grace_remaining},
      {QStringLiteral("locked_target_id"),
       static_cast<qint64>(combat.locked_target_id)},
      {QStringLiteral("locked_target_slot"), combat.locked_target_slot},
      {QStringLiteral("soft_target_id"), static_cast<qint64>(combat.soft_target_id)},
      {QStringLiteral("soft_target_slot"), combat.soft_target_slot},
      {QStringLiteral("hit_confirm_sequence"),
       static_cast<qint64>(combat.hit_confirm_sequence)},
      {QStringLiteral("action_hit_count"), combat.action_hit_count},
      {QStringLiteral("health"), combat.health},
      {QStringLiteral("stamina"), combat.stamina},
      {QStringLiteral("queue_outcome"),
       QString::fromLatin1(
           Game::Commander::combat_intent_outcome_name(combat.queue_outcome))},
      {QStringLiteral("queue_outcome_age"), combat.queue_outcome_age},
      {QStringLiteral("queue_accepted"), static_cast<qint64>(combat.queue_accepted)},
      {QStringLiteral("queue_buffered"), static_cast<qint64>(combat.queue_buffered)},
      {QStringLiteral("queue_refused"), static_cast<qint64>(combat.queue_refused)},
      {QStringLiteral("queue_expired"), static_cast<qint64>(combat.queue_expired)},
      {QStringLiteral("queue_overflow"), static_cast<qint64>(combat.queue_overflow)},
      {QStringLiteral("action_window_start"), combat.action_window_start},
      {QStringLiteral("action_window_end"), combat.action_window_end},
      {QStringLiteral("blocked_contacts"),
       static_cast<qint64>(combat.blocked_contacts)},
      {QStringLiteral("perfect_guard_contacts"),
       static_cast<qint64>(combat.perfect_guard_contacts)},
      {QStringLiteral("dodged_contacts"), static_cast<qint64>(combat.dodged_contacts)},
      {QStringLiteral("damaging_contacts"),
       static_cast<qint64>(combat.damaging_contacts)},
      {QStringLiteral("last_blow_region"), static_cast<int>(combat.last_blow_region)},
      {QStringLiteral("last_blow_bearing_degrees"),
       static_cast<double>(combat.last_blow_bearing_degrees)},
      {QStringLiteral("guard_broken_contacts"),
       static_cast<qint64>(combat.guard_broken_contacts)}};

  QJsonObject const costs_json{
      {QStringLiteral("motor_ms"), trace.costs.motor_ms},
      {QStringLiteral("targeting_ms"), trace.costs.targeting_ms},
      {QStringLiteral("weapon_trace_ms"), trace.costs.weapon_trace_ms},
      {QStringLiteral("engagement_ms"), trace.costs.engagement_ms},
      {QStringLiteral("camera_ms"), trace.costs.camera_ms},
      {QStringLiteral("total_ms"), trace.costs.total_ms()}};

  return QJsonObject{{QStringLiteral("sequence"), static_cast<qint64>(trace.sequence)},
                     {QStringLiteral("time_seconds"), trace.time_seconds},
                     {QStringLiteral("input"), input_json},
                     {QStringLiteral("motor"), motor_json},
                     {QStringLiteral("camera"), camera_json},
                     {QStringLiteral("combat"), combat_json},
                     {QStringLiteral("costs"), costs_json}};
}

} // namespace Game::Commander
