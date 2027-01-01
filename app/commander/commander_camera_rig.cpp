#include "app/commander/commander_camera_rig.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "animation/locomotion_manifest.h"
#include "animation/rig/humanoid_proportions.h"
#include "game/accessibility/commander_input_settings.h"
#include "game/accessibility/motion_settings.h"
#include "game/commander/commander_heading.h"
#include "game/core/commander_climb.h"
#include "game/core/commander_ride.h"
#include "game/core/component_commander.h"
#include "game/core/simulation_timing.h"
#include "game/systems/camera_obstruction.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"
#include "game/util/planar_math.h"
#include "scene/camera.h"

namespace App::Core {

using Game::Commander::CommanderFramingState;

namespace {

constexpr float k_pi = std::numbers::pi_v<float>;
constexpr float k_deg2rad = Game::Commander::k_degrees_to_radians;

// The lengths of the shot, in his own metres.

constexpr float k_look_distance = 5.0F;

constexpr float k_walk_bob_freq =
    2.0F * k_pi / Animation::k_humanoid_walk_cycle_distance;
constexpr float k_run_bob_freq = 2.0F * k_pi / Animation::k_humanoid_run_cycle_distance;

constexpr float k_bob_vert_amp = 0.012F;
constexpr float k_bob_lat_amp = 0.007F;
constexpr float k_bob_decay = 5.5F;

// The lens rides one spring over the height of his feet, whatever moves them: a
// slope, a step, a jump or a fall.
constexpr float k_height_follow_omega = 9.0F;
constexpr float k_height_follow_max_lag = 0.60F;

// The run pulls the lens back and opens it for as long as he is told to run.
// Following his gait instead would pump it in and out on every breath he loses.
constexpr float k_run_share_omega = 3.0F;
constexpr float k_run_pull_back = 0.60F;

// The closer view, as a turn of the wheel. The wheel draws the lens up and aside
// with the distance, so that he keeps his place in the picture. A duel is seen from
// near by anyway.
constexpr float k_close_view = 0.70F;
constexpr float k_close_duel_view = 0.86F;
constexpr float k_zoom_omega = 12.0F;
constexpr float k_zoom_rise_share = 0.85F;
constexpr float k_zoom_side_share = 0.70F;
constexpr float k_zoom_look_down = 6.0F;

// The stride does follow his gait.
constexpr float k_walk_pace = 3.0F;
constexpr float k_run_pace = 4.8F;

// Raised over the ground behind him the lens also looks down, so that he never
// sinks further than this below the middle of the picture.
constexpr float k_lowest_in_frame_degrees = 22.0F;
constexpr float k_steepest_look_degrees = 80.0F;

constexpr float k_breath_freq = 0.2F;
constexpr float k_breath_vert_amp = 0.005F;

constexpr float k_foe_follow = 12.0F;
constexpr float k_foe_look_share = 0.56F;
constexpr float k_lock_omega = 7.5F;
constexpr float k_lock_side = 1.0F;
constexpr float k_lead_side = 0.40F;

constexpr float k_fov_run_boost = 3.0F;
constexpr float k_fov_gallop_boost = 7.0F;
// A leap opens the lens a little for as long as he is in the air.
constexpr float k_fov_leap_boost = 2.0F;
constexpr float k_fov_lerp = 5.0F;

constexpr float k_aim_blend_rate = 9.0F;
constexpr float k_aim_sway_damping = 0.72F;

// Move in low, then across the shoulder while holding both fighters in frame.
constexpr float k_finishing_back_share = 0.80F;
constexpr float k_finishing_up_share = 0.62F;
constexpr float k_finishing_fov_share = 0.84F;
constexpr float k_finishing_side_start = 0.80F;
constexpr float k_finishing_side_end = 0.45F;
constexpr float k_finishing_foe_share = 0.65F;

// An elephant or an engine fills the picture at the distance that suits a man,
// so the lens stands further off while one is locked.
constexpr float k_big_foe_scale_from = 1.45F;
constexpr float k_big_foe_scale_to = 3.2F;
constexpr float k_big_foe_back = 0.90F;
constexpr float k_big_foe_up = 0.50F;

// A blow of weight 1 carries the lens three or four centimetres and it is back
// within a third of a second. The heaviest carries it no further than ten.
constexpr float k_push_omega = 14.0F;
constexpr float k_push_speed = 1.33F;
constexpr float k_push_max_speed = 3.8F;

constexpr float k_fov_max_degrees_per_second = 45.0F;

constexpr float k_threat_bias_follow = 3.0F;

constexpr float k_shoulder_swap_below = 0.55F;
constexpr float k_shoulder_swap_margin = 0.30F;
constexpr float k_shoulder_omega = 8.0F;
constexpr float k_shoulder_swap_dwell = 0.6F;

constexpr float k_crowd_follow = 1.6F;
constexpr float k_crowd_lift = 0.55F;
constexpr float k_crowd_pull_back = 0.45F;
constexpr float k_crowd_look_down = 1.7F;
constexpr float k_crowd_side_tuck = 0.55F;
constexpr float k_threat_bias_side = 0.30F;

constexpr float k_lock_full_cos = 0.6428F;
constexpr float k_lock_release_cos = 0.0872F;

// On a wall the lens stays where it is with this much of its boom.
constexpr float k_swing_room = 0.80F;
constexpr float k_swing_omega = 5.0F;
constexpr float k_duel_swing_omega = 12.0F;

// What the lens keeps clear of, in the world's metres.

// The leash of the shot. At this speed he is at the end of it.
constexpr float k_leash_on_foot = 0.30F;
constexpr float k_leash_taut_speed = 7.2F;

constexpr float k_course_follow = 15.0F;
constexpr float k_middle_omega = 9.0F;

constexpr float k_commander_near_plane = 0.05F;

using Obstruction = Game::Systems::CameraObstructionField;

auto smooth_alpha(float rate, float dt) -> float {
  return 1.0F - std::exp(-rate * std::max(dt, 0.0F));
}

auto elevation_of(const QVector3D& line) -> float {
  return std::atan2(line.y(), std::hypot(line.x(), line.z()));
}

// `line` turned up or down to `elevation`, a unit long.
auto at_elevation(const QVector3D& line, float elevation) -> QVector3D {
  float const level = std::hypot(line.x(), line.z());
  if (level < 1.0e-4F) {
    return line.normalized();
  }
  float const share = std::cos(elevation) / level;
  return {line.x() * share, std::sin(elevation), line.z() * share};
}

// The line of sight tilted down by the part of the drop to him that the eye's
// lift has added. Where the player looks is left alone. With his heels to a wall he
// stands beneath the lens, and it looks ahead with him instead of at the ground.
auto kept_in_frame(const QVector3D& pivot,
                   const QVector3D& eye,
                   float eye_lift,
                   const QVector3D& sight) -> QVector3D {
  constexpr float k_well_before_it = 0.50F;
  QVector3D const to_him = pivot - eye;
  float const before_it = std::clamp(
      QVector3D::dotProduct(to_him, at_elevation(sight, 0.0F)) / k_well_before_it,
      0.0F,
      1.0F);
  float const looking = elevation_of(sight);
  float const below = looking - elevation_of(to_him);
  float const unlifted =
      looking - elevation_of(to_him + QVector3D(0.0F, eye_lift, 0.0F));
  float const tilt =
      (below - std::max(k_lowest_in_frame_degrees * k_deg2rad, unlifted)) * before_it *
      before_it * (3.0F - (2.0F * before_it));
  return tilt <= 0.0F ? sight
                      : at_elevation(sight,
                                     std::max(looking - tilt,
                                              -k_steepest_look_degrees * k_deg2rad));
}

// The line of sight turned after him by as much as he is further to the side of it
// than this.
auto kept_beside(const QVector3D& sight,
                 const QVector3D& to_him,
                 float share) -> QVector3D {
  constexpr float k_furthest_aside = 26.0F * k_deg2rad;
  // Right under the lens he is on no side of it.
  constexpr float k_well_before_it = 0.50F;
  float const aside = std::remainder(std::atan2(to_him.x(), to_him.z()) -
                                         std::atan2(sight.x(), sight.z()),
                                     2.0F * k_pi);
  float const turn =
      (aside - std::clamp(aside, -k_furthest_aside, k_furthest_aside)) * share *
      std::min(1.0F, std::hypot(to_him.x(), to_him.z()) / k_well_before_it);
  float const cosine = std::cos(turn);
  float const sine = std::sin(turn);
  return {(sight.x() * cosine) + (sight.z() * sine),
          sight.y(),
          (sight.z() * cosine) - (sight.x() * sine)};
}

// How far along `across` the middle is between what stands on either side of `from`.
auto off_the_middle(const Obstruction& obstruction,
                    const QVector3D& from,
                    const QVector3D& across) -> float {
  constexpr float k_widest = Engine::Core::CommanderClimbComponent::k_alley;
  constexpr float k_furthest = 1.2F;
  auto const open = [&](float side) {
    return Game::Systems::building_clear_fraction(
        obstruction, from, from + (across * (side * k_widest)));
  };
  return std::clamp(
      0.5F * k_widest * (open(1.0F) - open(-1.0F)), -k_furthest, k_furthest);
}

auto shoulders_of(const CommanderCameraInputs& inputs) -> QVector3D {
  return {
      0.0F, Render::GL::HumanProportions::SHOULDER_Y * inputs.commander_scale, 0.0F};
}

auto goes_over_ground(const CommanderCameraInputs& inputs) -> bool {
  return inputs.move_speed > 0.05F && !inputs.airborne && !inputs.dodge_rolling;
}

auto on_his_feet(const CommanderCameraInputs& inputs) -> bool {
  return goes_over_ground(inputs) && !inputs.mount;
}

// The shoulder over his weapon, unless what stands there leaves much less of the boom
// than the other one does, or none at all. The way back to it is behind him.
template <typename Clearance>
auto better_shoulder(float held, float weapon, Clearance&& clearance) -> float {
  float best = held;
  float best_clear = clearance(held);
  if (best_clear >= k_shoulder_swap_below) {
    bool const goes_back = held != weapon && clearance(weapon) >= 1.0F &&
                           clearance(0.0F) >= k_shoulder_swap_below;
    return goes_back ? weapon : held;
  }
  for (float const side : {weapon, -weapon, 0.0F}) {
    float const clear = side == held ? best_clear : clearance(side);
    if (clear > best_clear + k_shoulder_swap_margin) {
      best = side;
      best_clear = clear;
    }
  }
  return best;
}

} // namespace

// How much the player lets the lens move by itself.
struct CommanderCameraRig::Comfort {
  float motion{1.0F};
  float bob{1.0F};
  float impulse{1.0F};
  float fov{1.0F};
};

// Where a framing puts the lens, and how fast the lens goes there: up to the bow at
// once, and out of a fight at its leisure, so that a man at the edge of one does not
// pump the view.
struct CommanderCameraRig::Style {
  Framing framing;
  float omega;
};

// The axes of the player's look, and of the orbit the lens rides round him. `swing`
// is how many degrees round it has gone by itself.
struct CommanderCameraRig::View {
  View(const CommanderCameraInputs& inputs, float swing)
      : yaw(inputs.view_yaw_degrees + swing)
      , pitch(inputs.view_pitch_degrees * k_deg2rad)
      , tilt(pitch -
             (Game::Commander::k_commander_rest_view_pitch_degrees * k_deg2rad)) {
    ahead = {std::sin(yaw * k_deg2rad), 0.0F, std::cos(yaw * k_deg2rad)};

    right = {-ahead.z(), 0.0F, ahead.x()};
    back = -ahead * std::cos(tilt) - QVector3D(0.0F, std::sin(tilt), 0.0F);
    up = QVector3D(0.0F, std::cos(tilt), 0.0F) - ahead * std::sin(tilt);
  }

