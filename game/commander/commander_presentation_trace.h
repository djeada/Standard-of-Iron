#pragma once

#include <QVector3D>

#include <cstdint>

namespace Game::Commander {

enum class CommanderFramingState : std::uint8_t {
  Explore,
  Melee,
  DuelLock,
  BowAim,
  Climb,
  Saddle,
  Howdah
};

struct CommanderCameraTrace {
  bool valid{false};
  QVector3D commander_position{};
  QVector3D visual_anchor{};
  float anchor_lag{0.0F};
  QVector3D pivot{};
  QVector3D eye_unconstrained{};
  QVector3D target_unconstrained{};
  QVector3D eye_resolved{};
  QVector3D target_resolved{};
  float boom_unconstrained{0.0F};
  float boom_resolved{0.0F};
  float boom_clear_fraction{1.0F};
  float terrain_clear_fraction{1.0F};
  float occlusion_fraction{1.0F};
  float eye_lift{0.0F};
  float eye_clearance{0.0F};
  float crowd_lift{0.0F};

  bool sight_line_clear{true};
  float fov{0.0F};
  float yaw{0.0F};
  float pitch{0.0F};
  float yaw_velocity{0.0F};
  float pitch_velocity{0.0F};
  float ground_y{0.0F};
  CommanderFramingState framing_state{CommanderFramingState::Explore};
  bool framing_changed{false};
  float dt{0.0F};
};

enum class CommanderDisplacementSource : std::uint8_t {
  None,
  Walk,
  DodgeRoll,
  DodgeRecover,
  StrikeLunge,
  BodySeparation,
  JumpRecovery,
  Airborne,
  VanguardRush,
  Climb,
  Ride
};

[[nodiscard]] inline auto
displacement_source_name(CommanderDisplacementSource source) -> const char* {
  switch (source) {
  case CommanderDisplacementSource::None:
    return "none";
  case CommanderDisplacementSource::Walk:
    return "walk";
  case CommanderDisplacementSource::DodgeRoll:
    return "dodge_roll";
  case CommanderDisplacementSource::DodgeRecover:
    return "dodge_recover";
  case CommanderDisplacementSource::StrikeLunge:
    return "strike_lunge";
  case CommanderDisplacementSource::BodySeparation:
    return "body_separation";
  case CommanderDisplacementSource::JumpRecovery:
    return "jump_recovery";
  case CommanderDisplacementSource::Airborne:
    return "airborne";
  case CommanderDisplacementSource::Climb:
    return "climb";
  case CommanderDisplacementSource::VanguardRush:
    return "vanguard_rush";
  case CommanderDisplacementSource::Ride:
    return "ride";
  }
  return "unknown";
}

struct CommanderInputTrace {
  std::uint64_t frame_index{0};

  std::uint64_t primary_press_sequence{0};
  std::uint64_t primary_release_sequence{0};
  std::uint64_t primary_consumed_sequence{0};
  std::uint64_t primary_dropped_sequence{0};
  std::uint64_t guard_press_sequence{0};
  std::uint64_t guard_release_sequence{0};
  std::uint64_t dodge_request_sequence{0};
  std::uint64_t dodge_consumed_sequence{0};
  std::uint64_t dodge_refused_sequence{0};
  std::uint64_t jump_request_sequence{0};
  std::uint64_t jump_consumed_sequence{0};
  std::uint64_t jump_refused_sequence{0};

  int move_forward_axis{0};
  int move_right_axis{0};
  bool run_held{false};
  bool primary_held{false};
  bool guard_held{false};
  float primary_held_duration{0.0F};

