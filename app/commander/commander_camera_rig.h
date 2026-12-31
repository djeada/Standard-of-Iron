#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>
#include <span>

#include "camera_easing.h"
#include "commander_camera_clearance.h"
#include "commander_finishing_blow.h"
#include "game/commander/commander_presentation_trace.h"
#include "game/systems/nav_grid_types.h"

namespace Engine::Core {
enum class FightContext : std::uint8_t;
enum class MountKind : std::uint8_t;
class World;
} // namespace Engine::Core

namespace Game::Map {
class TerrainService;
}

namespace Game::Systems {
class BuildingCollisionRegistry;
struct CameraObstructionField;
} // namespace Game::Systems

namespace Render::GL {
class Camera;
}

namespace App::Core {

using Game::Commander::CommanderCameraTrace;
using Game::Commander::CommanderFramingState;

struct CommanderCameraInputs {
  float dt{0.0F};
  float view_yaw_degrees{0.0F};
  float view_pitch_degrees{0.0F};
  float move_speed{0.0F};
  // He is told to run, whether or not he has the breath for it.
  bool run_held{false};
  int move_forward_axis{0};
  int move_right_axis{0};
  bool bow_ready{false};
  bool aiming_bow{false};
  // Where his weapon is seen from behind him: 1 to the right of the picture, -1 to
  // the left. The lens stands over that shoulder, or his own back hides every blow.
  float weapon_side{1.0F};
  bool close_camera_mode{false};
  bool airborne{false};
  bool dodge_rolling{false};
  // The way into the face he is climbing, level with the ground.
  std::optional<QVector3D> wall_ahead;
  // The animal that carries him, from the moment he gets on it.
  std::optional<Engine::Core::MountKind> mount;

  // Where his feet are, in the air or on the ground.
  QVector3D commander_position{};
  // How large he is drawn. A man of full height is 1.
  float commander_scale{1.0F};
  // The fighter he is locked on, if any.
  std::optional<QVector3D> lock_target_position;
  float lock_target_scale{1.0F};
  Engine::Core::FightContext fight_context{};
  FinishingShot finishing_blow{};
  float threat_side_bias{0.0F};
  float crowd_density{0.0F};
  const Game::Map::TerrainService* terrain{nullptr};
  const Game::Systems::BuildingCollisionRegistry* buildings{nullptr};
  std::span<const Game::Systems::GateBlocker> shut_gates{};
  const Engine::Core::World* world{nullptr};
};

// The shot is laid out round a man of full height and drawn to the size he is: its
// lengths are his own metres. What the lens must keep clear of is measured in the
// world's.
class CommanderCameraRig {
public:
  void reset() { *this = CommanderCameraRig{}; }

  // Returns true on a grounded foot contact, even with camera bob disabled.
  auto update(Render::GL::Camera& camera, const CommanderCameraInputs& inputs) -> bool;

  // A blow carries the lens a little way along with it, then lets it back. The
  // length of `blow` is its weight: 1 for an ordinary one.
  void push(const QVector3D& blow);

  [[nodiscard]] auto framing_state() const -> CommanderFramingState {
    return m_trace.framing_state;
  }
  [[nodiscard]] auto eye() const -> const QVector3D& { return m_trace.eye_resolved; }
  [[nodiscard]] auto forward() const -> const QVector3D& { return m_forward; }
  [[nodiscard]] auto fov() const -> float {
    return m_trace.valid ? m_trace.fov : 75.0F;
  }
  // 0 from the hip, 1 with the bow fully up to the eye.
  [[nodiscard]] auto aim_blend() const -> float { return m_aim_blend; }
  // What the last frame showed. `valid` once there has been one.
  [[nodiscard]] auto trace() const -> const CommanderCameraTrace& { return m_trace; }

  static auto
  select_framing(bool aiming_bow,
                 bool lock_target_active,
                 Engine::Core::FightContext fight_context) -> CommanderFramingState;

private:
  // Where the lens stands from his shoulders, how wide it sees and how many degrees
  // below the player's line of sight it looks. It rides on him with a `leash` as
  // long as he may get ahead of it, or, `centred`, in the middle of the lane he is in.
  struct Framing {
    float back{0.0F};
    float up{0.0F};
    float side{0.0F};
    float fov{0.0F};
    float look_down{0.0F};
    float leash{0.0F};
    float centred{0.0F};
  };

  // The locked fighter as the lens sees him: where he is from the anchor, along the
  // view's own axes, and how large, both against the commander.
  struct Foe {
    QVector3D at;
    float scale{1.0F};
  };

