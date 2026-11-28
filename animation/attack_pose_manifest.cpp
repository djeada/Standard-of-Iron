#include "attack_pose_manifest.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "pose_curve.h"

namespace Animation {

namespace {

[[nodiscard]] auto add(PoseVec3 a, PoseVec3 b) noexcept -> PoseVec3 {
  return {a.x + b.x, a.y + b.y, a.z + b.z};
}

[[nodiscard]] auto add(MountedSeatOffset a,
                       MountedSeatOffset b) noexcept -> MountedSeatOffset {
  return {a.forward + b.forward, a.right + b.right, a.up + b.up};
}

[[nodiscard]] auto scale(PoseVec3 v, float s) noexcept -> PoseVec3 {
  return {v.x * s, v.y * s, v.z * s};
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
  return scale(v, inv_len);
}

[[nodiscard]] auto scale(MountedSeatOffset v, float s) noexcept -> MountedSeatOffset {
  return {v.forward * s, v.right * s, v.up * s};
}

[[nodiscard]] auto lerp(PoseVec3 a, PoseVec3 b, float t) noexcept -> PoseVec3 {
  return add(scale(a, 1.0F - t), scale(b, t));
}

[[nodiscard]] auto smoothstep(float t) noexcept -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

[[nodiscard]] auto spear_direction_for_thrust(float attack_phase) noexcept -> PoseVec3 {

  (void)attack_phase;
  return normalize({0.02F, 0.18F, 1.0F});
}

[[nodiscard]] auto spear_braced_direction() noexcept -> PoseVec3 {
  return normalize({0.05F, 0.46F, 1.0F});
}

[[nodiscard]] auto
mounted_spear_direction_for_thrust(float attack_phase) noexcept -> PoseVec3 {
  PoseVec3 const couch = normalize({0.03F, 0.02F, 1.0F});
  PoseVec3 const pierce = normalize({0.02F, -0.28F, 1.0F});
  attack_phase = std::clamp(attack_phase, 0.0F, 1.0F);
  float const commit =
      smoothstep(std::clamp((attack_phase - 0.20F) / 0.28F, 0.0F, 1.0F));
  float const recover =
      smoothstep(std::clamp((attack_phase - 0.68F) / 0.25F, 0.0F, 1.0F));
  return normalize(lerp(lerp(couch, pierce, commit), couch, recover));
}

[[nodiscard]] auto spear_grip_extension(float attack_phase) noexcept -> float {
  attack_phase = std::clamp(attack_phase, 0.0F, 1.0F);
  if (attack_phase < 0.20F) {
    return 0.0F;
  }
  if (attack_phase < 0.50F) {
    return smoothstep((attack_phase - 0.20F) / 0.30F);
  }
  if (attack_phase < 0.68F) {
    return 1.0F;
  }
  return 1.0F - smoothstep((attack_phase - 0.68F) / 0.32F);
}

[[nodiscard]] auto
lerp(MountedSeatOffset a, MountedSeatOffset b, float t) noexcept -> MountedSeatOffset {
  return add(scale(a, 1.0F - t), scale(b, t));
}

[[nodiscard]] auto ease_out(float t) noexcept -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return 1.0F - (1.0F - t) * (1.0F - t);
}

[[nodiscard]] auto ease_in_out_cubic(float t) noexcept -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return t < 0.5F ? 4.0F * t * t * t : 1.0F - std::pow(-2.0F * t + 2.0F, 3.0F) / 2.0F;
}

[[nodiscard]] auto clamp_attack_reach_scale(float reach_scale) noexcept -> float {
  return std::clamp(reach_scale, 0.70F, 1.35F);
}

