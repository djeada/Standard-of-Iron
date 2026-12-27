#include <algorithm>

#include "attack_pose_manifest.h"
#include "pose_interpolation.h"

namespace Animation {
namespace {

using PoseInterpolation::smoothstep;

auto lerp(MountedSeatOffset a, MountedSeatOffset b, float t) -> MountedSeatOffset {
  return {a.forward * (1.0F - t) + b.forward * t,
          a.right * (1.0F - t) + b.right * t,
          a.up * (1.0F - t) + b.up * t};
}

struct SpearKey {
  MountedSeatOffset hand;
  MountedSeatOffset direction;
};

} // namespace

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
    float const t = smoothstep(attack_phase / 0.22F);
    sample.right_hand = lerp(rest_pos, chamber_pos, t);
    // Lift the hilt clear of the rider before drawing it back.
    sample.right_hand.forward += 0.10F * 4.0F * t * (1.0F - t);
    sample.torso_twist = -0.05F * t;
    sample.torso_commit = -0.02F * t;
    sample.shoulder_dip = 0.04F * t;
    sample.debug_label = "sword_chamber";
    return sample;
  }
  if (attack_phase < 0.42F) {
    float const t = smoothstep((attack_phase - 0.22F) / 0.20F);
    sample.right_hand = lerp(chamber_pos, apex_pos, t);
    sample.torso_twist = -0.05F;
    sample.forward_lean = 0.02F * t;
    sample.torso_commit = -0.02F + 0.06F * t;
    sample.counter_lift = 0.02F * t;
    sample.shoulder_dip = 0.04F + 0.03F * t;
    sample.debug_label = "sword_apex";
    return sample;
  }
  if (attack_phase < 0.68F) {
    float const t = smoothstep((attack_phase - 0.42F) / 0.26F);
    sample.right_hand = lerp(apex_pos, strike_pos, t);
    sample.torso_twist = -0.05F + 0.17F * t;
    sample.side_lean = 0.11F * t;
    sample.forward_lean = 0.02F + 0.08F * t;
    sample.torso_commit = 0.04F + 0.12F * t;
    sample.counter_lift = 0.02F + 0.06F * t;
    sample.shoulder_dip = 0.07F - 0.12F * t;
    sample.left_hand_up_offset = -0.02F - 0.05F * t;
    sample.debug_label = "sword_strike";
    return sample;
  }
  if (attack_phase < 0.84F) {
    float const t = smoothstep((attack_phase - 0.68F) / 0.16F);
    sample.right_hand = lerp(strike_pos, followthrough_pos, t);
    sample.torso_twist = 0.12F - 0.03F * t;
    sample.side_lean = 0.11F - 0.04F * t;
    sample.forward_lean = 0.10F - 0.03F * t;
    sample.torso_commit = 0.16F - 0.04F * t;
    sample.counter_lift = 0.08F - 0.02F * t;
    sample.shoulder_dip = -0.05F;
    sample.left_hand_up_offset = -0.07F + 0.03F * t;
    sample.debug_label = "sword_followthrough";
    return sample;
  }
  float const t = smoothstep((attack_phase - 0.84F) / 0.16F);
  sample.right_hand = lerp(followthrough_pos, rest_pos, t);
  sample.torso_twist = 0.09F * (1.0F - t);
  sample.side_lean = 0.07F * (1.0F - t);
  sample.forward_lean = 0.07F * (1.0F - t);
  sample.torso_commit = 0.12F * (1.0F - t);
  sample.counter_lift = 0.06F * (1.0F - t);
  sample.shoulder_dip = -0.05F * (1.0F - t);
  sample.left_hand_up_offset = -0.04F + 0.02F * t;
  sample.debug_label = "sword_recover";
  return sample;
}

