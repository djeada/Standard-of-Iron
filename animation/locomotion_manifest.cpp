#include "locomotion_manifest.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "locomotion/gait.h"
#include "pose_interpolation.h"

namespace Animation {
namespace {

using namespace Locomotion;
using PoseInterpolation::smoothstep;

// A walk needs double support. Let a sprint turn over faster once both
// feet can leave the ground between contacts.
constexpr float k_min_walk_cycle_time = 0.46F;
constexpr float k_min_run_cycle_time = 0.38F;
constexpr float k_max_cycle_time = 1.30F;
constexpr float k_min_cadence_speed = 0.35F;

constexpr float k_run_locomotion_blend_floor = 0.92F;
constexpr float k_run_blend_base = 0.80F;

[[nodiscard]] auto smoothing_alpha(float dt, float tau) noexcept -> float {
  // An initialized clock can be sampled by more than one pass in a frame.
  return -std::expm1(-dt / std::max(tau, 1.0e-4F));
}

[[nodiscard]] auto
smooth_towards(float current, float target, float dt, float tau) noexcept -> float {
  return current + (target - current) * smoothing_alpha(dt, tau);
}

[[nodiscard]] auto hash_01(std::uint32_t x) noexcept -> float {
  x ^= x << 13U;
  x ^= x >> 17U;
  x ^= x << 5U;
  return static_cast<float>(x & 0xFFFFFFU) / static_cast<float>(0x01000000U);
}

[[nodiscard]] auto normalized_or(float x,
                                 float z,
                                 float fallback_x,
                                 float fallback_z) noexcept -> std::pair<float, float> {
  float out_x = x;
  float out_z = z;
  float len_sq = out_x * out_x + out_z * out_z;
  if (len_sq <= 1.0e-6F) {
    out_x = fallback_x;
    out_z = fallback_z;
    len_sq = out_x * out_x + out_z * out_z;
  }
  if (len_sq <= 1.0e-6F) {
    out_x = 0.0F;
    out_z = 1.0F;
    len_sq = 1.0F;
  }
  float const inv_len = 1.0F / std::sqrt(len_sq);
  return {out_x * inv_len, out_z * inv_len};
}

constexpr float k_reverse_gait_enter_alignment = -0.30F;
constexpr float k_reverse_gait_exit_alignment = -0.05F;

constexpr float k_locomotion_residual_blend = 0.02F;

// At sprint speed spend less of each half-cycle on the ground. Match
// ground speed through the loaded part of stance and give the time back
// smoothly during toe-off and flight. Both feet still land half a cycle apart.
[[nodiscard]] auto sprint_phase(float phase, float rate) noexcept -> float {
  if (rate <= 1.0F) {
    return phase;
  }
  float const start = phase < 0.5F ? 0.0F : 0.5F;
  float const step = phase - start;
  float const release = 0.75F * k_run_planted_fraction / rate;
  float const ease = smoothstep((step - release) / (0.5F - release));
  return start + step * rate - 0.5F * (rate - 1.0F) * ease;
}

auto cycle_time(float speed, float distance, float minimum) -> float {
  return std::clamp(
      distance / std::max(k_min_cadence_speed, speed), minimum, k_max_cycle_time);
}

void set_moving_targets(HumanoidLocomotionSample& sample,
                        const HumanoidLocomotionInputs& inputs,
                        float body_speed) {
  bool const running = inputs.motion_state == HumanoidMotionState::Run;
  float const reference_speed =
      running ? inputs.tuning.reference_run_speed : inputs.tuning.reference_walk_speed;
  if (reference_speed > 0.0001F) {
    sample.normalized_speed = std::clamp(inputs.speed / reference_speed, 0.0F, 1.0F);
  }
  sample.locomotion_presence = std::clamp(inputs.stride_presence, 0.0F, 1.0F);
  sample.locomotion_blend = std::clamp(sample.normalized_speed * 1.10F, 0.0F, 1.0F);
  if (running) {
    sample.locomotion_blend =
        std::max(sample.locomotion_blend, k_run_locomotion_blend_floor);
    sample.run_blend = std::clamp(k_run_blend_base + sample.normalized_speed *
                                                         (1.0F - k_run_blend_base),
                                  0.0F,
                                  1.0F);
  }

  auto const [fx, fz] =
      normalized_or(inputs.entity_forward_x, inputs.entity_forward_z, 0.0F, 1.0F);
  auto const [mx, mz] = normalized_or(
      inputs.locomotion_direction_x, inputs.locomotion_direction_z, fx, fz);
  sample.turn_amount = std::clamp(fz * mx - fx * mz, -1.0F, 1.0F);
  sample.travel_alignment = std::clamp(fx * mx + fz * mz, -1.0F, 1.0F);

  // Let a small model jog to keep up on a march order. Keep the original
  // clips for side steps and backpedalling.
  float const forward = smoothstep((sample.travel_alignment - 0.75F) / 0.25F);
  float const jog = forward * smoothstep((body_speed - 3.2F) / 2.4F);
  sample.run_presence = running ? 1.0F : jog;
  sample.run_blend = std::max(sample.run_blend, jog);
  sample.cycle_time = cycle_time(
      body_speed,
      lerp(k_walk_cycle_distance, k_run_cycle_distance, sample.run_presence),
      lerp(k_min_walk_cycle_time, k_min_run_cycle_time, sample.run_presence));
}

void filter_motion(HumanoidLocomotionSample& sample,
                   const HumanoidLocomotionPersistentState& previous,
                   const HumanoidLocomotionTuning& tuning,
                   bool moving,
                   float dt) {
  float const motion = smoothing_alpha(dt, tuning.locomotion_blend_tau);
  float const run = smoothing_alpha(dt, tuning.run_blend_tau);

  sample.locomotion_presence =
      lerp(previous.locomotion_presence, sample.locomotion_presence, motion);
  sample.locomotion_blend =
      lerp(previous.locomotion_blend, sample.locomotion_blend, motion);
  sample.run_blend = lerp(previous.run_blend, sample.run_blend, run);

  // Presence fades the stride as a whole. Start in the requested direction
  // and keep the last stride on the way out, without passing through a
  // forward walk. Only blend between gaits while the feet are moving.
  if (dt == 0.0F ||
      (!moving && sample.locomotion_presence > k_locomotion_residual_blend)) {
    sample.run_presence = previous.run_presence;
    sample.travel_alignment = previous.filtered_travel_alignment;
    sample.turn_amount = previous.filtered_turn;
  } else if (!moving) {
    sample.locomotion_presence = 0.0F;
  } else if (previous.locomotion_presence > k_locomotion_residual_blend) {
    float const turn = smoothing_alpha(dt, tuning.turn_blend_tau);
    sample.run_presence = lerp(previous.run_presence, sample.run_presence, run);
    sample.travel_alignment =
        lerp(previous.filtered_travel_alignment, sample.travel_alignment, turn);
    sample.turn_amount = lerp(previous.filtered_turn, sample.turn_amount, turn);
  }
  sample.normalized_speed =
      lerp(previous.filtered_speed, sample.normalized_speed, motion);
  float const acceleration =
      dt > 1.0e-4F ? (sample.normalized_speed - previous.filtered_speed) / dt : 0.0F;
  sample.acceleration = smooth_towards(previous.filtered_acceleration,
                                       std::clamp(acceleration, -4.0F, 4.0F),
                                       dt,
                                       tuning.acceleration_blend_tau);
}

// During the fade to idle, keep the previous direction and cadence. While
// moving, a band between thresholds prevents flicker near a sideways step.
auto reverse_gait(float alignment, bool moving, bool previous) -> bool {
  if (!moving) {
    return previous;
  }
  if (alignment <= k_reverse_gait_enter_alignment) {
    return true;
  }
  if (alignment >= k_reverse_gait_exit_alignment) {
    return false;
  }
  return previous;
}

void advance_gait(HumanoidLocomotionSample& sample,
                  const HumanoidLocomotionPersistentState& previous,
                  bool moving,
                  float dt,
                  float cadence_tau) {
  sample.reverse_gait = reverse_gait(
      sample.travel_alignment, moving, previous.initialized && previous.reverse_gait);
  if (!previous.initialized) {
    return;
  }
  if (!moving && previous.state != HumanoidMotionState::Idle) {
    sample.state = previous.state;
  }
  float const prior =
      previous.cycle_time > 1.0e-4F ? previous.cycle_time : sample.cycle_time;
  float cycles = 0.0F;
  if (!moving || dt == 0.0F) {
    sample.cycle_time = prior;
    cycles = dt / prior;
  } else {
    // Smooth cycles per second and integrate that exponential over the frame.
    // Using just the final rate advances the feet too far on a long frame.
    float const target = 1.0F / sample.cycle_time;
    float const start = previous.locomotion_presence > k_locomotion_residual_blend
                            ? 1.0F / prior
                            : target;
    float const tau = std::max(cadence_tau, 1.0e-4F);
    float const change = (target - start) * smoothing_alpha(dt, tau);
    sample.cycle_time = 1.0F / (start + change);
    cycles = target * dt - tau * change;
  }
  sample.cycle_phase =
      wrap_locomotion_phase(previous.phase + (sample.reverse_gait ? -cycles : cycles));
}

auto persistent_state(const HumanoidLocomotionSample& sample,
                      float time,
                      float base_phase,
                      float stance_rate) -> HumanoidLocomotionPersistentState {
  return {.initialized = true,
          .last_sample_time = time,
          .phase_bias = sample.cycle_phase - base_phase,
          .cycle_time = sample.cycle_time,
          .phase = sample.cycle_phase,
          .stance_rate = stance_rate,
          .filtered_speed = sample.normalized_speed,
          .filtered_acceleration = sample.acceleration,
          .filtered_turn = sample.turn_amount,
          .filtered_travel_alignment = sample.travel_alignment,
          .locomotion_blend = sample.locomotion_blend,
          .run_blend = sample.run_blend,
          .locomotion_presence = sample.locomotion_presence,
          .run_presence = sample.run_presence,
          .reverse_gait = sample.reverse_gait,
          .state = sample.state};
}

} // namespace

auto wrap_locomotion_phase(float phase) noexcept -> float {
  float wrapped = std::fmod(phase, 1.0F);
  if (wrapped < 0.0F) {
    wrapped += 1.0F;
  }
  return wrapped;
}

auto humanoid_reference_cycle_time(HumanoidMotionState state,
                                   const HumanoidLocomotionTuning& tuning) noexcept
    -> float {
  if (state == HumanoidMotionState::Run) {
    return humanoid_run_cycle_time_for_speed(tuning.reference_run_speed);
  }
  if (state == HumanoidMotionState::Walk) {
    return humanoid_walk_cycle_time_for_speed(tuning.reference_walk_speed);
  }
  return tuning.idle_cycle_time;
}

auto humanoid_walk_cycle_time_for_speed(float speed) noexcept -> float {
  return cycle_time(speed, k_walk_cycle_distance, k_min_walk_cycle_time);
}

auto humanoid_run_cycle_time_for_speed(float speed) noexcept -> float {
  return cycle_time(speed, k_run_cycle_distance, k_min_run_cycle_time);
}

auto resolve_humanoid_locomotion_sample(const HumanoidLocomotionInputs& inputs) noexcept
    -> HumanoidLocomotionSample {
  bool const moving = is_moving(inputs.movement_state);
  float const body_speed = inputs.speed / std::clamp(inputs.body_scale, 0.25F, 4.0F);
  HumanoidLocomotionSample sample{};
  sample.state = inputs.motion_state;
  sample.speed = inputs.speed;
  sample.cycle_time = inputs.tuning.idle_cycle_time;
  if (moving) {
    set_moving_targets(sample, inputs, body_speed);
  }
  sample.cycle_time /= std::clamp(inputs.cadence_scale, 0.80F, 1.25F);
  float const base_phase = wrap_locomotion_phase(
      (inputs.sample_time + inputs.phase_offset) / std::max(0.001F, sample.cycle_time));
  sample.cycle_phase = base_phase;
  float const excess = body_speed * sample.cycle_time / k_run_cycle_distance - 1.0F;
  float const target_rate =
      1.0F + sample.run_presence * std::clamp(excess, 0.0F, 0.45F);

  // A read-only pose query can look backwards without resetting history.
  bool const rewind = inputs.previous.initialized && inputs.allow_persistent_update &&
                      inputs.sample_time < inputs.previous.last_sample_time;
  auto const previous = rewind ? HumanoidLocomotionPersistentState{} : inputs.previous;
  sample.previous_seen_initialized = previous.initialized;
  sample.previous_seen_presence = previous.locomotion_presence;
  float const dt = previous.initialized
                       ? std::max(0.0F, inputs.sample_time - previous.last_sample_time)
                       : 0.0F;
  float stance_rate = target_rate;
  if (previous.initialized) {
    filter_motion(sample, previous, inputs.tuning, moving, dt);
    stance_rate = smooth_towards(
        previous.stance_rate, target_rate, dt, inputs.tuning.cadence_blend_tau);
  }
  bool const gait_running = moving || sample.locomotion_presence > 0.0F;
  if (gait_running) {
    advance_gait(sample, previous, moving, dt, inputs.tuning.cadence_blend_tau);
    sample.stride_distance =
        body_speed * sample.cycle_time * std::max(0.0F, sample.locomotion_blend);
  }

  // The simulation clock stays uniform. Retiming it on each write would
  // shorten successive strides, so apply sprint timing only to the pose.
  bool const repeated = previous.initialized && dt <= 0.0F;
  sample.write_persistent_state =
      inputs.has_persistent_state && inputs.allow_persistent_update && !repeated;
  sample.persistent =
      sample.write_persistent_state
          ? persistent_state(sample, inputs.sample_time, base_phase, stance_rate)
          : previous;
  if (gait_running) {
    sample.cycle_phase = sprint_phase(sample.cycle_phase, stance_rate);
  }

  return sample;
}

auto resolve_humanoid_locomotion_variation(
    const HumanoidLocomotionVariationInputs& inputs) noexcept
    -> HumanoidLocomotionVariationSample {
  HumanoidLocomotionVariationSample sample{
      .walk_speed_multiplier = inputs.walk_speed_multiplier,
      .arm_swing_amplitude = inputs.arm_swing_amplitude,
      .stance_width = inputs.stance_width,
      .posture_slump = inputs.posture_slump,
  };

  if (!inputs.blend_from_presence && !inputs.running) {
    sample.walk_speed_multiplier *= inputs.has_locomotion ? 1.05F : 1.0F;
    return sample;
  }
  float const presence = inputs.blend_from_presence
                             ? std::clamp(inputs.locomotion_presence, 0.0F, 1.0F)
                             : 1.0F;
  float const run = inputs.blend_from_presence
                        ? presence * std::clamp(inputs.run_presence, 0.0F, 1.0F)
                        : 1.0F;
  float const walk = presence - run;
  sample.walk_speed_multiplier *= 1.0F + (0.25F * run) + (0.05F * walk);
  sample.arm_swing_amplitude *= 1.0F + (0.12F * run);
  sample.stance_width *= 1.0F - (0.04F * run);
  sample.posture_slump = std::min(0.16F, sample.posture_slump + (0.020F * run));

  return sample;
}

auto resolve_humanoid_base_pose(const HumanoidBasePoseInputs& inputs) noexcept
    -> HumanoidBasePoseSample {
  auto const& hp = inputs.proportions;
  float const h_scale = inputs.height_scale;
  float const b_scale = inputs.bulk_scale;
  float const s_width = inputs.stance_width;
  float const shoulder_span = hp.shoulder_width * (1.00F + (b_scale - 1.0F) * 0.10F);
  float const half_shoulder_span = 0.5F * shoulder_span;
  float const chest_forward = 0.014F + inputs.posture_slump * 0.08F;
  float const pelvis_setback = -0.010F * h_scale;

  HumanoidBasePoseSample sample{};
  sample.head_pos = {0.0F, hp.head_center_y * h_scale, chest_forward * 0.55F};
  sample.head_radius = hp.head_radius * h_scale;
  sample.neck_base = {0.0F, hp.neck_base_y * h_scale, chest_forward * 0.35F};
  sample.shoulder_l = {-half_shoulder_span, hp.shoulder_y * h_scale, chest_forward};
  sample.shoulder_r = {half_shoulder_span, hp.shoulder_y * h_scale, chest_forward};
  sample.pelvis = {0.0F, hp.waist_y * h_scale - 0.018F * h_scale, pelvis_setback};

  float const rest_stride = 0.018F + (s_width - 1.0F) * 0.024F;
  float const foot_x_span = shoulder_span * 0.40F * s_width;
  sample.foot_y_offset = hp.foot_y_offset_default;
  sample.foot_l = {-foot_x_span, hp.ground_y + sample.foot_y_offset, rest_stride};
  sample.foot_r = {foot_x_span, hp.ground_y + sample.foot_y_offset, -rest_stride};

  sample.shoulder_l.y += inputs.shoulder_tilt;
  sample.shoulder_r.y -= inputs.shoulder_tilt;

  float const slouch_offset = inputs.posture_slump * 0.15F;
  sample.shoulder_l.z += slouch_offset;
  sample.shoulder_r.z += slouch_offset;
  sample.neck_base.z += slouch_offset * 0.85F;
  sample.head_pos.z += slouch_offset * 0.65F;

  float const foot_inward_jitter = (hash_01(inputs.seed ^ 0x5678U) - 0.5F) * 0.008F;
  float const foot_forward_jitter = (hash_01(inputs.seed ^ 0x9ABCU) - 0.5F) * 0.016F;
  sample.foot_l.x += foot_inward_jitter;
  sample.foot_r.x -= foot_inward_jitter;
  sample.foot_l.z += foot_forward_jitter;
  sample.foot_r.z -= foot_forward_jitter;

  float const arm_height_jitter = (hash_01(inputs.seed ^ 0xABCDU) - 0.5F) * 0.016F;
  float const arm_asymmetry = (hash_01(inputs.seed ^ 0xDEF0U) - 0.5F) * 0.018F;
  float const relaxed_hand_y = (hp.shoulder_y * h_scale) - (0.545F * h_scale) +
                               arm_height_jitter + (inputs.posture_slump * 0.02F);
  float const hand_forward = 0.030F + inputs.posture_slump * 0.04F;
  sample.hand_l = {-half_shoulder_span * 0.62F - 0.022F + arm_asymmetry,
                   relaxed_hand_y,
                   hand_forward + 0.010F};
  sample.hand_r = {half_shoulder_span * 0.62F + 0.022F - arm_asymmetry * 0.60F,
                   relaxed_hand_y + 0.010F,
                   hand_forward - 0.010F};
  return sample;
}

} // namespace Animation
