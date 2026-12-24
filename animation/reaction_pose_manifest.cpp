#include "reaction_pose_manifest.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Animation {

namespace {

[[nodiscard]] auto clamp01(float t) noexcept -> float {
  return std::clamp(t, 0.0F, 1.0F);
}

[[nodiscard]] auto smooth01(float t) noexcept -> float {
  t = clamp01(t);
  return t * t * (3.0F - 2.0F * t);
}

[[nodiscard]] auto segment(float value, float start, float end) noexcept -> float {
  if (end <= start) {
    return value >= end ? 1.0F : 0.0F;
  }
  return clamp01((value - start) / (end - start));
}

[[nodiscard]] auto airborne_step(float phase,
                                 float out_start,
                                 float out_end,
                                 float back_start,
                                 float back_end,
                                 PoseVec3 target,
                                 float lift_height) noexcept -> PoseVec3 {
  float const u_out = segment(phase, out_start, out_end);
  float const u_back = segment(phase, back_start, back_end);
  float const amount = smooth01(u_out) - smooth01(u_back);
  float lift = 0.0F;
  if (phase > out_start && phase < out_end) {
    lift = std::sin(std::numbers::pi_v<float> * u_out) * lift_height;
  } else if (phase > back_start && phase < back_end) {
    lift = std::sin(std::numbers::pi_v<float> * u_back) * lift_height;
  }
  return {target.x * amount, lift, target.z * amount};
}

constexpr float k_two_pi = 2.0F * std::numbers::pi_v<float>;

} // namespace

auto resolve_humanoid_ready_stance(const HumanoidReadyStanceInputs& inputs) noexcept
    -> HumanoidFightPoseSample {
  float const t = inputs.phase - std::floor(inputs.phase);
  float const breathe = std::sin(k_two_pi * t);
  float const breathe_late = std::sin(k_two_pi * t + 0.9F);
  float const sway = std::sin(k_two_pi * t * 2.0F + 0.4F);

  HumanoidFightPoseSample sample{};
  sample.crouch = 0.058F + 0.012F * breathe;
  sample.torso_forward = 0.045F + 0.010F * breathe_late;
  sample.torso_side = 0.014F * sway;
  sample.torso_twist = -0.14F + 0.03F * breathe;
  sample.hip_twist = -0.14F + 0.02F * breathe;
  sample.hip_sway = {0.016F * std::sin(k_two_pi * t + 2.1F), 0.0F, 0.018F * breathe};
  sample.foot_l_delta = {-0.025F, 0.0F, 0.045F};
  sample.foot_r_delta = {0.030F, 0.0F, -0.045F};
  switch (inputs.weapon) {
  case HumanoidReadyWeapon::SwordAndShield:
    sample.weapon_phase = 0.030F + 0.022F * (0.5F + 0.5F * breathe_late);
    sample.shield_raise = 0.55F + 0.08F * breathe;
    break;
  case HumanoidReadyWeapon::Spear:
    sample.weapon_phase = 0.020F + 0.025F * (0.5F + 0.5F * breathe_late);
    break;
  case HumanoidReadyWeapon::None:
    sample.weapon_phase = 0.0F;
    break;
  }
  return sample;
}

