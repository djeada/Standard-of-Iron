#include "app/commander/commander_camera_rig.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

#include "animation/locomotion_manifest.h"
#include "game/accessibility/commander_input_settings.h"
#include "game/accessibility/motion_settings.h"
#include "game/commander/commander_heading.h"
#include "game/core/component_commander.h"
#include "game/core/simulation_timing.h"
#include "game/map/terrain_service.h"
#include "game/systems/camera_obstruction.h"
#include "game/systems/rigid_bodies.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"
#include "scene/camera.h"

namespace App::Core {

using Game::Commander::CommanderFramingState;

namespace {

constexpr float k_pi = std::numbers::pi_v<float>;
constexpr float k_deg2rad = 0.017453292519943295F;

constexpr float k_focus_height = 1.45F;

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

// The stride does follow his gait.
constexpr float k_walk_pace = 3.0F;
constexpr float k_run_pace = 4.8F;

// Raised over the ground behind him the lens also looks down, so that he never
// sinks further than this below the middle of the picture.
constexpr float k_lowest_in_frame_degrees = 22.0F;
constexpr float k_steepest_look_degrees = 80.0F;

constexpr float k_eye_lift_omega = 10.0F;
// Within the clearance kept over the ground, so the eye may take its time.
constexpr float k_eye_lift_slack = 0.35F;

constexpr float k_breath_freq = 0.2F;
constexpr float k_breath_vert_amp = 0.005F;

constexpr float k_anchor_follow_rate = 24.0F;
constexpr float k_anchor_max_lag = 0.30F;

constexpr float k_focus_point_follow = 12.0F;
constexpr float k_focus_enemy_share = 0.56F;
constexpr float k_focus_blend_omega = 7.5F;
constexpr float k_occlusion_follow = 18.0F;

constexpr float k_fov_run_boost = 3.0F;
constexpr float k_fov_lerp = 5.0F;

constexpr float k_aim_blend_rate = 9.0F;
constexpr float k_framing_blend_omega = 12.0F;
constexpr float k_aim_sway_damping = 0.72F;

// Leaning in on a champion's fall: nearer, lower and through a longer lens,
// without turning the player's view.
constexpr float k_finishing_back_share = 0.70F;
constexpr float k_finishing_up_share = 0.62F;
constexpr float k_finishing_fov_share = 0.82F;

// An elephant or an engine fills the picture at the distance that suits a man,
// so the lens stands further off while one is locked.
constexpr float k_big_foe_scale_from = 0.9F;
constexpr float k_big_foe_scale_to = 2.0F;
constexpr float k_big_foe_back = 0.75F;
constexpr float k_big_foe_up = 0.30F;

constexpr float k_hit_kick_decay = 9.0F;
constexpr float k_hit_kick_dolly = 0.07F;

constexpr float k_hit_kick_rise = 30.0F;
constexpr float k_hit_kick_fov = 2.6F;

constexpr float k_hit_kick_max_degrees = 3.0F;
constexpr float k_fov_max_degrees_per_second = 45.0F;

constexpr float k_threat_bias_follow = 3.0F;

constexpr float k_shoulder_swap_below = 0.55F;
constexpr float k_shoulder_swap_margin = 0.30F;
constexpr float k_shoulder_follow = 5.0F;
constexpr float k_shoulder_swap_dwell = 0.6F;
constexpr float k_retracted_rise = 0.50F;

constexpr float k_crowd_follow = 1.6F;
constexpr float k_crowd_lift = 0.55F;
constexpr float k_crowd_pull_back = 0.45F;
constexpr float k_crowd_look_drop_share = 0.3F;
constexpr float k_crowd_side_tuck = 0.55F;
constexpr float k_threat_bias_side = 0.30F;

constexpr float k_focus_full_cos = 0.6428F;
constexpr float k_focus_release_cos = 0.0872F;

constexpr float k_zoom_rise_share = 0.85F;
constexpr float k_zoom_look_drop = 0.55F;

constexpr float k_camera_body_radius = 0.28F;

constexpr float k_camera_depenetration_margin = 0.14F;

constexpr float k_camera_min_boom = 0.55F;
constexpr float k_camera_boom_backoff = 0.06F;

constexpr float k_camera_boom_release_speed = 6.0F;

constexpr float k_commander_near_plane = 0.05F;
constexpr float k_camera_terrain_clearance = 0.55F;

constexpr int k_camera_terrain_samples = 8;
constexpr float k_camera_terrain_max_lift = 2.5F;
// What stands no higher than this above the pivot (a wagon and its horse, a
// statue, a cart, a boulder) the camera looks over: it lifts the eye clear of
// the top instead of retracting into the commander's head. Taller things (a
// tent, a ruin, a house) still shorten the boom.
constexpr float k_camera_see_over_height = 0.95F;
constexpr float k_camera_see_over_clearance = 0.45F;
constexpr float k_camera_see_over_max_lift = 1.6F;

auto smooth_alpha(float rate, float dt) -> float {
  return 1.0F - std::exp(-rate * std::max(dt, 0.0F));
}

// Visits the ground under the boom from `pivot` to `eye`. `rise` is how much
// higher the eye would have to be for its line to clear the ground there.
template <typename Visit>
void for_each_ground_rise(const CommanderCameraInputs& inputs,
                          const QVector3D& pivot,
                          const QVector3D& eye,
                          Visit&& visit) {
  if (inputs.terrain == nullptr || !inputs.terrain->is_initialized()) {
    return;
  }
  QVector3D const boom = eye - pivot;
  for (int sample = 1; sample <= k_camera_terrain_samples; ++sample) {
    float const along =
        static_cast<float>(sample) / static_cast<float>(k_camera_terrain_samples);
    QVector3D const point = pivot + (boom * along);
    float const ground =
        inputs.terrain->resolve_surface_world_y(point.x(), point.z(), 0.0F, point.y());
    visit(along, ((ground + k_camera_terrain_clearance) - point.y()) / along);
  }
}

// How much of the boom can stay when the ground behind him rises further than
// the eye may be lifted. It shrinks from the whole boom as the ground rises and
// never jumps to where the ground first gets in the way.
auto terrain_clear_share(const CommanderCameraInputs& inputs,
                         const QVector3D& pivot,
                         const QVector3D& eye) -> float {
  constexpr float k_sample_share = 1.0F / static_cast<float>(k_camera_terrain_samples);
  float share = 1.0F;
  for_each_ground_rise(inputs, pivot, eye, [&share](float along, float rise) {
    if (rise > k_camera_terrain_max_lift) {
      share = std::min(
          share, std::max(k_camera_terrain_max_lift / rise, along - k_sample_share));
    }
  });
  return share;
}

struct EyeLift {
  float metres{0.0F};
  bool terrain_sight_clear{true};
};

// How far the eye must rise for the boom from `pivot` to clear the ground under
// it and anything low it crosses: a rigid unit body or a prop the camera sees
// over. These are lifted over, never retracted into: none is tall enough to
// justify losing the commander from view.
auto required_eye_lift(const CommanderCameraInputs& inputs,
                       const Game::Systems::CameraObstructionField& obstruction,
                       const QVector3D& pivot,
                       const QVector3D& eye) -> EyeLift {
  EyeLift lift;
  float required = 0.0F;
  for_each_ground_rise(inputs, pivot, eye, [&required](float, float rise) {
    required = std::max(required, rise);
  });
  lift.metres = std::min(required, k_camera_terrain_max_lift);
  lift.terrain_sight_clear = required <= k_camera_terrain_max_lift;
  std::optional<float> top = Game::Systems::rigid_body_top_under(
      inputs.world, pivot, eye, k_camera_body_radius);
  // Nothing is gained by rising part of the way up a siege tower.
  if (top.has_value() && *top - eye.y() > k_camera_see_over_max_lift) {
    top.reset();
  }
  if (auto const prop =
          Game::Systems::camera_see_over_top_under(obstruction, pivot, eye)) {
    top = std::max(top.value_or(*prop), *prop);
  }
  if (top.has_value()) {
    lift.metres = std::max(lift.metres,
                           std::clamp((*top + k_camera_see_over_clearance) - eye.y(),
                                      0.0F,
                                      k_camera_see_over_max_lift));
  }
  return lift;
}

// The look target after tilting the view down for the part of the drop to him
// that the eye's lift has added. Where the player looks is left alone.
auto kept_in_frame(const QVector3D& pivot,
                   const QVector3D& eye,
                   float eye_lift,
                   const QVector3D& target) -> QVector3D {
  constexpr float k_degrees = 57.29577951308232F;
  const auto elevation = [](const QVector3D& line) {
    return std::atan2(line.y(), std::hypot(line.x(), line.z())) * k_degrees;
  };
  QVector3D const view = target - eye;
  float const looking = elevation(view);
  float const below = looking - elevation(pivot - eye);
  float const unlifted =
      looking - elevation(pivot - (eye - QVector3D(0.0F, eye_lift, 0.0F)));
  float const tilt = below - std::max(k_lowest_in_frame_degrees, unlifted);
  float const planar = std::hypot(view.x(), view.z());
  if (tilt <= 0.0F || planar < 1.0e-4F) {
    return target;
  }
  float const tilted = std::max(looking - tilt, -k_steepest_look_degrees) / k_degrees;
  float const length = view.length();
  float const planar_scale = length * std::cos(tilted) / planar;
  return eye + QVector3D(view.x() * planar_scale,
                         length * std::sin(tilted),
                         view.z() * planar_scale);
}

void critically_damped_step(
    float& value, float& velocity, float target, float omega, float dt) {
  float const step = omega * std::max(dt, 0.0F);
  float const decay =
      1.0F / (1.0F + step + (0.48F * step * step) + (0.235F * step * step * step));
  float const change = value - target;
  float const pull = (velocity + (omega * change)) * std::max(dt, 0.0F);
  velocity = (velocity - (omega * pull)) * decay;
  value = target + ((change + pull) * decay);
}

auto signed_degrees_between(float target, float current) -> float {
  float diff = target - current;
  while (diff > 180.0F) {
    diff -= 360.0F;
  }
  while (diff < -180.0F) {
    diff += 360.0F;
  }
  return diff;
}

} // namespace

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

auto CommanderCameraRig::framing_for(CommanderFramingState state,
                                     bool close_camera_mode) -> Framing {
  switch (state) {
  case CommanderFramingState::BowAim:
    return {2.10F, 0.58F, 0.70F, 14.0F, 48.0F, 0.0F};
  case CommanderFramingState::DuelLock:
    return close_camera_mode ? Framing{2.30F, 0.95F, 0.95F, 4.6F, 60.0F, 1.45F}
                             : Framing{2.70F, 1.05F, 1.10F, 5.0F, 62.0F, 1.20F};
  case CommanderFramingState::Melee:
    return close_camera_mode ? Framing{2.45F, 1.20F, 1.02F, 5.0F, 61.0F, 1.55F}
                             : Framing{3.20F, 1.34F, 1.30F, 5.6F, 63.0F, 1.35F};
  case CommanderFramingState::Explore:
    break;
  }
  return close_camera_mode ? Framing{2.25F, 0.75F, 0.72F, 5.2F, 64.0F, 1.30F}
                           : Framing{3.10F, 1.15F, 0.90F, 6.0F, 68.0F, 1.00F};
}

void CommanderCameraRig::reset() {
  m_framing_state = CommanderFramingState::Explore;
  m_framing_current = {};
  m_framing_velocity = {0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F};
  m_framing_valid = false;
  m_bob_phase = 0.0F;
  m_bob_amplitude = 0.0F;
  m_breath_phase = 0.0F;
  m_idle_presence = 1.0F;
  m_eye_lift = 0.0F;
  m_eye_lift_velocity = 0.0F;
  m_ceiling_drop = 0.0F;
  m_ceiling_drop_velocity = 0.0F;
  m_run_share = 0.0F;
  m_run_share_velocity = 0.0F;
  m_anchor_height_velocity = 0.0F;
  m_fov_current = 75.0F;
  m_aim_blend = 0.0F;
  m_hit_impact_kick = 0.0F;
  m_hit_kick_dolly_envelope = 0.0F;
  m_threat_bias_smooth = 0.0F;
  m_crowd_smooth = 0.0F;
  m_shoulder = 1.0F;
  m_shoulder_target = 1.0F;
  m_shoulder_swap_cooldown = 0.0F;
  m_smooth_valid = false;
  m_forward_valid = false;
  m_state = {};
  m_focus_point_valid = false;
  m_focus_weight_smooth = 0.0F;
  m_focus_side_nudge_smooth = 0.0F;
  m_focus_weight_velocity = 0.0F;
  m_focus_side_nudge_velocity = 0.0F;
  m_occlusion_fraction = 1.0F;
  m_trace = {};
}

void CommanderCameraRig::add_impact_kick(float strength) {
  m_hit_impact_kick = std::max(m_hit_impact_kick, strength);
}

auto CommanderCameraRig::update(Render::GL::Camera& camera,
                                const CommanderCameraInputs& inputs) -> bool {
  Engine::Core::Timing::ScopedAccumulator const scope(
      Engine::Core::Timing::commander_camera());
  float const dt = inputs.dt;
  bool const moving =
      inputs.move_speed > 0.05F && !inputs.airborne && !inputs.dodge_rolling;
  float const motion_scale = Game::Accessibility::MotionSettings::camera_motion_scale();
  float const bob_scale =
      Game::Accessibility::CommanderInput::head_bob_enabled() ? motion_scale : 0.0F;
  float const impulse_scale =
      Game::Accessibility::CommanderInput::camera_impulse_enabled() ? motion_scale
                                                                    : 0.0F;
  float const fov_scale = Game::Accessibility::CommanderInput::field_of_view_scale();

  float const yaw_step = signed_degrees_between(inputs.view_yaw_degrees, m_state.yaw);
  float const pitch_step = inputs.view_pitch_degrees - m_state.pitch;
  m_state.yaw_velocity = dt > 0.0F ? yaw_step / dt : 0.0F;
  m_state.pitch_velocity = dt > 0.0F ? pitch_step / dt : 0.0F;
  m_state.yaw = inputs.view_yaw_degrees;
  m_state.pitch = inputs.view_pitch_degrees;

  critically_damped_step(m_run_share,
                         m_run_share_velocity,
                         inputs.run_held && inputs.move_speed > 0.05F ? 1.0F : 0.0F,
                         k_run_share_omega,
                         dt);
  float const run_share = std::clamp(m_run_share, 0.0F, 1.0F);

  CommanderFramingState const previous_framing_state = m_framing_state;
  m_framing_state = select_framing(
      inputs.aiming_bow, inputs.lock_target_active, inputs.fight_context);
  Framing framing_target = framing_for(m_framing_state, inputs.close_camera_mode);
  if (m_framing_state != CommanderFramingState::BowAim) {

    float const zoom = Game::Accessibility::CommanderInput::camera_distance_scale();
    framing_target.back *= zoom;
    framing_target.back +=
        (inputs.close_camera_mode ? 0.18F : 0.44F) * motion_scale * run_share;
    framing_target.up *= 1.0F + ((zoom - 1.0F) * k_zoom_rise_share);
    framing_target.look_drop += (zoom - 1.0F) * k_zoom_look_drop;
  }
  if (inputs.lock_target_position.has_value()) {
    float const size = std::clamp((inputs.lock_target_scale - k_big_foe_scale_from) /
                                      (k_big_foe_scale_to - k_big_foe_scale_from),
                                  0.0F,
                                  1.0F);
    framing_target.back *= 1.0F + (k_big_foe_back * size);
    framing_target.up *= 1.0F + (k_big_foe_up * size);
  }
  float const lean = std::clamp(inputs.finishing_blow, 0.0F, 1.0F) * motion_scale;
  framing_target.back *= std::lerp(1.0F, k_finishing_back_share, lean);
  framing_target.up *= std::lerp(1.0F, k_finishing_up_share, lean);
  framing_target.fov *= std::lerp(1.0F, k_finishing_fov_share, lean);
  if (!m_framing_valid) {
    m_framing_current = framing_target;
    m_framing_velocity = {0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F};
    m_framing_valid = true;

    m_fov_current = framing_target.fov * fov_scale;
  } else {
    critically_damped_step(m_framing_current.back,
                           m_framing_velocity.back,
                           framing_target.back,
                           k_framing_blend_omega,
                           dt);
    critically_damped_step(m_framing_current.up,
                           m_framing_velocity.up,
                           framing_target.up,
                           k_framing_blend_omega,
                           dt);
    critically_damped_step(m_framing_current.side,
                           m_framing_velocity.side,
                           framing_target.side,
                           k_framing_blend_omega,
                           dt);
    critically_damped_step(m_framing_current.distance,
                           m_framing_velocity.distance,
                           framing_target.distance,
                           k_framing_blend_omega,
                           dt);
    critically_damped_step(m_framing_current.fov,
                           m_framing_velocity.fov,
                           framing_target.fov,
                           k_framing_blend_omega,
                           dt);
    critically_damped_step(m_framing_current.look_drop,
                           m_framing_velocity.look_drop,
                           framing_target.look_drop,
                           k_framing_blend_omega,
                           dt);
  }

  m_aim_blend += ((inputs.aiming_bow ? 1.0F : 0.0F) - m_aim_blend) *
                 smooth_alpha(k_aim_blend_rate, dt);
  float const aim_blend = std::clamp(m_aim_blend, 0.0F, 1.0F);
  float const sway_scale = 1.0F - (k_aim_sway_damping * aim_blend);

  // Cadence follows distance. A gait switch alone must not move the lens.
  float const bob_alpha = smooth_alpha(k_bob_decay, dt);
  m_bob_amplitude += ((moving ? bob_scale : 0.0F) - m_bob_amplitude) * bob_alpha;
  bool foot_landed = false;
  if (moving) {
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
    auto const step = [](float phase) {
      return std::floor(phase / k_pi + 0.5F);
    };
    float const next = m_bob_phase + std::min(rate, 2.0F * k_pi / cycle_time) * dt;
    foot_landed = step(next) > step(m_bob_phase);
    m_bob_phase = std::fmod(next, 4.0F * k_pi);
  } else if (m_idle_presence > 0.99F) {
    m_bob_phase = 0.0F;
  }
  float const bob = m_bob_amplitude * sway_scale;
  float const bob_v = std::sin(m_bob_phase) * k_bob_vert_amp * bob;
  float const bob_l = std::sin(m_bob_phase * 0.5F) * k_bob_lat_amp * bob;

  m_breath_phase += k_breath_freq * 2.0F * k_pi * std::max(dt, 0.0F);

  float const idle_target = moving ? 0.0F : 1.0F;
  m_idle_presence += (idle_target - m_idle_presence) * bob_alpha;
  float const breath_v = std::sin(m_breath_phase) * k_breath_vert_amp * bob_scale *
                         m_idle_presence * sway_scale;

  m_threat_bias_smooth += (inputs.threat_side_bias - m_threat_bias_smooth) *
                          smooth_alpha(k_threat_bias_follow, dt);
  m_crowd_smooth += (std::clamp(inputs.crowd_density, 0.0F, 1.0F) - m_crowd_smooth) *
                    smooth_alpha(k_crowd_follow, dt);
  float const crowd = m_crowd_smooth * (1.0F - aim_blend);
  float const crowd_lift = k_crowd_lift * crowd;

  m_hit_impact_kick *= std::exp(-k_hit_kick_decay * std::max(dt, 0.0F));
  if (m_hit_impact_kick < 0.001F) {
    m_hit_impact_kick = 0.0F;
  }
  float const hit_kick = m_hit_impact_kick * impulse_scale;
  m_hit_kick_dolly_envelope +=
      (hit_kick - m_hit_kick_dolly_envelope) * smooth_alpha(k_hit_kick_rise, dt);

  float const framing_fov = (m_framing_current.fov * fov_scale) +
                            (k_fov_run_boost * motion_scale * run_share) +
                            (inputs.dodge_fov_kick * impulse_scale);

  float const yaw_rad = inputs.view_yaw_degrees * k_deg2rad;
  float const pitch_rad = inputs.view_pitch_degrees * k_deg2rad;
  float const pitch_cos = std::cos(pitch_rad);
  QVector3D const forward_vec(std::sin(yaw_rad) * pitch_cos,
                              std::sin(pitch_rad),
                              std::cos(yaw_rad) * pitch_cos);
  QVector3D const flat_forward(std::sin(yaw_rad), 0.0F, std::cos(yaw_rad));
  QVector3D const flat_right(-flat_forward.z(), 0.0F, flat_forward.x());

  float const orbit_pitch = (inputs.view_pitch_degrees -
                             Game::Commander::k_commander_rest_view_pitch_degrees) *
                            k_deg2rad;
  QVector3D const orbit_back = -flat_forward * std::cos(orbit_pitch) -
                               QVector3D(0.0F, std::sin(orbit_pitch), 0.0F);
  QVector3D const orbit_up = QVector3D(0.0F, std::cos(orbit_pitch), 0.0F) -
                             flat_forward * std::sin(orbit_pitch);

  QVector3D const commander_position = inputs.commander_position;
  if (!m_state.anchor_valid) {
    m_state.visual_anchor = commander_position;
    m_state.anchor_valid = true;
  } else {
    float const planar_alpha = smooth_alpha(k_anchor_follow_rate, dt);
    QVector3D anchor = m_state.visual_anchor;
    anchor.setX(anchor.x() + (commander_position.x() - anchor.x()) * planar_alpha);
    anchor.setZ(anchor.z() + (commander_position.z() - anchor.z()) * planar_alpha);

    float const lag_x = anchor.x() - commander_position.x();
    float const lag_z = anchor.z() - commander_position.z();
    float const planar_lag = std::hypot(lag_x, lag_z);
    if (planar_lag > k_anchor_max_lag) {
      float const shrink = k_anchor_max_lag / planar_lag;
      anchor.setX(commander_position.x() + (lag_x * shrink));
      anchor.setZ(commander_position.z() + (lag_z * shrink));
    }
    float height = anchor.y();
    critically_damped_step(height,
                           m_anchor_height_velocity,
                           commander_position.y(),
                           k_height_follow_omega,
                           dt);
    anchor.setY(std::clamp(height,
                           commander_position.y() - k_height_follow_max_lag,
                           commander_position.y() + k_height_follow_max_lag));
    m_state.visual_anchor = anchor;
  }

  QVector3D const pivot = m_state.visual_anchor + QVector3D(0.0F, k_focus_height, 0.0F);

  Game::Systems::CameraObstructionField const obstruction{
      .buildings = inputs.buildings,
      .terrain = inputs.terrain,
      .shut_gates = inputs.shut_gates,
      .radius = k_camera_body_radius,
      .see_over_below_y = pivot.y() + k_camera_see_over_height};

  // Smooth the opponent relative to the player, in view space. Smoothing a
  // world point leaves the camera aiming behind a circling or rushing fighter.
  float focus_target = 0.0F;
  float const travel = moving ? std::clamp(inputs.move_speed / 3.0F, 0.0F, 1.0F) : 0.0F;
  float lead = static_cast<float>(inputs.move_right_axis) *
               (inputs.close_camera_mode ? 0.16F : 0.32F) * travel * motion_scale *
               (1.0F - aim_blend);
  if (inputs.lock_target_position.has_value()) {
    QVector3D const offset = *inputs.lock_target_position - m_state.visual_anchor;
    QVector3D const local(QVector3D::dotProduct(offset, flat_right),
                          offset.y(),
                          QVector3D::dotProduct(offset, flat_forward));
    float const alignment =
        local.z() / std::max(0.45F, std::hypot(local.x(), local.z()));
    float const t = std::clamp((alignment - k_focus_release_cos) /
                                   (k_focus_full_cos - k_focus_release_cos),
                               0.0F,
                               1.0F);
    focus_target = t * t * (3.0F - 2.0F * t);
    lead = 0.0F;
    if (!m_focus_point_valid) {
      m_focus_offset_smooth = local;
      m_focus_point_valid = true;
    } else {
      m_focus_offset_smooth +=
          (local - m_focus_offset_smooth) * smooth_alpha(k_focus_point_follow, dt);
    }
  }
  critically_damped_step(m_focus_weight_smooth,
                         m_focus_weight_velocity,
                         focus_target,
                         k_focus_blend_omega,
                         dt);
  critically_damped_step(m_focus_side_nudge_smooth,
                         m_focus_side_nudge_velocity,
                         lead,
                         k_focus_blend_omega,
                         dt);
  float const lock_weight = std::clamp(m_focus_weight_smooth, 0.0F, 1.0F);
  float const focus_weight = lock_weight * (1.0F - aim_blend);
  if (lock_weight <= 0.001F && !inputs.lock_target_position.has_value()) {
    m_focus_point_valid = false;
  }

  float const lock_side = (inputs.close_camera_mode ? 0.78F : 1.02F) * focus_weight;
  float const shoulder_side =
      (m_framing_current.side + lock_side) * (1.0F - (k_crowd_side_tuck * crowd));
  if (inputs.terrain != nullptr || inputs.buildings != nullptr ||
      inputs.world != nullptr) {
    auto shoulder_clearance = [&](float shoulder) {
      QVector3D const eye = pivot + orbit_back * m_framing_current.back +
                            orbit_up * (m_framing_current.up + crowd_lift) +
                            flat_right * (shoulder_side * shoulder);
      return Game::Systems::camera_boom_clear_fraction(obstruction, pivot, eye);
    };
    m_shoulder_swap_cooldown = std::max(0.0F, m_shoulder_swap_cooldown - dt);
    float const held = shoulder_clearance(m_shoulder_target);
    if (m_shoulder_swap_cooldown <= 0.0F) {
      if (held < k_shoulder_swap_below) {
        float best_side = m_shoulder_target;
        float best_clear = held;
        for (float const candidate : {1.0F, -1.0F, 0.0F}) {
          if (candidate == m_shoulder_target) {
            continue;
          }
          float const clear = shoulder_clearance(candidate);
          if (clear > best_clear + k_shoulder_swap_margin) {
            best_side = candidate;
            best_clear = clear;
          }
        }
        if (best_side != m_shoulder_target) {
          m_shoulder_target = best_side;
          m_shoulder_swap_cooldown = k_shoulder_swap_dwell;
        }
      } else if (m_shoulder_target < 1.0F && shoulder_clearance(1.0F) >= 1.0F) {
        m_shoulder_target = 1.0F;
        m_shoulder_swap_cooldown = k_shoulder_swap_dwell;
      }
    }
  }
  m_shoulder += (m_shoulder_target - m_shoulder) * smooth_alpha(k_shoulder_follow, dt);

  float const side_offset =
      (shoulder_side * m_shoulder) +
      (k_threat_bias_side * m_threat_bias_smooth * (1.0F - aim_blend));
  QVector3D eye_desired =
      pivot + orbit_back * (m_framing_current.back + (k_crowd_pull_back * crowd)) +
      orbit_up * (m_framing_current.up + crowd_lift + bob_v + breath_v) +
      flat_right * (side_offset + bob_l);
  eye_desired -= flat_forward * (k_hit_kick_dolly * m_hit_kick_dolly_envelope);

  eye_desired += flat_right * m_focus_side_nudge_smooth;

  QVector3D const free_ray =
      forward_vec * m_framing_current.distance -
      orbit_up * ((m_framing_current.look_drop * (1.0F - aim_blend)) +
                  (crowd_lift * k_crowd_look_drop_share));
  QVector3D target_desired = eye_desired + free_ray;
  if (m_focus_point_valid && focus_weight > 0.001F) {
    // Look between the two bodies from the actual shoulder. Turn horizontally
    // without pitching down as the gap closes, even at point blank range.
    QVector3D const local = m_focus_offset_smooth * k_focus_enemy_share;
    float const reach = std::max(0.5F, m_framing_current.back + local.z());
    QVector3D const toward_pair =
        (flat_forward * reach + flat_right * (local.x() - side_offset)).normalized();
    float const horizontal = std::hypot(free_ray.x(), free_ray.z());
    float const elevation = std::clamp(local.y() / reach, -0.20F, 0.20F);
    float const far = std::clamp((m_focus_offset_smooth.z() - 4.5F) / 9.0F, 0.0F, 1.0F);
    float const tilt = std::lerp(-0.045F, 0.12F, far) + elevation;
    QVector3D const duel_ray = toward_pair * horizontal +
                               QVector3D(0.0F, free_ray.y() + tilt * horizontal, 0.0F);
    target_desired += (duel_ray - free_ray) * focus_weight;
  }

  // Under an arcade the lens comes down to his shoulder and looks along the
  // walk with him. Above the ceiling it would see only the roof he is under.
  constexpr float k_ceiling_clearance = 0.06F;
  // The lens can be under the walk he has just stepped out of, too.
  auto ceiling = Game::Systems::camera_ceiling_over(obstruction, pivot);
  if (auto const behind = Game::Systems::camera_ceiling_over(
          obstruction, QVector3D(eye_desired.x(), pivot.y(), eye_desired.z()))) {
    ceiling = ceiling ? std::min(*ceiling, *behind) : *behind;
  }
  float const lid = ceiling ? *ceiling - k_camera_body_radius - k_ceiling_clearance
                            : std::numeric_limits<float>::infinity();
  critically_damped_step(m_ceiling_drop,
                         m_ceiling_drop_velocity,
                         std::max(0.0F, eye_desired.y() - lid),
                         k_eye_lift_omega,
                         dt);
  m_ceiling_drop = std::max(m_ceiling_drop, 0.0F);
  eye_desired.setY(eye_desired.y() - m_ceiling_drop);

  QVector3D const eye_unconstrained = eye_desired;
  QVector3D const target_unconstrained = target_desired;

  float const boom_length = (eye_unconstrained - pivot).length();
  float const boom_floor =
      boom_length > k_camera_min_boom ? k_camera_min_boom / boom_length : 1.0F;

  float const terrain_clear = terrain_clear_share(inputs, pivot, eye_unconstrained);
  float const body_clear_fraction =
      Game::Systems::camera_boom_clear_fraction(obstruction, pivot, eye_desired);
  float const clear_fraction = std::min(body_clear_fraction, terrain_clear);
  float occlusion_target =
      clear_fraction < 1.0F
          ? std::clamp(clear_fraction - k_camera_boom_backoff, boom_floor, 1.0F)
          : 1.0F;
  // Close behind him the lens rises to look over his shoulder, under any ceiling.
  auto const retracted_rise = [&](float fraction) {
    float const height = std::lerp(pivot.y(), eye_unconstrained.y(), fraction);
    return std::min(k_retracted_rise * (1.0F - fraction), std::max(0.0F, lid - height));
  };
  auto const retracted_eye = [&](float fraction) {
    return pivot + ((eye_unconstrained - pivot) * fraction) +
           QVector3D(0.0F, retracted_rise(fraction), 0.0F);
  };
  {
    constexpr int k_retract_steps = 12;
    for (int step = 0; step <= k_retract_steps; ++step) {
      float const fraction = occlusion_target - ((occlusion_target - boom_floor) *
                                                 static_cast<float>(step) /
                                                 static_cast<float>(k_retract_steps));
      if (Game::Systems::camera_body_clearance(obstruction, retracted_eye(fraction)) >=
          k_camera_body_radius) {
        occlusion_target = fraction;
        break;
      }
      if (step == k_retract_steps) {
        occlusion_target = boom_floor;
      }
    }
  }

  if (!m_smooth_valid || occlusion_target < m_occlusion_fraction) {
    m_occlusion_fraction = occlusion_target;
  } else {
    float const eased =
        m_occlusion_fraction + (occlusion_target - m_occlusion_fraction) *
                                   smooth_alpha(k_occlusion_follow, dt);
    float const release_step =
        boom_length > 1.0e-4F
            ? (k_camera_boom_release_speed * std::max(dt, 0.0F)) / boom_length
            : 1.0F;
    m_occlusion_fraction = std::min(eased, m_occlusion_fraction + release_step);
  }
  eye_desired = retracted_eye(m_occlusion_fraction);

  if (Game::Systems::camera_body_clearance(obstruction, eye_desired) <
      k_camera_body_radius) {
    Game::Systems::CameraObstructionField escape = obstruction;
    escape.radius += k_camera_depenetration_margin;
    QVector3D const pushed =
        Game::Systems::camera_depenetrated_point(escape, eye_desired);
    float const planar_before =
        std::hypot(eye_desired.x() - pivot.x(), eye_desired.z() - pivot.z());
    float const push_x = pushed.x() - pivot.x();
    float const push_z = pushed.z() - pivot.z();
    float const planar_after = std::hypot(push_x, push_z);
    QVector3D resolved = pushed;
    if (planar_after > planar_before && planar_after > 1.0e-4F) {
      float const shrink = planar_before / planar_after;
      const QVector3D capped(
          pivot.x() + push_x * shrink, pushed.y(), pivot.z() + push_z * shrink);
      if (Game::Systems::camera_body_clearance(obstruction, capped) >=
              k_camera_body_radius ||
          Game::Systems::camera_body_clearance(obstruction, pivot) < 0.0F) {
        resolved = capped;
      }
    }
    eye_desired = resolved;
  }

  auto lift = required_eye_lift(inputs, obstruction, pivot, eye_desired);
  if (ceiling) {
    // There is no looking over what stands between him and the street.
    lift.metres = 0.0F;
  }
  critically_damped_step(
      m_eye_lift, m_eye_lift_velocity, lift.metres, k_eye_lift_omega, dt);
  m_eye_lift = std::max({m_eye_lift, lift.metres - k_eye_lift_slack, 0.0F});
  eye_desired.setY(eye_desired.y() + m_eye_lift);
  bool const terrain_sight_clear = lift.terrain_sight_clear;

  target_desired += eye_desired - eye_unconstrained;
  float const raised =
      m_eye_lift + (retracted_rise(m_occlusion_fraction) * (1.0F - aim_blend));
  target_desired = kept_in_frame(pivot, eye_desired, raised, target_desired);

  // The lens is beside the bow. At rest, converge on the locked body's chest
  // from the resolved shoulder. Use the player's heading and pitch offset so
  // a manual correction still aims above, below or beside that body.
  float const bow_weight = lock_weight * aim_blend;
  if (m_focus_point_valid && bow_weight > 0.001F) {
    auto const& local = m_focus_offset_smooth;
    float const range = std::max(0.5F, std::hypot(local.x(), local.z()));
    float const height =
        Game::Systems::RpgCombat::k_hurt_body_chest_height * inputs.lock_target_scale;
    QVector3D const chest = m_state.visual_anchor + flat_forward * range +
                            QVector3D(0.0F, local.y() + height, 0.0F);
    QVector3D const sight = chest - eye_desired;
    QVector3D const flat(sight.x(), 0.0F, sight.z());
    if (flat.lengthSquared() > 0.0001F) {
      float const angle =
          std::clamp(std::atan2(sight.y(), flat.length()) + orbit_pitch, -1.45F, 1.45F);
      QVector3D const direction =
          flat.normalized() * std::cos(angle) + QVector3D(0.0F, std::sin(angle), 0.0F);
      target_desired += (direction * free_ray.length() - free_ray) * bow_weight;
    }
  }

  m_trace.valid = true;
  m_trace.commander_position = commander_position;
  m_trace.visual_anchor = m_state.visual_anchor;
  m_trace.anchor_lag = (commander_position - m_state.visual_anchor).length();
  m_trace.pivot = pivot;
  m_trace.eye_unconstrained = eye_unconstrained;
  m_trace.target_unconstrained = target_unconstrained;
  m_trace.eye_resolved = eye_desired;
  m_trace.target_resolved = target_desired;
  m_trace.boom_unconstrained = (eye_unconstrained - pivot).length();
  m_trace.boom_resolved = (eye_desired - pivot).length();
  m_trace.boom_clear_fraction = clear_fraction;
  m_trace.terrain_clear_fraction = terrain_clear;
  m_trace.occlusion_fraction = m_occlusion_fraction;
  m_trace.eye_lift = m_eye_lift;
  m_trace.crowd_lift = crowd_lift;
  m_trace.eye_clearance =
      Game::Systems::camera_body_clearance(obstruction, eye_desired);
  m_trace.sight_line_clear =
      terrain_sight_clear && Game::Systems::camera_boom_clear_fraction(
                                 obstruction, pivot, eye_desired) >= 1.0F;
  m_trace.yaw = m_state.yaw;
  m_trace.pitch = m_state.pitch;
  m_trace.yaw_velocity = m_state.yaw_velocity;
  m_trace.pitch_velocity = m_state.pitch_velocity;
  m_trace.ground_y = m_state.visual_anchor.y();
  m_trace.framing_state = m_framing_state;
  m_trace.framing_changed = m_framing_state != previous_framing_state;
  m_trace.dt = dt;

  m_eye_smooth = eye_desired;
  m_target_smooth = target_desired;
  m_smooth_valid = true;

  camera.look_at(m_eye_smooth, m_target_smooth, QVector3D(0.0F, 1.0F, 0.0F));

  float const impulse_degrees =
      std::clamp(k_hit_kick_fov * hit_kick, 0.0F, k_hit_kick_max_degrees);
  float const fov_target = framing_fov + impulse_degrees;
  float fov_step = (fov_target - m_fov_current) * smooth_alpha(k_fov_lerp, dt);
  float const fov_step_limit = k_fov_max_degrees_per_second * std::max(dt, 0.0F);
  fov_step = std::clamp(fov_step, -fov_step_limit, fov_step_limit);
  m_fov_current += fov_step;
  m_trace.fov = m_fov_current;
  camera.set_perspective(
      m_fov_current, camera.get_aspect(), k_commander_near_plane, camera.get_far());

  QVector3D const view_axis = m_target_smooth - m_eye_smooth;
  if (view_axis.lengthSquared() > 1.0e-6F) {
    m_forward = view_axis.normalized();
    m_forward_valid = true;
  }

  return foot_landed;
}

} // namespace App::Core
