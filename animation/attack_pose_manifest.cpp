#include "attack_pose_manifest.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "pose_curve.h"
#include "pose_interpolation.h"

namespace Animation {
namespace {

using PoseInterpolation::ease_out;
using PoseInterpolation::lerp;
using PoseInterpolation::smoothstep;

[[nodiscard]] auto length_squared(PoseVec3 v) noexcept -> float {
  return v.x * v.x + v.y * v.y + v.z * v.z;
}

[[nodiscard]] auto normalize(PoseVec3 v) noexcept -> PoseVec3 {
  float const len_sq = length_squared(v);
  if (len_sq <= 1.0e-6F) {
    return {};
  }
  float const inv_len = 1.0F / std::sqrt(len_sq);
  return scaled(v, inv_len);
}

enum class LeadFoot {
  Right,
  Left
};

// Keep the supporting sole in place. Roll the moving foot through the air
// and set it flat before the weapon arrives. Reverse that arc on recovery.
void plant_lead_foot(HumanoidWeaponAttackPoseSample& sample,
                     float phase,
                     float start,
                     float land,
                     float release,
                     float width,
                     float reach,
                     LeadFoot lead = LeadFoot::Right) noexcept {
  bool const left = lead == LeadFoot::Left;
  float const progress = smoothstep((phase - start) / (land - start)) -
                         smoothstep((phase - release) / (0.96F - release));
  auto const step = plant_step(progress);
  float const height = std::min(0.085F, 0.025F + 0.36F * reach);
  // Long lunges already have an eased stride. Easing them twice makes the
  // foot rush through mid-swing. Let the toe dip once at the top of the arc
  // so a hit interrupting the step cannot flip its pitch back and forth.
  float const travel = reach > 0.12F ? progress : step.travel;
  float const pitch = -0.065F * step.lift * step.lift;
  (left ? sample.foot_l_x_delta : sample.foot_r_x_delta) += width * travel;
  (left ? sample.foot_l_y_delta : sample.foot_r_y_delta) += height * step.lift;
  (left ? sample.foot_l_z_delta : sample.foot_r_z_delta) += reach * travel;
  (left ? sample.foot_pitch_l_delta : sample.foot_pitch_r_delta) += pitch;
  float& knee = left ? sample.knee_l_z_delta : sample.knee_r_z_delta;
  knee += reach * 0.65F * travel;
}

[[nodiscard]] auto spear_direction_for_thrust(float attack_phase) noexcept -> PoseVec3 {

  // Tip the point up as the grip draws back, then lower it onto the
  // attack line before contact. Keep it steady until the shaft retracts.
  float const lift =
      smoothstep(attack_phase / 0.20F) - smoothstep((attack_phase - 0.23F) / 0.16F);
  float const recoil = smoothstep((attack_phase - 0.65F) / 0.11F) -
                       smoothstep((attack_phase - 0.76F) / 0.24F);
  return normalize(
      {0.02F - 0.06F * lift, 0.165F + 0.205F * lift + 0.08F * recoil, 1.0F});
}

[[nodiscard]] auto spear_braced_direction() noexcept -> PoseVec3 {
  return normalize({0.05F, 0.46F, 1.0F});
}

[[nodiscard]] auto
mounted_spear_direction_for_thrust(float attack_phase) noexcept -> PoseVec3 {
  auto const dir = resolve_mounted_spear_thrust_pose({attack_phase}).spear_direction;
  return normalize({dir.right, dir.up, dir.forward});
}

[[nodiscard]] auto clamp_attack_reach_scale(float reach_scale) noexcept -> float {
  return std::clamp(reach_scale, 0.70F, 1.35F);
}

struct ThrustKey {
  float phase;
  float chamber;
  float drive;
  float reach;
};

// The body starts before the rear hand. The point carries through the
// impact, then the shaft slides back before the weight leaves the front foot.
constexpr std::array<ThrustKey, 8> k_thrust{{
    {0.00F, 0.00F, 0.00F, 0.00F},
    {0.22F, 1.00F, 0.00F, 0.00F},
    {0.32F, 0.79F, 0.28F, 0.08F},
    {0.44F, 0.00F, 0.95F, 0.88F},
    {0.52F, 0.00F, 1.00F, 1.00F},
    {0.61F, 0.00F, 0.94F, 0.87F},
    {0.78F, 0.14F, 0.39F, 0.18F},
    {1.00F, 0.00F, 0.00F, 0.00F},
}};

[[nodiscard]] auto
resolve_spear_thrust_pose(const HumanoidWeaponAttackPoseInputs& inputs) noexcept
    -> HumanoidWeaponAttackPoseSample {
  float const phase = std::clamp(inputs.attack_phase, 0.0F, 1.0F);
  PoseCurveSample<ThrustKey> const channel{k_thrust, phase};
  float const chamber = channel(&ThrustKey::chamber);
  float const drive = channel(&ThrustKey::drive);
  float const extension = channel(&ThrustKey::reach);
  float const shoulder = inputs.shoulder_y;
  HumanoidWeaponAttackPoseSample sample{};
  if (inputs.kind == HumanoidWeaponAttackKind::SpearThrustFromHold) {
    float const level = shoulder - 0.35F * std::clamp(inputs.hold_depth, 0.0F, 1.0F);
    PoseVec3 const start{0.25F, level + 0.03F, 0.30F};
    PoseVec3 const drawn{0.27F, level + 0.05F, 0.055F};
    PoseVec3 const through{0.18F, level - 0.02F, 0.635F};
    sample.right_hand = lerp(lerp(start, drawn, chamber), through, extension);
    sample.shoulder_r_z_delta = 0.15F * drive - 0.05F * chamber;
    sample.shoulder_l_z_delta = 0.035F * drive + 0.018F * chamber;
    sample.shoulder_r_y_delta = -0.023F * drive;
    sample.neck_z_delta = 0.055F * drive;
    sample.head_z_delta = 0.044F * drive;
    sample.spear_grip = {
        normalize(
            lerp(spear_braced_direction(), spear_direction_for_thrust(phase), drive)),
        -0.16F - 0.095F * extension};
    return sample;
  }

  struct Line {
    float height;
    float pitch;
    float sink;
  };
  constexpr std::array lines{Line{0.0F, 0.0F, 0.0F},
                             Line{-0.12F, -0.09F, 0.045F},
                             Line{0.12F, 0.075F, -0.008F}};
  auto const line = lines[inputs.variant % lines.size()];
  PoseVec3 const start{0.27F, shoulder - 0.15F + line.height * 0.45F, 0.20F};
  PoseVec3 const drawn{0.22F, shoulder - 0.39F + line.height, -0.075F};
  PoseVec3 const through{0.10F, shoulder - 0.21F + line.height, 0.495F};
  sample.right_hand = lerp(lerp(start, drawn, chamber), through, extension);

  float const lean = 0.17F * drive - 0.055F * chamber;
  float const turn = 0.13F * drive - 0.052F * chamber;
  float const sink = line.sink * drive;
  sample.shoulder_r_z_delta = lean + turn;
  sample.shoulder_l_z_delta = lean - turn * 0.35F;
  sample.shoulder_r_x_delta = 0.018F * chamber - 0.035F * drive;
  sample.shoulder_l_x_delta = 0.025F * drive;
  sample.shoulder_l_y_delta = -sink * 0.6F;
  sample.shoulder_r_y_delta = -sink * 0.6F;
  sample.neck_z_delta = lean * 0.82F;
  sample.neck_y_delta = -sink * 0.5F;
  sample.head_z_delta = lean * 0.74F;
  sample.head_y_delta = -sink * 0.4F;
  sample.pelvis_z_delta = lean * 0.74F;
  sample.pelvis_x_delta = 0.014F * chamber - 0.022F * drive;
  sample.pelvis_y_delta = -0.058F * drive - 0.025F * chamber - sink;
  sample.hip_twist = 0.19F * drive - 0.10F * chamber;
  plant_lead_foot(sample, phase, 0.18F, 0.42F, 0.66F, 0.035F, 0.20F);
  sample.foot_pitch_l_delta = -0.18F * drive;
  PoseVec3 shaft = spear_direction_for_thrust(phase);
  shaft.y += line.pitch;
  sample.spear_grip = {normalize(shaft), 0.36F};
  return sample;
}

struct SwordMotion {
  float twist;
  float lean;
  float shoulder;
  float weight;
  float direction;
  float emphasis;
  float finish;