  struct Shot {
    QVector3D eye;
    QVector3D sight;
  };

  struct Style;
  struct Comfort;
  struct View;

  static auto style_of(CommanderFramingState state) -> Style;

  static auto framing_for(const CommanderCameraInputs& inputs,
                          CommanderFramingState previous) -> CommanderFramingState;
  void follow_course(const CommanderCameraInputs& inputs,
                     const CommanderCameraTrace& frame);

  auto choose_framing(const CommanderCameraInputs& inputs) -> CommanderFramingState;
  // The chosen framing with what the moment adds to it: the wheel, the run, the
  // foe, the crowd and the fall of a champion.
  [[nodiscard]] auto framing_now(const CommanderCameraInputs& inputs,
                                 const Comfort& comfort) const -> Framing;
  // True when a foot comes down.
  auto advance_stride(const CommanderCameraInputs& inputs) -> bool;
  auto follow_feet(const CommanderCameraInputs& inputs,
                   const Game::Systems::CameraObstructionField& obstruction,
                   const View& view) -> QVector3D;

  void follow_lock(const CommanderCameraInputs& inputs,
                   const View& view,
                   const QVector3D& anchor,
                   float motion_scale);
  // Over which shoulder the lens stands, and how much of its boom it has there.
  struct Stand {
    float swing{0.0F};
    float room{0.0F};
  };
  [[nodiscard]] static auto
  stand_over(float shoulder,
             const Game::Systems::CameraObstructionField& obstruction,
             const QVector3D& pivot,
             const Framing& framing,
             const CommanderCameraInputs& inputs) -> Stand;
  void choose_shoulder(const Game::Systems::CameraObstructionField& obstruction,
                       const QVector3D& pivot,
                       const View& view,
                       const Framing& framing,
                       const CommanderCameraInputs& inputs);
  void trail_the_duel(const CommanderCameraInputs& inputs);
  void swing_round(const Game::Systems::CameraObstructionField& obstruction,
                   const QVector3D& pivot,
                   const Framing& framing,
                   const CommanderCameraInputs& inputs);

  [[nodiscard]] auto compose(const QVector3D& pivot,
                             const View& view,
                             const Framing& framing,
                             const Comfort& comfort,
                             float scale) const -> Shot;
  // Turns the sight to between the two who fight, from wherever the lens has room.
  void look_between_them(const View& view,
                         const QVector3D& anchor,
                         float scale,
                         Shot& shot) const;
  void converge_bow(const View& view,
                    const QVector3D& anchor,
                    float scale,
                    Shot& shot) const;
  [[nodiscard]] auto open_lens(const CommanderCameraInputs& inputs,
                               const Comfort& comfort,
                               float framed_fov) const -> float;

  // 1 with his weapon in hand, 0 with the bow up to the eye.
  [[nodiscard]] auto from_hip() const -> float { return 1.0F - m_sight_blend; }
  [[nodiscard]] auto lock_weight() const -> float;

  Spring<Framing> m_framing{};
  // How far off the player has set the lens.
  Spring<float> m_zoom{};
  // 0 at a walk, 1 at a run. Out of breath with the run still held it stays.
  Spring<float> m_run_share{};
  float m_aim_blend{0.0F};
  float m_sight_blend{0.0F};

  // 0 standing, 1 in full stride.
  float m_stride{0.0F};
  float m_bob_phase{0.0F};
  float m_breath_phase{0.0F};

  Spring<float> m_anchor_height{};

  std::optional<Foe> m_foe{};
  Spring<float> m_lock_weight{};
  // Room left on the side he is walking to.
  Spring<float> m_lead{};

  float m_threat_bias{0.0F};
  float m_crowd{0.0F};
  Spring<QVector3D> m_push{};

  Spring<float> m_shoulder{1.0F};
  float m_shoulder_target{1.0F};
  float m_shoulder_swap_cooldown{0.0F};

  // Degrees the lens has gone round him from behind the player's line of sight.
  Spring<float> m_swing{};
  float m_swing_target{0.0F};
  // Where he looked a frame ago.
  float m_looked{0.0F};

  CommanderCameraClearance::Course m_course{};
  // From his feet to the middle between the walls on either side of him.
  Spring<QVector3D> m_to_the_middle{};

  CommanderCameraClearance m_clearance;
  QVector3D m_forward{0.0F, 0.0F, 1.0F};
  CommanderCameraTrace m_trace{};
};

} // namespace App::Core