auto resolve_mounted_spear_thrust_pose(
    const MountedSpearThrustPoseInputs& inputs) noexcept
    -> MountedSpearThrustPoseSample {
  float const attack_phase = std::clamp(inputs.attack_phase, 0.0F, 1.0F);

  constexpr SpearKey guard{{0.12F, 0.24F, 0.15F}, {1.0F, 0.055F, 0.02F}};
  constexpr SpearKey couch{{0.02F, 0.24F, 0.10F}, {1.0F, 0.055F, -0.06F}};
  constexpr SpearKey thrust{{0.49F, 0.22F, 0.04F}, {1.0F, 0.012F, -0.30F}};
  constexpr SpearKey extended{{0.52F, 0.21F, -0.02F}, {1.0F, 0.006F, -0.38F}};

  // Level the point and commit the shoulder before the active window closes.
  constexpr float contact = 0.44F;
  // Lower the chin into the charge and track the point through extension.
  float const head_tilt =
      0.10F * smoothstep(attack_phase / 0.20F) +
      0.20F * smoothstep((attack_phase - 0.24F) / (contact - 0.24F)) -
      0.30F * smoothstep((attack_phase - 0.56F) / 0.38F);
  auto const aim = [head_tilt](SpearKey from, SpearKey to, float t) {
    return MountedSpearThrustPoseSample{.right_hand = lerp(from.hand, to.hand, t),
                                        .left_hand = {0.26F, -0.08F, 0.02F},
                                        .head_forward_tilt = head_tilt,
                                        .spear_direction =
                                            lerp(from.direction, to.direction, t)};
  };

  if (attack_phase < 0.30F) {
    bool const drawing = attack_phase < 0.20F;
    float const t = drawing ? smoothstep(attack_phase / 0.20F) : 1.0F;
    auto sample = aim(guard, couch, t);
    sample.torso_compression = 0.03F * t;
    sample.forward_lean = 0.04F * t;
    sample.debug_label = drawing ? "spear_couch" : "spear_tension";
    return sample;
  }
  if (attack_phase < contact) {
    float const t = smoothstep((attack_phase - 0.30F) / (contact - 0.30F));
    auto sample = aim(couch, thrust, t);
    sample.forward_lean = 0.04F + 0.10F * t;
    sample.torso_twist = 0.05F * t;
    sample.shoulder_drop = 0.04F * t;
    sample.torso_compression = 0.03F * (1.0F - t * 0.5F);
    sample.debug_label = "spear_thrust";
    return sample;
  }
  if (attack_phase < 0.65F) {
    float const t = smoothstep((attack_phase - contact) / (0.65F - contact));
    auto sample = aim(thrust, extended, t);
    sample.forward_lean = 0.14F;
    sample.torso_twist = 0.05F;
    sample.shoulder_drop = 0.04F;
    sample.torso_compression = 0.015F * (1.0F - t);
    sample.debug_label = "spear_extend";
    return sample;
  }
  float const t = smoothstep((attack_phase - 0.65F) / 0.35F);
  auto sample = aim(extended, guard, t);
  sample.forward_lean = 0.14F * (1.0F - t);
  sample.torso_twist = 0.05F * (1.0F - t);
  sample.shoulder_drop = 0.04F * (1.0F - t);
  sample.debug_label = "spear_recover";
  return sample;
}

auto resolve_mounted_spear_guard_pose(
    const MountedSpearGuardPoseInputs& inputs) noexcept -> MountedSpearGuardPoseSample {
  switch (inputs.grip) {
  case MountedSpearGuardGrip::Couched:
    return {.right_hand = {-0.10F, 0.24F, 0.10F},
            .left_hand_uses_rein = true,
            .left_rein_slack = 0.35F,
            .left_rein_tension = 0.20F,
            .spear_direction = {1.0F, 0.14F, 0.03F}};
  case MountedSpearGuardGrip::TwoHanded:
    return {.right_hand = {0.02F, 0.20F, 0.12F},
            .left_hand = {0.30F, 0.12F, 0.16F},
            .spear_direction = {1.0F, -0.27F, 0.14F}};
  case MountedSpearGuardGrip::Overhand:
    return {.right_hand = {0.0F, 0.20F, 0.55F},
            .left_hand_uses_rein = true,
            .left_rein_slack = 0.30F,
            .left_rein_tension = 0.30F,
            .spear_direction = {1.0F, 0.10F, -0.30F}};
  case MountedSpearGuardGrip::Upright:
    return {.right_hand = {0.10F, 0.26F, 0.04F},
            .left_hand_uses_rein = true,
            .left_rein_slack = 0.40F,
            .left_rein_tension = 0.15F,
            .spear_direction = {0.30F, 0.03F, 1.0F},
            .debug_label = "spear_upright"};
  }
  return {};
}

auto resolve_mounted_bow_draw_pose(const MountedBowDrawPoseInputs& inputs) noexcept
    -> MountedBowDrawPoseSample {
  float const draw_phase = std::clamp(inputs.draw_phase, 0.0F, 1.0F);

  constexpr MountedSeatOffset bow_hold_pos{0.38F, -0.10F, 0.42F};
  constexpr MountedSeatOffset draw_start_pos{0.34F, 0.02F, 0.40F};
  constexpr MountedSeatOffset draw_end_pos{0.04F, 0.16F, 0.46F};
  constexpr MountedSeatOffset release_pos{-0.01F, 0.18F, 0.48F};

  if (draw_phase < 0.30F) {
    float const t = smoothstep(draw_phase / 0.30F);
    return {bow_hold_pos, lerp(draw_start_pos, draw_end_pos, t), -0.015F * (1.0F - t)};
  }
  if (draw_phase < 0.65F) {
    return {bow_hold_pos, draw_end_pos};
  }
  if (draw_phase < 0.72F) {
    float const t = smoothstep((draw_phase - 0.65F) / 0.07F);
    return {bow_hold_pos, lerp(draw_end_pos, release_pos, t)};
  }
  float const t = smoothstep((draw_phase - 0.72F) / 0.28F);
  return {bow_hold_pos, lerp(release_pos, draw_start_pos, t), -0.015F * t};
}

auto resolve_mounted_shield_defense_pose(
    const MountedShieldDefensePoseInputs& inputs) noexcept
    -> MountedShieldDefensePoseSample {
  if (inputs.raised) {
    return {
        .left_hand = {0.32F, -0.31F, 0.31F},
        .right_rein_slack = 0.15F,
        .right_rein_tension = 0.45F,
    };
  }
  return {.left_hand = {0.16F, -0.27F, 0.16F}};
}

} // namespace Animation
