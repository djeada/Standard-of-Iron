#include <algorithm>
#include <cmath>
#include <numbers>

#include "locomotion/gait.h"
#include "locomotion_manifest.h"
#include "pose_interpolation.h"

namespace Animation {
namespace {

using namespace Locomotion;
using PoseInterpolation::smoothstep;

constexpr float k_torso_lag_phase = 0.06F;
constexpr float k_arm_swing_phase_shift = 0.30F;
constexpr float k_arm_forward_bias = 0.86F;
constexpr float k_arm_backward_bias = 1.18F;

constexpr float k_walk_arm_hang = 0.045F;

constexpr float k_reverse_stride_scale = 0.74F;

constexpr float k_foot_toe_length = 0.165F;
constexpr float k_foot_heel_length = 0.060F;

constexpr float k_min_planted_fraction = k_run_planted_fraction;
constexpr float k_max_planted_fraction = 0.74F;
static_assert(k_min_planted_fraction <= k_walk_planted_fraction);

constexpr float k_leg_reach_limit = 0.985F;

// Going sideways the chest stays where he looks. Hips, knees and toes turn this
// far towards the way he goes, so the legs still take proper steps.
constexpr float k_sidestep_turn = 1.0F;

constexpr float k_run_flight_lift = 0.032F;

[[nodiscard]] auto ankle_lift_for_pitch(float pitch) noexcept -> float {
  return (pitch < 0.0F) ? (k_foot_toe_length * -std::sin(pitch))
                        : (k_foot_heel_length * std::sin(pitch));
}

struct LocomotionPoseProfile {
  float planted_fraction{0.5F};
  float stance_forward_fraction{0.5F};
  float track_ratio{0.5F};
  float swing_lift_advance{0.0F};
  float stride_length{0.0F};
  float step_height{0.0F};
  // How high the hips ride over a stride, against the height he stands at.
  float hips_lowest{0.0F};
  float hips_highest{0.0F};
  float hip_sway{0.0F};
  float shoulder_sway{0.0F};
  float shoulder_twist{0.0F};
  // Radians the hips swing round to each side with the stride.
  float pelvis_twist{0.0F};
  float forward_lean{0.0F};
  float lateral_foot_shift{0.0F};
  float arm_swing{0.0F};
  float max_arm_displacement{0.0F};
  float elbow_flex{0.0F};
  float arm_counter_shift{0.0F};
  float weight_shift{0.0F};
  // How far the hip over the swinging leg hangs below the other one.
  float hip_list{0.0F};
  float head_stabilization{0.0F};
  float contact_lift{0.0F};
  float knee_drive{0.0F};
  float heel_recovery{0.0F};
  float heel_strike_pitch{0.0F};
  float toe_off_pitch{0.0F};
  float swing_clearance_pitch{0.0F};
};

[[nodiscard]] auto profile_for_pose(const HumanoidLocomotionPoseInputs& inputs,
                                    float speed_factor,
                                    float run_blend) noexcept -> LocomotionPoseProfile {
  auto const mix = [run_blend](float walk, float run) {
    return lerp(walk, run, run_blend);
  };
  float const walk_stride = k_walk_stance_travel * inputs.walk_speed_multiplier *
                            (0.90F + 0.10F * speed_factor);
  float const run_stride = k_run_stance_travel * inputs.walk_speed_multiplier *
                           (0.90F + 0.10F * speed_factor);
  return {
      .planted_fraction = mix(k_walk_planted_fraction, k_run_planted_fraction),
      .stance_forward_fraction = mix(0.46F, 0.42F),
      .track_ratio = mix(0.50F, 0.32F),
      .swing_lift_advance = mix(0.28F, 0.78F),
      .stride_length = mix(walk_stride, run_stride),
      .step_height = mix(0.082F * (0.92F + 0.10F * speed_factor),
                         0.172F * (0.90F + 0.15F * speed_factor)),
      .hips_lowest = mix(-0.028F, -0.072F),
      .hips_highest = mix(0.019F, 0.018F),
      .hip_sway = mix(0.026F * inputs.stance_width, 0.009F * inputs.stance_width),
      .shoulder_sway = mix(0.015F, 0.006F),
      .shoulder_twist = mix(0.052F, 0.108F),
      .pelvis_twist = mix(0.36F, 0.66F),
      .forward_lean = mix(0.034F + (speed_factor - 1.0F) * 0.014F,
                          0.222F + (speed_factor - 1.0F) * 0.042F),
      .lateral_foot_shift = mix(0.008F, 0.004F),
      .arm_swing =
          mix(0.205F * inputs.arm_swing_amplitude, 0.325F * inputs.arm_swing_amplitude),
      .max_arm_displacement = mix(0.225F, 0.345F),
      .elbow_flex = mix(0.092F, 0.345F),
      .arm_counter_shift = mix(0.14F, 0.19F),
      .weight_shift = mix(0.015F, 0.005F),
      .hip_list = mix(0.016F, 0.038F),
      .head_stabilization = mix(0.78F, 0.90F),
      .contact_lift = mix(0.0025F, 0.010F),
      .knee_drive = mix(0.020F, 0.068F),
      .heel_recovery = mix(0.0F, 0.175F),
      .heel_strike_pitch = mix(0.28F, -0.05F),
      .toe_off_pitch = mix(-0.44F, -1.05F),
      .swing_clearance_pitch = mix(0.13F, 0.24F),
  };
}

[[nodiscard]] auto reference_stride_distance(
    float run_blend, const HumanoidLocomotionPoseInputs& inputs) noexcept -> float {
  float const speed_scale = std::max(0.1F, inputs.walk_speed_multiplier);
  float const walk_reference = k_walk_cycle_distance * speed_scale;
  float const run_reference = k_run_cycle_distance * speed_scale;
  return lerp(walk_reference, run_reference, run_blend);
}

[[nodiscard]] auto stride_distance_scale(const HumanoidLocomotionPoseInputs& inputs,
                                         float run_blend) noexcept -> float {
  float const reference_distance = reference_stride_distance(run_blend, inputs);
  if (inputs.stride_distance > 1.0e-4F && reference_distance > 1.0e-4F) {
    return std::clamp(inputs.stride_distance / reference_distance, 0.72F, 1.28F);
  }
  return std::clamp(
      inputs.normalized_speed > 0.0F ? inputs.normalized_speed : 1.0F, 0.72F, 1.15F);
}

[[nodiscard]] auto swing_travel(float t, float planted_fraction) noexcept -> float {
  // Match the exact stance velocity at toe-off and at the next contact.
  // The two halves of the stride have different durations.
  float const stance_slope =
      -(1.0F - planted_fraction) / std::max(0.05F, planted_fraction);
  float const t2 = t * t;
  float const t3 = t2 * t;
  return (stance_slope * ((2.0F * t3) - (3.0F * t2) + t)) + ((3.0F * t2) - (2.0F * t3));
}

[[nodiscard]] auto
smooth_pulse(float t, float start, float peak, float end) noexcept -> float {
  if (t <= start || t >= end) {
    return 0.0F;
  }
  if (t <= peak) {
    float const u =
        std::clamp((t - start) / std::max(1.0e-4F, peak - start), 0.0F, 1.0F);
    return smoothstep(u);
  }
  float const u = std::clamp((t - peak) / std::max(1.0e-4F, end - peak), 0.0F, 1.0F);
  return 1.0F - smoothstep(u);
}

struct TravelShares {
  float forward{1.0F};
  float lateral{0.0F};
};

[[nodiscard]] auto
travel_shares_of(const HumanoidLocomotionPoseInputs& inputs) noexcept -> TravelShares {
  float const alignment = std::clamp(inputs.travel_alignment, -1.0F, 1.0F);
  float const lateral = std::clamp(inputs.travel_lateral, -1.0F, 1.0F);
  float const length = std::hypot(alignment, lateral);
  if (length <= 1.0e-4F) {
    return {};
  }
  return {.forward = std::abs(alignment) / length, .lateral = lateral / length};
}

// Derived once per pose. All limbs share the same cadence and travel frame.
struct Stride {
  LocomotionPoseProfile profile;
  TravelShares travel;
  float locomotion_blend;
  float run_blend;
  float stride_scale;
  float step_scale;
  float planted_fraction;
  float turn;
  float acceleration;
  float braking;
  float length;
  float step_height;
};

auto stride_for(const HumanoidLocomotionPoseInputs& inputs) -> Stride {
  float const speed_factor = std::clamp(
      inputs.normalized_speed > 0.0F ? inputs.normalized_speed : 1.0F, 0.75F, 1.20F);
  float const locomotion_blend =
      std::clamp((inputs.locomotion_blend > 0.0F) ? inputs.locomotion_blend
                                                  : inputs.normalized_speed,
                 0.0F,
                 1.0F);
  float const run_blend =
      std::clamp((inputs.run_blend > 0.0F)
                     ? inputs.run_blend
                     : (inputs.state == HumanoidMotionState::Run ? 1.0F : 0.0F),
                 0.0F,
                 1.0F);
  LocomotionPoseProfile const profile =
      profile_for_pose(inputs, speed_factor, run_blend);
  float const distance_scale = stride_distance_scale(inputs, run_blend);
  float const acceleration = std::clamp(inputs.acceleration, -2.0F, 2.0F);
  float const acceleration_push = std::max(0.0F, acceleration);
  float const braking = std::max(0.0F, -acceleration);
  float const turn_amount = std::clamp(inputs.turn_amount, -1.0F, 1.0F);
  float const turn_abs = std::abs(turn_amount);
  float const travel_alignment = std::clamp(inputs.travel_alignment, -1.0F, 1.0F);
  TravelShares const travel = travel_shares_of(inputs);

  float const travel_stride_scale =
      lerp(k_reverse_stride_scale, 1.0F, (travel_alignment + 1.0F) * 0.5F);
  float const stride_scale =
      std::max(0.10F,
               locomotion_blend * travel_stride_scale *
                   (1.0F + acceleration_push * 0.12F - braking * 0.16F));
  float const step_scale = std::max(0.15F,
                                    locomotion_blend * travel_stride_scale *
                                        (1.0F + acceleration_push * 0.08F));
  float const planted_fraction =
      std::clamp(profile.planted_fraction + braking * 0.06F -
                     acceleration_push * 0.04F + turn_abs * 0.04F,
                 k_min_planted_fraction,
                 k_max_planted_fraction);
  float const acceleration_stride_scale =
      std::max(0.68F, 1.0F + acceleration_push * 0.22F - braking * 0.28F);
  float const length =
      profile.stride_length * stride_scale * acceleration_stride_scale * distance_scale;
  float const foot_step_height = profile.step_height * step_scale *
                                 std::max(0.70F, 1.0F - turn_abs * 0.12F) *
                                 std::max(0.85F, std::sqrt(distance_scale));
  return {profile,
          travel,
          locomotion_blend,
          run_blend,
          stride_scale,
          step_scale,
          planted_fraction,
          turn_amount,
          acceleration,
          braking,
          length,
          foot_step_height};
}

struct FootMotion {
  float along;
  float pitch;
  float inward{0.0F};
  float height{0.0F};
  float toe_drop{0.0F};
};

auto foot_motion(const Stride& stride, float phase, float side) -> FootMotion {
  auto const& profile = stride.profile;
  float const foot_turn_scale = 1.0F - stride.turn * side * 0.45F;
  float const length = stride.length * std::max(0.60F, foot_turn_scale);
  float const planted_fraction = stride.planted_fraction;
  if (phase < planted_fraction) {
    float const t = std::clamp(phase / planted_fraction, 0.0F, 1.0F);
    float const heel_roll = 1.0F - smoothstep(t / 0.22F);
    float const push_start = lerp(0.52F, 0.31F, stride.run_blend);
    float const toe_roll = smoothstep((t - push_start) / (1.0F - push_start));
    // The planted sole retreats exactly as fast as the root advances.
    return {length * (profile.stance_forward_fraction - t),
            profile.heel_strike_pitch * heel_roll + profile.toe_off_pitch * toe_roll};
  }

  float const t = std::clamp((phase - planted_fraction) /
                                 std::max(1.0e-4F, 1.0F - planted_fraction),
                             0.0F,
                             1.0F);
  float const travel_curve = swing_travel(t, planted_fraction);

  float const lift_time = t * (1.0F + profile.swing_lift_advance * (1.0F - t));
  float const clearance = smoothstep(t / 0.10F) * smoothstep((1.0F - t) / 0.12F);
  float const lift_curve = std::sin(lift_time * std::numbers::pi_v<float>) * clearance;
  float const landing_soften = smooth_pulse(t, 0.72F, 0.90F, 1.0F);
  float const height =
      smooth_pulse(t, 0.0F, 0.30F, 0.80F) * profile.heel_recovery * stride.step_scale +
      lift_curve * stride.step_height +
      std::sin(t * std::numbers::pi_v<float>) * clearance * profile.knee_drive *
          stride.step_scale +
      landing_soften * profile.contact_lift * 0.25F;
  float const recover = smoothstep(t / 0.34F);
  float const reach = smoothstep((t - 0.45F) / 0.55F);
  float const pitch =
      std::lerp(profile.toe_off_pitch, profile.swing_clearance_pitch, recover);
  // Let the toes trail the folding shin, then unfold before landing.
  float const fold = smooth_pulse(t, 0.0F, 0.36F, 0.80F);
  return {.along = -length * (1.0F - profile.stance_forward_fraction) +
                   length * travel_curve,
          .pitch = std::lerp(pitch, profile.heel_strike_pitch, reach),
          .inward = smooth_pulse(t, 0.0F, 0.58F, 1.0F),
          .height = height,
          .toe_drop = fold * lerp(0.47F, 1.57F, stride.run_blend)};
}

struct FootPose {
  PoseVec3 position;
  float pitch;
};

auto foot_pose(const Stride& stride,
               float phase,
               float side,
               PoseVec3 base,
               float rest_height) -> FootPose {
  auto const motion = foot_motion(stride, phase, side);
  float const blend = stride.locomotion_blend;
  float const pitch = (motion.pitch - motion.toe_drop) * blend;

  // Preserve the ankle trajectory unless the rotated toe would hit the ground.
  float const height = rest_height + motion.height + ankle_lift_for_pitch(motion.pitch);
  float lift = (height - rest_height) * blend;
  if (motion.toe_drop > 0.0F) {
    lift = std::max(lift, ankle_lift_for_pitch(pitch));
  }

  float const turn_step_bias = stride.turn * 0.018F * stride.stride_scale;
  float const stance_turn_bias = stride.turn * side * (0.014F + 0.006F * blend);
  float const beside =
      base.x * stride.profile.track_ratio -
      side * motion.inward * stride.profile.lateral_foot_shift * stride.stride_scale +
      turn_step_bias * side + stance_turn_bias;
  auto const travel = stride.travel;
  float const x = beside * travel.forward + motion.along * travel.lateral;
  float const z = motion.along * travel.forward - beside * travel.lateral;
  return {{lerp(base.x, x, blend), rest_height + lift, lerp(base.z, z, blend)}, pitch};
}

auto support_amount(float phase, float planted_fraction) -> float {
  // Load through heel strike and release through toe-off. A pulse
  // subtracted from full support would reload the departing foot.
  float const stance = phase / planted_fraction;
  float const load = smoothstep(stance / 0.18F);
  float const release = smoothstep((stance - 0.72F) / 0.28F);
  return load * (1.0F - release);
}

auto flight_amount(float phase, float planted_fraction) -> float {
  float const half = std::fmod(phase, 0.5F);
  if (half < planted_fraction || planted_fraction >= 0.5F) {
    return 0.0F;
  }
  float const t = (half - planted_fraction) / (0.5F - planted_fraction);
  // Bound the lift velocity as the flight interval opens up in a jog.
  float const duration = (0.5F - planted_fraction) / (0.5F - k_run_planted_fraction);
  float const arc = std::sin(t * std::numbers::pi_v<float>);
  return duration * arc * arc;
}

auto arm_swing(const HumanoidLocomotionPoseInputs& inputs,
               const Stride& stride,
               float phase,
               float lateral_sign) -> PoseVec3 {
  auto const& profile = stride.profile;
  float const stride_scale = stride.stride_scale;
  float const run_blend = stride.run_blend;
  float const arm_length = std::max(0.20F, inputs.arm_pendulum_length);
  float const arm_swing_travel_scale = lerp(0.35F, 1.0F, stride.travel.forward);
  // Let the elbow and wrist follow the shoulder through a change in
  // direction. Blend the two lever lengths as the arm passes the hip.
  float const wrist_lag = lerp(0.024F, 0.013F, run_blend);
  float const raw = std::sin((phase - k_arm_swing_phase_shift - wrist_lag) * 2.0F *
                             std::numbers::pi_v<float>);
  float const rising = smoothstep(0.5F + 1.8F * raw);
  float const bias = lerp(k_arm_backward_bias, k_arm_forward_bias, rising);
  float const forward = std::clamp(raw * bias * profile.arm_swing,
                                   -profile.max_arm_displacement * k_arm_backward_bias,
                                   profile.max_arm_displacement * k_arm_forward_bias) *
                        stride_scale * arm_swing_travel_scale;
  float const angle = std::asin(std::clamp(forward / arm_length, -0.85F, 0.85F));
  float const flex = profile.elbow_flex * (0.55F + 0.45F * std::max(0.0F, raw));
  float const extension = arm_length * (1.0F - flex);
  float const walk_z = extension * std::sin(angle);
  float const walk_y = arm_length - extension * std::cos(angle);

  float const upper_swing = lerp(0.85F, 0.60F, rising);
  float const upper_angle = raw * upper_swing * inputs.arm_swing_amplitude *
                                stride_scale * arm_swing_travel_scale -
                            0.20F;

  float const elbow_angle = 1.32F - 0.14F * raw;
  float const upper_length = arm_length * 0.50F;
  float const forearm_length = arm_length * 0.45F;
  float const run_z = upper_length * std::sin(upper_angle) +
                      forearm_length * std::sin(upper_angle + elbow_angle);
  float const run_y = arm_length - upper_length * std::cos(upper_angle) -
                      forearm_length * std::cos(upper_angle + elbow_angle);
  PoseVec3 hand_delta{};
  hand_delta.z += lerp(walk_z, run_z, run_blend);
  hand_delta.y += lerp(walk_y - k_walk_arm_hang, run_y, run_blend);
  hand_delta.x -= lateral_sign * forward * profile.arm_counter_shift;
  return hand_delta;
}

void limit_leg_reach(const HumanoidLocomotionPoseInputs& inputs,
                     HumanoidLocomotionPoseSample& sample) {
  bool const has_leg_metrics = inputs.leg_length > 1.0e-3F && inputs.pelvis_y > 1.0e-3F;
  if (!has_leg_metrics) {
    return;
  }
  auto const [pelvis_x_shift, rise, pelvis_z_shift] = sample.pelvis_delta;
  // The hips lead. A foot his leg cannot reach with comes along.
  auto const keep_on_leg = [&](PoseVec3& foot,
                               float lateral_sign,
                               const PoseVec3& hip_delta) {
    float const hip_x =
        pelvis_x_shift + lateral_sign * inputs.hip_lateral_offset + hip_delta.x;
    float const hip_y =
        inputs.pelvis_y + inputs.hip_vertical_offset + rise + hip_delta.y;
    float const hip_z = pelvis_z_shift + hip_delta.z;
    float const length = std::hypot(foot.x - hip_x, foot.y - hip_y, foot.z - hip_z);
    float const within = std::min(1.0F, inputs.leg_length * k_leg_reach_limit / length);
    foot = {lerp(hip_x, foot.x, within),
            lerp(hip_y, foot.y, within),
            lerp(hip_z, foot.z, within)};
  };
  keep_on_leg(sample.foot_l, -1.0F, sample.hip_l_delta);
  keep_on_leg(sample.foot_r, 1.0F, sample.hip_r_delta);
}

void pose_torso(const HumanoidLocomotionPoseInputs& inputs,
                const Stride& stride,
                float walk_phase,
                float support_shift,
                HumanoidLocomotionPoseSample& sample) {
  auto const& profile = stride.profile;
  auto const travel = stride.travel;
  float const turn_amount = stride.turn;
  float const stride_scale = stride.stride_scale;
  float const cycle_radians = walk_phase * 2.0F * std::numbers::pi_v<float>;
  // One smooth wave carries the hips, twice a stride. A walk vaults them over the
  // standing leg, so they are lowest with both feet down. A run sinks them into
  // the standing leg and lifts them highest between two steps.
  float const lowest_at =
      0.5F * stride.planted_fraction - 0.25F * (1.0F - stride.run_blend);
  float const vault = 0.5F - 0.5F * std::cos((walk_phase - lowest_at) * 4.0F *
                                             std::numbers::pi_v<float>);

  float const sway_raw = std::sin(cycle_radians);
  float const sway_lagged =
      std::sin(cycle_radians - k_torso_lag_phase * 2.0F * std::numbers::pi_v<float>);
  float const hip_sway = -sway_raw * profile.hip_sway * stride_scale;
  float const shoulder_sway = -sway_lagged * profile.shoulder_sway * stride_scale;

  float const torso_basis = std::sin((walk_phase - k_arm_swing_phase_shift) * 2.0F *
                                     std::numbers::pi_v<float>);
  float const twist_travel_scale = lerp(0.30F, 1.0F, travel.forward);
  float const shoulder_twist =
      torso_basis * profile.shoulder_twist * stride_scale * twist_travel_scale;
  float const stride_yaw = k_sidestep_turn * travel.lateral;
  float const hips_yaw = stride_yaw - torso_basis * profile.pelvis_twist *
                                          stride_scale * twist_travel_scale;
  float const acceleration_lean = stride.acceleration * 0.014F;
  float const braking_sink = stride.braking * 0.018F * stride.locomotion_blend;
  float const travel_alignment = std::clamp(inputs.travel_alignment, -1.0F, 1.0F);
  float const forward_lean =
      profile.forward_lean * stride_scale * travel_alignment + acceleration_lean;

  float const lateral_lean =
      profile.forward_lean * stride_scale * travel.lateral * 0.70F;
  float const turn_lean = turn_amount * (0.012F + 0.014F * stride.locomotion_blend);
  float const turn_twist = turn_amount * (0.009F + 0.012F * stride.locomotion_blend);
  float const weight_shift = support_shift * profile.weight_shift * stride_scale;
  float const pelvis_lateral = hip_sway + weight_shift;
  float const torso_lateral = shoulder_sway + weight_shift * 0.45F;
  float const head_lateral = pelvis_lateral * (1.0F - profile.head_stabilization);
  float const pelvis_x_shift =
      pelvis_lateral + turn_lean * 0.55F + lateral_lean * 0.35F;
  float const pelvis_z_shift = forward_lean * 0.20F;

  float const hip_list = profile.hip_list * stride.step_scale;
  sample.hip_l_delta = {inputs.hip_lateral_offset * (1.0F - std::cos(hips_yaw)),
                        support_shift * hip_list * -0.5F,
                        inputs.hip_lateral_offset * std::sin(hips_yaw)};
  sample.hip_r_delta = {
      -sample.hip_l_delta.x, -sample.hip_l_delta.y, -sample.hip_l_delta.z};
  sample.stride_yaw = stride_yaw;

  float const rise =
      lerp(profile.hips_lowest, profile.hips_highest, vault) * stride.step_scale -
      braking_sink;
  // The rib cage counters the tilt of the hips over the supporting leg.
  // The spine, neck and head all follow the same vertical displacement.
  float const shoulder_roll = support_shift * hip_list * 0.32F;
  float const shoulder_x = torso_lateral + turn_lean + lateral_lean;
  sample.pelvis_delta = {pelvis_x_shift, rise, pelvis_z_shift};
  sample.shoulder_l_delta = {
      shoulder_x, rise + shoulder_roll, forward_lean + shoulder_twist + turn_twist};
  sample.shoulder_r_delta = {
      shoulder_x, rise - shoulder_roll, forward_lean - shoulder_twist - turn_twist};
  sample.neck_delta = {
      lerp(torso_lateral, head_lateral, 0.55F), rise, forward_lean * 0.78F};
  sample.head_delta = {head_lateral + turn_lean * 0.40F,
                       rise,
                       forward_lean * 0.68F -
                           stride.braking * 0.004F * stride.locomotion_blend};
}

} // namespace

auto humanoid_foot_contact_lift(float foot_pitch) noexcept -> float {
  return ankle_lift_for_pitch(foot_pitch);
}

auto resolve_humanoid_locomotion_pose(
    const HumanoidLocomotionPoseInputs& inputs) noexcept
    -> HumanoidLocomotionPoseSample {
  bool const is_moving = inputs.state == HumanoidMotionState::Walk ||
                         inputs.state == HumanoidMotionState::Run;
  if (!is_moving) {
    return {};
  }

  auto const stride = stride_for(inputs);
  float const left_phase = wrap_locomotion_phase(inputs.cycle_phase);
  float const right_phase = wrap_locomotion_phase(left_phase + 0.5F);
  float const left_support = support_amount(left_phase, stride.planted_fraction);
  float const right_support = support_amount(right_phase, stride.planted_fraction);
  float const support_shift = std::clamp(right_support - left_support, -1.0F, 1.0F);

  HumanoidLocomotionPoseSample sample{};
  sample.active = true;
  pose_torso(inputs, stride, left_phase, support_shift, sample);

  float const rest_height = inputs.ground_y + inputs.foot_y_offset;
  auto const left =
      foot_pose(stride, left_phase, -1.0F, inputs.base_foot_l, rest_height);
  auto const right =
      foot_pose(stride, right_phase, 1.0F, inputs.base_foot_r, rest_height);
  float const flight_lift = flight_amount(left_phase, stride.planted_fraction) *
                            k_run_flight_lift * stride.step_scale * stride.run_blend;
  sample.foot_l = left.position;
  sample.foot_r = right.position;
  sample.foot_pitch_l = left.pitch;
  sample.foot_pitch_r = right.pitch;
  sample.foot_l.y += flight_lift;
  sample.foot_r.y += flight_lift;
  limit_leg_reach(inputs, sample);

  sample.hand_l_delta =
      add(arm_swing(inputs, stride, left_phase, -1.0F), sample.shoulder_l_delta);
  sample.hand_r_delta =
      add(arm_swing(inputs, stride, right_phase, 1.0F), sample.shoulder_r_delta);
  float const arm_lateral_drift = stride.travel.lateral *
                                  std::abs(stride.travel.lateral) * 0.055F *
                                  stride.locomotion_blend * stride.stride_scale;
  sample.hand_l_delta.x += arm_lateral_drift;
  sample.hand_r_delta.x += arm_lateral_drift;
  return sample;
}

} // namespace Animation
