#pragma once

#include <cmath>
#include <cstdint>

#include "entity_id.h"

namespace Engine::Core {

enum class MovementOrderState : std::uint8_t {
  Idle = 0,
  Following,
  Turning,
  LocallyBlocked,
  // 4 was a troop waiting for friends to pass. Friends pass through each other.
  Repathing = 5,
  Recovering,
  Arrived,
  Unreachable,
  Cancelled,
  Superseded
};

[[nodiscard]] auto
is_terminal_movement_state(MovementOrderState state) noexcept -> bool;
[[nodiscard]] auto is_active_movement_state(MovementOrderState state) noexcept -> bool;
[[nodiscard]] auto movement_state_name(MovementOrderState state) noexcept -> const
    char*;

enum class MovementDirectionSource : std::uint8_t {
  None = 0,
  AcceptedVelocity,
  RouteTangent,
  BodyForward,
  DesiredVelocity,
  LayoutRelocation
};

[[nodiscard]] auto
movement_direction_source_name(MovementDirectionSource source) noexcept -> const char*;

enum class TraversalLayoutMode : std::uint8_t {
  Normal = 0,
  NarrowRanks,
  MarchingOrder,
  SingleFile
};

[[nodiscard]] auto
traversal_layout_mode_name(TraversalLayoutMode mode) noexcept -> const char*;

enum class MovementRepathReason : std::uint8_t {
  None = 0,
  GoalChanged,
  TopologyChanged,
  RouteInvalid,
  Blocked,
  ClearanceChanged,
  ObstructionReleased,
  RecoveryEscalation,
  InvalidCellEjection
};

[[nodiscard]] auto
movement_repath_reason_name(MovementRepathReason reason) noexcept -> const char*;

struct RootPoseFacts {
  bool valid{false};
  float x{0.0F};
  float z{0.0F};
  float yaw{0.0F};
};

enum class DesiredMotionSource : std::uint8_t {
  None = 0,
  Route,
  DirectControl
};

[[nodiscard]] auto
desired_motion_source_name(DesiredMotionSource source) noexcept -> const char*;

struct DesiredMotionFacts {
  bool valid{false};
  DesiredMotionSource source{DesiredMotionSource::None};
  float velocity_x{0.0F};
  float velocity_z{0.0F};
  float tangent_x{0.0F};
  float tangent_z{1.0F};

  float heading_x{0.0F};
  float heading_z{0.0F};
  float lookahead_x{0.0F};
  float lookahead_z{0.0F};
  float speed_limit{0.0F};
  bool turning_in_place{false};
};

enum class SteeringResult : std::uint8_t {
  Unconstrained = 0,
  Deviated
};

struct SteeringFacts {
  bool valid{false};
  float velocity_x{0.0F};
  float velocity_z{0.0F};
  float correction_x{0.0F};
  float correction_z{0.0F};
  std::uint32_t neighbor_count{0};

  float body_overlap{0.0F};

  float contact_push_x{0.0F};
  float contact_push_z{0.0F};
  SteeringResult result{SteeringResult::Unconstrained};
};

struct MotorFacts {
  bool valid{false};
  float accepted_dx{0.0F};
  float accepted_dz{0.0F};
  float accepted_vx{0.0F};
  float accepted_vz{0.0F};
  float rejected_dx{0.0F};
  float rejected_dz{0.0F};
  float accepted_fraction{1.0F};
  bool blocked{false};
  bool has_contact{false};
  float contact_nx{0.0F};
  float contact_nz{0.0F};
  float penetration_depth{0.0F};
};

enum class MovementRecoveryRung : std::uint8_t {
  None = 0,
  Replan,
  Sidestep,
  Abandoned = 4
};

[[nodiscard]] auto
movement_recovery_rung_name(MovementRecoveryRung rung) noexcept -> const char*;

// Where a troop was sent, and what has been tried since it got stuck on the way.
struct MovementStallFacts {
  bool objective_valid{false};
  float objective_x{0.0F};
  float objective_z{0.0F};

  MovementRecoveryRung rung{MovementRecoveryRung::None};
  // Where it needed help first. The rung holds until it has left that place behind.
  float stuck_x{0.0F};
  float stuck_z{0.0F};

  // With this order, and how often it was given up before.
  std::uint32_t recovery_attempts{0};
  std::uint32_t abandon_count{0};

  [[nodiscard]] auto abandoned() const noexcept -> bool {
    return rung == MovementRecoveryRung::Abandoned;
  }
};

// A troop on ground where nobody may stand: for how long, where it was when that was
// last looked at, and whether there was no way off then.
struct GroundRecoveryFacts {
  float seconds{0.0F};
  float seen_x{0.0F};
  float seen_z{0.0F};
  bool sealed_in{false};
};

struct MovementProgressFacts {
  MovementOrderState state{MovementOrderState::Idle};
  float state_seconds{0.0F};
  float order_seconds{0.0F};
  std::uint64_t tracked_order{0};

  float remaining_arclength{0.0F};
  float route_advance{0.0F};
  float lateral_route_error{0.0F};
  // For how long it has hardly been getting on.
  float stalled_seconds{0.0F};
  std::uint32_t blocked_steps{0};

  std::uint32_t repath_count{0};
  MovementRepathReason repath_reason{MovementRepathReason::None};

  bool arrived_short{false};
  std::uint32_t short_route_replans{0};
  // For how long it has waited where its road ends, for the rest to open.
  float holding_seconds{0.0F};

  MovementStallFacts stall;
  GroundRecoveryFacts off_ground;

  [[nodiscard]] auto holding_at_obstruction() const noexcept -> bool {
    return holding_seconds > 0.0F;
  }
  // Stuck where it is although something was tried already, up to `rung` at least.
  [[nodiscard]] auto stuck_after(MovementRecoveryRung rung) const noexcept -> bool {
    return stalled_seconds > 0.0F && stall.rung >= rung;
  }

  void enter(MovementOrderState next) noexcept {
    state_seconds = next == state ? state_seconds : 0.0F;
    state = next;
  }
};

// Runs a clock on and says whether it passed a whole second.
[[nodiscard]] inline auto passes_a_second(float& seconds,
                                          float delta_time) noexcept -> bool {
  float const whole = std::floor(seconds);
  seconds += delta_time;
  return std::floor(seconds) > whole;
}

struct TraversalLayoutFacts {
  TraversalLayoutMode mode{TraversalLayoutMode::Normal};
  TraversalLayoutMode target_mode{TraversalLayoutMode::Normal};
  std::uint32_t portal_id{0};
  std::uint32_t normal_files{0};
  std::uint32_t current_files{0};
  std::uint32_t target_files{0};
  float corridor_half_width{0.0F};
  float desired_half_width{0.0F};
  float soldier_body_radius{0.0F};
  float file_spacing{0.0F};
  float lateral_scale{1.0F};
  float transition_progress{1.0F};
  float mode_dwell_seconds{0.0F};
  bool about_faced{false};
};

} // namespace Engine::Core