auto resolve_humanoid_reaction_pose(const HumanoidReactionPoseInputs& inputs) noexcept
    -> HumanoidFightPoseSample {
  float const q = clamp01(inputs.phase);
  bool const shield = inputs.weapon == HumanoidReadyWeapon::SwordAndShield;
  bool const spear = inputs.weapon == HumanoidReadyWeapon::Spear;
  float const env = impact_response(inputs.kind, q);
  // A planted stance takes the weight a beat after the head and hands.
  float const settle = inputs.kind == HitReactionKind::Evade
                           ? env
                           : smooth01(segment(q, 0.025F, 0.32F)) *
                                 (1.0F - smooth01(segment(q, 0.32F, 1.0F)));
  float const rebound = std::sin(std::numbers::pi_v<float> * segment(q, 0.46F, 0.96F));
  auto sample = resolve_humanoid_ready_stance({.weapon = inputs.weapon});
  // The rear foot catches him and comes back to its place.
  auto const step_back = [&](float out_end,
                             float back_start,
                             float back_end,
                             PoseVec3 target,
                             float lift) {
    sample.foot_r_delta =
        add(sample.foot_r_delta,
            airborne_step(q, 0.04F, out_end, back_start, back_end, target, lift));
  };
  // The shield drops away with the arm unless it is what meets the blow.
  sample.shield_raise *= 1.0F - env;
  switch (inputs.kind) {
  case HitReactionKind::Recoil:
    // Recoil moves the attacker with the same held swing.
    break;
  case HitReactionKind::Flinch: {
    sample.flinch += 0.80F * env;
    sample.crouch += 0.060F * settle;
    sample.torso_forward -= 0.095F * env;
    sample.torso_side += 0.050F * env;
    sample.torso_twist -= 0.20F * env;
    sample.hip_twist -= 0.14F * settle;
    sample.head_back += 0.060F * env - 0.021F * rebound;
    sample.body_delta = scaled({0.035F, 0.0F, -0.085F}, settle);
    step_back(0.32F, 0.64F, 0.94F, {0.045F, 0.0F, -0.14F}, 0.085F);
    sample.foot_pitch_l += 0.14F * env;
    sample.hand_r_delta = scaled({0.12F, -0.08F, -0.16F}, env);
    sample.hand_l_delta = scaled({-0.08F, 0.06F, -0.08F}, env);
    break;
  }
  case HitReactionKind::Block: {
    sample.crouch += 0.085F * settle;
    sample.torso_forward += 0.085F * env;
    sample.torso_side -= 0.050F * env;
    sample.torso_twist += 0.20F * env;
    sample.hip_twist += 0.14F * settle;
    sample.head_back += 0.024F * env - 0.018F * settle;
    sample.body_delta = scaled({-0.028F, 0.0F, -0.050F}, settle);
    step_back(0.28F, 0.64F, 0.94F, {0.050F, 0.0F, -0.15F}, 0.085F);
    sample.foot_pitch_r -= 0.12F * env;
    if (shield) {
      sample.shield_raise += env;
      // Meet the cut in front of the ribs. Let the elbow yield on contact
      // so the top of the shield stays below the eyes as the body sinks.
      sample.hand_l_delta = scaled({0.055F, 0.0F, -0.060F}, env);
      sample.hand_l_delta.z += 0.035F * rebound;
      sample.hand_r_delta = scaled({0.11F, -0.05F, -0.16F}, env);
    } else if (spear) {
      sample.hand_l_delta = scaled({0.04F, 0.16F, 0.08F}, env);
      sample.hand_r_delta = scaled({-0.04F, 0.13F, 0.05F}, env);
    } else {
      sample.hand_l_delta = scaled({0.07F, 0.17F, 0.13F}, env);
      sample.hand_r_delta = scaled({-0.07F, 0.15F, 0.11F}, env);
    }
    break;
  }
  case HitReactionKind::Evade: {
    sample.crouch += 0.28F * settle;
    sample.torso_forward += 0.22F * env;
    sample.torso_side += 0.095F * env;
    sample.torso_twist -= 0.24F * env;
    sample.hip_twist -= 0.16F * settle;
    sample.head_back += 0.025F * env;
    sample.body_delta = scaled({0.10F, 0.0F, -0.08F}, settle);
    step_back(0.34F, 0.64F, 0.94F, {0.125F, 0.0F, -0.14F}, 0.090F);
    sample.foot_pitch_r -= 0.14F * env;
    sample.hand_l_delta = scaled({-0.09F, -0.14F, 0.16F}, env);
    sample.hand_r_delta = scaled({0.13F, -0.16F, 0.13F}, env);
    break;
  }
  case HitReactionKind::Stagger: {
    sample.flinch += 0.85F * env;
    sample.crouch += 0.13F * settle;
    sample.torso_forward -= 0.120F * env;
    sample.torso_side += 0.075F * env;
    sample.torso_twist -= 0.26F * env;
    sample.hip_twist -= 0.18F * settle;
    sample.head_back += 0.072F * env - 0.028F * rebound;
    sample.body_delta = scaled({0.060F, 0.0F, -0.14F}, settle);
    step_back(0.36F, 0.66F, 0.95F, {0.070F, 0.0F, -0.20F}, 0.095F);
    sample.foot_pitch_l += 0.16F * env;
    sample.foot_pitch_r -= 0.10F * env;
    sample.hand_r_delta = scaled({0.19F, 0.12F, -0.16F}, env);
    sample.hand_l_delta = scaled({-0.14F, -0.07F, -0.12F}, env);
    break;
  }
  }
  return sample;
}

} // namespace Animation
