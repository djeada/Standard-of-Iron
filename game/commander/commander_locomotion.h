#pragma once

#include <QVector3D>

#include <optional>

#include "game/commander/commander_entity_access.h"
#include "game/commander/commander_input_port.h"
#include "game/commander/commander_latency_probe.h"
#include "game/commander/commander_motor.h"
#include "game/commander/commander_presentation_trace.h"
#include "game/core/commander_flight.h"

enum class DodgeState {
  None,
  Rolling,
  Recovering,
  // The roll he comes out of a long drop with. It saves him from nothing.
  Tumbling
};

inline constexpr float k_commander_ground_acceleration_mps2 = 30.0F;
inline constexpr float k_commander_ground_deceleration_mps2 = 36.0F;

inline constexpr float k_commander_air_acceleration_mps2 = 4.0F;

// Out of breath mid-run, or letting go of the run, he eases back to a walk.
inline constexpr float k_commander_ease_to_walk_mps2 = 7.0F;

inline constexpr float k_commander_movement_buffer_seconds = 0.20F;

// Whether a press that comes this much too early waits for its moment.
[[nodiscard]] constexpr auto worth_waiting_for(float seconds) -> bool {
  return seconds > 0.0F && seconds <= k_commander_movement_buffer_seconds;
}

inline constexpr float k_commander_slope_easy_grade = 0.35F;
inline constexpr float k_commander_slope_hard_grade = 2.0F;
inline constexpr float k_commander_slope_uphill_cost = 0.70F;
inline constexpr float k_commander_slope_slide_grade = 1.0F;
inline constexpr float k_commander_slope_slide_speed = 1.6F;

namespace Engine::Core {
struct CommanderClimbComponent;
class RpgCommanderActionComponent;
class WadingComponent;
} // namespace Engine::Core

namespace Game::Commander {

// How much of his pace the hillside leaves him that way.
[[nodiscard]] auto
pace_on_slope(const QVector3D& way, float grade, const QVector3D& downhill) -> float;

struct MotorReport {
  CommanderDisplacementSource source{CommanderDisplacementSource::None};
  bool blocked{false};
  bool slid{false};
  float requested_speed{0.0F};
  float actual_speed{0.0F};
  // What the tick covered, his stride and the step into a blow together.
  QVector3D velocity{0.0F, 0.0F, 0.0F};
  bool running{false};
  float lunge_distance{0.0F};
  float snap_back_distance{0.0F};
  bool dodge_pose_active{false};
  float dodge_pose_phase{0.0F};
  QVector3D move{0.0F, 0.0F, 0.0F};
};

struct JumpTickInput {
  bool jump_pressed{false};
  bool primary_held{false};
  bool guard_held{false};
  bool ability_requested{false};

  bool staggered{false};
  bool slipping{false};
  // The take-off that carries him over a gap, and the wall he can lay hands on.
  std::optional<QVector3D> leap{};
  const Engine::Core::CommanderClimbComponent* hold{nullptr};
};

// Where a tick of movement left the ground under him, in world heights.
struct FeetTickInput {
  float feet_before{0.0F};
  float ground{0.0F};
  // Motion eases toward support, but must never go below the floor underfoot.
  float floor{ground};
  float support{0.0F};
  float grade{0.0F};
  // How high his feet can go before his head meets something.
  float highest{std::numeric_limits<float>::infinity()};
  float travelled{0.0F};
  float dt{0.0F};
};

struct JumpTickResult {
  bool active{false};
  EdgeOutcome edge{EdgeOutcome::None};
};

struct DodgeStartInput {
  bool pressed{false};
  bool staggered{false};
  bool has_direction{false};
  QVector3D direction{0.0F, 0.0F, 0.0F};
  QVector3D move{0.0F, 0.0F, 0.0F};
  QVector3D forward{0.0F, 0.0F, 1.0F};

  [[nodiscard]] auto resolved_direction() const -> QVector3D {
    if (has_direction && direction.lengthSquared() > 0.0001F) {
      return direction.normalized();
    }
    return move.lengthSquared() > 0.0001F ? move.normalized() : forward;
  }
};

struct MotionTickInput {
  QVector3D move{0.0F, 0.0F, 0.0F};
  std::optional<QVector3D> rush_step{};
  int forward_axis{0};
  int right_axis{0};
  bool run_held{false};
  bool drawing_bow{false};
  bool jump_active{false};
  bool jump_started{false};
  // How much of his speed ends this flight on footing.
  float air_speed_share{1.0F};

  bool squared_up{false};

  const Engine::Core::WadingComponent* wading{nullptr};

  float slope_grade{0.0F};
  QVector3D slope_downhill{0.0F, 0.0F, 0.0F};
  bool slope_too_steep{false};
  bool holds_footing{false};
  // How firmly the blow he is striking holds his feet, from 0 to 1.
  float planted{0.0F};
  float dt{0.0F};
};

struct TravelInput {
  // The step he would take at the pace and heading he asks for.
  QVector3D wish{0.0F, 0.0F, 0.0F};
  CommanderDisplacementSource source{CommanderDisplacementSource::None};
  bool airborne{false};
  bool running{false};
  float dt{0.0F};
  LongBody body{};
};

struct MoveBasis {
  QVector3D forward{0.0F, 0.0F, 1.0F};
  QVector3D move{0.0F, 0.0F, 0.0F};
};

class CommanderLocomotion {
public:
  [[nodiscard]] static auto
  move_basis(float view_yaw,
             int forward_axis,
             int right_axis,
             const Engine::Core::TransformComponent& transform,
             const std::optional<QVector3D>& lock_target_position) -> MoveBasis;