  // From his shoulders to the lens, `side` metres off the middle.
  [[nodiscard]] auto to_lens(const Framing& framing, float side) const -> QVector3D {
    return back * framing.back + up * framing.up + right * side;
  }

  float yaw;
  float pitch;
  // How far he looks above where the lens rests.
  float tilt;

  QVector3D ahead;
  QVector3D right;
  QVector3D back;
  QVector3D up;
};

auto CommanderCameraRig::select_framing(bool aiming_bow,
                                        bool lock_target_active,
                                        Engine::Core::FightContext fight_context)
    -> CommanderFramingState {
  if (aiming_bow) {
    return CommanderFramingState::BowAim;
  }
  if (lock_target_active && fight_context == Engine::Core::FightContext::Duel) {
    return CommanderFramingState::DuelLock;
  }
  if (fight_context != Engine::Core::FightContext::None) {
    return CommanderFramingState::Melee;
  }
  return CommanderFramingState::Explore;
}

auto CommanderCameraRig::style_of(CommanderFramingState state) -> Style {
  switch (state) {
  case CommanderFramingState::BowAim:
    return {{2.10F, 0.58F, 0.70F, 48.0F, 0.0F, k_leash_on_foot, 0.0F}, 12.0F};
  // Low enough to see over the other man's head to what lies behind him, and near
  // enough that the two of them fill half the picture.
  case CommanderFramingState::DuelLock:
    return {{2.80F, 0.66F, 1.45F, 52.0F, 5.0F, k_leash_on_foot, 0.0F}, 6.0F};
  case CommanderFramingState::Melee:
    return {{4.20F, 1.75F, 1.50F, 60.0F, 16.5F, k_leash_on_foot, 0.0F}, 5.0F};
  // Low and further off, to see the wall above him.
  case CommanderFramingState::Climb:
    return {{4.90F, 0.85F, 0.0F, 62.0F, -2.0F, 1.0F, 1.0F}, 3.5F};
  // Over his head and past the ears of the horse.
  case CommanderFramingState::Saddle:
    return {{5.60F, 1.55F, 0.80F, 62.0F, 11.0F, 0.50F, 0.0F}, 3.0F};
  // The whole elephant under him.
  case CommanderFramingState::Howdah:
    return {{12.50F, 3.20F, 2.00F, 62.0F, 15.0F, 0.60F, 0.0F}, 2.6F};
  case CommanderFramingState::Explore:
    break;
  }
  return {{4.20F, 1.35F, 0.95F, 60.0F, 12.0F, k_leash_on_foot, 0.0F}, 3.0F};
}

void CommanderCameraRig::push(const QVector3D& blow) {
  QVector3D const speed = m_push.velocity + (blow * k_push_speed);
  m_push.velocity =
      speed * std::min(1.0F, k_push_max_speed / std::max(1.0e-4F, speed.length()));
}

auto CommanderCameraRig::lock_weight() const -> float {
  return std::clamp(m_lock_weight.value, 0.0F, 1.0F);
}

auto CommanderCameraRig::framing_for(const CommanderCameraInputs& inputs,
                                     CommanderFramingState previous)
    -> CommanderFramingState {
  // A mount keeps the same framing on the road and in a fight.
  if (inputs.mount && !inputs.aiming_bow) {
    return inputs.mount == Engine::Core::MountKind::Elephant
               ? CommanderFramingState::Howdah
               : CommanderFramingState::Saddle;
  }
  // From one wall to the next he is still climbing.
  if (inputs.wall_ahead ||
      (inputs.airborne && previous == CommanderFramingState::Climb)) {
    return CommanderFramingState::Climb;
  }
  return select_framing(inputs.bow_ready || inputs.aiming_bow,
                        inputs.lock_target_position.has_value(),
                        inputs.fight_context);
}

auto CommanderCameraRig::choose_framing(const CommanderCameraInputs& inputs)
    -> CommanderFramingState {
  bool const running = inputs.run_held && inputs.move_speed > 0.05F;
  m_run_share.pull(running ? 1.0F : 0.0F, k_run_share_omega, inputs.dt);

  const auto state = framing_for(inputs, m_trace.framing_state);
  Style style = style_of(state);
  if (state == CommanderFramingState::DuelLock) {
    // At sword reach the near shoulder can hide both weapons. Lift and
    // offset the boom before damping and clearance, keeping the manual yaw.
    auto const offset = *inputs.lock_target_position - inputs.commander_position;
    float const distance =
        std::hypot(offset.x(), offset.z()) / std::max(0.01F, inputs.commander_scale);
    float const close = std::clamp((3.8F - distance) / 2.4F, 0.0F, 1.0F);
    float const share = close * close * (3.0F - 2.0F * close) * lock_weight();
    style.framing.side += 0.70F * share;
    style.framing.up += 0.46F * share;
    style.framing.look_down += 3.0F * share;
  }
  if (state == CommanderFramingState::BowAim && !inputs.aiming_bow) {
    // Keep the eye on the same line before, during and after a draw.
    // Pull straight back along it for a wider view between arrows.
    style.framing.back = 3.35F;
    style.framing.fov = 60.0F;
  }
  float const close_view =
      state == CommanderFramingState::DuelLock ? k_close_duel_view : k_close_view;
  float const zoom = Game::Accessibility::CommanderInput::camera_distance_scale() *
                     (inputs.close_camera_mode ? close_view : 1.0F);
  if (!m_trace.valid) {
    m_framing.value = style.framing;
    m_zoom.value = zoom;
    return state;
  }
  m_zoom.pull(zoom, k_zoom_omega, inputs.dt);
  // As quick to leave the bow as to raise it.
  float const omega = std::lerp(
      style.omega, style_of(CommanderFramingState::BowAim).omega, m_aim_blend);
  for (auto const part : {&Framing::back,
                          &Framing::up,
                          &Framing::side,
                          &Framing::fov,
                          &Framing::look_down,
                          &Framing::leash,
                          &Framing::centred}) {

    critically_damped_step(m_framing.value.*part,
                           m_framing.velocity.*part,
                           style.framing.*part,
                           omega,
                           inputs.dt);
  }
  return state;
}

auto CommanderCameraRig::framing_now(const CommanderCameraInputs& inputs,
                                     const Comfort& comfort) const -> Framing {
  Framing framing = m_framing.value;
  float const zoom = (m_zoom.value - 1.0F) * from_hip();
  framing.back *= 1.0F + (m_zoom.value - 1.0F) * (1.0F - m_aim_blend);
  framing.up *= 1.0F + (zoom * k_zoom_rise_share);
  framing.side *= 1.0F + (zoom * k_zoom_side_share);
  framing.look_down += zoom * k_zoom_look_down;

  framing.back += k_run_pull_back * comfort.motion * from_hip() *
                  std::clamp(m_run_share.value, 0.0F, 1.0F);

  float const locked = lock_weight() * from_hip();
  float const size = m_foe ? std::clamp((m_foe->scale - k_big_foe_scale_from) /
                                            (k_big_foe_scale_to - k_big_foe_scale_from),
                                        0.0F,
                                        1.0F)
                           : 0.0F;
  framing.side += k_lock_side * locked;
  framing.back *= 1.0F + (k_big_foe_back * size * locked);
  framing.up *= 1.0F + (k_big_foe_up * size * locked);

  float const crowd = m_crowd * from_hip();
  framing.back += k_crowd_pull_back * crowd;
  framing.up += k_crowd_lift * crowd;
  framing.side *= 1.0F - (k_crowd_side_tuck * crowd);
  framing.look_down += k_crowd_look_down * crowd;

  // The boom rotates about the resting view while the reticle looks along
  // the actual pitch. Compensate for that angle as the lens slides in.
  float const travel =
      framing.back - style_of(CommanderFramingState::BowAim).framing.back;
  framing.up -=
      m_sight_blend * travel *
      std::tan(Game::Commander::k_commander_rest_view_pitch_degrees * k_deg2rad);

  auto const& blow = inputs.finishing_blow;
  float const lean = blow.presence * comfort.motion;
  float const side =
      std::lerp(k_finishing_side_start, k_finishing_side_end, blow.sweep);
  framing.side *= std::lerp(1.0F, side, lean);
  framing.back *= std::lerp(1.0F, k_finishing_back_share, lean);
  framing.up *= std::lerp(1.0F, k_finishing_up_share, lean);
  framing.fov *= std::lerp(1.0F, k_finishing_fov_share, lean);
  return framing;
}

auto CommanderCameraRig::advance_stride(const CommanderCameraInputs& inputs) -> bool {
  bool const moving = on_his_feet(inputs);
  m_stride +=
      ((moving ? 1.0F : 0.0F) - m_stride) * smooth_alpha(k_bob_decay, inputs.dt);
  m_breath_phase += k_breath_freq * 2.0F * k_pi * std::max(inputs.dt, 0.0F);
  if (!moving) {
    m_bob_phase = m_stride < 0.01F ? 0.0F : m_bob_phase;
    return false;
  }
  // Cadence follows distance. A gait switch alone must not move the lens.
  float const pace = std::clamp(
      (inputs.move_speed - k_walk_pace) / (k_run_pace - k_walk_pace), 0.0F, 1.0F);
  float const rate =
      inputs.move_speed * std::lerp(k_walk_bob_freq, k_run_bob_freq, pace);
  float const cycle_time =
      std::lerp(Animation::humanoid_walk_cycle_time_for_speed(inputs.move_speed),
                Animation::humanoid_run_cycle_time_for_speed(inputs.move_speed),
                pace);
  // Two alternating contacts per animation cycle. Don't play a flurry
  // of steps from an impulse faster than the legs can move.
  auto const steps = [](float phase) {
    return std::floor(phase / k_pi + 0.5F);
  };
  float const next =
      m_bob_phase + (std::min(rate, 2.0F * k_pi / cycle_time) * inputs.dt);
  bool const foot_landed = steps(next) > steps(m_bob_phase);
  m_bob_phase = std::fmod(next, 4.0F * k_pi);
  return foot_landed;
}

auto CommanderCameraRig::follow_feet(const CommanderCameraInputs& inputs,
                                     const Obstruction& obstruction,
                                     const View& view) -> QVector3D {
  float const dt = inputs.dt;
  QVector3D feet = inputs.commander_position;
  QVector3D to_the_middle;
  if (float const centred = m_framing.value.centred; centred > 0.001F) {
    // Seen from the side the middle of the lane is further from the lens, or nearer.
    QVector3D const across = inputs.wall_ahead.value_or(view.right);
    float const along_it = QVector3D::dotProduct(across, view.right);
    to_the_middle =
        across * (centred * along_it * along_it *
                  off_the_middle(obstruction, feet + shoulders_of(inputs), across));
  }
  if (!m_trace.valid) {
    m_to_the_middle = {.value = to_the_middle};
    feet += to_the_middle;
    m_anchor_height.value = feet.y();
    return feet;
  }
  // Past a balcony or the edge of a roof the middle is all at once somewhere else.
  m_to_the_middle.pull(to_the_middle, k_middle_omega, dt);
  feet += m_to_the_middle.value;
  // The lag left after this frame, never more than the leash.
  float const leash = m_framing.value.leash;
  float const kept = 1.0F - smooth_alpha(k_leash_taut_speed / leash, dt);
  float const lag_x = (m_trace.visual_anchor.x() - feet.x()) * kept;
  float const lag_z = (m_trace.visual_anchor.z() - feet.z()) * kept;
  float const share =
      std::min(1.0F, leash / std::max(1.0e-6F, std::hypot(lag_x, lag_z)));

  m_anchor_height.pull(feet.y(), k_height_follow_omega, dt);
  m_anchor_height.value = std::clamp(m_anchor_height.value,
                                     feet.y() - k_height_follow_max_lag,
                                     feet.y() + k_height_follow_max_lag);
  return {
      feet.x() + (lag_x * share), m_anchor_height.value, feet.z() + (lag_z * share)};
}

void CommanderCameraRig::follow_course(const CommanderCameraInputs& inputs,
                                       const CommanderCameraTrace& frame) {
  if (!m_trace.valid || inputs.dt <= 0.0F) {
    return;
  }
  // On a slope or a pitched roof his way goes up with the ground, and off its edge
  // down.
  QVector3D const gone = frame.visual_anchor - m_trace.visual_anchor;
  float const climbed = inputs.airborne || goes_over_ground(inputs) ? gone.y() : 0.0F;

  float const turned =
      Game::Systems::signed_yaw_delta(m_trace.yaw, frame.yaw) * k_deg2rad;

  float const follow = smooth_alpha(k_course_follow, inputs.dt);
  m_course.velocity +=
      (QVector3D(gone.x(), climbed, gone.z()) / inputs.dt - m_course.velocity) * follow;
  m_course.turn += ((turned / inputs.dt) - m_course.turn) * follow;
}

// Smooth the opponent relative to the player, in view space. Smoothing a
// world point leaves the camera aiming behind a circling or rushing fighter.
void CommanderCameraRig::follow_lock(const CommanderCameraInputs& inputs,
                                     const View& view,
                                     const QVector3D& anchor,
                                     float motion_scale) {
  if (!inputs.lock_target_position.has_value()) {
    float const travel = goes_over_ground(inputs)
                             ? std::clamp(inputs.move_speed / 3.0F, 0.0F, 1.0F)
                             : 0.0F;
    float const room = static_cast<float>(inputs.move_right_axis) * k_lead_side *
                       travel * motion_scale * from_hip();
    m_lead.pull(room, k_lock_omega, inputs.dt);
    m_lock_weight.pull(0.0F, k_lock_omega, inputs.dt);
    if (lock_weight() <= 0.001F) {
      m_foe.reset();
    }
    return;
  }
  QVector3D const offset =
      (*inputs.lock_target_position - anchor) / inputs.commander_scale;
  Foe const seen{.at = QVector3D(QVector3D::dotProduct(offset, view.right),
                                 offset.y(),
                                 QVector3D::dotProduct(offset, view.ahead)),
                 .scale = inputs.lock_target_scale / inputs.commander_scale};
  float const alignment =
      seen.at.z() / std::max(0.45F, std::hypot(seen.at.x(), seen.at.z()));
  float const t = std::clamp((alignment - k_lock_release_cos) /
                                 (k_lock_full_cos - k_lock_release_cos),
                             0.0F,
                             1.0F);
  Foe const from = m_foe.value_or(seen);
  float const follow = smooth_alpha(k_foe_follow, inputs.dt);
  m_foe = Foe{.at = from.at + ((seen.at - from.at) * follow),
              .scale = std::lerp(from.scale, seen.scale, follow)};
  m_lock_weight.pull(t * t * (3.0F - 2.0F * t), k_lock_omega, inputs.dt);
  m_lead.pull(0.0F, k_lock_omega, inputs.dt);
}

// With a wall at his back the lens would be drawn in until he hides the man he fights.
// So in a duel it goes round on its own side of him, along the wall, no further than to
// where it sees the two of them from the side.
auto CommanderCameraRig::stand_over(float shoulder,
                                    const Obstruction& obstruction,
                                    const QVector3D& pivot,
                                    const Framing& framing,
                                    const CommanderCameraInputs& inputs) -> Stand {
  constexpr float k_furthest_degrees = 60.0F;
  constexpr int k_steps = 12;
  constexpr float k_worth_a_step = 0.02F;
  // Skimming a curved wall the lens would be drawn in and let out again with every
  // step, so its boom leads away from the wall he stands at.
  constexpr float k_berth = CommanderCameraClearance::k_body_radius + 0.17F;
  auto const wall_at = [&](const QVector3D& point) {
    return Game::Systems::camera_body_clearance(obstruction, point);
  };
  float const beside_him = std::clamp(wall_at(pivot), 0.05F, k_berth);
  Stand best;
  int const steps = shoulder == 0.0F ? 0 : k_steps;
  for (int step = 0; step <= steps && best.room < 1.0F; ++step) {
    float const swing =
        shoulder * k_furthest_degrees * static_cast<float>(step) / k_steps;
    auto const lens = View(inputs, swing).to_lens(framing, framing.side * shoulder);
    QVector3D const eye = pivot + (lens * inputs.commander_scale);
    float room = Game::Systems::camera_boom_clear_fraction(obstruction, pivot, eye);
    for (float const along : {0.35F, 0.65F, 1.0F}) {
      room = std::min(room,
                      wall_at(pivot + ((eye - pivot) * along)) /
                          std::lerp(beside_him, k_berth, along));
    }
    if (room > best.room + k_worth_a_step) {
      best = {.swing = swing, .room = room};
    }
  }
  return best;
}

void CommanderCameraRig::choose_shoulder(const Obstruction& obstruction,
                                         const QVector3D& pivot,
                                         const View& view,
                                         const Framing& framing,
                                         const CommanderCameraInputs& inputs) {
  if (!m_trace.valid) {
    m_shoulder.value = m_shoulder_target = inputs.weapon_side;
  }
  m_shoulder_swap_cooldown = std::max(0.0F, m_shoulder_swap_cooldown - inputs.dt);
  if (m_shoulder_swap_cooldown <= 0.0F) {
    bool const in_a_duel = m_trace.framing_state == CommanderFramingState::DuelLock;
    auto const clearance = [&](float shoulder) {
      return in_a_duel ? stand_over(shoulder, obstruction, pivot, framing, inputs).room
                       : Game::Systems::camera_boom_clear_fraction(
                             obstruction,
                             pivot,
                             pivot + (view.to_lens(framing, framing.side * shoulder) *
                                      inputs.commander_scale));
    };
    float const side =
        better_shoulder(m_shoulder_target, inputs.weapon_side, clearance);
    m_shoulder_swap_cooldown = side != m_shoulder_target ? k_shoulder_swap_dwell : 0.0F;
    m_shoulder_target = side;
  }
  m_shoulder.pull(m_shoulder_target, k_shoulder_omega, inputs.dt);
}

// In a duel his look is tied to the other man, and a leap past him would whip the lens
// round with it. So the lens keeps to the world and comes after the two of them. The
// further it has fallen behind, the more of the turn it follows, or the nearer man
// would come to stand before the other.
void CommanderCameraRig::trail_the_duel(const CommanderCameraInputs& inputs) {
  constexpr float k_furthest_behind = 25.0F;
  if (m_trace.framing_state != CommanderFramingState::DuelLock) {
    return;
  }
  float const behind = std::abs(m_swing.value - m_swing_target) / k_furthest_behind;
  m_swing.value -= std::max(0.0F, 1.0F - behind) *
                   Game::Systems::signed_yaw_delta(m_looked, inputs.view_yaw_degrees);
  m_looked = inputs.view_yaw_degrees;
}

// A man on a wall leaps from it to one at his back, and there the lens would be in his
// way. So it goes round to look along the wall, whichever way is nearer and open: at
// once in a lane, and in a street as soon as he is steered off the wall. It stays there
// until he is off the walls. Which way the player steers him does not change.
void CommanderCameraRig::swing_round(const Obstruction& obstruction,
                                     const QVector3D& pivot,
                                     const Framing& framing,
                                     const CommanderCameraInputs& inputs) {
  constexpr float k_steered_off = -0.35F;
  auto const room = [&](float swing) {
    const auto offset = View(inputs, swing).to_lens(framing, 0.0F);
    return CommanderCameraClearance::swing_room(
        obstruction, pivot, pivot + offset * inputs.commander_scale);
  };
  auto const has_room = [&](float swing) {
    return room(swing) >= k_swing_room;
  };
  auto const must_go_round = [&](const QVector3D& into) {
    if (!has_room(m_swing_target)) {
      return true;
    }
    if (m_swing_target != 0.0F) {
      return false;
    }
    View const player(inputs, 0.0F);
    QVector3D const steered =
        (player.ahead * static_cast<float>(inputs.move_forward_axis)) +
        (player.right * static_cast<float>(inputs.move_right_axis));
    constexpr float k_alley = Engine::Core::CommanderClimbComponent::k_alley;
    return QVector3D::dotProduct(steered, into) < k_steered_off ||
           QVector3D::dotProduct(player.ahead, into) < 0.0F ||
           Game::Systems::building_clear_fraction(
               obstruction, pivot, pivot - (into * k_alley)) < 1.0F;
  };

  float const turned =
      Game::Systems::signed_yaw_delta(m_looked, inputs.view_yaw_degrees);
  m_looked = inputs.view_yaw_degrees;
  // Gone round, it turns with his look until the next step would have a wall draw it
  // in. There, and on its way round, it keeps to the world while his look goes on.
  constexpr float k_there = 2.0F;
  bool const in_a_duel = m_trace.framing_state == CommanderFramingState::DuelLock;
  bool const turns_with_him = std::abs(m_swing_target - m_swing.value) < k_there &&
                              room(m_swing.value + turned) >= 1.0F;
  if (m_swing_target != 0.0F && !turns_with_him) {
    m_swing_target -= turned;
    m_swing.value -= turned;
  }
  if (in_a_duel) {
    m_swing_target =
        stand_over(m_shoulder_target, obstruction, pivot, framing, inputs).swing;
  } else if (m_trace.framing_state != CommanderFramingState::Climb) {
    m_swing_target = 0.0F;
  } else if (inputs.wall_ahead && must_go_round(*inputs.wall_ahead)) {
    float const wall = Game::Systems::yaw_degrees_from_direction(
        inputs.wall_ahead->x(), inputs.wall_ahead->z());
    auto const along = [&](float quarter) {
      return Game::Systems::signed_yaw_delta(inputs.view_yaw_degrees, wall + quarter);
    };
    float const near =
        std::abs(along(90.0F)) <= std::abs(along(-90.0F)) ? 90.0F : -90.0F;
    // In a corner there may be no room along the wall either way, only straight behind.
    std::array const ways{along(near), along(-near), m_swing_target, along(0.0F)};
    auto const open = std::ranges::find_if(ways, has_room);
    m_swing_target = open != ways.end() ? *open : m_swing_target;
  }
  m_swing.pull(
      m_swing_target, in_a_duel ? k_duel_swing_omega : k_swing_omega, inputs.dt);
}

auto CommanderCameraRig::compose(const QVector3D& pivot,
                                 const View& view,
                                 const Framing& framing,
                                 const Comfort& comfort,
                                 float scale) const -> Shot {
  float const side = (framing.side * m_shoulder.value) +
                     (k_threat_bias_side * m_threat_bias * from_hip());
  // The stride and, standing still, the breath.
  float const sway = comfort.bob * (1.0F - (k_aim_sway_damping * m_aim_blend));
  float const sway_up =
      sway * ((std::sin(m_bob_phase) * k_bob_vert_amp * m_stride) +
              (std::sin(m_breath_phase) * k_breath_vert_amp * (1.0F - m_stride)));
  float const sway_right =
      sway * std::sin(m_bob_phase * 0.5F) * k_bob_lat_amp * m_stride;

  return {.eye = pivot + (view.to_lens(framing, side) + view.up * sway_up +
                          view.right * (sway_right + m_lead.value) +
                          m_push.value * comfort.impulse) *
                             scale,
          .sight =
              at_elevation(view.ahead, view.pitch - (framing.look_down * k_deg2rad))};
}

// It turns level, without pitching down as the gap closes, even at point blank range.
void CommanderCameraRig::look_between_them(const View& view,
                                           const QVector3D& anchor,
                                           float scale,
                                           Shot& shot) const {
  float const duel = lock_weight() * from_hip();
  if (!m_foe.has_value() || duel <= 0.001F) {
    return;
  }
  QVector3D const between = m_foe->at * k_foe_look_share;
  QVector3D const to_them = ((anchor - shot.eye) / scale) + view.right * between.x() +
                            view.ahead * between.z();
  float const reach = std::max(0.5F, QVector3D::dotProduct(to_them, view.ahead));
  QVector3D const toward_pair =
      (view.ahead * reach + view.right * QVector3D::dotProduct(to_them, view.right))
          .normalized();
  float const level = std::hypot(shot.sight.x(), shot.sight.z());
  float const elevation = std::clamp(between.y() / reach, -0.20F, 0.20F);
  float const far = std::clamp((m_foe->at.z() - 4.5F) / 9.0F, 0.0F, 1.0F);
  float const tilt = std::lerp(-0.045F, 0.12F, far) + elevation;
  QVector3D const at_pair =
      toward_pair * level + QVector3D(0.0F, shot.sight.y() + (tilt * level), 0.0F);
  shot.sight = (shot.sight + ((at_pair - shot.sight) * duel)).normalized();
}

// The lens is beside the bow. At rest, converge on the locked body's chest
// from the resolved shoulder. Use the player's heading and pitch offset so
// a manual correction still aims above, below or beside that body.
void CommanderCameraRig::converge_bow(const View& view,
                                      const QVector3D& anchor,
                                      float scale,
                                      Shot& shot) const {
  float const weight = lock_weight() * m_sight_blend;
  if (!m_foe.has_value() || weight <= 0.001F) {
    return;
  }
  QVector3D const foe = m_foe->at * scale;
  float const range = std::max(0.5F, std::hypot(foe.x(), foe.z()));
  float const chest = foe.y() + (Game::Systems::RpgCombat::k_hurt_body_chest_height *
                                 m_foe->scale * scale);
  QVector3D const line =
      anchor + view.ahead * range + QVector3D(0.0F, chest, 0.0F) - shot.eye;
  if (std::hypot(line.x(), line.z()) <= 0.01F) {
    return;
  }
  QVector3D const at_chest =
      at_elevation(line, std::clamp(elevation_of(line) + view.tilt, -1.45F, 1.45F));
  shot.sight = (shot.sight + ((at_chest - shot.sight) * weight)).normalized();
}

auto CommanderCameraRig::open_lens(const CommanderCameraInputs& inputs,
                                   const Comfort& comfort,
                                   float framed_fov) const -> float {
  float const wanted =
      (framed_fov * comfort.fov) +
      ((inputs.mount ? k_fov_gallop_boost : k_fov_run_boost) * comfort.motion *
       std::clamp(m_run_share.value, 0.0F, 1.0F)) +
      (inputs.dodge_rolling ? k_fov_leap_boost * comfort.impulse : 0.0F);
  if (!m_trace.valid) {
    return wanted;
  }
  float const limit = k_fov_max_degrees_per_second * std::max(inputs.dt, 0.0F);
  const float delta = (wanted - fov()) * smooth_alpha(k_fov_lerp, inputs.dt);
  return fov() + std::clamp(delta, -limit, limit);
}

auto CommanderCameraRig::update(Render::GL::Camera& camera,
                                const CommanderCameraInputs& inputs) -> bool {
  Engine::Core::Timing::ScopedAccumulator const scope(
      Engine::Core::Timing::commander_camera());
  namespace Settings = Game::Accessibility::CommanderInput;
  float const dt = inputs.dt;
  float const motion_scale = Game::Accessibility::MotionSettings::camera_motion_scale();
  Comfort const comfort{.motion = motion_scale,
                        .bob = Settings::head_bob_enabled() ? motion_scale : 0.0F,
                        .impulse =
                            Settings::camera_impulse_enabled() ? motion_scale : 0.0F,
                        .fov = Settings::field_of_view_scale()};
  trail_the_duel(inputs);
  View const view(inputs, m_swing.value);

  CommanderCameraTrace frame;
  frame.framing_state = choose_framing(inputs);
  float const response = smooth_alpha(k_aim_blend_rate, dt);
  m_aim_blend += ((inputs.aiming_bow ? 1.0F : 0.0F) - m_aim_blend) * response;
  // Drawing steadies the controls. Having the bow in hand already puts the
  // reticle on the aiming line, without applying the draw's sensitivity.
  bool const on_sight = frame.framing_state == CommanderFramingState::BowAim;
  m_sight_blend += ((on_sight ? 1.0F : 0.0F) - m_sight_blend) * response;
  bool const foot_landed = advance_stride(inputs);
  m_threat_bias += (inputs.threat_side_bias - m_threat_bias) *
                   smooth_alpha(k_threat_bias_follow, dt);
  m_crowd += (std::clamp(inputs.crowd_density, 0.0F, 1.0F) - m_crowd) *
             smooth_alpha(k_crowd_follow, dt);
  m_push.pull({}, k_push_omega, dt);
  Obstruction const obstruction{.buildings = inputs.buildings,
                                .terrain = inputs.terrain,
                                .world = inputs.world,
                                .shut_gates = inputs.shut_gates,
                                .radius = CommanderCameraClearance::k_body_radius};
  frame.yaw = view.yaw;
  frame.visual_anchor = follow_feet(inputs, obstruction, view);
  follow_course(inputs, frame);
  follow_lock(inputs, view, frame.visual_anchor, motion_scale);

  float const scale = inputs.commander_scale;
  Framing const framing = framing_now(inputs, comfort);
  frame.pivot = frame.visual_anchor + shoulders_of(inputs);

  choose_shoulder(obstruction, frame.pivot, view, framing, inputs);

  Shot shot = compose(frame.pivot, view, framing, comfort, scale);
  frame.eye_unconstrained = shot.eye;
  auto course = m_course;
  // When looking along a wall, predict no turn beyond the room available.
  if (m_swing_target != 0.0F) {
    course.turn = 0.0F;
  }
  const float boom_rise =
      m_clearance.resolve(obstruction, inputs, course, !m_trace.valid, frame);
  frame.target_unconstrained = frame.eye_unconstrained + (shot.sight * k_look_distance);
  shot.eye = frame.eye_resolved;
  look_between_them(view, frame.visual_anchor, scale, shot);
  shot.sight = kept_in_frame(
      frame.pivot, shot.eye, frame.eye_lift + (boom_rise * from_hip()), shot.sight);
  shot.sight = kept_beside(shot.sight,
                           inputs.commander_position - shot.eye,
                           std::clamp(framing.centred, 0.0F, 1.0F));
  converge_bow(view, frame.visual_anchor, scale, shot);
  auto const& blow = inputs.finishing_blow;
  if (blow.presence > 0.0F && !inputs.bow_ready && !inputs.aiming_bow) {
    // Aim from the eye left by wall clearance. Let a turn away from the
    // fight override the shot without changing the player's yaw or pitch.
    auto const pair = frame.pivot + (blow.focus - frame.pivot) * k_finishing_foe_share;
    auto const toward = (pair - shot.eye).normalized();
    float const alignment = std::max(0.0F, QVector3D::dotProduct(shot.sight, toward));
    float const weight = blow.presence * motion_scale * alignment;
    shot.sight = (shot.sight + (toward - shot.sight) * weight).normalized();
  }
  frame.fov = open_lens(inputs, comfort, framing.fov);

  QVector3D const target = shot.eye + (shot.sight * (k_look_distance * scale));
  camera.look_at(shot.eye, target, QVector3D(0.0F, 1.0F, 0.0F));
  camera.set_perspective(
      frame.fov, camera.get_aspect(), k_commander_near_plane, camera.get_far());
  m_forward = shot.sight;

  frame.valid = true;
  frame.commander_position = inputs.commander_position;
  frame.anchor_lag = (inputs.commander_position - frame.visual_anchor).length();
  frame.target_resolved = target;
  frame.crowd_lift = k_crowd_lift * m_crowd * from_hip() * scale;
  frame.pitch = inputs.view_pitch_degrees;
  if (dt > 0.0F) {
    frame.yaw_velocity = Game::Systems::signed_yaw_delta(m_trace.yaw, frame.yaw) / dt;
    frame.pitch_velocity = (frame.pitch - m_trace.pitch) / dt;
  }
  frame.ground_y = m_anchor_height.value;
  frame.framing_changed = frame.framing_state != m_trace.framing_state;
  frame.dt = dt;
  m_trace = frame;
  swing_round(obstruction, frame.pivot, framing, inputs);
  return foot_landed;
}

} // namespace App::Core