[[nodiscard]] auto resolve_infantry_spear_thrust_pose(
    const HumanoidWeaponAttackPoseInputs& inputs) noexcept
    -> HumanoidWeaponAttackPoseSample {
  float const phase = std::clamp(inputs.attack_phase, 0.0F, 1.0F);
  float const shoulder_y = inputs.shoulder_y;

  float height_bias = 0.0F;
  float crouch = 0.0F;
  float pitch = 0.0F;
  float reach_bias = 0.0F;
  switch (inputs.variant % 3U) {
  case 1U:

    height_bias = -0.130F;
    crouch = 0.045F;
    pitch = -0.09F;
    reach_bias = 0.02F;
    break;
  case 2U:

    height_bias = 0.160F;
    crouch = -0.008F;
    pitch = 0.13F;
    reach_bias = 0.02F;
    break;
  default:
    break;
  }

  PoseVec3 const start_rear{0.26F, shoulder_y - 0.12F + height_bias * 0.5F, 0.22F};
  PoseVec3 const chamber_rear{0.22F, shoulder_y - 0.38F + height_bias, -0.04F};
  PoseVec3 const contact_rear{
      0.14F, shoulder_y - 0.22F + height_bias, 0.44F + reach_bias};

  HumanoidWeaponAttackPoseSample sample{};
  float drive = 0.0F;
  float chamber = 0.0F;
  if (phase < 0.20F) {
    chamber = smoothstep(phase / 0.20F);
    sample.right_hand = lerp(start_rear, chamber_rear, chamber);
  } else if (phase < 0.44F) {
    float const t = (phase - 0.20F) / 0.24F;
    drive = t * t * (3.0F - 2.0F * t);
    chamber = 1.0F - drive;
    sample.right_hand = lerp(chamber_rear, contact_rear, drive);
  } else if (phase < 0.60F) {
    drive = 1.0F;
    sample.right_hand = lerp(contact_rear,
                             add(contact_rear, {0.0F, 0.01F, 0.04F}),
                             smoothstep((phase - 0.44F) / 0.16F));
  } else {
    float const recover = smoothstep((phase - 0.60F) / 0.40F);
    drive = 1.0F - recover;
    sample.right_hand =
        lerp(add(contact_rear, {0.0F, 0.01F, 0.04F}), start_rear, recover);
  }

  float const forward_commit = 0.15F * drive - 0.05F * chamber;
  float const rear_shoulder_drive = 0.100F * drive - 0.055F * chamber;
  float const step_out_lift =
      (phase > 0.18F && phase < 0.44F)
          ? std::sin(std::numbers::pi_v<float> * ((phase - 0.18F) / 0.26F))
          : 0.0F;
  float const step_back_lift =
      (phase > 0.60F && phase < 0.96F)
          ? std::sin(std::numbers::pi_v<float> * ((phase - 0.60F) / 0.36F))
          : 0.0F;
  sample.shoulder_r_z_delta += forward_commit + rear_shoulder_drive;
  sample.shoulder_l_z_delta += forward_commit - rear_shoulder_drive * 0.60F;
  sample.shoulder_r_x_delta -= 0.028F * drive - 0.018F * chamber;
  sample.shoulder_l_x_delta -= 0.020F * drive;
  sample.neck_z_delta += forward_commit * 0.82F;
  sample.head_z_delta += forward_commit * 0.74F;
  sample.pelvis_z_delta += forward_commit * 0.74F;
  sample.pelvis_x_delta -= 0.022F * drive - 0.014F * chamber;
  sample.pelvis_y_delta -= 0.050F * drive + 0.020F * chamber;
  sample.hip_twist = 0.16F * drive - 0.10F * chamber;
  sample.foot_r_x_delta += 0.035F * drive;
  sample.foot_r_y_delta += 0.085F * std::max(step_out_lift, step_back_lift);
  sample.foot_r_z_delta += 0.20F * drive;
  sample.knee_r_z_delta += 0.13F * drive;
  sample.foot_pitch_l_delta -= 0.18F * drive;

  if (crouch > 0.001F || crouch < -0.001F) {
    float const sink = crouch * drive;
    sample.pelvis_y_delta -= sink;
    sample.shoulder_l_y_delta -= sink * 0.6F;
    sample.shoulder_r_y_delta -= sink * 0.6F;
    sample.neck_y_delta -= sink * 0.5F;
    sample.head_y_delta -= sink * 0.4F;
  }

  sample.use_offhand_spear_grip = true;
  PoseVec3 shaft = resolve_humanoid_spear_direction({
      .is_attacking = true,
      .is_melee = true,
      .attack_phase = phase,
  });

  shaft = normalize({shaft.x, shaft.y + pitch, shaft.z});
  sample.offhand_spear_direction = shaft;

  sample.offhand_along_offset = 0.36F;
  sample.offhand_y_drop = 0.0F;
  sample.offhand_lateral_offset = 0.0F;

  sample.left_hand = add(sample.right_hand, scale(shaft, sample.offhand_along_offset));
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
  float const step_out_arc =
      (attack_phase > 0.28F && attack_phase < 0.56F)
          ? std::sin(std::numbers::pi_v<float> * ((attack_phase - 0.28F) / 0.28F))
          : 0.0F;
  float const step_back_arc =
      (attack_phase > 0.68F && attack_phase < 0.96F)
          ? std::sin(std::numbers::pi_v<float> * ((attack_phase - 0.68F) / 0.28F))
          : 0.0F;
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

  sample.foot_r_x_delta += 0.035F * std::max(0.0F, weight_shift);
  sample.foot_r_y_delta += 0.085F * std::max(step_out_arc, step_back_arc);
  sample.foot_r_z_delta += std::max(0.0F, weight_shift) * 1.05F;
  sample.knee_r_z_delta += weight_shift * (combat_variant ? 0.72F : 0.68F);
}