  [[nodiscard]] auto scale(float base, float power, float bonus) const -> float {
    return base + power * emphasis + bonus * finish;
  }
};

struct SwordStyle {
  float twist;
  float lean;
  float shoulder;
  float weight;
  float shoulder_turn;
  float shoulder_lift;
  float neck_lean;
  float head_lean;
  float pelvis_drop;
  float pelvis_drive;
  float head_drive;
  float neck_drop;
  float neck_drive;
  float head_drop;
};

auto sword_style(const SwordMotion& motion, bool combat) -> SwordStyle {
  if (combat) {
    return {.twist = motion.scale(1.0F, 1.45F, 0.30F),
            .lean = motion.scale(1.0F, 1.60F, 0.34F),
            .shoulder = motion.scale(1.0F, 1.00F, 0.20F),
            .weight = motion.scale(1.0F, 1.28F, 0.25F),
            .shoulder_turn = 0.68F,
            .shoulder_lift = 0.50F,
            .neck_lean = 0.78F,
            .head_lean = 0.62F,
            .pelvis_drop = motion.scale(0.058F, 0.030F, 0.018F),
            .pelvis_drive = motion.scale(0.095F, 0.045F, 0.024F),
            .head_drive = motion.scale(0.048F, 0.030F, 0.018F),
            .neck_drop = 0.26F,
            .neck_drive = 0.50F,
            .head_drop = 0.38F};
  }
  return {.twist = motion.scale(1.0F, 1.35F, 0.28F),
          .lean = motion.scale(1.0F, 1.55F, 0.30F),
          .shoulder = motion.scale(1.0F, 0.95F, 0.18F),
          .weight = motion.scale(1.0F, 1.25F, 0.24F),
          .shoulder_turn = 0.64F,
          .shoulder_lift = 0.44F,
          .neck_lean = 0.74F,
          .head_lean = 0.56F,
          .pelvis_drop = motion.scale(0.044F, 0.024F, 0.014F),
          .pelvis_drive = motion.scale(0.070F, 0.038F, 0.018F),
          .head_drive = motion.scale(0.036F, 0.025F, 0.015F),
          .neck_drop = 0.22F,
          .neck_drive = 0.46F,
          .head_drop = 0.35F};
}

void apply_sword_body_drive(HumanoidWeaponAttackPoseSample& sample,
                            float attack_phase,
                            const SwordMotion& motion,
                            bool combat_variant) noexcept {
  auto const style = sword_style(motion, combat_variant);
  float const torso_twist = motion.twist * style.twist;
  float const forward_lean = motion.lean * style.lean;
  float const shoulder_rotation = motion.shoulder * style.shoulder;
  float const weight_shift = motion.weight * style.weight;

  sample.shoulder_r_z_delta += torso_twist * 1.04F;
  sample.shoulder_l_z_delta -= torso_twist * style.shoulder_turn;
  sample.shoulder_r_x_delta -= torso_twist * 0.18F;
  sample.shoulder_l_x_delta -= torso_twist * 0.15F;
  sample.shoulder_r_y_delta -= shoulder_rotation * 1.00F;
  sample.shoulder_l_y_delta += shoulder_rotation * style.shoulder_lift;

  if (std::abs(forward_lean) > 0.001F) {
    sample.shoulder_l_z_delta += forward_lean * 1.04F;
    sample.shoulder_r_z_delta += forward_lean * 1.04F;
    sample.neck_z_delta += forward_lean * style.neck_lean;
    sample.head_z_delta += forward_lean * style.head_lean;

    sample.pelvis_z_delta += forward_lean * 0.60F;
  }

  float const swing_phase = combat_variant
                                ? std::clamp((attack_phase - 0.12F) / 0.76F, 0.0F, 1.0F)
                                : std::clamp(attack_phase, 0.0F, 1.0F);
  float const swing_drive = std::sin(swing_phase * std::numbers::pi_v<float>);
  float const chamber_coil = std::sin(std::clamp(attack_phase / 0.34F, 0.0F, 1.0F) *
                                      std::numbers::pi_v<float>);
  float const pelvis_drop = 0.022F * chamber_coil + swing_drive * style.pelvis_drop;
  float const pelvis_drive = -0.034F * chamber_coil + swing_drive * style.pelvis_drive;
  float const head_drive = -0.020F * chamber_coil + swing_drive * style.head_drive;

  sample.pelvis_x_delta +=
      motion.direction * (0.030F * chamber_coil - 0.044F * swing_drive);
  sample.pelvis_y_delta -= pelvis_drop;
  sample.pelvis_z_delta += pelvis_drive;
  sample.hip_twist += torso_twist * 0.85F;
  sample.neck_y_delta -= pelvis_drop * style.neck_drop;
  sample.neck_z_delta += head_drive * style.neck_drive;
  sample.head_y_delta -= pelvis_drop * style.head_drop;
  sample.head_z_delta += head_drive;

  sample.foot_pitch_l_delta -= 0.20F * swing_drive;
  sample.knee_l_z_delta -= 0.04F * swing_drive;

  plant_lead_foot(sample,
                  attack_phase,
                  0.16F,
                  0.43F,
                  0.68F,
                  0.04F + 0.03F * motion.direction,
                  motion.scale(0.16F, 0.08F, 0.05F));
  sample.knee_r_z_delta += 0.24F * weight_shift;
}

struct SwordKey {
  float phase;
  // Offsets from the shoulder line and a direction in body space.
  PoseVec3 grip;
  PoseVec3 blade;
};

// The elbow leads the point out of the chamber. Each edge passes through
// the centre line at contact, then travels past it before the wrist turns.
constexpr std::array<SwordKey, 8> k_forehand{{
    {0.00F, {0.24F, -0.02F, 0.21F}, {0.12F, 0.87F, 0.48F}},
    {0.18F, {0.43F, 0.10F, -0.11F}, {0.50F, 0.75F, -0.43F}},
    {0.32F, {0.50F, 0.22F, 0.02F}, {0.72F, 0.65F, -0.25F}},
    {0.42F, {0.26F, 0.11F, 0.32F}, {0.16F, 0.79F, 0.52F}},
    {0.50F, {0.15F, -0.13F, 0.70F}, {-0.20F, -0.05F, 0.98F}},
    {0.64F, {-0.07F, -0.36F, 0.62F}, {-0.77F, -0.42F, 0.48F}},
    {0.84F, {0.15F, -0.26F, 0.36F}, {-0.24F, 0.22F, 0.94F}},
    {1.00F, {0.24F, -0.02F, 0.21F}, {0.12F, 0.87F, 0.48F}},
}};

// A backhand starts in front of the chest so the hilt clears the shield.
constexpr std::array<SwordKey, 8> k_backhand{{
    k_forehand.front(),
    {0.16F, {0.09F, -0.14F, 0.32F}, {-0.58F, 0.69F, 0.44F}},
    {0.29F, {-0.05F, -0.08F, 0.39F}, {-0.88F, 0.13F, 0.47F}},
    {0.41F, {-0.02F, -0.16F, 0.54F}, {-0.69F, -0.04F, 0.72F}},
    {0.50F, {0.12F, -0.11F, 0.59F}, {-0.12F, 0.08F, 0.99F}},
    {0.63F, {0.53F, 0.05F, 0.43F}, {0.80F, 0.31F, 0.52F}},
    {0.81F, {0.40F, 0.01F, 0.17F}, {0.58F, 0.75F, 0.32F}},
    k_forehand.back(),
}};

constexpr std::array<SwordKey, 8> k_overhand{{
    k_forehand.front(),
    {0.20F, {0.34F, 0.26F, -0.10F}, {0.38F, 0.83F, -0.41F}},
    {0.34F, {0.30F, 0.48F, 0.04F}, {0.10F, 0.62F, -0.78F}},
    {0.43F, {0.22F, 0.31F, 0.50F}, {0.02F, 0.88F, 0.46F}},
    {0.50F, {0.15F, -0.06F, 0.73F}, {-0.14F, -0.04F, 0.99F}},
    {0.62F, {0.12F, -0.44F, 0.62F}, {-0.29F, -0.65F, 0.71F}},
    {0.86F, {0.24F, -0.25F, 0.29F}, {-0.09F, 0.06F, 0.99F}},
    k_forehand.back(),
}};

[[nodiscard]] auto
resolve_sword_pose(const HumanoidWeaponAttackPoseInputs& inputs,
                   bool combat_variant) noexcept -> HumanoidWeaponAttackPoseSample {
  constexpr std::array strokes{&k_forehand, &k_backhand, &k_overhand};
  auto const variant = inputs.variant % strokes.size();
  auto const& keys = *strokes[variant];
  float const phase = std::clamp(inputs.attack_phase, 0.0F, 1.0F);
  PoseCurveSample<SwordKey> const at{keys, phase};
  auto vector = [&](PoseVec3 SwordKey::*member) {
    auto channel = [&](float PoseVec3::*axis) {
      return at([&](const SwordKey& key) { return (key.*member).*axis; });
    };
    return PoseVec3{
        channel(&PoseVec3::x), channel(&PoseVec3::y), channel(&PoseVec3::z)};
  };

  bool const reverse = variant == 1U;
  float const direction = reverse ? -1.0F : 1.0F;
  float const drive = combat_variant ? 1.0F : 0.80F;
  float const emphasis = std::max(0.0F, inputs.attack_emphasis - 1.0F);
  float const finish = inputs.finisher_attack ? 1.0F : 0.0F;
  float const coil = smoothstep(phase / 0.23F) - smoothstep((phase - 0.27F) / 0.18F);
  float const cut =
      smoothstep((phase - 0.30F) / 0.19F) - smoothstep((phase - 0.59F) / 0.32F);
  float const step =
      smoothstep((phase - 0.25F) / 0.22F) - smoothstep((phase - 0.61F) / 0.34F);
  float const power = 0.12F * emphasis + 0.06F * finish;
  PoseVec3 hand = lerp(keys.front().grip, vector(&SwordKey::grip), drive);
  hand.y += inputs.shoulder_y + power * (coil - cut * 0.35F);
  hand.z = hand.z * clamp_attack_reach_scale(inputs.reach_scale) + power * (cut - coil);

  // The shield leads while the sword loads, then covers the exposed side.
  PoseVec3 const guard{-0.33F, inputs.shoulder_y - 0.52F, 0.32F};
  PoseVec3 const loaded = reverse ? PoseVec3{-0.38F, inputs.shoulder_y - 0.50F, 0.26F}
                                  : PoseVec3{-0.29F, inputs.shoulder_y - 0.49F, 0.39F};
  PoseVec3 const cover = reverse ? PoseVec3{-0.28F, inputs.shoulder_y - 0.49F, 0.39F}
                                 : PoseVec3{-0.38F, inputs.shoulder_y - 0.53F, 0.29F};
  HumanoidWeaponAttackPoseSample sample{};
  sample.right_hand = hand;
  auto const ready = lerp(guard, loaded, smoothstep(phase / 0.23F));
  auto const braced = lerp(ready, cover, smoothstep((phase - 0.24F) / 0.25F));
  sample.left_hand = lerp(braced, guard, smoothstep((phase - 0.60F) / 0.32F));
  sample.blade_direction = normalize(vector(&SwordKey::blade));
  sample.has_blade_direction = true;

  float const turn = reverse ? 0.10F : 0.16F;
  SwordMotion const motion{.twist = direction * drive * (turn * cut - 0.128F * coil),
                           .lean = drive * (0.15F * step - 0.026F * coil),
                           .shoulder = drive * (0.055F * cut - 0.07F * coil),
                           .weight = drive * 0.20F * step,
                           .direction = direction,
                           .emphasis = emphasis,
                           .finish = finish};
  apply_sword_body_drive(sample, phase, motion, combat_variant);
  return sample;
}

// Both strikes move the right hand and a second channel. Unarmed, this
// channel is the left hand. With the bow it is the axis of the grip.
struct StrikeFrame {
  PoseVec3 right;
  PoseVec3 support;
  float rotation{0.0F};
  float lean{0.0F};
};

struct Strike {
  StrikeFrame guard;
  StrikeFrame chamber;
  StrikeFrame contact;
  StrikeFrame follow;
  float stride;
  LeadFoot lead;
  float crouch{0.0F};
};

auto punch(std::uint8_t variant, float shoulder_y) -> Strike {
  PoseVec3 const guard_l{-0.14F, shoulder_y + 0.10F, 0.29F};
  PoseVec3 const guard_r{0.14F, shoulder_y + 0.11F, 0.27F};
  StrikeFrame const guard{guard_r, guard_l};
  switch (variant % 3U) {
  case 0U:
    return {guard,
            {guard_r, {-0.20F, shoulder_y + 0.12F, 0.20F}, -0.035F},
            {guard_r, {-0.055F, shoulder_y + 0.055F, 0.735F}, 0.045F, 0.040F},
            {guard_r, {-0.035F, shoulder_y + 0.035F, 0.665F}, 0.030F, 0.032F},
            0.075F,
            LeadFoot::Left};
  case 1U:
    return {guard,
            {{0.25F, shoulder_y + 0.08F, 0.16F}, guard_l, -0.080F},
            {{0.045F, shoulder_y + 0.035F, 0.765F}, guard_l, 0.135F, 0.070F},
            {{-0.015F, shoulder_y + 0.005F, 0.685F}, guard_l, 0.095F, 0.052F},
            0.070F,
            LeadFoot::Right};
  default:
    return {guard,
            {guard_r, {-0.30F, shoulder_y + 0.06F, 0.30F}, -0.105F},
            {guard_r, {0.115F, shoulder_y + 0.035F, 0.555F}, 0.155F, 0.050F},
            {guard_r, {0.175F, shoulder_y - 0.015F, 0.475F}, 0.105F, 0.038F},
            0.048F,
            LeadFoot::Left};
  }
}

auto bow_strike(std::uint8_t variant, float shoulder_y) -> Strike {
  StrikeFrame const guard{{0.18F, shoulder_y - 0.06F, 0.30F}, {0.0F, 0.86F, 0.50F}};
  switch (variant % 3U) {
  case 1U:
    return {
        guard,
        {{0.34F, shoulder_y + 0.14F, 0.02F}, {0.55F, 0.45F, -0.70F}, -0.16F},
        {{-0.06F, shoulder_y + 0.02F, 0.56F}, {-0.75F, 0.10F, 0.65F}, 0.20F, 0.06F},
        {{-0.14F, shoulder_y - 0.05F, 0.40F}, {-0.95F, -0.05F, 0.25F}, 0.20F, 0.06F},
        0.09F,
        LeadFoot::Left,
        0.025F};
  case 2U:
    return {guard,
            {{0.12F, shoulder_y + 0.42F, -0.02F}, {0.05F, 0.55F, -0.83F}, -0.05F},
            {{0.06F, shoulder_y - 0.02F, 0.50F}, {0.0F, -0.35F, 0.94F}, 0.06F, 0.12F},
            {{0.05F, shoulder_y - 0.16F, 0.42F}, {0.0F, -0.65F, 0.76F}, 0.06F, 0.12F},
            0.08F,
            LeadFoot::Left,
            0.06F};
  default:
    return {guard,
            {{0.04F, shoulder_y + 0.04F, 0.14F}, {1.0F, 0.05F, 0.0F}, -0.08F},
            {{0.10F, shoulder_y + 0.10F, 0.62F}, {1.0F, 0.08F, 0.0F}, 0.04F, 0.12F},
            {{0.10F, shoulder_y + 0.13F, 0.58F}, {1.0F, 0.12F, 0.05F}, 0.04F, 0.12F},
            0.10F,
            LeadFoot::Right,
            0.03F};
  }
}

struct StrikeSample {
  StrikeFrame frame;
  float commit;
};

auto strike_at(const Strike& keys, float phase, bool bow) -> StrikeSample {
  auto const blend = [](const StrikeFrame& from, const StrikeFrame& to, float t) {
    return StrikeFrame{lerp(from.right, to.right, t),
                       lerp(from.support, to.support, t),
                       from.rotation + ((to.rotation - from.rotation) * t),
                       from.lean + ((to.lean - from.lean) * t)};
  };
  float const start = bow ? 0.12F : 0.10F;
  if (phase < start) {
    return {keys.guard, 0.0F};
  }
  if (phase < 0.30F) {
    float const t = smoothstep((phase - start) / (bow ? 0.18F : 0.20F));
    return {blend(keys.guard, keys.chamber, t), 0.0F};
  }
  if (phase < 0.50F) {
    float const u = (phase - 0.30F) / 0.20F;
    float const t = bow ? ease_out(u) : smoothstep(u);
    return {blend(keys.chamber, keys.contact, t), t};
  }
  float const recover = bow ? 0.66F : 0.64F;
  if (phase < recover) {
    float const t = smoothstep((phase - 0.50F) / (bow ? 0.16F : 0.14F));
    return {blend(keys.contact, keys.follow, t), 1.0F};
  }
  float const u = (phase - recover) / (bow ? 0.34F : 0.36F);
  float const t = bow ? smoothstep(u) : ease_out(u);
  float const commit = 1.0F - t;
  return {{lerp(keys.follow.right, keys.guard.right, t),
           lerp(keys.follow.support, keys.guard.support, t),
           keys.follow.rotation * commit,
           keys.follow.lean * commit},
          commit};
}

auto resolve_melee_pose(const HumanoidWeaponAttackPoseInputs& inputs)
    -> HumanoidWeaponAttackPoseSample {
  bool const bow = inputs.kind == HumanoidWeaponAttackKind::BowMeleeStrike;
  auto const keys = bow ? bow_strike(inputs.variant, inputs.shoulder_y)
                        : punch(inputs.variant, inputs.shoulder_y);
  float const phase = std::clamp(inputs.attack_phase, 0.0F, 1.0F);
  auto const [frame, commit] = strike_at(keys, phase, bow);
  float const rotation = frame.rotation;
  HumanoidWeaponAttackPoseSample sample{};
  sample.right_hand = frame.right;
  sample.shoulder_l_z_delta -= rotation * 0.48F;
  sample.shoulder_r_z_delta += rotation * 0.48F;
  sample.shoulder_l_x_delta += rotation * 0.16F;
  sample.shoulder_r_x_delta -= rotation * 0.16F;
  sample.shoulder_l_z_delta += frame.lean;
  sample.shoulder_r_z_delta += frame.lean;
  if (bow) {
    constexpr float offhand_along = -0.30F;
    sample.blade_direction = normalize(frame.support);
    sample.has_blade_direction = true;
    sample.left_hand = add(frame.right, scaled(sample.blade_direction, offhand_along));
    sample.pelvis_z_delta += rotation * 0.24F + 0.035F * commit;
    sample.pelvis_y_delta -= keys.crouch * commit;
    sample.neck_z_delta += keys.contact.lean * 0.72F * commit;
    sample.head_z_delta += keys.contact.lean * 0.48F * commit;
    plant_lead_foot(sample, phase, 0.17F, 0.42F, 0.68F, 0.0F, keys.stride, keys.lead);
    return sample;
  }

  sample.left_hand = frame.support;
  sample.pelvis_y_delta -= 0.035F;
  sample.pelvis_z_delta += rotation * 0.24F;
  sample.neck_z_delta += frame.lean * 0.72F;
  sample.head_z_delta += frame.lean * 0.48F;
  sample.foot_l_z_delta += 0.055F;
  sample.knee_l_z_delta += 0.032F;
  sample.foot_r_z_delta -= 0.045F;
  sample.knee_r_z_delta -= 0.025F;
  plant_lead_foot(sample, phase, 0.19F, 0.44F, 0.65F, 0.0F, keys.stride, keys.lead);
  return sample;
}

// The right hand carries the bow. Measure the other wrist from the nock
// until the loose, then let it slide along the jaw before lowering the bow.
// Grip height is relative to the shoulders, including a kneel or a saddle.
struct BowKey {
  float phase;
  PoseVec3 grip;
  float tilt;
  float depth;
  float turn;
  float lean;
  PoseVec3 elbow;
  PoseVec3 follow{};
};

constexpr BowKey k_nock{0.0F,
                        {0.09F, -0.145F, 0.565F},
                        0.32F,
                        k_bow_ready_depth,
                        0.26F,
                        0.0F,
                        {-0.42F, -0.85F, -0.44F}};
constexpr BowKey k_anchor{k_bow_anchor_phase,
                          {-0.137F, 0.083F, 0.65F},
                          0.0F,
                          0.65F,
                          0.37F,
                          0.132F,
                          {-0.535F, -0.16F, -1.0F}};
constexpr std::array k_bow_keys{
    k_nock,
    BowKey{0.17F,
           {-0.05F, 0.014F, 0.598F},
           0.069F,
           0.29F,
           0.315F,
           0.046F,
           {-0.9F, -0.6F, -0.2F}},
    BowKey{0.305F,
           {-0.217F, 0.071F, 0.582F},
           0.0F,
           0.485F,
           0.399F,
           0.132F,
           {-1.0F, -0.38F, -0.16F}},
    BowKey{0.41F,
           {-0.172F, 0.081F, 0.648F},
           0.0F,
           0.625F,
           0.405F,
           0.148F,
           {-0.66F, -0.28F, -0.79F}},
    k_anchor,
    BowKey{0.58F,
           {-0.133F, 0.08F, 0.644F},
           0.008F,
           0.65F,
           0.55F,
           0.067F,
           {-0.54F, -0.208F, -1.0F},
           {-0.018F, -0.003F, -0.106F}},
    BowKey{0.66F,
           {-0.088F, 0.06F, 0.64F},
           0.04F,
           0.58F,
           0.466F,
           0.058F,
           {-0.82F, -0.23F, -0.57F},
           {-0.126F, -0.023F, -0.113F}},
    BowKey{0.72F,
           {-0.05F, 0.03F, 0.632F},
           0.075F,
           0.535F,
           0.41F,
           0.05F,
           {-1.0F, -0.38F, -0.22F},
           {-0.18F, -0.051F, -0.047F}},
    BowKey{0.81F,
           {-0.03F, 0.006F, 0.617F},
           0.13F,
           0.458F,
           0.367F,
           0.046F,
           {-1.0F, -0.58F, -0.14F},
           {-0.143F, -0.094F, -0.014F}},
    BowKey{0.92F,
           {0.068F, -0.11F, 0.58F},
           0.27F,
           0.29F,
           0.3F,
           0.003F,
           {-0.58F, -0.75F, -0.4F},
           {-0.054F, -0.095F, 0.0F}},
    BowKey{1.0F,
           k_nock.grip,
           k_nock.tilt,
           k_nock.depth,
           k_nock.turn,
           k_nock.lean,
           k_nock.elbow},
};

} // namespace

auto resolve_humanoid_weapon_attack_pose(
    const HumanoidWeaponAttackPoseInputs& inputs) noexcept
    -> HumanoidWeaponAttackPoseSample {
  switch (inputs.kind) {
  case HumanoidWeaponAttackKind::BasicMeleeStrike:
  case HumanoidWeaponAttackKind::BowMeleeStrike:
    return resolve_melee_pose(inputs);
  case HumanoidWeaponAttackKind::CombatSwordSlash:
    return resolve_sword_pose(inputs, true);
  case HumanoidWeaponAttackKind::SpearThrustFromHold:
  case HumanoidWeaponAttackKind::SpearThrust: {
    auto sample = resolve_spear_thrust_pose(inputs);
    sample.left_hand =
        add(sample.right_hand,
            scaled(sample.spear_grip.direction, sample.spear_grip.spacing));
    return sample;
  }
  case HumanoidWeaponAttackKind::SwordSlash:
    break;
  }
  return resolve_sword_pose(inputs, false);
}

auto resolve_humanoid_spear_direction(
    const HumanoidSpearDirectionInputs& inputs) noexcept -> PoseVec3 {
  PoseVec3 const rest = normalize({0.05F, 0.55F, 0.85F});
  float const hold_blend = std::clamp(inputs.hold_blend, 0.0F, 1.0F);
  if (hold_blend > 0.0F) {
    return normalize(lerp(rest, spear_braced_direction(), hold_blend));
  }
  if (!inputs.is_attacking || !inputs.is_melee) {
    return rest;
  }
  if (inputs.authored_move != CommanderSpearMove::None) {
    return normalize(
        resolve_commander_spear_pose(inputs.authored_move, inputs.authored_phase)
            .spear_dir);
  }
  return inputs.is_mounted ? mounted_spear_direction_for_thrust(inputs.attack_phase)
                           : spear_direction_for_thrust(inputs.attack_phase);
}

auto bow_nock_depth(float phase) noexcept -> float {
  return phase <= k_bow_anchor_phase
             ? sample_pose_channel(k_bow_keys, phase, &BowKey::depth)
             : 0.0F;
}

auto resolve_humanoid_bow_draw_pose(const HumanoidBowDrawPoseInputs& inputs) noexcept
    -> HumanoidBowDrawPoseSample {
  float const phase = std::clamp(inputs.draw_phase, 0.0F, 1.0F);
  PoseCurveSample<BowKey> const at(k_bow_keys, phase);
  auto vector = [&](PoseVec3 BowKey::*field) -> PoseVec3 {
    return {at([&](auto const& k) { return (k.*field).x; }),
            at([&](auto const& k) { return (k.*field).y; }),
            at([&](auto const& k) { return (k.*field).z; })};
  };
  auto const tilt = at(&BowKey::tilt);
  float const load =
      smoothstep(phase / 0.33F) * (1.0F - smoothstep((phase - 0.62F) / 0.38F));

  HumanoidBowDrawPoseSample sample{};
  float const c = std::cos(inputs.cant);
  float const s = std::sin(inputs.cant);
  sample.bow_up = {-s, c * std::cos(tilt), c * std::sin(tilt)};
  sample.bow_right = {c, s * std::cos(tilt), s * std::sin(tilt)};
  PoseVec3 const forward{0.0F, -std::sin(tilt), std::cos(tilt)};
  auto& grip = sample.right_hand;
  grip = vector(&BowKey::grip);
  float const breath = inputs.jitter_seed * 2.0F * std::numbers::pi_v<float>;
  grip.y += inputs.shoulder_y + 0.004F * pose_arc(load) * std::sin(breath);
  // The hook of the fingers sits ahead of the wrist. The arrow rides
  // just above the knuckles on the inside of the bow.
  PoseVec3 const rest = add(scaled(sample.bow_up, k_bow_arrow_rest),
                            scaled(sample.bow_right, k_bow_arrow_side));
  // Cant the bow around the arrow, keeping the anchor beside the cheek.
  grip.x += k_bow_arrow_side - rest.x;
  grip.y += k_bow_arrow_rest * std::cos(tilt) - rest.y;
  auto const nock = add(add(grip, rest), scaled(forward, -at(&BowKey::depth)));
  sample.string_fingers = add(nock, vector(&BowKey::follow));
  sample.bow_elbow_pole = lerp({0.36F, -0.92F, -0.38F}, {0.88F, -0.35F, 0.20F}, load);
  sample.string_elbow_pole = normalize(vector(&BowKey::elbow));
  sample.shoulder_turn = at(&BowKey::turn);
  sample.shoulder_l_y_delta = -0.010F * load;
  sample.shoulder_r_y_delta = -0.016F * load;
  sample.shoulder_l_z_delta = at(&BowKey::lean);
  sample.shoulder_r_z_delta = sample.shoulder_l_z_delta;
  sample.neck_z_delta = sample.shoulder_l_z_delta + 0.008F * load;
  sample.head_x_delta = -0.050F * load;
  sample.head_z_delta = 0.026F * load;
  sample.pelvis_z_delta = -0.015F * load;
  return sample;
}

} // namespace Animation
