#include "render/creature/horse/horse_motion.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

#include "animation/horse_gait_manifest.h"
#include "animation/quadruped_gait_manifest.h"
#include "animation/rig/quadruped_gait.h"
#include "game/core/component.h"
#include "game/core/entity.h"
#include "render/creature/horse/dimensions.h"
#include "render/creature/horse/horse_anatomy.h"
#include "render/creature/horse/horse_components.h"
#include "render/creature/horse/horse_layout.h"
#include "render/creature/horse/horse_source_asset.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/math/creature_math_utils.h"

namespace Render::GL {

using Render::Creature::hash01;

namespace {

constexpr float k_pi = std::numbers::pi_v<float>;
constexpr float k_epsilon = 1.0e-4F;

namespace Quadruped = Render::Creature::Quadruped;

auto normalized_or(const QVector3D& v, const QVector3D& fallback) -> QVector3D {
  if (v.lengthSquared() <= k_epsilon) {
    return fallback;
  }
  return v.normalized();
}

auto resolve_turn_amount(const HumanoidAnimationContext& rider_ctx,
                         float rider_intensity) -> float {
  QVector3D heading = rider_ctx.heading_forward();
  heading.setY(0.0F);
  heading = normalized_or(heading, QVector3D(0.0F, 0.0F, 1.0F));

  QVector3D velocity = rider_ctx.locomotion_velocity_flat();
  velocity.setY(0.0F);
  QVector3D const velocity_dir = normalized_or(velocity, heading);

  float const signed_vel_turn =
      std::clamp(QVector3D::crossProduct(heading, velocity_dir).y(), -1.0F, 1.0F);
  float const yaw_turn =
      std::clamp(rider_ctx.yaw_radians / (k_pi * (1.0F / 3.0F)), -1.0F, 1.0F);
  return std::clamp(
      (yaw_turn * 0.55F + signed_vel_turn * 0.45F) * rider_intensity, -1.0F, 1.0F);
}

auto resolve_stop_intent(float speed,
                         bool is_moving,
                         const HumanoidAnimationContext& rider_ctx) -> float {
  if (!is_moving) {
    return 1.0F;
  }
  float const normalized_low_speed = std::clamp((3.0F - speed) / 3.0F, 0.0F, 1.0F);
  float const target_bias = rider_ctx.gait.has_target ? 1.0F : 0.70F;
  return normalized_low_speed * target_bias;
}

[[nodiscard]] auto
to_quadruped_dimensions(const HorseDimensions& d) noexcept -> Quadruped::Dimensions {
  Quadruped::Dimensions dims{};
  dims.body_width = d.body_width;
  dims.body_height = d.body_height;
  dims.body_length = d.body_length;
  dims.barrel_center_y = d.barrel_center_y;
  dims.leg_length = d.leg_length;
  dims.neck_length = d.neck_length;
  dims.head_width = d.head_width;
  dims.head_height = d.head_height;
  dims.head_length = d.head_length;
  dims.idle_bob_amplitude = d.idle_bob_amplitude;
  dims.move_bob_amplitude = d.move_bob_amplitude;
  return dims;
}

[[nodiscard]] constexpr auto
horse_motion_config(GaitType gait_type) noexcept -> Quadruped::MotionConfig {
  Quadruped::MotionConfig config{};
  config.idle_phase_speed = 0.15F;
  config.cycle_time_floor = 0.0001F;
  config.moving_primary_weight = 1.0F;
  config.moving_secondary_phase = 0.0F;
  config.moving_secondary_weight = 0.0F;
  config.running_bob_scale = 1.0F;

  switch (gait_type) {
  case GaitType::TROT:
    config.moving_secondary_weight = 0.125F;
    break;
  case GaitType::CANTER:
    config.moving_tertiary_frequency = 1.5F;
    config.moving_tertiary_weight = 0.15F;
    break;
  case GaitType::GALLOP:
    config.moving_primary_weight = 1.2F;
    config.moving_secondary_weight = 0.075F;
    break;
  case GaitType::IDLE:
  case GaitType::WALK:
    break;
  }
  return config;
}

[[nodiscard]] constexpr auto horse_sway_config() noexcept -> Quadruped::SwayConfig {
  Quadruped::SwayConfig config{};
  config.idle_frequency = 0.4F;
  config.idle_amplitude = 0.005F;
  config.moving_secondary_weight = 0.0F;
  config.base_amplitude = 0.007F;
  config.stride_scale = 0.004F;
  return config;
}

} // namespace

auto compute_mount_frame(const HorseProfile& profile) -> MountedAttachmentFrame {
  using namespace MountFrameConstants;
  const HorseDimensions& d = profile.dims;
  MountedAttachmentFrame frame{};

  frame.seat_forward = QVector3D(0.0F, 0.0F, 1.0F);
  frame.seat_right = QVector3D(1.0F, 0.0F, 0.0F);
  frame.seat_up = QVector3D(0.0F, 1.0F, 0.0F);
  frame.ground_offset = QVector3D(0.0F, -d.barrel_center_y, 0.0F);

  Render::Horse::HorseAnatomy const anatomy = Render::Horse::make_horse_anatomy(d);
  frame.saddle_center = anatomy.saddle_center;
  frame.seat_position = anatomy.seat;

  frame.stirrup_attach_left =
      frame.saddle_center + QVector3D(-anatomy.body_width * 0.52F,
                                      -d.saddle_thickness * k_stirrup_thickness_offset,
                                      d.seat_forward_offset * k_stirrup_forward_scale *
                                          Render::Horse::k_horse_length_scale);
  frame.stirrup_attach_right =
      frame.saddle_center + QVector3D(anatomy.body_width * 0.52F,
                                      -d.saddle_thickness * k_stirrup_thickness_offset,
                                      d.seat_forward_offset * k_stirrup_forward_scale *
                                          Render::Horse::k_horse_length_scale);

  frame.stirrup_bottom_left =
      frame.stirrup_attach_left + QVector3D(0.0F, -d.stirrup_drop, 0.0F);
  frame.stirrup_bottom_right =
      frame.stirrup_attach_right + QVector3D(0.0F, -d.stirrup_drop, 0.0F);

  QVector3D const head_center =
      anatomy.poll + QVector3D(0.0F,
                               d.head_height * k_head_center_height_scale,
                               d.head_length * k_head_center_length_scale *
                                   Render::Horse::k_horse_length_scale);
  float const muzzle_forward = d.head_length * k_muzzle_length_offset *
                               Render::Horse::k_horse_muzzle_length_scale *
                               Render::Horse::k_horse_length_scale;
  float const muzzle_length = d.muzzle_length *
                              Render::Horse::k_horse_muzzle_length_scale *
                              Render::Horse::k_horse_length_scale;

  QVector3D const muzzle_center =
      head_center +
      QVector3D(0.0F, -d.head_height * k_muzzle_height_offset, muzzle_forward);
  frame.bridle_base = muzzle_center + QVector3D(0.0F,
                                                -d.head_height * k_bridle_height_offset,
                                                muzzle_length * k_bridle_length_offset);
  frame.rein_bit_left = muzzle_center + QVector3D(d.head_width * k_bit_width_offset,
                                                  -d.head_height * k_bit_height_offset,
                                                  muzzle_length * k_bit_length_offset);
  frame.rein_bit_right = muzzle_center + QVector3D(-d.head_width * k_bit_width_offset,
                                                   -d.head_height * k_bit_height_offset,
                                                   muzzle_length * k_bit_length_offset);

  return frame;
}

auto compute_rein_handle(const MountedAttachmentFrame& mount,
                         Side side,
                         float slack,
                         float tension) -> QVector3D {
  using namespace ReinConstants;
  float const clamped_slack = std::clamp(slack, 0.0F, 1.0F);
  float const clamped_tension = std::clamp(tension, 0.0F, 1.0F);

  QVector3D const& bit =
      (side == Side::Left) ? mount.rein_bit_left : mount.rein_bit_right;

  QVector3D desired = mount.seat_position;
  desired += ((side == Side::Left) ? -mount.seat_right : mount.seat_right) *
             k_handle_right_offset;
  desired += -mount.seat_forward *
             (k_handle_forward_base + clamped_tension * k_handle_forward_tension_scale);
  desired +=
      mount.seat_up * (k_handle_up_base + clamped_slack * k_handle_up_slack_scale +
                       clamped_tension * k_handle_up_tension_scale);

  QVector3D dir = desired - bit;
  if (dir.lengthSquared() < k_dir_length_threshold) {
    dir = -mount.seat_forward;
  }
  dir.normalize();

  float const rein_length = k_rein_base_length + clamped_slack * k_slack_length_scale;
  return bit + dir * rein_length;
}

auto movement_animation_for_horse_gait(GaitType gait) noexcept
    -> Render::Creature::MovementAnimationState {
  switch (gait) {
  case GaitType::IDLE:
    return Render::Creature::MovementAnimationState::Idle;
  case GaitType::WALK:
    return Render::Creature::MovementAnimationState::Walk;
  case GaitType::TROT:
  case GaitType::CANTER:
  case GaitType::GALLOP:
    return Render::Creature::MovementAnimationState::Run;
  }
  return Render::Creature::MovementAnimationState::Idle;
}

auto horse_state_of(const HorseClipMoment& clip) noexcept
    -> Render::Creature::AnimationStateId {
  return clip.fighting ? Render::Creature::AnimationStateId::AttackMelee
                       : Render::Creature::animation_state_for_movement(
                             movement_animation_for_horse_gait(clip.gait));
}

namespace {

constexpr float k_idle_breathing_primary_freq = 0.4F;
constexpr float k_idle_breathing_secondary_freq = 0.15F;
constexpr float k_idle_breathing_primary_weight = 0.6F;
constexpr float k_idle_breathing_secondary_weight = 0.4F;
constexpr float k_gait_transition_duration = 0.3F;

auto to_animation_gait_type(GaitType gait) noexcept -> Animation::HorseGaitType {
  switch (gait) {
  case GaitType::IDLE:
    return Animation::HorseGaitType::Idle;
  case GaitType::WALK:
    return Animation::HorseGaitType::Walk;
  case GaitType::TROT:
    return Animation::HorseGaitType::Trot;
  case GaitType::CANTER:
    return Animation::HorseGaitType::Canter;
  case GaitType::GALLOP:
    return Animation::HorseGaitType::Gallop;
  }
  return Animation::HorseGaitType::Idle;
}

auto to_render_gait_type(Animation::HorseGaitType gait) noexcept -> GaitType {
  switch (gait) {
  case Animation::HorseGaitType::Idle:
    return GaitType::IDLE;
  case Animation::HorseGaitType::Walk:
    return GaitType::WALK;
  case Animation::HorseGaitType::Trot:
    return GaitType::TROT;
  case Animation::HorseGaitType::Canter:
    return GaitType::CANTER;
  case Animation::HorseGaitType::Gallop:
    return GaitType::GALLOP;
  }
  return GaitType::IDLE;
}

auto resolve_persistent_gait(
    const Render::Creature::HorseAnimationStateComponent& state,
    const HorseProfile& profile) -> HorseGait {
  HorseGait const current = state.transition_source_valid
                                ? state.transition_source
                                : gait_for_type(state.current_gait, profile.gait);
  if (state.gait_transition_progress < 1.0F) {
    HorseGait const target = gait_for_type(state.target_gait, profile.gait);
    float const t = state.gait_transition_progress;
    float const eased = t * t * (3.0F - 2.0F * t);
    return blend_gaits(current, target, eased);
  }
  return gait_for_type(state.current_gait, profile.gait);
}

auto gait_has_motion(const Render::Creature::HorseAnimationStateComponent& state)
    -> bool {
  return state.current_gait != GaitType::IDLE || state.target_gait != GaitType::IDLE ||
         (state.gait_transition_progress < 1.0F && state.transition_has_motion);
}

// A new clip is a new pose from one frame to the next. This gives the body a moment to
// get into it.
void ease_clip(Render::Creature::HorseAnimationStateComponent& state,
               HorseMotionSample& sample,
               float time) noexcept {
  constexpr float k_ease_seconds = 0.22F;
  constexpr float k_longest_gap_seconds = 0.5F;
  auto const now = sample.clip();
  auto& shown = state.shown_clip;
  float const since = time - state.clip_shown_at;
  bool const seen_lately =
      state.clip_shown_at >= 0.0F && since >= 0.0F && since <= k_longest_gap_seconds;
  auto const matches = [&](const HorseClipMoment& clip) {
    return horse_state_of(now) == horse_state_of(clip) && now.leaping == clip.leaping;
  };
  auto& fade = state.clip_fade;
  fade.advance(since);
  if (!seen_lately) {
    state.clip_changed_at = -1.0F;
    fade = {};
  } else if (!matches(shown)) {
    bool const grounded = !now.leaping && !shown.leaping;
    bool const reverse = grounded && matches(state.outgoing_clip);
    fade.start(k_ease_seconds, reverse);
    state.outgoing_clip = shown;
    // Standing actions share the idle clock. Walk and gallop share the stride clock.
    if (grounded && (shown.gait == GaitType::IDLE) == (now.gait == GaitType::IDLE)) {
      state.outgoing_clip.phase = now.phase;
    }
    state.clip_changed_at = time;
  } else if (fade.active()) {
    // The old stride goes on with the new one, so no hoof drags through the change.
    state.outgoing_clip.phase =
        Quadruped::wrap_phase(state.outgoing_clip.phase + (now.phase - shown.phase));
    // A restart while the last step is visible must pick up that foot position.
    if (!sample.is_moving && !state.outgoing_clip.leaping &&
        state.outgoing_clip.gait != GaitType::IDLE) {
      state.locomotion_phase = state.outgoing_clip.phase;
    }
  }
  shown = now;
  state.clip_shown_at = time;
  if (fade.active()) {
    sample.outgoing = state.outgoing_clip;
    sample.outgoing_weight = fade.outgoing_weight();
  }
}

void evaluate_phase_and_bob(Render::Creature::HorseAnimationStateComponent& state,
                            const HorseProfile& profile,
                            const AnimationInputs& anim,
                            const HumanoidAnimationContext& rider_ctx,
                            const HorseGait& resolved,
                            float starting_period,
                            float rider_intensity,
                            float& out_phase,
                            float& out_bob) {
  bool const is_moving = gait_has_motion(state);
  float const phase_offset = resolved.phase_offset;

  if (is_moving) {
    float const cycle_time = std::max(resolved.cycle_time, 0.0001F);
    if (state.locomotion_phase_valid) {
      float const cycles =
          std::max(anim.time - state.locomotion_phase_time, 0.0F) / cycle_time;
      out_phase = Quadruped::wrap_phase(
          state.locomotion_phase + (rider_ctx.gait.reverse_gait ? -cycles : cycles));
    } else {
      out_phase = Quadruped::wrap_phase(anim.time / starting_period + phase_offset);
    }
    state.locomotion_phase = out_phase;
    state.locomotion_phase_time = anim.time;
    state.locomotion_phase_valid = true;

    float const base_bob_amp = profile.dims.idle_bob_amplitude +
                               rider_intensity * (profile.dims.move_bob_amplitude -
                                                  profile.dims.idle_bob_amplitude);
    float const bob_amp = base_bob_amp * Animation::horse_bob_scale_for_gait(
                                             to_animation_gait_type(state.target_gait));
    float const tertiary_variation =
        std::sin(anim.time * 0.7F + phase_offset * k_pi) * 0.08F + 1.0F;

    Quadruped::Dimensions dims = to_quadruped_dimensions(profile.dims);
    dims.move_bob_amplitude = bob_amp * tertiary_variation;
    HorseGait gait = resolved;
    gait.phase_offset = 0.0F;
    Quadruped::MotionSample const quadruped_motion =
        Quadruped::evaluate_cycle_motion(dims,
                                         gait,
                                         out_phase * cycle_time,
                                         true,
                                         false,
                                         false,
                                         horse_motion_config(state.current_gait));
    out_phase = quadruped_motion.phase;
    out_bob = quadruped_motion.bob;
  } else {
    float const breathing = std::sin((anim.time + phase_offset * 2.0F) *
                                     k_idle_breathing_primary_freq * 2.0F * k_pi) *
                                k_idle_breathing_primary_weight +
                            std::sin((anim.time + phase_offset) *
                                     k_idle_breathing_secondary_freq * 2.0F * k_pi) *
                                k_idle_breathing_secondary_weight;
    float const weight_shift =
        std::sin(anim.time * 0.18F + phase_offset * 3.0F) * 0.20F;
    HorseGait gait = resolved;
    gait.phase_offset = phase_offset;
    Quadruped::MotionSample const quadruped_motion =
        Quadruped::evaluate_cycle_motion(to_quadruped_dimensions(profile.dims),
                                         gait,
                                         anim.time,
                                         false,
                                         false,
                                         false,
                                         horse_motion_config(GaitType::IDLE));
    out_phase = quadruped_motion.phase;
    out_bob = (breathing + weight_shift) * profile.dims.idle_bob_amplitude * 0.8F *
              state.idle_bob_intensity;

    state.locomotion_phase_time = anim.time;
  }
}

} // namespace

auto evaluate_horse_motion(const HorseProfile& profile,
                           const AnimationInputs& anim,
                           const HumanoidAnimationContext& rider_ctx,
                           Render::Creature::HorseAnimationStateComponent* io_state,
                           float model_scale) -> HorseMotionSample {
  Render::Creature::HorseAnimationStateComponent fallback_state{};
  Render::Creature::HorseAnimationStateComponent& state =
      io_state != nullptr ? *io_state : fallback_state;

  HorseMotionSample sample{};
  bool const rider_has_motion = rider_ctx.is_walking() || rider_ctx.is_running();
  bool const anim_has_motion =
      Render::Creature::is_moving_animation(anim.movement_state);
  bool const anim_has_run = Render::Creature::is_running_animation(anim.movement_state);
  bool const has_locomotion_input = rider_has_motion || anim_has_motion;

  constexpr float k_canter_speed_max = 8.0F;

  float speed = rider_ctx.locomotion_speed();
  if (speed < 0.01F) {
    speed = anim_has_run ? 6.2F : (anim_has_motion ? 1.4F : 0.0F);
  }
  sample.rider_intensity = std::max(rider_ctx.locomotion_normalized_speed(),
                                    std::clamp(speed / k_canter_speed_max, 0.0F, 1.0F));

  auto const desired_gait = Animation::resolve_horse_desired_gait({
      .has_locomotion_input = has_locomotion_input,
      .anim_has_motion = anim_has_motion,
      .anim_has_run = anim_has_run,
      .speed = speed,
      .anchor = to_animation_gait_type(state.target_gait),
  });
  if (desired_gait != to_animation_gait_type(state.target_gait)) {

    HorseGait const source = resolve_persistent_gait(state, profile);
    state.transition_has_motion =
        gait_has_motion(state) || desired_gait != Animation::HorseGaitType::Idle;
    state.current_gait =
        to_render_gait_type(Animation::horse_playback_gait_for_transition(
            to_animation_gait_type(state.current_gait),
            to_animation_gait_type(state.target_gait),
            gait_has_motion(state)));
    state.transition_source = source;
    state.transition_source_valid = true;
  }
  auto const transition = Animation::resolve_horse_gait_transition({
      .current = to_animation_gait_type(state.current_gait),
      .target = to_animation_gait_type(state.target_gait),
      .transition_progress = state.gait_transition_progress,
      .transition_start_time = state.transition_start_time,
      .sample_time = anim.time,
      .desired = desired_gait,
      .idle_bob_intensity = 1.0F,
      .transition_duration = k_gait_transition_duration,
  });
  state.current_gait = to_render_gait_type(transition.current);
  state.target_gait = to_render_gait_type(transition.target);
  state.gait_transition_progress = transition.transition_progress;
  state.transition_start_time = transition.transition_start_time;
  state.idle_bob_intensity = transition.idle_bob_intensity;

  HorseGait resolved = resolve_persistent_gait(state, profile);

  auto const& individuality = rider_ctx.individuality;
  // The narrow marching offset keeps infantry in step. Give each mount
  // the rider's full-cycle variation when its own stride clock starts.
  resolved.phase_offset =
      Quadruped::wrap_phase(resolved.phase_offset + individuality.gait_phase_offset +
                            individuality.idle_phase_offset);

  sample.is_moving = gait_has_motion(state);
  sample.is_leaping = rider_ctx.gait.is_airborne;
  // The headbutt plants the hooves. A rider can strike and recover while the
  // horse keeps its own stride, including during takeoff and landing.
  sample.is_fighting =
      !sample.is_moving && !sample.is_leaping &&
      (anim.is_attacking || anim.combat_phase != CombatAnimPhase::Idle);
  auto const playback = Animation::horse_playback_gait_for_transition(
      transition.current, transition.target, sample.is_moving);
  sample.playback_gait_type = to_render_gait_type(playback);
  float starting_period = resolved.cycle_time;
  if (sample.is_moving) {
    // Match the visible clip from the first step. Blending the idle breathing
    // period into a gallop nearly stalls the legs before they catch up.
    float const period =
        gait_for_type(sample.playback_gait_type, profile.gait).cycle_time;
    float const scale = std::max(model_scale, 0.05F);
    constexpr float k_horse_stride_to_local = 0.56F;
    Animation::QuadrupedCadenceInputs const inputs{
        .ground_speed = speed / scale,
        .reference_speed = Animation::horse_reference_speed_for_gait(playback) / scale,
        .authored_cycle_time = period,
        .authored_stride_swing = resolved.stride_swing,
        .stance_fraction = Animation::horse_stance_fraction_for_cycle(period),
        .stride_to_local = k_horse_stride_to_local,
    };
    auto const cadence = Animation::resolve_quadruped_cadence(inputs);
    // A horse leaving idle picks its lead foot independently of the new
    // speed. Only seed from idle once. Stateless draws need the live period
    // because they reconstruct the whole stride from absolute time.
    starting_period =
        io_state != nullptr && transition.current == Animation::HorseGaitType::Idle
            ? resolved.cycle_time * inputs.min_cycle_scale
            : cadence.cycle_time;
    resolved.cycle_time = cadence.cycle_time;
    resolved.stride_swing = cadence.stride_swing;
  }

  float const cadence_scale = std::clamp(individuality.cadence_scale, 0.80F, 1.25F);
  resolved.cycle_time /= cadence_scale;

  evaluate_phase_and_bob(state,
                         profile,
                         anim,
                         rider_ctx,
                         resolved,
                         starting_period / cadence_scale,
                         sample.rider_intensity,
                         sample.phase,
                         sample.bob);
  sample.gait = resolved;
  sample.gait_type = state.current_gait;
  sample.turn_amount = resolve_turn_amount(rider_ctx, sample.rider_intensity);
  sample.stop_intent = resolve_stop_intent(speed, has_locomotion_input, rider_ctx);

  sample.gait.lateral_lead_front =
      std::clamp(0.50F - sample.turn_amount * 0.18F, 0.15F, 0.85F);
  sample.gait.lateral_lead_rear =
      std::clamp(0.50F - sample.turn_amount * 0.12F, 0.18F, 0.82F);

  float const turn_speed_penalty = std::abs(sample.turn_amount);
  sample.gait.cycle_time *=
      1.0F + sample.stop_intent * 0.10F + turn_speed_penalty * 0.04F;
  sample.gait.stride_swing *=
      1.0F - sample.stop_intent * 0.20F - turn_speed_penalty * 0.06F;
  sample.gait.stride_lift *=
      1.0F - sample.stop_intent * 0.26F - turn_speed_penalty * 0.05F;
  sample.gait.stride_swing = std::max(sample.gait.stride_swing, 0.02F);
  sample.gait.stride_lift = std::max(sample.gait.stride_lift, 0.01F);

  float const sway_intensity =
      sample.is_moving ? (1.0F - sample.rider_intensity * 0.5F) : 0.3F;
  float const gait_swing = std::clamp(sample.gait.stride_swing, 0.0F, 1.0F);
  float const gait_lift = std::clamp(sample.gait.stride_lift / 0.5F, 0.0F, 1.0F);
  sample.body_sway = Quadruped::body_sway(sample.is_moving,
                                          sample.phase,
                                          anim.time,
                                          sway_intensity - 0.8F,
                                          sample.gait.stride_swing,
                                          horse_sway_config());
  sample.body_sway += sample.turn_amount * (0.004F + sample.rider_intensity * 0.006F);

  float const pitch_intensity = sample.rider_intensity * 0.7F + 0.1F;
  sample.body_pitch = sample.is_moving
                          ? std::sin((sample.phase + 0.22F) * 2.0F * k_pi) *
                                (0.004F + gait_lift * 0.004F) * pitch_intensity
                          : std::sin(anim.time * 0.25F) * 0.003F;
  sample.body_pitch -= sample.stop_intent * sample.rider_intensity * 0.003F;

  float const nod_base =
      sample.is_moving
          ? std::sin((sample.phase + 0.18F) * 2.0F * k_pi) *
                (0.014F + gait_lift * 0.015F + sample.rider_intensity * 0.010F)
          : std::sin(anim.time * 1.5F) * 0.008F;
  float const nod_secondary = std::sin(anim.time * 0.8F) * 0.003F;
  sample.head_nod = (nod_base + nod_secondary) * (1.0F - sample.stop_intent * 0.15F);
  sample.head_lateral =
      sample.body_sway * (0.40F + gait_swing * 0.10F) + sample.turn_amount * 0.006F;
  sample.spine_flex = sample.is_moving
                          ? std::sin((sample.phase + 0.08F) * 2.0F * k_pi) *
                                (0.002F + gait_lift * 0.0025F) * sample.rider_intensity
                          : 0.0F;
  sample.spine_flex += sample.turn_amount * (0.0015F + gait_lift * 0.001F);

  if (sample.is_fighting) {

    float const fight_nod = std::sin(anim.time * k_pi * 2.0F / 1.1F) * 0.007F;
    sample.body_sway *= 0.55F;
    sample.head_nod += fight_nod;
    sample.body_pitch += 0.002F;
  }

  if (sample.is_leaping) {
    // In that part of the gallop it pushes off with its hind legs, stretches out and
    // comes down on its forelegs. The stride goes on from there.
    constexpr float k_pushes_off = 0.52F;
    constexpr float k_comes_down = 0.93F;
    sample.playback_gait_type = GaitType::GALLOP;
    sample.phase = std::lerp(k_pushes_off, k_comes_down, rider_ctx.gait.cycle_phase);
    state.locomotion_phase = sample.phase;
  }
  ease_clip(state, sample, anim.time);
  return sample;
}

namespace {

auto mount_pose_of(const HorseClipMoment& clip,
                   MountedAttachmentFrame& frame) noexcept -> bool {
  using State = Render::Creature::AnimationStateId;
  auto const state = horse_state_of(clip);
  std::string_view const source_clip = state == State::AttackMelee ? "Attack_Headbutt"
                                       : state == State::Run       ? "Gallop"
                                       : state == State::Walk      ? "Walk"
                                                                   : "Idle";
  return Render::Horse::horse_source_pose_mount_frame(source_clip, clip.phase, frame);
}

} // namespace

auto apply_authored_horse_mount_pose(const HorseMotionSample& motion,
                                     MountedAttachmentFrame& frame) noexcept -> bool {
  auto leaving = frame;
  if (!mount_pose_of(motion.clip(), frame)) {
    return false;
  }
  if (motion.outgoing_weight <= 0.0F || !mount_pose_of(motion.outgoing, leaving)) {
    return true;
  }
  auto const ease = [&](QVector3D& now, const QVector3D& before) {
    now += (before - now) * motion.outgoing_weight;
  };
  ease(frame.saddle_center, leaving.saddle_center);
  ease(frame.seat_position, leaving.seat_position);
  ease(frame.stirrup_attach_left, leaving.stirrup_attach_left);
  ease(frame.stirrup_attach_right, leaving.stirrup_attach_right);
  ease(frame.stirrup_bottom_left, leaving.stirrup_bottom_left);
  ease(frame.stirrup_bottom_right, leaving.stirrup_bottom_right);
  ease(frame.rein_bit_left, leaving.rein_bit_left);
  ease(frame.rein_bit_right, leaving.rein_bit_right);
  ease(frame.bridle_base, leaving.bridle_base);
  ease(frame.seat_forward, leaving.seat_forward);
  ease(frame.seat_up, leaving.seat_up);
  frame.seat_forward.normalize();
  frame.seat_right =
      QVector3D::crossProduct(frame.seat_up, frame.seat_forward).normalized();
  frame.seat_up = QVector3D::crossProduct(frame.seat_forward, frame.seat_right);
  return true;
}

} // namespace Render::GL