[[nodiscard]] auto
resolve_sword_pose(const HumanoidWeaponAttackPoseInputs& inputs,
                   bool combat_variant) noexcept -> HumanoidWeaponAttackPoseSample {
  float const attack_phase = std::clamp(inputs.attack_phase, 0.0F, 1.0F);
  float const reach_scale = clamp_attack_reach_scale(inputs.reach_scale);
  float const shoulder_y = inputs.shoulder_y;
  float const waist_y = inputs.waist_y;
  constexpr float k_strike_right_to_left = 1.0F;
  constexpr float k_strike_left_to_right = -1.0F;

  PoseVec3 rest_pos = combat_variant ? PoseVec3{0.23F, shoulder_y + 0.02F, 0.20F}
                                     : PoseVec3{0.21F, shoulder_y + 0.03F, 0.16F};
  PoseVec3 chamber_pos = combat_variant ? PoseVec3{0.43F, shoulder_y + 0.22F, -0.18F}
                                        : PoseVec3{0.35F, shoulder_y + 0.18F, -0.10F};
  PoseVec3 apex_pos = combat_variant ? PoseVec3{0.50F, shoulder_y + 0.34F, -0.06F}
                                     : PoseVec3{0.39F, shoulder_y + 0.27F, 0.00F};
  PoseVec3 strike_pos = combat_variant ? PoseVec3{-0.06F, shoulder_y - 0.32F, 1.07F}
                                       : PoseVec3{0.08F, shoulder_y - 0.30F, 0.90F};
  PoseVec3 followthrough_pos = combat_variant
                                   ? PoseVec3{-0.46F, waist_y - 0.14F, 0.98F}
                                   : PoseVec3{-0.12F, waist_y - 0.08F, 0.74F};
  PoseVec3 recover_pos =
      combat_variant ? PoseVec3{0.18F, shoulder_y - 0.01F, 0.30F} : rest_pos;

  PoseVec3 rest_blade{0.12F, 0.86F, 0.50F};
  PoseVec3 chamber_blade{0.44F, 0.76F, -0.48F};
  PoseVec3 apex_blade{0.30F, 0.90F, -0.32F};
  PoseVec3 strike_blade{-0.54F, -0.30F, 0.78F};
  PoseVec3 followthrough_blade{-0.86F, -0.40F, 0.30F};
  PoseVec3 recover_blade{0.10F, 0.80F, 0.58F};

  float strike_direction = k_strike_right_to_left;
  switch (inputs.variant % 3U) {
  case 1U:
    chamber_pos = combat_variant ? PoseVec3{-0.28F, shoulder_y + 0.23F, -0.17F}
                                 : PoseVec3{-0.18F, shoulder_y + 0.20F, -0.10F};
    apex_pos = combat_variant ? PoseVec3{-0.25F, shoulder_y + 0.35F, -0.05F}
                              : PoseVec3{-0.16F, shoulder_y + 0.29F, 0.00F};
    strike_pos = combat_variant ? PoseVec3{0.58F, shoulder_y - 0.30F, 1.04F}
                                : PoseVec3{0.44F, shoulder_y - 0.28F, 0.86F};
    followthrough_pos = combat_variant ? PoseVec3{0.79F, waist_y - 0.12F, 0.97F}
                                       : PoseVec3{0.54F, waist_y - 0.06F, 0.72F};
    if (combat_variant) {
      recover_pos = {0.28F, shoulder_y - 0.02F, 0.32F};
    }
    chamber_blade = {-0.44F, 0.76F, -0.48F};
    apex_blade = {-0.30F, 0.90F, -0.32F};
    strike_blade = {0.54F, -0.30F, 0.78F};
    followthrough_blade = {0.86F, -0.40F, 0.30F};
    strike_direction = k_strike_left_to_right;
    break;
  case 2U:
    chamber_pos = combat_variant ? PoseVec3{0.36F, shoulder_y + 0.33F, -0.20F}
                                 : PoseVec3{0.42F, shoulder_y + 0.10F, -0.12F};
    apex_pos = combat_variant ? PoseVec3{0.41F, shoulder_y + 0.39F, -0.06F}
                              : PoseVec3{0.46F, shoulder_y + 0.12F, -0.02F};
    strike_pos = combat_variant ? PoseVec3{-0.12F, waist_y - 0.14F, 1.12F}
                                : PoseVec3{-0.02F, shoulder_y - 0.24F, 0.94F};
    followthrough_pos = combat_variant ? PoseVec3{-0.40F, waist_y - 0.22F, 1.01F}
                                       : PoseVec3{-0.22F, shoulder_y - 0.30F, 0.80F};
    if (combat_variant) {
      recover_pos = {0.14F, shoulder_y - 0.04F, 0.34F};
    }
    chamber_blade = {0.10F, 0.96F, -0.26F};
    apex_blade = {0.04F, 0.99F, -0.12F};
    strike_blade = {-0.06F, -0.46F, 0.89F};
    followthrough_blade = {-0.12F, -0.74F, 0.66F};
    break;
  default:
    break;
  }

  float const emphasis = std::max(1.0F, inputs.attack_emphasis);
  float const amplified_weight = emphasis - 1.0F;
  float const finisher_bonus = inputs.finisher_attack ? 1.0F : 0.0F;
  if (amplified_weight > 0.001F || finisher_bonus > 0.0F) {
    float const chamber_pull = (combat_variant ? 0.08F : 0.06F) +
                               (combat_variant ? 0.08F : 0.06F) * amplified_weight +
                               (combat_variant ? 0.05F : 0.04F) * finisher_bonus;
    float const apex_lift = (combat_variant ? 0.08F : 0.06F) +
                            (combat_variant ? 0.10F : 0.08F) * amplified_weight +
                            (combat_variant ? 0.06F : 0.05F) * finisher_bonus;
    float const strike_drive = (combat_variant ? 0.14F : 0.10F) +
                               (combat_variant ? 0.16F : 0.12F) * amplified_weight +
                               (combat_variant ? 0.12F : 0.10F) * finisher_bonus;
    float const followthrough_drive =
        (combat_variant ? 0.12F : 0.08F) +
        (combat_variant ? 0.14F : 0.12F) * amplified_weight +
        (combat_variant ? 0.12F : 0.10F) * finisher_bonus;

    rest_pos = add(rest_pos,
                   {0.00F, 0.00F, (combat_variant ? 0.03F : 0.02F) * amplified_weight});
    chamber_pos =
        add(chamber_pos,
            {0.10F * strike_direction * chamber_pull +
                 (combat_variant ? 0.02F * strike_direction * chamber_pull : 0.0F),
             (combat_variant ? 0.08F : 0.06F) * chamber_pull,
             (combat_variant ? -0.64F : -0.55F) * chamber_pull});
    apex_pos = add(apex_pos,
                   {(combat_variant ? 0.08F : 0.06F) * strike_direction * chamber_pull,
                    (combat_variant ? 0.10F : 0.08F) * apex_lift,
                    (combat_variant ? -0.22F : -0.18F) * chamber_pull});
    strike_pos =
        add(strike_pos,
            {(combat_variant ? -0.24F : -0.20F) * strike_direction * strike_drive,
             (combat_variant ? -0.14F : -0.12F) * strike_drive,
             (combat_variant ? 0.62F : 0.55F) * strike_drive});
    followthrough_pos = add(
        followthrough_pos,
        {(combat_variant ? -0.30F : -0.26F) * strike_direction * followthrough_drive,
         (combat_variant ? -0.12F : -0.08F) * followthrough_drive,
         (combat_variant ? 0.48F : 0.44F) * followthrough_drive});
  }

  strike_pos.z *= reach_scale;
  followthrough_pos.z *= reach_scale;
  if (combat_variant) {
    recover_pos.z = std::lerp(rest_pos.z, recover_pos.z, reach_scale);
  }

  struct Key {
    float phase;
    PoseVec3 hand, offhand, blade;
    float twist, lean, shoulder, step;
  };

  PoseVec3 const offhand_guard{-0.29F, shoulder_y - 0.15F, 0.30F};
  PoseVec3 const offhand_loaded = strike_direction > 0.0F
                                      ? PoseVec3{-0.23F, shoulder_y - 0.11F, 0.37F}
                                      : PoseVec3{-0.34F, shoulder_y - 0.14F, 0.27F};
  PoseVec3 const offhand_contact = strike_direction > 0.0F
                                       ? PoseVec3{-0.34F, shoulder_y - 0.18F, 0.31F}
                                       : PoseVec3{-0.23F, shoulder_y - 0.12F, 0.38F};
  PoseVec3 const offhand_follow = strike_direction > 0.0F
                                      ? PoseVec3{-0.35F, shoulder_y - 0.19F, 0.29F}
                                      : PoseVec3{-0.25F, shoulder_y - 0.13F, 0.36F};
  float const drive = combat_variant ? 1.0F : 0.85F;

  std::array const keys{Key{0.00F, rest_pos, offhand_guard, rest_blade, 0, 0, 0, 0},
                        Key{0.18F,
                            chamber_pos,
                            offhand_loaded,
                            chamber_blade,
                            -0.12F,
                            -0.03F,
                            0.07F,
                            0.0F},
                        Key{combat_variant ? 0.32F : 0.34F,
                            apex_pos,
                            offhand_loaded,
                            apex_blade,
                            -0.14F,
                            0.02F,
                            0.11F,
                            0.0F},
                        Key{0.54F,
                            strike_pos,
                            offhand_contact,
                            strike_blade,
                            0.19F,
                            0.14F,
                            -0.12F,
                            0.20F},
                        Key{0.70F,
                            followthrough_pos,
                            offhand_follow,
                            followthrough_blade,
                            0.14F,
                            0.11F,
                            -0.06F,
                            0.20F},
                        Key{0.88F,
                            recover_pos,
                            offhand_guard,
                            recover_blade,
                            0.04F,
                            0.04F,
                            -0.02F,
                            0.04F},
                        Key{1.00F, rest_pos, offhand_guard, rest_blade, 0, 0, 0, 0}};
  auto channel = [&](auto member) {
    return sample_pose_channel(keys, attack_phase, member);
  };
  auto vector = [&](PoseVec3 Key::*member) {
    return PoseVec3{channel([&](auto const& key) { return (key.*member).x; }),
                    channel([&](auto const& key) { return (key.*member).y; }),
                    channel([&](auto const& key) { return (key.*member).z; })};
  };
  HumanoidWeaponAttackPoseSample sample{};
  sample.right_hand = vector(&Key::hand);
  sample.left_hand = vector(&Key::offhand);
  sample.blade_direction = normalize(vector(&Key::blade));
  float const torso_twist =
      channel([](auto const& k) { return k.twist; }) * strike_direction * drive;
  float const forward_lean = channel([](auto const& k) { return k.lean; }) * drive;
  float const shoulder_rotation =
      channel([](auto const& k) { return k.shoulder; }) * drive;
  float const weight_shift = channel([](auto const& k) { return k.step; }) * drive;
  sample.has_blade_direction = true;
  apply_sword_body_drive(sample,
                         attack_phase,
                         torso_twist,
                         forward_lean,
                         shoulder_rotation,
                         weight_shift,
                         strike_direction,
                         amplified_weight,
                         finisher_bonus,
                         combat_variant);
  return sample;
}

