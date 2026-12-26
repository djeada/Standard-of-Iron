#include <algorithm>
#include <cmath>
#include <numbers>

#include "attack_pose_manifest.h"
#include "pose_interpolation.h"

namespace Animation {
namespace {

using PoseInterpolation::ease_out;
using PoseInterpolation::lerp;
using PoseInterpolation::smoothstep;

using Sample = HumanoidConstructionPoseSample;
constexpr float k_two_pi = 2.0F * std::numbers::pi_v<float>;

void lean_forward(Sample& sample, float lean) {
  sample.shoulder_l_z_delta += lean;
  sample.shoulder_r_z_delta += lean;
  sample.neck_z_delta += lean * 0.75F;
  sample.head_z_delta += lean * 0.55F;
}

auto tool_impact(float phase, float contact, float width) -> float {
  return smoothstep(1.0F - std::clamp(std::abs(phase - contact) / width, 0.0F, 1.0F));
}

auto saw(float cycle, float shoulder_y, float jitter_seed) -> Sample {
  Sample sample{};
  float const jitter_phase = jitter_seed * k_two_pi;
  float const stroke = std::sin(cycle);
  float const abs_stroke = std::abs(stroke);
  float const body_sway = std::cos(cycle + jitter_phase * 0.7F);
  float const effort = 0.5F + 0.5F * std::sin(cycle - 0.5F * std::numbers::pi_v<float>);
  float const blade_chatter = std::sin(cycle * 3.0F + jitter_phase) * abs_stroke;

  sample.use_two_handed_grip = true;
  sample.grip_center = {0.04F + body_sway * 0.012F,
                        shoulder_y - 0.12F + abs_stroke * 0.010F +
                            blade_chatter * 0.004F,
                        0.46F + stroke * 0.18F + blade_chatter * 0.008F};
  sample.hand_separation = 0.22F + abs_stroke * 0.03F;

  lean_forward(sample, 0.065F + abs_stroke * 0.030F);
  float const shoulder_drop = 0.030F + abs_stroke * 0.010F;
  sample.shoulder_l_y_delta -= shoulder_drop;
  sample.shoulder_r_y_delta -= shoulder_drop;
  sample.head_y_delta -= shoulder_drop * 0.30F;

  float const lateral_shift = stroke * 0.018F;
  sample.pelvis_x_delta += lateral_shift;
  sample.pelvis_y_delta -= 0.012F + effort * 0.010F;
  sample.pelvis_z_delta -= stroke * 0.016F;
  sample.shoulder_l_x_delta += lateral_shift * 0.50F;
  sample.shoulder_r_x_delta += lateral_shift * 0.50F;

  sample.foot_l_z_delta -= 0.030F;
  sample.foot_r_z_delta += 0.045F;
  sample.knee_l_z_delta -= 0.015F;
  sample.knee_r_z_delta += 0.020F;
  return sample;
}

struct HammerStroke {
  PoseVec3 hand;
  float lean;
  float shoulder_drop;
  float head_drop;
};

auto hammer_stroke(float phase, float shoulder_y) -> HammerStroke {
  PoseVec3 const rest_pos{0.16F, shoulder_y - 0.30F, 0.36F};
  PoseVec3 const wind_pos{0.20F, shoulder_y + 0.30F, -0.06F};
  PoseVec3 const apex_pos{0.14F, shoulder_y + 0.38F, 0.10F};
  PoseVec3 const strike_pos{0.10F, shoulder_y - 0.36F, 0.50F};
  PoseVec3 const bounce_pos{0.12F, shoulder_y - 0.24F, 0.44F};
  if (phase < 0.30F) {
    float const t = smoothstep(phase / 0.30F);
    return {lerp(rest_pos, wind_pos, t), 0.04F - 0.06F * t, -0.05F * t, -0.02F * t};
  }
  if (phase < 0.40F) {
    float const t = smoothstep((phase - 0.30F) / 0.10F);
    return {lerp(wind_pos, apex_pos, t), -0.02F, -0.06F, -0.02F};
  }
  if (phase < 0.56F) {
    float const fall = (phase - 0.40F) / 0.16F;
    float const t = fall * fall;
    return {lerp(apex_pos, strike_pos, t),
            -0.02F + 0.14F * t,
            -0.06F + 0.11F * t,
            -0.02F + 0.06F * t};
  }
  if (phase < 0.66F) {
    float const t = (phase - 0.56F) / 0.10F;
    return {lerp(strike_pos, bounce_pos, ease_out(t)),
            0.12F - 0.03F * t,
            0.05F - 0.02F * t,
            0.04F};
  }
  float const t = smoothstep((phase - 0.66F) / 0.34F);
  return {lerp(bounce_pos, rest_pos, t),
          0.09F - 0.05F * t,
          0.03F - 0.03F * t,
          0.04F - 0.04F * t};
}

auto hammer(float phase, float shoulder_y) -> Sample {
  Sample sample{};
  auto const [hand, torso_lean, shoulder_r_drop, head_drop] =
      hammer_stroke(phase, shoulder_y);
  float const impact = tool_impact(phase, 0.56F, 0.13F);
  sample.right_hand = hand;
  sample.left_hand = {-0.14F, shoulder_y - 0.34F, 0.42F};
  sample.shoulder_l_z_delta += torso_lean * 0.7F;
  sample.shoulder_r_z_delta += torso_lean;
  sample.neck_z_delta += torso_lean * 0.7F;
  sample.head_z_delta += torso_lean * 0.6F;
  sample.shoulder_r_y_delta += shoulder_r_drop;
  sample.shoulder_l_y_delta -= 0.015F;
  sample.head_y_delta -= head_drop;
  sample.left_hand.z += impact * 0.045F;
  sample.left_hand.y -= impact * 0.018F;
  sample.pelvis_y_delta -= 0.012F + impact * 0.035F;
  sample.pelvis_z_delta -= 0.025F - impact * 0.055F;
  sample.pelvis_x_delta -= impact * 0.012F;
  sample.foot_l_z_delta -= 0.06F;
  sample.foot_r_z_delta += 0.05F;
  sample.knee_l_z_delta -= 0.03F;
  sample.knee_r_z_delta += 0.025F;
  return sample;
}

auto crew_push(float cycle, float shoulder_y) -> Sample {
  Sample sample{};
  float const drive = 0.5F + 0.5F * std::sin(cycle * 2.0F - 0.6F);
  float const hand_y = shoulder_y - 0.42F + std::sin(cycle * 2.0F) * 0.010F;
  float const hand_z = 0.47F + drive * 0.025F;
  sample.right_hand = {0.18F, hand_y, hand_z};
  sample.left_hand = {-0.18F, hand_y, hand_z};

  float const lean = 0.20F + drive * 0.025F;
  sample.shoulder_l_z_delta += lean;
  sample.shoulder_r_z_delta += lean;
  sample.neck_z_delta += lean * 0.80F;
  sample.head_z_delta += lean * 0.62F;
  sample.shoulder_l_y_delta -= 0.055F;
  sample.shoulder_r_y_delta -= 0.055F;
  sample.head_y_delta -= 0.035F;
  sample.shoulder_l_x_delta += std::sin(cycle) * 0.012F;
  sample.shoulder_r_x_delta += std::sin(cycle) * 0.012F;
  sample.pelvis_y_delta -= 0.030F + drive * 0.008F;
  sample.pelvis_z_delta -= 0.045F;
  return sample;
}

auto crew_crank(float angle, float shoulder_y) -> Sample {
  Sample sample{};
  float const radius = 0.11F;
  float const reach = std::sin(angle);
  sample.use_two_handed_grip = true;
  sample.grip_center = {
      0.0F, shoulder_y - 0.48F + std::cos(angle) * radius, 0.40F + reach * radius};
  sample.hand_separation = 0.13F;

  lean_forward(sample, 0.17F + reach * 0.045F);
  float const heave = 0.5F - 0.5F * std::cos(angle);
  sample.shoulder_l_y_delta -= 0.05F + heave * 0.025F;
  sample.shoulder_r_y_delta -= 0.05F + heave * 0.025F;
  sample.head_y_delta -= 0.04F;
  sample.pelvis_y_delta -= 0.035F + heave * 0.012F;
  sample.pelvis_z_delta -= 0.030F - reach * 0.020F;
  sample.foot_l_z_delta -= 0.07F;
  sample.foot_r_z_delta += 0.09F;
  sample.knee_l_z_delta -= 0.030F;
  sample.knee_r_z_delta += 0.050F;
  return sample;
}

struct Lift {
  PoseVec3 grip;
  float lean;
  float crouch;
};

auto lift_load(float phase, float shoulder_y) -> Lift {
  PoseVec3 const ground{0.0F, shoulder_y - 0.60F, 0.38F};
  PoseVec3 const chest{0.0F, shoulder_y - 0.30F, 0.24F};
  PoseVec3 const press{0.0F, shoulder_y + 0.02F, 0.44F};
  if (phase < 0.22F) {
    float const t = smoothstep(phase / 0.22F);
    return {ground, 0.30F, 0.050F + 0.010F * t};
  }
  if (phase < 0.52F) {
    float const t = smoothstep((phase - 0.22F) / 0.30F);
    return {lerp(ground, chest, t), 0.30F - 0.24F * t, 0.060F * (1.0F - t)};
  }
  if (phase < 0.72F) {
    float const t = smoothstep((phase - 0.52F) / 0.20F);
    return {lerp(chest, press, t), 0.06F + 0.06F * t, 0.012F * t};
  }
  float const t = smoothstep((phase - 0.72F) / 0.28F);
  return {lerp(press, ground, t), 0.12F + 0.18F * t, 0.012F + 0.048F * t};
}

auto crew_heave(float phase, float shoulder_y) -> Sample {
  Sample sample{};
  auto const [grip, lean, crouch] = lift_load(phase, shoulder_y);
  sample.use_two_handed_grip = true;
  sample.grip_center = grip;
  sample.hand_separation = 0.24F;
  lean_forward(sample, lean);
  sample.shoulder_l_y_delta -= lean * 0.25F;
  sample.shoulder_r_y_delta -= lean * 0.25F;
  sample.head_y_delta -= lean * 0.15F;
  sample.pelvis_y_delta -= crouch;
  sample.pelvis_z_delta -= lean * 0.12F;
  sample.foot_l_z_delta -= 0.04F;
  sample.foot_r_z_delta += 0.04F;
  sample.knee_l_z_delta -= 0.018F - crouch * 0.4F;
  sample.knee_r_z_delta += 0.020F + crouch * 0.6F;
  return sample;
}

auto reap(float cycle, float shoulder_y) -> Sample {
  Sample sample{};
  float const sweep = std::sin(cycle);
  float const lift = std::max(0.0F, -std::cos(cycle));
  float const follow_through = std::max(0.0F, std::sin(cycle - 0.35F));

  sample.right_hand = {0.02F + sweep * 0.30F,
                       shoulder_y - 0.62F + lift * 0.14F,
                       0.42F + (1.0F - std::abs(sweep)) * 0.10F - lift * 0.08F};
  sample.left_hand = {-0.24F + sweep * 0.06F, shoulder_y - 0.56F + lift * 0.05F, 0.40F};

  float const lean = 0.16F + std::abs(sweep) * 0.02F;
  sample.shoulder_l_z_delta += lean * 0.85F;
  sample.shoulder_r_z_delta += lean;
  sample.neck_z_delta += lean * 0.75F;
  sample.head_z_delta += lean * 0.65F;
  sample.shoulder_l_y_delta -= 0.06F;
  sample.shoulder_r_y_delta -= 0.06F + std::abs(sweep) * 0.02F;
  sample.head_y_delta -= 0.05F;
  sample.pelvis_x_delta += sweep * 0.02F;
  sample.pelvis_y_delta -= 0.025F + follow_through * 0.018F;
  sample.pelvis_z_delta += 0.025F - lift * 0.045F;
  sample.shoulder_l_x_delta += sweep * 0.04F;
  sample.shoulder_r_x_delta += sweep * 0.05F + follow_through * 0.025F;
  sample.foot_l_z_delta += 0.05F;
  sample.foot_r_z_delta -= 0.04F;
  sample.knee_l_z_delta += 0.03F;
  sample.knee_r_z_delta -= 0.02F;
  return sample;
}

struct ChiselStroke {
  PoseVec3 hand;
  float drop;
  float lean;
};

auto chisel_stroke(float phase, float shoulder_y, bool kneeling) -> ChiselStroke {
  PoseVec3 const raised_pos{
      0.15F, shoulder_y + (kneeling ? -0.05F : 0.03F), kneeling ? 0.30F : 0.24F};
  PoseVec3 const strike_pos{
      0.09F, shoulder_y + (kneeling ? -0.16F : -0.10F), kneeling ? 0.58F : 0.52F};
  PoseVec3 const recover_pos{
      0.12F, shoulder_y + (kneeling ? -0.10F : -0.04F), kneeling ? 0.42F : 0.38F};

  if (phase < 0.24F) {
    float const t = phase / 0.24F;
    return {lerp(recover_pos, raised_pos, t * t), -0.01F * (t * t), 0.0F};
  }
  if (phase < 0.36F) {
    return {raised_pos, -0.01F, 0.0F};
  }
  if (phase < 0.58F) {
    float const t = smoothstep((phase - 0.36F) / 0.22F);
    return {lerp(raised_pos, strike_pos, t), 0.04F * t, 0.04F * t};
  }
  if (phase < 0.70F) {
    return {strike_pos, 0.04F, 0.04F};
  }
  float const t = ease_out((phase - 0.70F) / 0.30F);
  float const drop = 0.04F * (1.0F - t);
  return {lerp(strike_pos, recover_pos, t), drop, drop};
}

auto chisel(float phase, float shoulder_y, bool kneeling) -> Sample {
  Sample sample{};
  auto const [hand, shoulder_drop, lean] = chisel_stroke(phase, shoulder_y, kneeling);
  float const torso_lean = (kneeling ? 0.08F : 0.05F) + lean;
  sample.right_hand = hand;
  sample.left_hand = {
      -0.05F, shoulder_y + (kneeling ? -0.19F : -0.14F), kneeling ? 0.54F : 0.48F};
  sample.shoulder_l_z_delta += torso_lean * 0.75F;
  sample.shoulder_r_z_delta += torso_lean;
  sample.neck_z_delta += torso_lean * 0.70F;
  sample.head_z_delta += torso_lean * 0.55F;
  sample.shoulder_r_y_delta += shoulder_drop;
  float const impact = tool_impact(phase, 0.58F, 0.11F);
  sample.pelvis_y_delta -= (kneeling ? 0.018F : 0.008F) + impact * 0.018F;
  sample.pelvis_z_delta -= impact * 0.015F;

  if (kneeling) {
    sample.shoulder_l_y_delta -= 0.02F;
    sample.shoulder_r_y_delta -= 0.02F;
  } else {
    sample.foot_r_z_delta += 0.03F;
    sample.knee_r_z_delta += 0.02F;
  }

  return sample;
}

} // namespace

auto resolve_humanoid_construction_pose(
    const HumanoidConstructionPoseInputs& inputs) noexcept
    -> HumanoidConstructionPoseSample {
  float const work_phase = std::clamp(inputs.work_phase, 0.0F, 1.0F);
  float const shoulder_y = inputs.shoulder_y;
  float const cycle = work_phase * k_two_pi;
  using Kind = HumanoidConstructionPoseKind;
  switch (inputs.kind) {
  case Kind::Saw:
    return saw(cycle, shoulder_y, inputs.jitter_seed);
  case Kind::Hammer:
    return hammer(work_phase, shoulder_y);
  case Kind::CrewPush:
    return crew_push(cycle, shoulder_y);
  case Kind::CrewCrank:
    return crew_crank(cycle, shoulder_y);
  case Kind::CrewHeave:
    return crew_heave(work_phase, shoulder_y);
  case Kind::Reap:
    return reap(cycle, shoulder_y);
  case Kind::KneelingChisel:
    return chisel(work_phase, shoulder_y, true);
  case Kind::Chisel:
    break;
  }
  return chisel(work_phase, shoulder_y, false);
}

} // namespace Animation