  [[nodiscard]] auto dodge_state() const -> DodgeState { return m_dodge_state; }
  // Head over heels, whether he dodges or lands that way.
  [[nodiscard]] auto rolling() const -> bool {
    return m_dodge_state == DodgeState::Rolling ||
           m_dodge_state == DodgeState::Tumbling;
  }
  [[nodiscard]] auto dodge_timer() const -> float { return m_dodge_timer; }
  // How long the leap under way lasts, and how far it carries on open ground.
  [[nodiscard]] auto dodge_span() const -> float { return m_dodge_span; }
  [[nodiscard]] auto dodge_reach() const -> float { return m_dodge_reach; }
  [[nodiscard]] auto dodge_direction() const -> const QVector3D& {
    return m_dodge_direction;
  }
  [[nodiscard]] auto move_speed() const -> float { return m_move_speed; }
  [[nodiscard]] auto planar_speed() const -> float {
    return m_planar_velocity.length();
  }
  [[nodiscard]] auto move_right_axis() const -> int { return m_move_right_axis; }
  [[nodiscard]] auto move_forward_axis() const -> int { return m_move_forward_axis; }
  [[nodiscard]] auto move_running() const -> bool { return m_move_running; }
  [[nodiscard]] static auto airborne(const CommanderHandles& body) -> bool;
  // Where he is flying, once that is fast enough to give him a front.
  [[nodiscard]] auto flight_heading() const -> QVector3D;
  [[nodiscard]] auto jump_followup_pending() const -> bool {
    return m_jump_followup_pending;
  }
  void clear_jump_followup() { m_jump_followup_pending = false; }

  // How long until he has both feet on the ground again, out of a leap or a dodge.
  [[nodiscard]] auto busy_seconds(const CommanderHandles& body) const -> float;

  [[nodiscard]] auto advance_jump(const CommanderHandles& body,
                                  const JumpTickInput& input) -> JumpTickResult;

  [[nodiscard]] auto try_start_dodge(const CommanderHandles& body,
                                     const DodgeStartInput& input,
                                     CommanderLatencyProbe* probe) -> EdgeOutcome;

  [[nodiscard]] auto advance_motion(const CommanderHandles& body,
                                    CommanderMotor& motor,
                                    const MotionTickInput& input) -> MotorReport;

  // Settles his feet after the tick's horizontal movement: on the ground they
  // follow it, in the air they fall, and past an edge they leave it. Returns how
  // hard he came down, or nothing while he did not land.
  static auto settle_feet(const CommanderHandles& body,
                          const FeetTickInput& input) -> float;

  // Out of a long drop he rolls on in the direction he is heading.
  void roll_out(const CommanderHandles& body, float impact, const QVector3D& steering);
  // Head over heels the way he is going, if he is going anywhere.
  void tumble(const CommanderHandles& body);

  void
  commit_motion(const MotorReport& report, int forward_axis, int right_axis, float dt);

  void publish_fpv_motion(const CommanderHandles& body,
                          const MotorReport& report) const;

  [[nodiscard]] auto engage_manual_motion(const CommanderHandles& body,
                                          CommanderLatencyProbe* probe) const -> float;

  void hold_for_rally();
  void release_input();
  void reset();

private:
  friend class CommanderRuntime;

  [[nodiscard]] auto running_start(const CommanderHandles& body) const -> bool;
  static constexpr float k_running_takeoff_mps = 1.20F * k_commander_jump_speed_mps;
  [[nodiscard]] static auto full_run_speed(const CommanderHandles& body) -> float;
  [[nodiscard]] auto takeoff_speed(const CommanderHandles& body) const -> float;
  void take_hold(const CommanderHandles& body,
                 const Engine::Core::CommanderClimbComponent& hold);
  void leave_hold(const CommanderHandles& body, const QVector3D& velocity);

  void steer_airborne(const QVector3D& desired_velocity, float target_speed, float dt);

  void roll(const CommanderHandles& body,
            CommanderMotor& motor,
            const MotionTickInput& input,
            MotorReport& report);
  void
  accelerate_toward(const QVector3D& desired_velocity, float target_speed, float dt);
  [[nodiscard]] auto
  walk_source(const MotionTickInput& input) const -> CommanderDisplacementSource;
  void walk(const CommanderHandles& body,
            CommanderMotor& motor,
            const MotionTickInput& input,
            MotorReport& report);
  // Goes on at the velocity he has now, as far as the motor lets him, and keeps what
  // is left of it.
  void travel(const CommanderHandles& body,
              CommanderMotor& motor,
              const TravelInput& input,
              MotorReport& report);

  float m_move_speed = 0.0F;
  QVector3D m_planar_velocity{0.0F, 0.0F, 0.0F};
  float m_accepted_speed_smooth = 0.0F;
  int m_move_right_axis = 0;
  int m_move_forward_axis = 0;
  bool m_move_running = false;

  DodgeState m_dodge_state = DodgeState::None;
  float m_dodge_timer = 0.0F;
  float m_dodge_span = 0.5F;
  float m_dodge_reach = 2.5F;
  QVector3D m_dodge_direction{0.0F, 0.0F, 1.0F};

  bool m_jump_followup_pending = false;
  float m_edge_grace = 0.0F;
  bool m_wait_for_jump_release = false;
};

} // namespace Game::Commander