[[maybe_unused, nodiscard]] auto
resolve_spear_pose(const HumanoidWeaponAttackPoseInputs& inputs) noexcept
    -> HumanoidWeaponAttackPoseSample {
  float const attack_phase = std::clamp(inputs.attack_phase, 0.0F, 1.0F);
  float const shoulder_y = inputs.shoulder_y;
  constexpr float k_thrust_high = 1.0F;
  constexpr float k_thrust_middle = 0.0F;
  constexpr float k_thrust_low = -1.0F;

  PoseVec3 const guard_pos{0.30F, shoulder_y + 0.02F, 0.30F};
  PoseVec3 chamber_pos{0.32F, shoulder_y + 0.05F, 0.02F};
  PoseVec3 thrust_pos{0.27F, shoulder_y + 0.01F, 0.64F};
  PoseVec3 extended_pos{0.24F, shoulder_y + 0.03F, 0.72F};
  PoseVec3 recover_pos{0.29F, shoulder_y + 0.01F, 0.40F};
  float thrust_height = k_thrust_middle;
  float crouch_amount = 0.0F;

  switch (inputs.variant % 3U) {
  case 1U:
    chamber_pos = {0.31F, shoulder_y + 0.04F, 0.03F};
    thrust_pos = {0.25F, shoulder_y - 0.05F, 0.62F};
    extended_pos = {0.22F, shoulder_y - 0.03F, 0.70F};
    recover_pos = {0.28F, shoulder_y - 0.04F, 0.38F};
    thrust_height = k_thrust_low;
    crouch_amount = 0.03F;
    break;
  case 2U:
    chamber_pos = {0.33F, shoulder_y + 0.04F, 0.04F};
    thrust_pos = {0.28F, shoulder_y + 0.06F, 0.62F};
    extended_pos = {0.25F, shoulder_y + 0.09F, 0.70F};
    thrust_height = k_thrust_high;
    break;
  default:
    break;
  }

  HumanoidWeaponAttackPoseSample sample{};
  float forward_lean = 0.0F;
  float torso_twist = 0.0F;
  float shoulder_drop = 0.0F;
  float step_forward = 0.0F;
  float hip_rotation = 0.0F;
  float crouch_factor = 0.0F;

  if (attack_phase < 0.20F) {
    float const t = ease_in_out_cubic(attack_phase / 0.20F);
    sample.right_hand = lerp(guard_pos, chamber_pos, t);
    sample.left_hand = {-0.08F, shoulder_y - 0.04F, 0.22F * (1.0F - t) + 0.06F * t};
    torso_twist = -0.04F * t;
    hip_rotation = -0.02F * t;
    forward_lean = -0.015F * t;
    crouch_factor = crouch_amount * t;
  } else if (attack_phase < 0.30F) {
    sample.right_hand = chamber_pos;
    sample.left_hand = {-0.08F, shoulder_y - 0.04F, 0.06F};
    torso_twist = -0.04F;
    hip_rotation = -0.02F;
    forward_lean = -0.015F;
    crouch_factor = crouch_amount;
  } else if (attack_phase < 0.50F) {
    float const t = (attack_phase - 0.30F) / 0.20F;
    float const power_t = t * t * t;
    sample.right_hand = lerp(chamber_pos, thrust_pos, power_t);
    sample.left_hand = {-0.08F + 0.06F * power_t,
                        shoulder_y - 0.04F + 0.02F * power_t,
                        0.06F + 0.50F * power_t};
    torso_twist = -0.04F + 0.09F * power_t;
    hip_rotation = -0.02F + 0.05F * power_t;
    forward_lean = -0.015F + 0.065F * power_t;
    shoulder_drop = 0.02F * power_t;
    step_forward = 0.04F * power_t;
    crouch_factor = crouch_amount * (1.0F - power_t * 0.3F);
    if (thrust_height < 0.0F) {
      crouch_factor += 0.025F * power_t;
    } else if (thrust_height > 0.0F) {
      crouch_factor += 0.01F * power_t;
    }
  } else if (attack_phase < 0.66F) {
    float const t = smoothstep((attack_phase - 0.50F) / 0.16F);
    sample.right_hand = lerp(thrust_pos, extended_pos, t);
    sample.left_hand = {-0.02F, shoulder_y - 0.02F, 0.56F + 0.10F * t};
    torso_twist = 0.05F;
    hip_rotation = 0.03F;
    forward_lean = 0.05F + 0.01F * t;
    shoulder_drop = 0.02F;
    step_forward = 0.04F + 0.01F * t;
    crouch_factor = crouch_amount * 0.7F;
  } else if (attack_phase < 0.84F) {
    float const t = ease_in_out_cubic((attack_phase - 0.66F) / 0.18F);
    sample.right_hand = lerp(extended_pos, recover_pos, t);
    sample.left_hand = {-0.02F * (1.0F - t) - 0.08F * t,
                        shoulder_y - 0.02F * (1.0F - t) - 0.05F * t,
                        0.66F * (1.0F - t) + 0.38F * t};
    torso_twist = 0.05F * (1.0F - t);
    hip_rotation = 0.03F * (1.0F - t);
    forward_lean = 0.06F * (1.0F - t) + 0.015F * t;
    shoulder_drop = 0.02F * (1.0F - t);
    step_forward = 0.05F * (1.0F - t * 0.5F);
    crouch_factor = crouch_amount * 0.7F * (1.0F - t);
  } else {
    float const t = ease_out((attack_phase - 0.84F) / 0.16F);
    sample.right_hand = lerp(recover_pos, guard_pos, t);
    sample.left_hand = {-0.08F,
                        shoulder_y - 0.05F * (1.0F - t) - 0.02F * t,
                        0.38F * (1.0F - t) + 0.22F * t};
    forward_lean = 0.015F * (1.0F - t);
    step_forward = 0.025F * (1.0F - t);
  }

  sample.shoulder_r_z_delta += torso_twist;
  sample.shoulder_l_z_delta -= torso_twist * 0.4F;
  sample.pelvis_z_delta += hip_rotation * 0.5F;
  sample.shoulder_l_z_delta += forward_lean;
  sample.shoulder_r_z_delta += forward_lean;
  sample.neck_z_delta += forward_lean * 0.85F;
  sample.head_z_delta += forward_lean * 0.7F;
  sample.shoulder_r_y_delta -= shoulder_drop;
  sample.shoulder_l_y_delta -= shoulder_drop * 0.3F;
  sample.foot_r_z_delta += step_forward;
  sample.knee_r_z_delta += step_forward * 0.6F;
  sample.foot_l_z_delta -= step_forward * 0.15F;

  if (crouch_factor > 0.001F) {
    sample.pelvis_y_delta -= crouch_factor;
    sample.shoulder_l_y_delta -= crouch_factor * 0.6F;
    sample.shoulder_r_y_delta -= crouch_factor * 0.6F;
    sample.neck_y_delta -= crouch_factor * 0.5F;
    sample.head_y_delta -= crouch_factor * 0.4F;
  }

  float const thrust_drive =
      std::sin(std::clamp((attack_phase - 0.22F) / 0.64F, 0.0F, 1.0F) *
               std::numbers::pi_v<float>);
  float const height_abs = std::abs(thrust_height);
  float const pelvis_drop =
      thrust_drive * (0.006F + 0.008F * height_abs + 0.012F * crouch_amount);
  float const pelvis_drive =
      thrust_drive * (0.010F + 0.012F * height_abs + 0.015F * crouch_amount);
  float const head_drive =
      thrust_drive * (0.006F + 0.008F * height_abs + 0.008F * crouch_amount);
  sample.pelvis_y_delta -= pelvis_drop;
  sample.pelvis_z_delta += pelvis_drive;
  sample.neck_y_delta -= pelvis_drop * 0.18F;
  sample.neck_z_delta += head_drive * 0.42F;
  sample.head_y_delta -= pelvis_drop * 0.28F;
  sample.head_z_delta += head_drive;

  float const thrust_extent = spear_grip_extension(attack_phase);
  sample.use_offhand_spear_grip = true;
  sample.offhand_spear_direction = resolve_humanoid_spear_direction({
      .is_attacking = true,
      .is_melee = true,
      .attack_phase = attack_phase,
  });
  sample.offhand_along_offset = -0.08F - 0.20F * thrust_extent;
  sample.offhand_y_drop = 0.005F + 0.045F * thrust_extent;
  sample.offhand_lateral_offset = -0.05F;
  return sample;
}