  float look_delta_yaw{0.0F};
  float look_delta_pitch{0.0F};
  float view_yaw{0.0F};
  float view_pitch{0.0F};
};

enum class CommanderMovementMode : std::uint8_t {
  Rts,
  DirectControl
};

[[nodiscard]] inline auto movement_mode_name(CommanderMovementMode mode) -> const
    char* {
  switch (mode) {
  case CommanderMovementMode::Rts:
    return "rts";
  case CommanderMovementMode::DirectControl:
    return "direct_control";
  }
  return "unknown";
}

struct CommanderMotorTrace {
  QVector3D previous_position{};
  QVector3D position{};
  QVector3D desired_velocity{};
  QVector3D actual_velocity{};
  float requested_speed{0.0F};
  float smoothed_speed{0.0F};
  float speed_error{0.0F};
  bool grounded{true};
  bool blocked{false};
  bool slid{false};
  float separation_push{0.0F};

  CommanderMovementMode movement_mode{CommanderMovementMode::Rts};

  const char* steering_source{"None"};

  bool static_walkable{true};

  QVector3D dynamic_push{};
  std::uint32_t dynamic_neighbors{0};
  float dynamic_overlap{0.0F};

  float accepted_displacement{0.0F};
  float lunge_distance{0.0F};
  float snap_back_distance{0.0F};
  CommanderDisplacementSource displacement_source{CommanderDisplacementSource::None};
  float dt{0.0F};

  QVector3D presented_position{};
  float presented_yaw{0.0F};
  float presentation_alpha{1.0F};
  bool presentation_extrapolated{false};
};

struct CommanderCombatTrace {
  int action_id{0};
  int action_phase{0};
  float action_normalized_time{0.0F};
  int queued_intents{0};
  bool action_running{false};
  bool guard_active{false};
  float perfect_guard_remaining{0.0F};
  int dodge_state{0};
  float dodge_timer{0.0F};
  float dodge_grace_remaining{0.0F};
  std::uint64_t locked_target_id{0};
  int locked_target_slot{-1};
  std::uint64_t soft_target_id{0};
  int soft_target_slot{-1};
  std::uint32_t hit_confirm_sequence{0};
  int action_hit_count{0};
  int health{-1};
  float stamina{-1.0F};

  int queue_outcome{0};
  float queue_outcome_age{0.0F};
  std::uint32_t queue_accepted{0};
  std::uint32_t queue_buffered{0};
  std::uint32_t queue_refused{0};
  std::uint32_t queue_expired{0};
  std::uint32_t queue_overflow{0};

  float action_window_start{0.0F};
  float action_window_end{0.0F};

  std::uint32_t blocked_contacts{0};
  std::uint32_t perfect_guard_contacts{0};
  std::uint32_t dodged_contacts{0};
  std::uint32_t damaging_contacts{0};
  // BodyRegion of the last blow taken, and where it came from (0 ahead,
  // +90 from the right hand).
  std::uint8_t last_blow_region{1};
  float last_blow_bearing_degrees{0.0F};
  std::uint32_t guard_broken_contacts{0};
};

[[nodiscard]] inline auto combat_intent_outcome_name(int outcome) -> const char* {
  switch (outcome) {
  case 0:
    return "accepted";
  case 1:
    return "buffered";
  case 2:
    return "insufficient_stamina";
  case 3:
    return "recovering";
  case 4:
    return "committed";
  case 5:
    return "guard_broken";
  case 6:
    return "staggered";
  case 7:
    return "no_fighter";
  case 8:
    return "expired";
  }
  return "unknown";
}

struct CommanderCostTrace {
  float motor_ms{0.0F};
  float targeting_ms{0.0F};
  float weapon_trace_ms{0.0F};
  float engagement_ms{0.0F};
  float camera_ms{0.0F};

  [[nodiscard]] auto total_ms() const noexcept -> float {
    return motor_ms + targeting_ms + weapon_trace_ms + engagement_ms + camera_ms;
  }
};

struct CommanderPresentationTrace {
  bool valid{false};
  std::uint64_t sequence{0};
  float time_seconds{0.0F};
  CommanderInputTrace input;
  CommanderMotorTrace motor;
  CommanderCameraTrace camera;
  CommanderCombatTrace combat;
  CommanderCostTrace costs;
};

} // namespace Game::Commander
