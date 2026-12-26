#include "attack_pose_manifest.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "pose_curve.h"

namespace Animation {

namespace {

[[nodiscard]] auto add(MountedSeatOffset a,
                       MountedSeatOffset b) noexcept -> MountedSeatOffset {
  return {a.forward + b.forward, a.right + b.right, a.up + b.up};
}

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

[[nodiscard]] auto scaled(MountedSeatOffset v, float s) noexcept -> MountedSeatOffset {
  return {v.forward * s, v.right * s, v.up * s};
}

[[nodiscard]] auto lerp(PoseVec3 a, PoseVec3 b, float t) noexcept -> PoseVec3 {
  return add(scaled(a, 1.0F - t), scaled(b, t));
}

[[nodiscard]] auto smoothstep(float t) noexcept -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

// Keep the supporting sole in place. Roll the moving foot through the air
// and set it flat before the weapon arrives. Reverse that arc on recovery.
void plant_lead_foot(HumanoidWeaponAttackPoseSample& sample,
                     float phase,
                     float start,
                     float land,
                     float release,
                     float width,
                     float reach,
                     bool left = false) noexcept {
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

[[nodiscard]] auto
lerp(MountedSeatOffset a, MountedSeatOffset b, float t) noexcept -> MountedSeatOffset {
  return add(scaled(a, 1.0F - t), scaled(b, t));
}

[[nodiscard]] auto ease_out(float t) noexcept -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return 1.0F - (1.0F - t) * (1.0F - t);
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
  auto channel = [&](float ThrustKey::*member) {
    return sample_pose_channel(
        k_thrust, phase, [member](const ThrustKey& key) { return key.*member; });
  };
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

void apply_sword_body_drive(HumanoidWeaponAttackPoseSample& sample,
                            float attack_phase,
                            float torso_twist,
                            float forward_lean,
                            float shoulder_rotation,
                            float weight_shift,
                            float strike_direction,
                            float amplified_weight,
                            float finisher_bonus,
                            bool combat_variant) noexcept {
  float const twist_scale = 1.0F + amplified_weight * (combat_variant ? 1.45F : 1.35F) +
                            finisher_bonus * (combat_variant ? 0.30F : 0.28F);
  float const lean_scale = 1.0F + amplified_weight * (combat_variant ? 1.60F : 1.55F) +
                           finisher_bonus * (combat_variant ? 0.34F : 0.30F);
  float const shoulder_scale = 1.0F +
                               amplified_weight * (combat_variant ? 1.00F : 0.95F) +
                               finisher_bonus * (combat_variant ? 0.20F : 0.18F);
  float const weight_scale = 1.0F +
                             amplified_weight * (combat_variant ? 1.28F : 1.25F) +
                             finisher_bonus * (combat_variant ? 0.25F : 0.24F);
  torso_twist *= twist_scale;
  forward_lean *= lean_scale;
  shoulder_rotation *= shoulder_scale;
  weight_shift *= weight_scale;

  sample.shoulder_r_z_delta += torso_twist * 1.04F;
  sample.shoulder_l_z_delta -= torso_twist * (combat_variant ? 0.68F : 0.64F);
  sample.shoulder_r_x_delta -= torso_twist * 0.18F;
  sample.shoulder_l_x_delta -= torso_twist * 0.15F;
  sample.shoulder_r_y_delta -= shoulder_rotation * 1.00F;
  sample.shoulder_l_y_delta += shoulder_rotation * (combat_variant ? 0.50F : 0.44F);

  if (forward_lean > 0.001F || forward_lean < -0.001F) {
    sample.shoulder_l_z_delta += forward_lean * 1.04F;
    sample.shoulder_r_z_delta += forward_lean * 1.04F;
    sample.neck_z_delta += forward_lean * (combat_variant ? 0.78F : 0.74F);
    sample.head_z_delta += forward_lean * (combat_variant ? 0.62F : 0.56F);

    sample.pelvis_z_delta += forward_lean * 0.60F;
  }

  float const swing_phase = combat_variant
                                ? std::clamp((attack_phase - 0.12F) / 0.76F, 0.0F, 1.0F)
                                : std::clamp(attack_phase, 0.0F, 1.0F);
  float const swing_drive = std::sin(swing_phase * std::numbers::pi_v<float>);
  float const chamber_coil = std::sin(std::clamp(attack_phase / 0.34F, 0.0F, 1.0F) *
                                      std::numbers::pi_v<float>);
  float const pelvis_drop =
      0.022F * chamber_coil +
      swing_drive * ((combat_variant ? 0.058F : 0.044F) +
                     (combat_variant ? 0.030F : 0.024F) * amplified_weight +
                     (combat_variant ? 0.018F : 0.014F) * finisher_bonus);
  float const pelvis_drive =
      -0.034F * chamber_coil +
      swing_drive * ((combat_variant ? 0.095F : 0.070F) +
                     (combat_variant ? 0.045F : 0.038F) * amplified_weight +
                     (combat_variant ? 0.024F : 0.018F) * finisher_bonus);
  float const head_drive =
      -0.020F * chamber_coil +
      swing_drive * ((combat_variant ? 0.048F : 0.036F) +
                     (combat_variant ? 0.030F : 0.025F) * amplified_weight +
                     (combat_variant ? 0.018F : 0.015F) * finisher_bonus);

  sample.pelvis_x_delta +=
      strike_direction * (0.030F * chamber_coil - 0.044F * swing_drive);
  sample.pelvis_y_delta -= pelvis_drop;
  sample.pelvis_z_delta += pelvis_drive;
  sample.hip_twist += torso_twist * 0.85F;
  sample.neck_y_delta -= pelvis_drop * (combat_variant ? 0.26F : 0.22F);
  sample.neck_z_delta += head_drive * (combat_variant ? 0.50F : 0.46F);
  sample.head_y_delta -= pelvis_drop * (combat_variant ? 0.38F : 0.35F);
  sample.head_z_delta += head_drive;

  sample.foot_pitch_l_delta -= 0.20F * swing_drive;
  sample.knee_l_z_delta -= 0.04F * swing_drive;

  plant_lead_foot(sample,
                  attack_phase,
                  0.16F,
                  0.43F,
                  0.68F,
                  0.04F + 0.03F * strike_direction,
                  0.16F + 0.08F * amplified_weight + 0.05F * finisher_bonus);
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
  auto vector = [&](PoseVec3 SwordKey::*member) {
    auto channel = [&](float PoseVec3::*axis) {
      return sample_pose_channel(
          keys, phase, [&](const SwordKey& key) { return (key.*member).*axis; });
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
  apply_sword_body_drive(sample,
                         phase,
                         direction * drive * (turn * cut - 0.128F * coil),
                         drive * (0.15F * step - 0.026F * coil),
                         drive * (0.055F * cut - 0.07F * coil),
                         drive * 0.20F * step,
                         direction,
                         emphasis,
                         finish,
                         combat_variant);
  return sample;
}

[[nodiscard]] auto
resolve_basic_melee_pose(const HumanoidWeaponAttackPoseInputs& inputs) noexcept
    -> HumanoidWeaponAttackPoseSample {
  float const phase = std::clamp(inputs.attack_phase, 0.0F, 1.0F);
  float const shoulder_y = inputs.shoulder_y;
  HumanoidWeaponAttackPoseSample sample{};
  auto const mix = [](float from, float to, float t) {
    return from + ((to - from) * t);
  };

  PoseVec3 const guard_l{-0.14F, shoulder_y + 0.10F, 0.29F};
  PoseVec3 const guard_r{0.14F, shoulder_y + 0.11F, 0.27F};
  PoseVec3 chamber_l = guard_l;
  PoseVec3 chamber_r = guard_r;
  PoseVec3 contact_l = guard_l;
  PoseVec3 contact_r = guard_r;
  PoseVec3 follow_l = guard_l;
  PoseVec3 follow_r = guard_r;

  float chamber_rotation = 0.0F;
  float contact_rotation = 0.0F;
  float follow_rotation = 0.0F;
  float contact_lean = 0.0F;
  float follow_lean = 0.0F;
  float reach = 0.0F;

  switch (inputs.variant % 3U) {
  case 0U:
    chamber_l = {-0.20F, shoulder_y + 0.12F, 0.20F};
    contact_l = {-0.055F, shoulder_y + 0.055F, 0.735F};
    follow_l = {-0.035F, shoulder_y + 0.035F, 0.665F};
    chamber_rotation = -0.035F;
    contact_rotation = 0.045F;
    follow_rotation = 0.030F;
    contact_lean = 0.040F;
    follow_lean = 0.032F;
    reach = 0.075F;
    break;
  case 1U:
    chamber_r = {0.25F, shoulder_y + 0.08F, 0.16F};
    contact_r = {0.045F, shoulder_y + 0.035F, 0.765F};
    follow_r = {-0.015F, shoulder_y + 0.005F, 0.685F};
    chamber_rotation = -0.080F;
    contact_rotation = 0.135F;
    follow_rotation = 0.095F;
    contact_lean = 0.070F;
    follow_lean = 0.052F;
    reach = 0.070F;
    break;
  default:
    chamber_l = {-0.30F, shoulder_y + 0.06F, 0.30F};
    contact_l = {0.115F, shoulder_y + 0.035F, 0.555F};
    follow_l = {0.175F, shoulder_y - 0.015F, 0.475F};
    chamber_rotation = -0.105F;
    contact_rotation = 0.155F;
    follow_rotation = 0.105F;
    contact_lean = 0.050F;
    follow_lean = 0.038F;
    reach = 0.048F;
    break;
  }

  float rotation = 0.0F;
  float forward_lean = 0.0F;

  if (phase < 0.10F) {

    sample.left_hand = guard_l;
    sample.right_hand = guard_r;
  } else if (phase < 0.30F) {
    float const t = smoothstep((phase - 0.10F) / 0.20F);
    sample.left_hand = lerp(guard_l, chamber_l, t);
    sample.right_hand = lerp(guard_r, chamber_r, t);
    rotation = chamber_rotation * t;
  } else if (phase < 0.50F) {
    float const t = smoothstep((phase - 0.30F) / 0.20F);
    sample.left_hand = lerp(chamber_l, contact_l, t);
    sample.right_hand = lerp(chamber_r, contact_r, t);
    rotation = mix(chamber_rotation, contact_rotation, t);
    forward_lean = contact_lean * t;
  } else if (phase < 0.64F) {
    float const t = smoothstep((phase - 0.50F) / 0.14F);
    sample.left_hand = lerp(contact_l, follow_l, t);
    sample.right_hand = lerp(contact_r, follow_r, t);
    rotation = mix(contact_rotation, follow_rotation, t);
    forward_lean = mix(contact_lean, follow_lean, t);
  } else {
    float const t = ease_out((phase - 0.64F) / 0.36F);
    sample.left_hand = lerp(follow_l, guard_l, t);
    sample.right_hand = lerp(follow_r, guard_r, t);
    rotation = follow_rotation * (1.0F - t);
    forward_lean = follow_lean * (1.0F - t);
  }

  sample.pelvis_y_delta -= 0.035F;
  sample.pelvis_z_delta += rotation * 0.24F;
  sample.shoulder_l_z_delta -= rotation * 0.48F;
  sample.shoulder_r_z_delta += rotation * 0.48F;
  sample.shoulder_l_x_delta += rotation * 0.16F;
  sample.shoulder_r_x_delta -= rotation * 0.16F;
  sample.shoulder_l_z_delta += forward_lean;
  sample.shoulder_r_z_delta += forward_lean;
  sample.neck_z_delta += forward_lean * 0.72F;
  sample.head_z_delta += forward_lean * 0.48F;
  sample.foot_l_z_delta += 0.055F;
  sample.knee_l_z_delta += 0.032F;
  sample.foot_r_z_delta -= 0.045F;
  sample.knee_r_z_delta -= 0.025F;
  const bool jab_or_hook = inputs.variant % 3U != 1U;
  plant_lead_foot(sample, phase, 0.19F, 0.44F, 0.65F, 0.0F, reach, jab_or_hook);

  return sample;
}

struct BowMeleeKeys {
  PoseVec3 guard_r;
  PoseVec3 chamber_r;
  PoseVec3 strike_r;
  PoseVec3 follow_r;
  PoseVec3 guard_axis;
  PoseVec3 chamber_axis;
  PoseVec3 strike_axis;
  PoseVec3 follow_axis;
  float offhand_along{0.0F};
  float chamber_rotation{0.0F};
  float strike_rotation{0.0F};
  float strike_lean{0.0F};
  float stride{0.0F};
  bool left_lead{false};
  float strike_crouch{0.0F};
};

[[nodiscard]] auto bow_melee_keys(std::uint8_t variant,
                                  float shoulder_y) noexcept -> BowMeleeKeys {
  PoseVec3 const guard_r{0.18F, shoulder_y - 0.06F, 0.30F};
  PoseVec3 const guard_axis{0.0F, 0.86F, 0.50F};
  switch (variant % 3U) {
  case 1U:
    return {
        .guard_r = guard_r,
        .chamber_r = {0.34F, shoulder_y + 0.14F, 0.02F},
        .strike_r = {-0.06F, shoulder_y + 0.02F, 0.56F},
        .follow_r = {-0.14F, shoulder_y - 0.05F, 0.40F},
        .guard_axis = guard_axis,
        .chamber_axis = {0.55F, 0.45F, -0.70F},
        .strike_axis = {-0.75F, 0.10F, 0.65F},
        .follow_axis = {-0.95F, -0.05F, 0.25F},
        .offhand_along = -0.30F,
        .chamber_rotation = -0.16F,
        .strike_rotation = 0.20F,
        .strike_lean = 0.06F,
        .stride = 0.09F,
        .left_lead = true,
        .strike_crouch = 0.025F,
    };
  case 2U:
    return {
        .guard_r = guard_r,
        .chamber_r = {0.12F, shoulder_y + 0.42F, -0.02F},
        .strike_r = {0.06F, shoulder_y - 0.02F, 0.50F},
        .follow_r = {0.05F, shoulder_y - 0.16F, 0.42F},
        .guard_axis = guard_axis,
        .chamber_axis = {0.05F, 0.55F, -0.83F},
        .strike_axis = {0.0F, -0.35F, 0.94F},
        .follow_axis = {0.0F, -0.65F, 0.76F},
        .offhand_along = -0.30F,
        .chamber_rotation = -0.05F,
        .strike_rotation = 0.06F,
        .strike_lean = 0.12F,
        .stride = 0.08F,
        .left_lead = true,
        .strike_crouch = 0.06F,
    };
  default:
    return {
        .guard_r = guard_r,
        .chamber_r = {0.04F, shoulder_y + 0.04F, 0.14F},
        .strike_r = {0.10F, shoulder_y + 0.10F, 0.62F},
        .follow_r = {0.10F, shoulder_y + 0.13F, 0.58F},
        .guard_axis = guard_axis,
        .chamber_axis = {1.0F, 0.05F, 0.0F},
        .strike_axis = {1.0F, 0.08F, 0.0F},
        .follow_axis = {1.0F, 0.12F, 0.05F},
        .offhand_along = -0.30F,
        .chamber_rotation = -0.08F,
        .strike_rotation = 0.04F,
        .strike_lean = 0.12F,
        .stride = 0.10F,
        .strike_crouch = 0.03F,
    };
  }
}

[[nodiscard]] auto
resolve_bow_melee_pose(const HumanoidWeaponAttackPoseInputs& inputs) noexcept
    -> HumanoidWeaponAttackPoseSample {
  float const phase = std::clamp(inputs.attack_phase, 0.0F, 1.0F);
  auto const keys = bow_melee_keys(inputs.variant, inputs.shoulder_y);
  auto const mix = [](float from, float to, float t) {
    return from + ((to - from) * t);
  };

  PoseVec3 right = keys.guard_r;
  PoseVec3 axis = keys.guard_axis;
  float rotation = 0.0F;
  float commit = 0.0F;
  if (phase < 0.12F) {
    right = keys.guard_r;
  } else if (phase < 0.30F) {
    float const t = smoothstep((phase - 0.12F) / 0.18F);
    right = lerp(keys.guard_r, keys.chamber_r, t);
    axis = lerp(keys.guard_axis, keys.chamber_axis, t);
    rotation = keys.chamber_rotation * t;
  } else if (phase < 0.50F) {
    float const t = ease_out((phase - 0.30F) / 0.20F);
    right = lerp(keys.chamber_r, keys.strike_r, t);
    axis = lerp(keys.chamber_axis, keys.strike_axis, t);
    rotation = mix(keys.chamber_rotation, keys.strike_rotation, t);
    commit = t;
  } else if (phase < 0.66F) {
    float const t = smoothstep((phase - 0.50F) / 0.16F);
    right = lerp(keys.strike_r, keys.follow_r, t);
    axis = lerp(keys.strike_axis, keys.follow_axis, t);
    rotation = keys.strike_rotation;
    commit = 1.0F;
  } else {
    float const t = smoothstep((phase - 0.66F) / 0.34F);
    right = lerp(keys.follow_r, keys.guard_r, t);
    axis = lerp(keys.follow_axis, keys.guard_axis, t);
    rotation = keys.strike_rotation * (1.0F - t);
    commit = 1.0F - t;
  }

  PoseVec3 const bow_axis = normalize(axis);
  HumanoidWeaponAttackPoseSample sample{};
  sample.right_hand = right;
  sample.left_hand = add(right, scaled(bow_axis, keys.offhand_along));
  sample.has_blade_direction = true;
  sample.blade_direction = bow_axis;

  sample.pelvis_z_delta += rotation * 0.24F + 0.035F * commit;
  sample.pelvis_y_delta -= keys.strike_crouch * commit;
  sample.shoulder_l_z_delta -= rotation * 0.48F;
  sample.shoulder_r_z_delta += rotation * 0.48F;
  sample.shoulder_l_x_delta += rotation * 0.16F;
  sample.shoulder_r_x_delta -= rotation * 0.16F;
  sample.shoulder_l_z_delta += keys.strike_lean * commit;
  sample.shoulder_r_z_delta += keys.strike_lean * commit;
  sample.neck_z_delta += keys.strike_lean * 0.72F * commit;
  sample.head_z_delta += keys.strike_lean * 0.48F * commit;
  plant_lead_foot(
      sample, phase, 0.17F, 0.42F, 0.68F, 0.0F, keys.stride, keys.left_lead);
  return sample;
}

} // namespace

auto resolve_humanoid_weapon_attack_pose(
    const HumanoidWeaponAttackPoseInputs& inputs) noexcept
    -> HumanoidWeaponAttackPoseSample {
  switch (inputs.kind) {
  case HumanoidWeaponAttackKind::BowMeleeStrike:
    return resolve_bow_melee_pose(inputs);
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
  case HumanoidWeaponAttackKind::BasicMeleeStrike:
    return resolve_basic_melee_pose(inputs);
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

auto resolve_humanoid_bow_draw_pose(const HumanoidBowDrawPoseInputs& inputs) noexcept
    -> HumanoidBowDrawPoseSample {
  float const draw_phase = std::clamp(inputs.draw_phase, 0.0F, 1.0F);
  float const shoulder_y = inputs.shoulder_y;

  PoseVec3 const rest_bow{0.10F, shoulder_y - 0.04F, 0.50F};
  PoseVec3 const rest_string{0.03F, shoulder_y - 0.02F, 0.40F};
  PoseVec3 const set_bow{0.12F, shoulder_y + 0.09F, 0.62F};
  PoseVec3 const set_string{0.06F, shoulder_y + 0.10F, 0.44F};
  PoseVec3 const full_bow{0.13F, shoulder_y + 0.10F, 0.66F};
  PoseVec3 const anchor_string{-0.07F, shoulder_y + 0.14F, 0.05F};
  PoseVec3 const loosed_bow{0.13F, shoulder_y + 0.06F, 0.67F};
  PoseVec3 const loosed_string{-0.15F, shoulder_y + 0.17F, -0.10F};

  PoseVec3 const lowered_elbow_pole{-0.60F, -0.70F, -0.20F};
  PoseVec3 const raised_elbow_pole{-0.60F, 0.30F, -0.75F};

  HumanoidBowDrawPoseSample sample{};
  sample.shoulder_r_z_delta = 0.10F;

  float side_on = 0.0F;
  // Hold the anchor through the loose. The string hand moves first and
  // the head settles back a beat later, well before the bow is lowered.
  float const head_recoil = 0.022F * (smoothstep((draw_phase - 0.52F) / 0.10F) -
                                      smoothstep((draw_phase - 0.65F) / 0.29F));
  float forward_lean = 0.0F;
  float exhale_dip = 0.0F;
  float draw_sway_x = 0.0F;
  float draw_sway_y = 0.0F;
  float draw_tension = 0.0F;
  float elbow_raise = 0.0F;
  float pelvis_setback = 0.0F;

  float const two_pi = 2.0F * std::numbers::pi_v<float>;
  float const jitter_phase = inputs.jitter_seed * two_pi;

  if (draw_phase < 0.20F) {
    float const t = smoothstep(draw_phase / 0.20F);
    sample.right_hand = lerp(rest_bow, set_bow, t);
    sample.left_hand = lerp(rest_string, set_string, t);
    side_on = t * 0.03F;
    forward_lean = t * 0.025F;
    draw_tension = t * 0.020F;
    elbow_raise = t * 0.25F;
  } else if (draw_phase < 0.50F) {
    float const t = smoothstep((draw_phase - 0.20F) / 0.30F);
    sample.right_hand = lerp(set_bow, full_bow, t);
    sample.left_hand = lerp(set_string, anchor_string, t);
    side_on = 0.03F + 0.05F * t;
    forward_lean = 0.025F + 0.018F * t;
    draw_tension = 0.020F + 0.060F * t;
    elbow_raise = 0.25F + 0.75F * t;
    pelvis_setback = -0.016F * t;

    float const sway_envelope = std::sin(t * std::numbers::pi_v<float>);
    float const sway_amp = (0.004F + t * 0.004F) * sway_envelope * sway_envelope;
    draw_sway_x = std::sin(draw_phase * 5.0F * two_pi + jitter_phase) * sway_amp;
    draw_sway_y =
        std::cos(draw_phase * 7.3F * two_pi + jitter_phase * 1.7F) * sway_amp * 0.7F;
  } else if (draw_phase < 0.58F) {
    float const t = ease_out((draw_phase - 0.50F) / 0.08F);
    sample.right_hand = lerp(full_bow, loosed_bow, t);
    sample.left_hand = lerp(anchor_string, loosed_string, t);
    side_on = 0.08F * (1.0F - t * 0.35F);
    forward_lean = 0.043F * (1.0F - t);
    exhale_dip = t * 0.014F;
    draw_tension = 0.080F * (1.0F - t);
    elbow_raise = 1.0F;
    pelvis_setback = -0.016F * (1.0F - t);
  } else {
    float const t = smoothstep((draw_phase - 0.58F) / 0.42F);
    sample.right_hand = lerp(loosed_bow, rest_bow, t);
    sample.left_hand = lerp(loosed_string, rest_string, t);
    side_on = 0.052F * (1.0F - t);
    exhale_dip = 0.014F * (1.0F - t);
    elbow_raise = 1.0F - t;
  }

  sample.left_hand.x += draw_sway_x;
  sample.left_hand.y += draw_sway_y;
  sample.right_hand.x += draw_sway_x * 0.3F;
  sample.right_hand.y += draw_sway_y * 0.3F;
  // Swing the elbow out as the string hand travels between the chest and
  // the cheek. The straight interpolation crosses the line of the forearm.
  auto pole = lerp(lowered_elbow_pole, raised_elbow_pole, elbow_raise);
  pole.x -= 1.50F * 4.0F * elbow_raise * (1.0F - elbow_raise);
  sample.string_elbow_pole = normalize(pole);

  if (side_on != 0.0F) {
    sample.shoulder_r_z_delta += side_on * 0.6F;
    sample.shoulder_l_z_delta -= side_on;
    sample.shoulder_l_y_delta += side_on * 0.5F;
  }

  if (forward_lean > 0.001F) {
    sample.shoulder_l_z_delta += forward_lean;
    sample.shoulder_r_z_delta += forward_lean;
    sample.neck_z_delta += forward_lean * 0.7F;
    sample.head_z_delta += forward_lean * 0.5F;
  }

  if (draw_tension != 0.0F) {
    sample.shoulder_l_z_delta += draw_tension * 0.25F;
    sample.shoulder_r_z_delta += draw_tension;
    sample.shoulder_r_y_delta -= draw_tension * 0.30F;
    sample.neck_z_delta += draw_tension * 0.55F;
    sample.head_z_delta += draw_tension * 0.42F;
  }

  if (pelvis_setback != 0.0F) {
    sample.pelvis_z_delta += pelvis_setback;
  }

  if (exhale_dip != 0.0F) {
    sample.shoulder_l_y_delta -= exhale_dip;
    sample.shoulder_r_y_delta -= exhale_dip;
    sample.neck_y_delta -= exhale_dip * 0.7F;
  }

  if (head_recoil != 0.0F) {
    sample.head_z_delta -= head_recoil;
    sample.neck_z_delta -= head_recoil * 0.45F;
  }

  return sample;
}

auto resolve_humanoid_construction_pose(
    const HumanoidConstructionPoseInputs& inputs) noexcept
    -> HumanoidConstructionPoseSample {
  float const work_phase = std::clamp(inputs.work_phase, 0.0F, 1.0F);
  float const shoulder_y = inputs.shoulder_y;

  HumanoidConstructionPoseSample sample{};

  if (inputs.kind == HumanoidConstructionPoseKind::Saw) {
    float const two_pi = 2.0F * std::numbers::pi_v<float>;
    float const cycle = work_phase * two_pi;
    float const jitter_phase = inputs.jitter_seed * two_pi;
    float const stroke = std::sin(cycle);
    float const abs_stroke = std::abs(stroke);
    float const body_sway = std::cos(cycle + jitter_phase * 0.7F);
    float const effort =
        0.5F + 0.5F * std::sin(cycle - 0.5F * std::numbers::pi_v<float>);
    float const blade_chatter = std::sin(cycle * 3.0F + jitter_phase) * abs_stroke;

    sample.use_two_handed_grip = true;
    sample.grip_center = {0.04F + body_sway * 0.012F,
                          shoulder_y - 0.12F + abs_stroke * 0.010F +
                              blade_chatter * 0.004F,
                          0.46F + stroke * 0.18F + blade_chatter * 0.008F};
    sample.hand_separation = 0.22F + abs_stroke * 0.03F;

    float const lean = 0.065F + abs_stroke * 0.030F;
    sample.shoulder_l_z_delta += lean;
    sample.shoulder_r_z_delta += lean;
    sample.neck_z_delta += lean * 0.75F;
    sample.head_z_delta += lean * 0.55F;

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

  if (inputs.kind == HumanoidConstructionPoseKind::Hammer) {

    PoseVec3 const rest_pos{0.16F, shoulder_y - 0.30F, 0.36F};
    PoseVec3 const wind_pos{0.20F, shoulder_y + 0.30F, -0.06F};
    PoseVec3 const apex_pos{0.14F, shoulder_y + 0.38F, 0.10F};
    PoseVec3 const strike_pos{0.10F, shoulder_y - 0.36F, 0.50F};
    PoseVec3 const bounce_pos{0.12F, shoulder_y - 0.24F, 0.44F};
    PoseVec3 const brace_pos{-0.14F, shoulder_y - 0.34F, 0.42F};

    sample.left_hand = brace_pos;
    float impact = 1.0F - std::clamp(std::abs(work_phase - 0.56F) / 0.13F, 0.0F, 1.0F);
    impact = smoothstep(impact);
    float torso_lean = 0.04F;
    float shoulder_r_drop = 0.0F;
    float head_drop = 0.0F;

    if (work_phase < 0.30F) {
      float const t = work_phase / 0.30F;
      float const ease_t = smoothstep(t);
      sample.right_hand = lerp(rest_pos, wind_pos, ease_t);
      torso_lean = 0.04F - 0.06F * ease_t;
      shoulder_r_drop = -0.05F * ease_t;
      head_drop = -0.02F * ease_t;
    } else if (work_phase < 0.40F) {
      float const t = (work_phase - 0.30F) / 0.10F;
      sample.right_hand = lerp(wind_pos, apex_pos, smoothstep(t));
      torso_lean = -0.02F;
      shoulder_r_drop = -0.06F;
      head_drop = -0.02F;
    } else if (work_phase < 0.56F) {
      float const t = (work_phase - 0.40F) / 0.16F;
      float const ease_t = t * t;
      sample.right_hand = lerp(apex_pos, strike_pos, ease_t);
      torso_lean = -0.02F + 0.14F * ease_t;
      shoulder_r_drop = -0.06F + 0.11F * ease_t;
      head_drop = -0.02F + 0.06F * ease_t;
    } else if (work_phase < 0.66F) {
      float const t = (work_phase - 0.56F) / 0.10F;
      sample.right_hand = lerp(strike_pos, bounce_pos, ease_out(t));
      torso_lean = 0.12F - 0.03F * t;
      shoulder_r_drop = 0.05F - 0.02F * t;
      head_drop = 0.04F;
    } else {
      float const t = (work_phase - 0.66F) / 0.34F;
      float const ease_t = smoothstep(t);
      sample.right_hand = lerp(bounce_pos, rest_pos, ease_t);
      torso_lean = 0.09F - 0.05F * ease_t;
      shoulder_r_drop = 0.03F - 0.03F * ease_t;
      head_drop = 0.04F - 0.04F * ease_t;
    }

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

  if (inputs.kind == HumanoidConstructionPoseKind::CrewPush) {
    float const two_pi = 2.0F * std::numbers::pi_v<float>;
    float const cycle = work_phase * two_pi;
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

  if (inputs.kind == HumanoidConstructionPoseKind::CrewCrank) {
    float const two_pi = 2.0F * std::numbers::pi_v<float>;
    float const angle = work_phase * two_pi;
    float const radius = 0.11F;
    float const reach = std::sin(angle);
    sample.use_two_handed_grip = true;
    sample.grip_center = {
        0.0F, shoulder_y - 0.48F + std::cos(angle) * radius, 0.40F + reach * radius};
    sample.hand_separation = 0.13F;

    float const lean = 0.17F + reach * 0.045F;
    sample.shoulder_l_z_delta += lean;
    sample.shoulder_r_z_delta += lean;
    sample.neck_z_delta += lean * 0.75F;
    sample.head_z_delta += lean * 0.55F;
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

  if (inputs.kind == HumanoidConstructionPoseKind::CrewHeave) {
    PoseVec3 const ground{0.0F, shoulder_y - 0.60F, 0.38F};
    PoseVec3 const chest{0.0F, shoulder_y - 0.30F, 0.24F};
    PoseVec3 const press{0.0F, shoulder_y + 0.02F, 0.44F};
    float lean = 0.0F;
    float crouch = 0.0F;
    PoseVec3 grip = ground;
    if (work_phase < 0.22F) {
      float const t = smoothstep(work_phase / 0.22F);
      grip = ground;
      lean = 0.30F;
      crouch = 0.050F + 0.010F * t;
    } else if (work_phase < 0.52F) {
      float const t = smoothstep((work_phase - 0.22F) / 0.30F);
      grip = lerp(ground, chest, t);
      lean = 0.30F - 0.24F * t;
      crouch = 0.060F * (1.0F - t);
    } else if (work_phase < 0.72F) {
      float const t = smoothstep((work_phase - 0.52F) / 0.20F);
      grip = lerp(chest, press, t);
      lean = 0.06F + 0.06F * t;
      crouch = 0.012F * t;
    } else {
      float const t = smoothstep((work_phase - 0.72F) / 0.28F);
      grip = lerp(press, ground, t);
      lean = 0.12F + 0.18F * t;
      crouch = 0.012F + 0.048F * t;
    }
    sample.use_two_handed_grip = true;
    sample.grip_center = grip;
    sample.hand_separation = 0.24F;
    sample.shoulder_l_z_delta += lean;
    sample.shoulder_r_z_delta += lean;
    sample.neck_z_delta += lean * 0.75F;
    sample.head_z_delta += lean * 0.55F;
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

  if (inputs.kind == HumanoidConstructionPoseKind::Reap) {

    float const two_pi = 2.0F * std::numbers::pi_v<float>;
    float const cycle = work_phase * two_pi;
    float const sweep = std::sin(cycle);
    float const lift = std::max(0.0F, -std::cos(cycle));
    float const follow_through = std::max(0.0F, std::sin(cycle - 0.35F));

    sample.right_hand = {0.02F + sweep * 0.30F,
                         shoulder_y - 0.62F + lift * 0.14F,
                         0.42F + (1.0F - std::abs(sweep)) * 0.10F - lift * 0.08F};
    sample.left_hand = {
        -0.24F + sweep * 0.06F, shoulder_y - 0.56F + lift * 0.05F, 0.40F};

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

  bool const kneeling = inputs.kind == HumanoidConstructionPoseKind::KneelingChisel;
  PoseVec3 const brace_pos{
      -0.05F, shoulder_y + (kneeling ? -0.19F : -0.14F), kneeling ? 0.54F : 0.48F};
  PoseVec3 const raised_pos{
      0.15F, shoulder_y + (kneeling ? -0.05F : 0.03F), kneeling ? 0.30F : 0.24F};
  PoseVec3 const strike_pos{
      0.09F, shoulder_y + (kneeling ? -0.16F : -0.10F), kneeling ? 0.58F : 0.52F};
  PoseVec3 const recover_pos{
      0.12F, shoulder_y + (kneeling ? -0.10F : -0.04F), kneeling ? 0.42F : 0.38F};

  sample.left_hand = brace_pos;
  float torso_lean = kneeling ? 0.08F : 0.05F;
  float shoulder_drop = 0.0F;

  if (work_phase < 0.24F) {
    float const t = work_phase / 0.24F;
    float const ease_t = t * t;
    sample.right_hand = lerp(recover_pos, raised_pos, ease_t);
    shoulder_drop = -0.01F * ease_t;
  } else if (work_phase < 0.36F) {
    sample.right_hand = raised_pos;
    shoulder_drop = -0.01F;
  } else if (work_phase < 0.58F) {
    float const t = (work_phase - 0.36F) / 0.22F;
    float const ease_t = smoothstep(t);
    sample.right_hand = lerp(raised_pos, strike_pos, ease_t);
    shoulder_drop = 0.04F * ease_t;
    torso_lean += 0.04F * ease_t;
  } else if (work_phase < 0.70F) {
    sample.right_hand = strike_pos;
    shoulder_drop = 0.04F;
    torso_lean += 0.04F;
  } else {
    float const t = (work_phase - 0.70F) / 0.30F;
    float const ease_t = ease_out(t);
    sample.right_hand = lerp(strike_pos, recover_pos, ease_t);
    shoulder_drop = 0.04F * (1.0F - ease_t);
    torso_lean += 0.04F * (1.0F - ease_t);
  }

  sample.shoulder_l_z_delta += torso_lean * 0.75F;
  sample.shoulder_r_z_delta += torso_lean;
  sample.neck_z_delta += torso_lean * 0.70F;
  sample.head_z_delta += torso_lean * 0.55F;
  sample.shoulder_r_y_delta += shoulder_drop;
  float const chisel_impact =
      1.0F - std::clamp(std::abs(work_phase - 0.58F) / 0.11F, 0.0F, 1.0F);
  sample.pelvis_y_delta -=
      (kneeling ? 0.018F : 0.008F) + smoothstep(chisel_impact) * 0.018F;
  sample.pelvis_z_delta -= smoothstep(chisel_impact) * 0.015F;

  if (kneeling) {
    sample.shoulder_l_y_delta -= 0.02F;
    sample.shoulder_r_y_delta -= 0.02F;
  } else {
    sample.foot_r_z_delta += 0.03F;
    sample.knee_r_z_delta += 0.02F;
  }

  return sample;
}

auto resolve_mounted_sword_strike_pose(
    const MountedSwordStrikePoseInputs& inputs) noexcept
    -> MountedSwordStrikePoseSample {
  float const attack_phase = std::clamp(inputs.attack_phase, 0.0F, 1.0F);

  constexpr MountedSeatOffset rest_pos{0.08F, 0.24F, 0.12F};
  constexpr MountedSeatOffset chamber_pos{-0.09F, 0.34F, 0.44F};
  constexpr MountedSeatOffset apex_pos{-0.04F, 0.44F, 0.52F};

  constexpr MountedSeatOffset strike_pos{0.58F, 0.52F, 0.18F};
  constexpr MountedSeatOffset followthrough_pos{0.66F, 0.62F, 0.08F};

  MountedSwordStrikePoseSample sample{};
  // Sight the cut before the arm descends. Follow the opponent briefly
  // past contact, then look up before the sword returns to guard.
  float const sight = smoothstep((attack_phase - 0.28F) / 0.34F);
  float const recover = smoothstep((attack_phase - 0.70F) / 0.26F);
  sample.head_forward_tilt = 0.38F * (sight - recover);
  sample.head_side_tilt = 0.14F * (sight - recover);

  if (attack_phase < 0.22F) {
    float const t = attack_phase / 0.22F;
    float const ease_t = smoothstep(t);
    sample.right_hand = lerp(rest_pos, chamber_pos, ease_t);
    // Lift the hilt clear of the rider before drawing it back.
    sample.right_hand.forward += 0.10F * 4.0F * ease_t * (1.0F - ease_t);
    sample.torso_twist = -0.05F * ease_t;
    sample.torso_commit = -0.02F * ease_t;
    sample.shoulder_dip = 0.04F * ease_t;
    sample.debug_label = "sword_chamber";
  } else if (attack_phase < 0.42F) {
    float const t = (attack_phase - 0.22F) / 0.20F;
    float const ease_t = smoothstep(t);
    sample.right_hand = lerp(chamber_pos, apex_pos, ease_t);
    sample.torso_twist = -0.05F;
    sample.forward_lean = 0.02F * ease_t;
    sample.torso_commit = -0.02F + 0.06F * ease_t;
    sample.counter_lift = 0.02F * ease_t;
    sample.shoulder_dip = 0.04F + 0.03F * ease_t;
    sample.debug_label = "sword_apex";
  } else if (attack_phase < 0.68F) {
    float const t = (attack_phase - 0.42F) / 0.26F;
    float const ease_t = smoothstep(t);
    sample.right_hand = lerp(apex_pos, strike_pos, ease_t);
    sample.torso_twist = -0.05F + 0.17F * ease_t;
    sample.side_lean = 0.11F * ease_t;
    sample.forward_lean = 0.02F + 0.08F * ease_t;
    sample.torso_commit = 0.04F + 0.12F * ease_t;
    sample.counter_lift = 0.02F + 0.06F * ease_t;
    sample.shoulder_dip = 0.07F - 0.12F * ease_t;
    sample.left_hand_up_offset = -0.02F - 0.05F * ease_t;
    sample.debug_label = "sword_strike";
  } else if (attack_phase < 0.84F) {
    float const t = (attack_phase - 0.68F) / 0.16F;
    float const ease_t = smoothstep(t);
    sample.right_hand = lerp(strike_pos, followthrough_pos, ease_t);
    sample.torso_twist = 0.12F - 0.03F * ease_t;
    sample.side_lean = 0.11F - 0.04F * ease_t;
    sample.forward_lean = 0.10F - 0.03F * ease_t;
    sample.torso_commit = 0.16F - 0.04F * ease_t;
    sample.counter_lift = 0.08F - 0.02F * ease_t;
    sample.shoulder_dip = -0.05F;
    sample.left_hand_up_offset = -0.07F + 0.03F * ease_t;
    sample.debug_label = "sword_followthrough";
  } else {
    float const t = (attack_phase - 0.84F) / 0.16F;
    float const ease_t = smoothstep(t);
    sample.right_hand = lerp(followthrough_pos, rest_pos, ease_t);
    sample.torso_twist = 0.09F * (1.0F - ease_t);
    sample.side_lean = 0.07F * (1.0F - ease_t);
    sample.forward_lean = 0.07F * (1.0F - ease_t);
    sample.torso_commit = 0.12F * (1.0F - ease_t);
    sample.counter_lift = 0.06F * (1.0F - ease_t);
    sample.shoulder_dip = -0.05F * (1.0F - ease_t);
    sample.left_hand_up_offset = -0.04F + 0.02F * ease_t;
    sample.debug_label = "sword_recover";
  }

  return sample;
}

auto resolve_mounted_spear_thrust_pose(
    const MountedSpearThrustPoseInputs& inputs) noexcept
    -> MountedSpearThrustPoseSample {
  float const attack_phase = std::clamp(inputs.attack_phase, 0.0F, 1.0F);

  constexpr MountedSeatOffset guard_pos{0.12F, 0.24F, 0.15F};
  constexpr MountedSeatOffset couch_pos{0.02F, 0.24F, 0.10F};
  constexpr MountedSeatOffset thrust_pos{0.49F, 0.22F, 0.04F};
  constexpr MountedSeatOffset extended_pos{0.52F, 0.21F, -0.02F};
  constexpr MountedSeatOffset left_rein{0.26F, -0.08F, 0.02F};

  constexpr MountedSeatOffset guard_dir{1.0F, 0.055F, 0.02F};
  constexpr MountedSeatOffset couch_dir{1.0F, 0.055F, -0.06F};
  constexpr MountedSeatOffset thrust_dir{1.0F, 0.012F, -0.30F};
  constexpr MountedSeatOffset extended_dir{1.0F, 0.006F, -0.38F};

  // Level the point and commit the shoulder before the active window closes.
  constexpr float contact = 0.44F;
  MountedSpearThrustPoseSample sample{};
  sample.left_hand = left_rein;
  // Lower the chin into the charge and track the point through extension.
  sample.head_forward_tilt =
      0.10F * smoothstep(attack_phase / 0.20F) +
      0.20F * smoothstep((attack_phase - 0.24F) / (contact - 0.24F)) -
      0.30F * smoothstep((attack_phase - 0.56F) / 0.38F);

  if (attack_phase < 0.20F) {
    float const ease_t = smoothstep(attack_phase / 0.20F);
    sample.right_hand = lerp(guard_pos, couch_pos, ease_t);
    sample.spear_direction = lerp(guard_dir, couch_dir, ease_t);
    sample.torso_compression = 0.03F * ease_t;
    sample.forward_lean = 0.04F * ease_t;
    sample.debug_label = "spear_couch";
  } else if (attack_phase < 0.30F) {
    sample.right_hand = couch_pos;
    sample.spear_direction = couch_dir;
    sample.torso_compression = 0.03F;
    sample.forward_lean = 0.04F;
    sample.debug_label = "spear_tension";
  } else if (attack_phase < contact) {
    float const power_t = smoothstep((attack_phase - 0.30F) / (contact - 0.30F));
    sample.right_hand = lerp(couch_pos, thrust_pos, power_t);
    sample.spear_direction = lerp(couch_dir, thrust_dir, power_t);
    sample.forward_lean = 0.04F + 0.10F * power_t;
    sample.torso_twist = 0.05F * power_t;
    sample.shoulder_drop = 0.04F * power_t;
    sample.torso_compression = 0.03F * (1.0F - power_t * 0.5F);
    sample.debug_label = "spear_thrust";
  } else if (attack_phase < 0.65F) {
    float const ease_t = smoothstep((attack_phase - contact) / (0.65F - contact));
    sample.right_hand = lerp(thrust_pos, extended_pos, ease_t);
    sample.spear_direction = lerp(thrust_dir, extended_dir, ease_t);
    sample.forward_lean = 0.14F;
    sample.torso_twist = 0.05F;
    sample.shoulder_drop = 0.04F;
    sample.torso_compression = 0.015F * (1.0F - ease_t);
    sample.debug_label = "spear_extend";
  } else {
    float const ease_t = smoothstep((attack_phase - 0.65F) / 0.35F);
    sample.right_hand = lerp(extended_pos, guard_pos, ease_t);
    sample.spear_direction = lerp(extended_dir, guard_dir, ease_t);
    sample.forward_lean = 0.14F * (1.0F - ease_t);
    sample.torso_twist = 0.05F * (1.0F - ease_t);
    sample.shoulder_drop = 0.04F * (1.0F - ease_t);
    sample.debug_label = "spear_recover";
  }

  return sample;
}

auto resolve_mounted_spear_guard_pose(
    const MountedSpearGuardPoseInputs& inputs) noexcept -> MountedSpearGuardPoseSample {
  MountedSpearGuardPoseSample sample{};

  switch (inputs.grip) {
  case MountedSpearGuardGrip::Couched:
    sample.right_hand = {-0.10F, 0.24F, 0.10F};
    sample.left_hand_uses_rein = true;
    sample.left_rein_slack = 0.35F;
    sample.left_rein_tension = 0.20F;
    sample.spear_direction = {1.0F, 0.14F, 0.03F};
    break;
  case MountedSpearGuardGrip::TwoHanded:
    sample.right_hand = {0.02F, 0.20F, 0.12F};
    sample.left_hand = {0.30F, 0.12F, 0.16F};
    sample.spear_direction = {1.0F, -0.27F, 0.14F};
    break;
  case MountedSpearGuardGrip::Overhand:
    sample.right_hand = {0.0F, 0.20F, 0.55F};
    sample.left_hand_uses_rein = true;
    sample.left_rein_slack = 0.30F;
    sample.left_rein_tension = 0.30F;
    sample.spear_direction = {1.0F, 0.10F, -0.30F};
    break;
  case MountedSpearGuardGrip::Upright:
    sample.right_hand = {0.10F, 0.26F, 0.04F};
    sample.left_hand_uses_rein = true;
    sample.left_rein_slack = 0.40F;
    sample.left_rein_tension = 0.15F;
    sample.spear_direction = {0.30F, 0.03F, 1.0F};
    sample.debug_label = "spear_upright";
    break;
  }

  return sample;
}

auto resolve_mounted_bow_draw_pose(const MountedBowDrawPoseInputs& inputs) noexcept
    -> MountedBowDrawPoseSample {
  float const draw_phase = std::clamp(inputs.draw_phase, 0.0F, 1.0F);

  constexpr MountedSeatOffset bow_hold_pos{0.38F, -0.10F, 0.42F};
  constexpr MountedSeatOffset draw_start_pos{0.34F, 0.02F, 0.40F};
  constexpr MountedSeatOffset draw_end_pos{0.04F, 0.16F, 0.46F};
  constexpr MountedSeatOffset release_pos{-0.01F, 0.18F, 0.48F};

  MountedBowDrawPoseSample sample{};
  sample.left_hand = bow_hold_pos;

  if (draw_phase < 0.30F) {
    float const t = draw_phase / 0.30F;
    float const ease_t = smoothstep(t);
    sample.right_hand = lerp(draw_start_pos, draw_end_pos, ease_t);
    sample.right_hand_world_y_offset = -0.015F * (1.0F - ease_t);
  } else if (draw_phase < 0.65F) {
    sample.right_hand = draw_end_pos;
  } else if (draw_phase < 0.72F) {

    float const release = smoothstep((draw_phase - 0.65F) / 0.07F);
    sample.right_hand = lerp(draw_end_pos, release_pos, release);
  } else {
    float const t = (draw_phase - 0.72F) / 0.28F;
    float const ease_t = smoothstep(t);
    sample.right_hand = lerp(release_pos, draw_start_pos, ease_t);
    sample.right_hand_world_y_offset = -0.015F * ease_t;
  }

  return sample;
}

auto resolve_mounted_shield_defense_pose(
    const MountedShieldDefensePoseInputs& inputs) noexcept
    -> MountedShieldDefensePoseSample {
  if (inputs.raised) {
    return {
        .left_hand = {0.32F, -0.31F, 0.31F},
        .right_rein_slack = 0.15F,
        .right_rein_tension = 0.45F,
        .debug_label = "shield_defense",
    };
  }

  return {
      .left_hand = {0.16F, -0.27F, 0.16F},
      .right_rein_slack = 0.30F,
      .right_rein_tension = 0.25F,
      .debug_label = "shield_defense",
  };
}

} // namespace Animation