[[nodiscard]] auto
resolve_classic_spear_pose(const HumanoidWeaponAttackPoseInputs& inputs,
                           bool from_hold) noexcept -> HumanoidWeaponAttackPoseSample {
  if (!from_hold) {
    return resolve_infantry_spear_thrust_pose(inputs);
  }
  float const attack_phase = std::clamp(inputs.attack_phase, 0.0F, 1.0F);
  float const hold_depth = std::clamp(inputs.hold_depth, 0.0F, 1.0F);
  float const shoulder_y = inputs.shoulder_y;
  float const height_offset = from_hold ? -hold_depth * 0.35F : 0.0F;

  PoseVec3 const guard_pos =
      from_hold ? PoseVec3{0.22F, shoulder_y + height_offset + 0.03F, 0.30F}
                : PoseVec3{0.30F, shoulder_y + 0.03F, 0.30F};
  PoseVec3 const chamber_pos =
      from_hold ? PoseVec3{0.28F, shoulder_y + height_offset + 0.05F, 0.06F}
                : PoseVec3{0.32F, shoulder_y + 0.05F, 0.04F};
  PoseVec3 const thrust_pos =
      from_hold ? PoseVec3{0.24F, shoulder_y + height_offset - 0.02F, 0.58F}
                : PoseVec3{0.28F, shoulder_y + 0.03F, 0.60F};
  PoseVec3 const extended_pos =
      from_hold ? PoseVec3{0.22F, shoulder_y + height_offset + 0.01F, 0.64F}
                : PoseVec3{0.25F, shoulder_y + 0.07F, 0.66F};
  PoseVec3 const recover_pos =
      from_hold ? PoseVec3{0.24F, shoulder_y + height_offset + 0.01F, 0.40F}
                : PoseVec3{0.30F, shoulder_y + 0.02F, 0.40F};

  HumanoidWeaponAttackPoseSample sample{};
  float forward_lean = 0.0F;
  float torso_twist = 0.0F;
  float shoulder_drop = 0.0F;
  float shoulder_extension = 0.0F;
  float step_forward = 0.0F;
  float hip_rotation = 0.0F;

  if (from_hold) {
    if (attack_phase < 0.15F) {
      float const t = attack_phase / 0.15F;
      float const ease_t = t * t;
      sample.right_hand = lerp(guard_pos, chamber_pos, ease_t);
      sample.left_hand = {-0.06F,
                          shoulder_y + height_offset - 0.03F,
                          0.28F * (1.0F - ease_t) + 0.10F * ease_t};
      torso_twist = -0.04F * ease_t;
    } else if (attack_phase < 0.22F) {
      sample.right_hand = chamber_pos;
      sample.left_hand = {-0.06F, shoulder_y + height_offset - 0.03F, 0.10F};
      torso_twist = -0.04F;
    } else if (attack_phase < 0.42F) {
      float const t = (attack_phase - 0.22F) / 0.20F;
      float const power_t = t * t * t;
      sample.right_hand = lerp(chamber_pos, thrust_pos, power_t);
      sample.left_hand = {-0.06F + 0.05F * power_t,
                          shoulder_y + height_offset - 0.03F + 0.01F * power_t,
                          0.10F + 0.48F * power_t};
      torso_twist = -0.04F + 0.10F * power_t;
      forward_lean = 0.04F * power_t;
      shoulder_extension = 0.025F * power_t;
    } else if (attack_phase < 0.55F) {
      float const t = smoothstep((attack_phase - 0.42F) / 0.13F);
      sample.right_hand = lerp(thrust_pos, extended_pos, t);
      sample.left_hand = {
          -0.01F, shoulder_y + height_offset - 0.02F, 0.58F + 0.08F * t};
      torso_twist = 0.06F;
      forward_lean = 0.04F + 0.01F * t;
      shoulder_extension = 0.025F + 0.01F * t;
    } else if (attack_phase < 0.75F) {
      float const t = smoothstep((attack_phase - 0.55F) / 0.20F);
      sample.right_hand = lerp(extended_pos, recover_pos, t);
      sample.left_hand = {-0.01F * (1.0F - t) - 0.05F * t,
                          shoulder_y + height_offset - 0.02F * (1.0F - t) - 0.04F * t,
                          0.66F * (1.0F - t) + 0.40F * t};
      torso_twist = 0.06F * (1.0F - t);
      forward_lean = 0.05F * (1.0F - t) + 0.015F * t;
      shoulder_extension = 0.035F * (1.0F - t);
    } else {
      float const t = ease_out((attack_phase - 0.75F) / 0.25F);
      sample.right_hand = lerp(recover_pos, guard_pos, t);
      sample.left_hand = {-0.05F - 0.01F * t,
                          shoulder_y + height_offset - 0.04F * (1.0F - t) - 0.03F * t,
                          0.40F * (1.0F - t) + 0.28F * t};
      forward_lean = 0.015F * (1.0F - t);
    }

    sample.shoulder_r_z_delta += torso_twist + shoulder_extension;
    sample.shoulder_l_z_delta -= torso_twist * 0.3F;
    sample.shoulder_r_y_delta -= shoulder_extension * 0.3F;
    sample.shoulder_l_z_delta += forward_lean;
    sample.shoulder_r_z_delta += forward_lean;
    sample.neck_z_delta += forward_lean * 0.9F;
    sample.head_z_delta += forward_lean * 0.75F;

    float const thrust_extent = spear_grip_extension(attack_phase);
    sample.offhand_along_offset = -0.08F - 0.18F * thrust_extent;
    sample.offhand_y_drop = 0.005F + 0.045F * thrust_extent;
  } else {
    if (attack_phase < 0.18F) {
      float const t = ease_in_out_cubic(attack_phase / 0.18F);
      sample.right_hand = lerp(guard_pos, chamber_pos, t);
      sample.left_hand = {-0.08F, shoulder_y - 0.04F, 0.22F * (1.0F - t) + 0.06F * t};
      torso_twist = -0.04F * t;
      hip_rotation = -0.02F * t;
      forward_lean = -0.015F * t;
    } else if (attack_phase < 0.28F) {
      float const t = (attack_phase - 0.18F) / 0.10F;
      sample.right_hand = chamber_pos;
      sample.left_hand = {-0.08F, shoulder_y - 0.04F, 0.06F};
      torso_twist = -0.04F;
      hip_rotation = -0.02F;
      forward_lean = -0.015F - 0.005F * t;
    } else if (attack_phase < 0.48F) {
      float const t = (attack_phase - 0.28F) / 0.20F;
      float const power_t = t * t * t;
      sample.right_hand = lerp(chamber_pos, thrust_pos, power_t);
      sample.left_hand = {-0.08F + 0.06F * power_t,
                          shoulder_y - 0.04F + 0.02F * power_t,
                          0.06F + 0.50F * power_t};
      torso_twist = -0.04F + 0.09F * power_t;
      hip_rotation = -0.02F + 0.05F * power_t;
      forward_lean = -0.02F + 0.07F * power_t;
      shoulder_drop = 0.02F * power_t;
      step_forward = 0.04F * power_t;
    } else if (attack_phase < 0.60F) {
      float const t = ease_out((attack_phase - 0.48F) / 0.12F);
      sample.right_hand = lerp(thrust_pos, extended_pos, t);
      sample.left_hand = {-0.02F, shoulder_y - 0.02F, 0.56F + 0.10F * t};
      torso_twist = 0.05F;
      hip_rotation = 0.03F;
      forward_lean = 0.05F + 0.01F * t;
      shoulder_drop = 0.02F;
      step_forward = 0.04F + 0.01F * t;
    } else if (attack_phase < 0.78F) {
      float const t = ease_out((attack_phase - 0.60F) / 0.18F);
      sample.right_hand = lerp(extended_pos, recover_pos, t);
      sample.left_hand = {-0.02F * (1.0F - t) - 0.08F * t,
                          shoulder_y - 0.02F * (1.0F - t) - 0.05F * t,
                          0.66F * (1.0F - t) + 0.38F * t};
      torso_twist = 0.05F * (1.0F - t);
      hip_rotation = 0.03F * (1.0F - t);
      forward_lean = 0.06F * (1.0F - t) + 0.015F * t;
      shoulder_drop = 0.02F * (1.0F - t);
      step_forward = 0.05F * (1.0F - t * 0.5F);
    } else {
      float const t = ease_out((attack_phase - 0.78F) / 0.22F);
      sample.right_hand = lerp(recover_pos, guard_pos, t);
      sample.left_hand = {-0.08F,
                          shoulder_y - 0.05F * (1.0F - t) - 0.02F * t,
                          0.38F * (1.0F - t) + 0.22F * t};
      forward_lean = 0.015F * (1.0F - t);
      step_forward = 0.025F * (1.0F - t);
    }

    sample.shoulder_r_z_delta += torso_twist;
    sample.shoulder_l_z_delta -= torso_twist * 0.4F;
    sample.pelvis_z_delta += hip_rotation * 0.5F;
    sample.shoulder_l_z_delta += forward_lean;
    sample.shoulder_r_z_delta += forward_lean;
    sample.neck_z_delta += forward_lean * 0.85F;
    sample.head_z_delta += forward_lean * 0.7F;
    sample.shoulder_r_y_delta -= shoulder_drop;
    sample.shoulder_l_y_delta -= shoulder_drop * 0.3F;
    sample.foot_r_z_delta += step_forward;
    sample.knee_r_z_delta += step_forward * 0.6F;
    sample.foot_l_z_delta -= step_forward * 0.15F;

    float const thrust_extent = spear_grip_extension(attack_phase);
    sample.offhand_along_offset = -0.08F - 0.20F * thrust_extent;
    sample.offhand_y_drop = 0.005F + 0.045F * thrust_extent;
  }

  sample.use_offhand_spear_grip = true;
  sample.offhand_spear_direction = resolve_humanoid_spear_direction({
      .is_attacking = true,
      .is_melee = true,
      .attack_phase = attack_phase,
  });
  sample.offhand_lateral_offset = -0.05F;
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
  float contact_step_l = 0.0F;
  float contact_step_r = 0.0F;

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
    contact_step_l = 0.075F;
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
    contact_step_r = 0.070F;
    contact_step_l = 0.018F;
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
    contact_step_l = 0.048F;
    contact_step_r = 0.018F;
    break;
  }

  float rotation = 0.0F;
  float forward_lean = 0.0F;
  float step_l = 0.0F;
  float step_r = 0.0F;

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
    step_l = contact_step_l * t;
    step_r = contact_step_r * t;
  } else if (phase < 0.64F) {
    float const t = smoothstep((phase - 0.50F) / 0.14F);
    sample.left_hand = lerp(contact_l, follow_l, t);
    sample.right_hand = lerp(contact_r, follow_r, t);
    rotation = mix(contact_rotation, follow_rotation, t);
    forward_lean = mix(contact_lean, follow_lean, t);
    step_l = contact_step_l;
    step_r = contact_step_r;
  } else {
    float const t = ease_out((phase - 0.64F) / 0.36F);
    sample.left_hand = lerp(follow_l, guard_l, t);
    sample.right_hand = lerp(follow_r, guard_r, t);
    rotation = follow_rotation * (1.0F - t);
    forward_lean = follow_lean * (1.0F - t);
    step_l = contact_step_l * (1.0F - t);
    step_r = contact_step_r * (1.0F - t);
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
  sample.foot_l_z_delta += 0.055F + step_l;
  sample.knee_l_z_delta += 0.032F + step_l * 0.55F;
  sample.foot_r_z_delta -= 0.045F;
  sample.foot_r_z_delta += step_r;
  sample.knee_r_z_delta -= 0.025F;
  sample.knee_r_z_delta += step_r * 0.55F;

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
  float strike_step_l{0.0F};
  float strike_step_r{0.0F};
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
        .strike_step_l = 0.09F,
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
        .strike_step_l = 0.08F,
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
        .strike_step_r = 0.10F,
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
  sample.left_hand = add(right, scale(bow_axis, keys.offhand_along));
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
  sample.foot_l_z_delta += keys.strike_step_l * commit;
  sample.knee_l_z_delta += keys.strike_step_l * 0.55F * commit;
  sample.foot_r_z_delta += keys.strike_step_r * commit;
  sample.knee_r_z_delta += keys.strike_step_r * 0.55F * commit;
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
  case HumanoidWeaponAttackKind::SpearThrustClassic:
    return resolve_classic_spear_pose(inputs, false);
  case HumanoidWeaponAttackKind::SpearThrustFromHold:
    return resolve_classic_spear_pose(inputs, true);
  case HumanoidWeaponAttackKind::SpearThrust:
    return resolve_infantry_spear_thrust_pose(inputs);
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
  if (inputs.is_attacking && inputs.is_melee) {
    if (inputs.authored_move != CommanderSpearMove::None) {
      return normalize(
          resolve_commander_spear_pose(inputs.authored_move, inputs.authored_phase)
              .spear_dir);
    }
    if (inputs.is_mounted) {
      return mounted_spear_direction_for_thrust(inputs.attack_phase);
    }
    return spear_direction_for_thrust(inputs.attack_phase);
  }
  return rest;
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
  float head_recoil = 0.0F;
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
    head_recoil = t * 0.045F;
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
    head_recoil = 0.045F * (1.0F - t);
    exhale_dip = 0.014F * (1.0F - t);
    elbow_raise = 1.0F - t;
  }

  sample.left_hand.x += draw_sway_x;
  sample.left_hand.y += draw_sway_y;
  sample.right_hand.x += draw_sway_x * 0.3F;
  sample.right_hand.y += draw_sway_y * 0.3F;
  sample.string_elbow_pole =
      normalize(lerp(lowered_elbow_pole, raised_elbow_pole, elbow_raise));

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

  if (attack_phase < 0.22F) {
    float const t = attack_phase / 0.22F;
    float const ease_t = smoothstep(t);
    sample.right_hand = lerp(rest_pos, chamber_pos, ease_t);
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
    sample.head_forward_tilt = 0.40F * ease_t;
    sample.head_side_tilt = 0.16F * ease_t;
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
    sample.head_forward_tilt = 0.40F - 0.18F * ease_t;
    sample.head_side_tilt = 0.16F - 0.04F * ease_t;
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
    sample.head_forward_tilt = 0.22F * (1.0F - ease_t);
    sample.head_side_tilt = 0.12F * (1.0F - ease_t);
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
  constexpr MountedSeatOffset thrust_pos{0.46F, 0.22F, 0.04F};
  constexpr MountedSeatOffset extended_pos{0.52F, 0.21F, -0.02F};
  constexpr MountedSeatOffset left_rein{0.26F, -0.08F, 0.02F};

  constexpr MountedSeatOffset guard_dir{1.0F, 0.12F, 0.02F};
  constexpr MountedSeatOffset couch_dir{1.0F, 0.13F, -0.06F};
  constexpr MountedSeatOffset thrust_dir{1.0F, 0.10F, -0.30F};
  constexpr MountedSeatOffset extended_dir{1.0F, 0.09F, -0.38F};

  MountedSpearThrustPoseSample sample{};
  sample.left_hand = left_rein;

  if (attack_phase < 0.20F) {
    float const ease_t = smoothstep(attack_phase / 0.20F);
    sample.right_hand = lerp(guard_pos, couch_pos, ease_t);
    sample.spear_direction = lerp(guard_dir, couch_dir, ease_t);
    sample.torso_compression = 0.03F * ease_t;
    sample.forward_lean = 0.04F * ease_t;
    sample.head_forward_tilt = 0.1F * ease_t;
    sample.debug_label = "spear_couch";
  } else if (attack_phase < 0.30F) {
    sample.right_hand = couch_pos;
    sample.spear_direction = couch_dir;
    sample.torso_compression = 0.03F;
    sample.forward_lean = 0.04F;
    sample.head_forward_tilt = 0.1F;
    sample.debug_label = "spear_tension";
  } else if (attack_phase < 0.50F) {
    float const power_t = smoothstep((attack_phase - 0.30F) / 0.20F);
    sample.right_hand = lerp(couch_pos, thrust_pos, power_t);
    sample.spear_direction = lerp(couch_dir, thrust_dir, power_t);
    sample.forward_lean = 0.04F + 0.10F * power_t;
    sample.torso_twist = 0.05F * power_t;
    sample.shoulder_drop = 0.04F * power_t;
    sample.torso_compression = 0.03F * (1.0F - power_t * 0.5F);
    sample.head_forward_tilt = 0.10F + 0.20F * power_t;
    sample.debug_label = "spear_thrust";
  } else if (attack_phase < 0.65F) {
    float const ease_t = smoothstep((attack_phase - 0.50F) / 0.15F);
    sample.right_hand = lerp(thrust_pos, extended_pos, ease_t);
    sample.spear_direction = lerp(thrust_dir, extended_dir, ease_t);
    sample.forward_lean = 0.14F;
    sample.torso_twist = 0.05F;
    sample.shoulder_drop = 0.04F;
    sample.head_forward_tilt = 0.30F;
    sample.torso_compression = 0.015F * (1.0F - ease_t);
    sample.debug_label = "spear_extend";
  } else {
    float const ease_t = smoothstep((attack_phase - 0.65F) / 0.35F);
    sample.right_hand = lerp(extended_pos, guard_pos, ease_t);
    sample.spear_direction = lerp(extended_dir, guard_dir, ease_t);
    sample.forward_lean = 0.14F * (1.0F - ease_t);
    sample.torso_twist = 0.05F * (1.0F - ease_t);
    sample.shoulder_drop = 0.04F * (1.0F - ease_t);
    sample.head_forward_tilt = 0.30F * (1.0F - ease_t);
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
        .left_hand = {0.15F, -0.18F, 0.40F},
        .right_rein_slack = 0.15F,
        .right_rein_tension = 0.45F,
        .debug_label = "shield_defense",
    };
  }

  return {
      .left_hand = {0.05F, -0.16F, 0.22F},
      .right_rein_slack = 0.30F,
      .right_rein_tension = 0.25F,
      .debug_label = "shield_defense",
  };
}

} // namespace Animation
