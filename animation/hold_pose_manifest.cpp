#include "hold_pose_manifest.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Animation {

auto resolve_humanoid_held_pose(const HumanoidHeldPoseInputs& inputs) noexcept
    -> HumanoidHeldPoseSample {
  float const shoulder_y = inputs.shoulder_y;
  float const run_mix = inputs.running ? 1.0F : 0.0F;
  float const march_mix = inputs.moving && !inputs.running ? 1.0F : 0.0F;
  float const hold_cycle =
      std::sin(inputs.sample_time * (2.0F * std::numbers::pi_v<float>) / 1.8F);
  HumanoidHeldPoseSample sample{};

  switch (inputs.kind) {
  case HumanoidHeldPoseKind::SpearIdle:

    sample.right_hand = {
        0.26F - 0.04F * run_mix - 0.02F * march_mix,
        shoulder_y - 0.36F - 0.04F * run_mix - 0.04F * march_mix,
        0.10F + 0.14F * run_mix - 0.02F * march_mix,
    };
    sample.use_offhand_spear_grip = true;
    sample.offhand_spear_direction = inputs.running  ? PoseVec3{0.030F, 0.420F, 0.907F}
                                     : inputs.moving ? PoseVec3{0.035F, 0.860F, 0.509F}
                                                     : PoseVec3{0.040F, 0.616F, 0.787F};
    sample.offhand_along_offset = 0.44F - 0.06F * run_mix;
    sample.offhand_y_drop = 0.0F;
    sample.offhand_lateral_offset = -0.04F;
    sample.clamp_left_hand_x_min = true;
    sample.left_hand_x_min = 0.10F;
    sample.clamp_left_hand_y_max = true;
    sample.left_hand_y_max = shoulder_y + 0.12F;
    sample.shoulder_r_x_delta = 0.025F;
    sample.shoulder_l_x_delta = 0.015F;
    sample.shoulder_r_y_delta = -0.025F * run_mix;
    sample.shoulder_l_y_delta = -0.015F * run_mix;
    sample.shoulder_r_z_delta = 0.025F + 0.045F * run_mix;
    sample.shoulder_l_z_delta = 0.020F + 0.040F * run_mix;
    sample.neck_z_delta = 0.035F * run_mix;
    sample.head_y_delta = -0.010F * run_mix;
    sample.head_z_delta = 0.030F * run_mix;
    break;
  case HumanoidHeldPoseKind::SpearBrace:
    sample.right_hand = {
        0.30F, shoulder_y - 0.30F - 0.006F * hold_cycle, 0.46F + 0.014F * hold_cycle};
    sample.use_offhand_spear_grip = true;
    sample.offhand_spear_direction = {0.0453777F, 0.4174751F, 0.9075546F};
    sample.offhand_along_offset = -0.24F;
    sample.offhand_y_drop = 0.045F;
    sample.offhand_lateral_offset = -0.04F;
    sample.left_hand_z_delta = 0.03F;
    sample.shoulder_r_y_delta = -0.05F;
    sample.shoulder_l_y_delta = -0.03F;
    sample.shoulder_r_z_delta = 0.08F;
    sample.shoulder_l_z_delta = 0.06F;
    sample.neck_z_delta = 0.07F + 0.006F * hold_cycle;
    sample.head_z_delta = 0.06F;
    sample.head_y_delta = -0.01F;
    break;
  case HumanoidHeldPoseKind::BowReady:
    sample.right_hand = {
        0.19F, shoulder_y - 0.07F + 0.008F * hold_cycle, 0.62F - 0.008F * hold_cycle};
    sample.left_hand = {
        -0.07F, shoulder_y - 0.03F + 0.006F * hold_cycle, 0.24F + 0.005F * hold_cycle};
    sample.shoulder_r_z_delta = 0.11F;
    sample.shoulder_l_y_delta = 0.01F;
    sample.shoulder_r_y_delta = -0.05F;
    sample.shoulder_l_z_delta = -0.01F;
    sample.neck_z_delta = 0.03F;
    sample.head_z_delta = 0.02F;
    sample.head_y_delta = -0.01F + 0.004F * hold_cycle;
    break;
  case HumanoidHeldPoseKind::BowRest: {
    float const phase_rad = inputs.cycle_phase * (2.0F * std::numbers::pi_v<float>);
    float const breath = std::sin(phase_rad);
    float const sway = std::cos(phase_rad);
    sample.right_hand = {
        0.23F + 0.005F * sway,
        shoulder_y - 0.31F + 0.008F * breath,
        0.29F + 0.006F * breath,
    };
    sample.left_hand = {
        -0.20F - 0.004F * sway,
        shoulder_y - 0.41F + 0.005F * breath,
        0.16F - 0.005F * sway,
    };
    sample.shoulder_r_x_delta = 0.018F;
    sample.shoulder_r_z_delta = 0.042F;
    sample.shoulder_l_z_delta = -0.010F;
    sample.shoulder_r_y_delta = -0.016F;
    sample.shoulder_l_y_delta = -0.006F;
    sample.neck_z_delta = 0.024F;
    sample.head_z_delta = 0.016F;
    sample.head_y_delta = -0.006F + 0.003F * breath;
    break;
  }
  case HumanoidHeldPoseKind::BowCarry: {
    sample.right_hand = {
        0.22F - 0.025F * run_mix,
        shoulder_y - 0.27F - 0.035F * run_mix,
        0.20F + 0.09F * run_mix,
    };
    sample.left_hand = {
        -0.21F + 0.020F * run_mix,
        shoulder_y - 0.34F + 0.055F * run_mix,
        0.13F + 0.08F * run_mix,
    };
    sample.shoulder_r_x_delta = 0.015F;
    sample.shoulder_r_y_delta = -0.018F * run_mix;
    sample.shoulder_l_y_delta = -0.012F * run_mix;
    sample.shoulder_r_z_delta = 0.025F + 0.035F * run_mix;
    sample.shoulder_l_z_delta = 0.015F + 0.035F * run_mix;
    sample.neck_z_delta = 0.015F + 0.028F * run_mix;
    sample.head_y_delta = -0.008F - 0.008F * run_mix;
    sample.head_z_delta = 0.012F + 0.024F * run_mix;
    break;
  }
  case HumanoidHeldPoseKind::CasterChannel: {

    float const bob = 0.006F * hold_cycle;
    sample.right_hand = {
        0.075F - 0.015F * run_mix,
        shoulder_y - 0.40F - 0.085F * run_mix + bob,
        0.22F + 0.10F * run_mix,
    };
    sample.left_hand = {
        -0.075F + 0.015F * run_mix,
        shoulder_y - 0.40F - 0.085F * run_mix + bob,
        0.22F + 0.10F * run_mix,
    };
    sample.shoulder_r_z_delta = 0.03F - 0.010F * run_mix;
    sample.shoulder_l_z_delta = 0.03F - 0.010F * run_mix;
    sample.shoulder_r_y_delta = -0.01F - 0.020F * run_mix;
    sample.shoulder_l_y_delta = -0.01F - 0.020F * run_mix;
    sample.neck_z_delta = 0.015F + 0.025F * run_mix;
    sample.head_z_delta = 0.010F + 0.020F * run_mix;
    sample.head_y_delta = -0.012F - 0.008F * run_mix;
    break;
  }
  case HumanoidHeldPoseKind::StaveCarry: {

    float const bob = 0.012F * hold_cycle;
    sample.right_hand = {
        0.31F - 0.035F * run_mix,
        shoulder_y - 0.13F - 0.07F * run_mix,
        0.28F + 0.12F * run_mix,
    };
    sample.left_hand = {
        -0.16F + 0.025F * run_mix,
        shoulder_y + 0.055F - 0.075F * run_mix + bob,
        0.44F + 0.08F * run_mix,
    };
    sample.shoulder_r_x_delta = 0.02F;
    sample.shoulder_r_z_delta = 0.03F + 0.035F * run_mix;
    sample.shoulder_l_z_delta = 0.07F + 0.025F * run_mix;
    sample.shoulder_l_y_delta = 0.01F - 0.025F * run_mix;
    sample.shoulder_r_y_delta = -0.020F * run_mix;
    sample.neck_z_delta = 0.02F + 0.025F * run_mix;
    sample.head_z_delta = 0.015F + 0.020F * run_mix;
    sample.head_y_delta = -0.010F * run_mix;
    break;
  }
  case HumanoidHeldPoseKind::SwordShieldCarry: {
    float const moving_mix = inputs.moving ? 1.0F : 0.0F;
    sample.right_hand = {
        0.38F + moving_mix * 0.03F - run_mix * 0.09F - march_mix * 0.11F,
        shoulder_y - 0.14F - moving_mix * 0.05F - run_mix * 0.07F - march_mix * 0.19F,
        0.52F + moving_mix * 0.06F + run_mix * 0.09F - march_mix * 0.30F};
    sample.left_hand = {
        -0.32F - moving_mix * 0.03F + run_mix * 0.07F + march_mix * 0.04F,
        shoulder_y - 0.16F - moving_mix * 0.03F + run_mix * 0.09F - march_mix * 0.12F,
        0.28F + moving_mix * 0.05F + run_mix * 0.13F - march_mix * 0.09F};
    sample.shoulder_r_y_delta = -0.020F * run_mix;
    sample.shoulder_l_y_delta = -0.010F * run_mix;
    sample.shoulder_r_z_delta = 0.045F * run_mix;
    sample.shoulder_l_z_delta = 0.055F * run_mix;
    sample.neck_z_delta = 0.035F * run_mix;
    sample.head_y_delta = -0.010F * run_mix;
    sample.head_z_delta = 0.030F * run_mix;

    sample.has_blade_direction = true;
    sample.blade_direction = {0.05F,
                              0.985F - 0.030F * march_mix,
                              0.17F + 0.03F * run_mix + 0.10F * march_mix};

    sample.has_offhand_axis = true;
    sample.offhand_axis = {-0.10F - 0.04F * run_mix + 0.04F * march_mix,
                           0.98F,
                           0.17F + 0.06F * run_mix - 0.07F * march_mix};
    break;
  }
  case HumanoidHeldPoseKind::WadeSwordShield: {
    float const bob = 0.010F * hold_cycle;
    sample.right_hand = {0.27F, shoulder_y + 0.17F + bob, 0.15F};
    sample.left_hand = {-0.25F, shoulder_y - 0.02F - bob, 0.33F};
    sample.has_blade_direction = true;
    sample.blade_direction = {0.10F, 0.94F, 0.32F};
    sample.has_offhand_axis = true;
    sample.offhand_axis = {-0.08F, 0.97F, 0.22F};
    sample.shoulder_r_y_delta = 0.035F;
    sample.shoulder_l_y_delta = 0.015F;
    sample.shoulder_r_z_delta = 0.02F;
    sample.shoulder_l_z_delta = 0.05F;
    sample.neck_z_delta = 0.035F;
    sample.head_z_delta = 0.025F;
    sample.head_y_delta = -0.008F;
    break;
  }
  case HumanoidHeldPoseKind::WadeSpear: {
    float const bob = 0.010F * hold_cycle;
    sample.right_hand = {0.17F, shoulder_y + 0.20F + bob, 0.02F};
    sample.use_offhand_spear_grip = true;
    sample.offhand_spear_direction = {0.030F, 0.150F, 0.988F};
    sample.offhand_along_offset = 0.40F;
    sample.offhand_y_drop = 0.0F;
    sample.offhand_lateral_offset = -0.10F;
    sample.shoulder_r_y_delta = 0.040F;
    sample.shoulder_l_y_delta = 0.030F;
    sample.shoulder_r_z_delta = 0.02F;
    sample.shoulder_l_z_delta = 0.03F;
    sample.neck_z_delta = 0.030F;
    sample.head_z_delta = 0.020F;
    sample.head_y_delta = -0.006F;
    break;
  }
  case HumanoidHeldPoseKind::WadeHandsHigh: {
    float const bob = 0.010F * hold_cycle;
    sample.right_hand = {0.21F, shoulder_y + 0.14F + bob, 0.17F};
    sample.left_hand = {-0.19F, shoulder_y + 0.15F - bob, 0.19F};
    sample.shoulder_r_y_delta = 0.030F;
    sample.shoulder_l_y_delta = 0.030F;
    sample.shoulder_r_z_delta = 0.02F;
    sample.shoulder_l_z_delta = 0.02F;
    sample.neck_z_delta = 0.030F;
    sample.head_z_delta = 0.020F;
    sample.head_y_delta = -0.006F;
    break;
  }
  case HumanoidHeldPoseKind::ResourceCarry: {
    float const bob = 0.006F * hold_cycle;
    float const hand_y = shoulder_y + k_resource_carry_hand_y_from_shoulder;
    sample.right_hand = {
        k_resource_carry_hand_half_span, hand_y + bob, k_resource_carry_hand_z};
    sample.left_hand = {
        -k_resource_carry_hand_half_span, hand_y - bob, k_resource_carry_hand_z};
    sample.shoulder_r_z_delta = 0.035F;
    sample.shoulder_l_z_delta = 0.035F;
    sample.neck_z_delta = 0.012F;
    break;
  }
  }

  if (march_mix > 0.0F) {
    float const sway =
        std::sin((inputs.cycle_phase - 0.30F) * 2.0F * std::numbers::pi_v<float>);
    float const settle =
        std::cos((inputs.cycle_phase - 0.30F) * 4.0F * std::numbers::pi_v<float>);
    switch (inputs.kind) {
    case HumanoidHeldPoseKind::SwordShieldCarry:
      sample.right_hand.z -= 0.050F * sway;
      sample.right_hand.y -= 0.012F * sway + 0.008F * settle;
      sample.left_hand.z += 0.022F * sway;
      sample.left_hand.y -= 0.008F * settle;

      sample.offhand_axis.z += 0.025F * sway;
      sample.offhand_axis.x += 0.012F * settle;
      break;
    case HumanoidHeldPoseKind::SpearIdle:
      sample.right_hand.z -= 0.035F * sway;
      sample.right_hand.y -= 0.008F * settle;
      break;
    case HumanoidHeldPoseKind::BowCarry:
      sample.right_hand.z -= 0.038F * sway;
      sample.right_hand.y -= 0.009F * settle;
      sample.left_hand.z += 0.075F * sway;
      sample.left_hand.y += 0.018F * std::abs(sway);
      break;
    default:
      break;
    }
  }

  if (inputs.running) {

    float const pump =
        std::sin((inputs.cycle_phase - 0.30F) * 2.0F * std::numbers::pi_v<float>);
    float const bounce = 0.018F * std::cos((inputs.cycle_phase - 0.40F) * 4.0F *
                                           std::numbers::pi_v<float>);
    switch (inputs.kind) {
    case HumanoidHeldPoseKind::SwordShieldCarry:
      sample.right_hand.z -= 0.10F * pump;
      sample.right_hand.y -= 0.035F * pump;
      sample.left_hand.z += 0.030F * pump;
      sample.left_hand.y += 0.012F * pump;
      sample.offhand_axis.z += 0.035F * pump;
      break;
    case HumanoidHeldPoseKind::SpearIdle:
      sample.right_hand.z -= 0.045F * pump;
      sample.right_hand.y += bounce;
      break;
    case HumanoidHeldPoseKind::BowCarry:
      sample.right_hand.z -= 0.055F * pump;
      sample.right_hand.y += bounce * 0.85F;
      sample.left_hand.z += 0.105F * pump;
      sample.left_hand.y += bounce + 0.030F * pump;
      break;
    case HumanoidHeldPoseKind::CasterChannel:
    case HumanoidHeldPoseKind::StaveCarry:
      sample.right_hand.z -= 0.065F * pump;
      sample.left_hand.z += 0.065F * pump;
      sample.right_hand.y += bounce - 0.025F * pump;
      sample.left_hand.y += bounce + 0.025F * pump;
      break;
    default:
      break;
    }
  }

  return sample;
}

auto resolve_humanoid_guard_stance_pose(
    const HumanoidGuardStanceInputs& inputs) noexcept -> HumanoidGuardStanceSample {
  float const amount = std::clamp(inputs.amount, 0.0F, 1.0F);
  if (amount <= 1.0e-4F) {
    return {};
  }

  float const shoulder_y = inputs.shoulder_y;
  HumanoidGuardStanceSample sample{};
  sample.active = true;
  sample.blend_amount = amount;
  sample.right_hand = {0.20F, shoulder_y - 0.20F, 0.24F};
  sample.left_hand = {-0.12F, shoulder_y + 0.10F, 0.54F};
  sample.shoulder_l_delta = {0.0F, 0.04F * amount, 0.14F * amount};
  sample.shoulder_r_delta = {0.0F, -0.03F * amount, 0.06F * amount};
  sample.neck_delta = {0.0F, -0.01F * amount, 0.09F * amount};
  sample.head_delta = {0.0F, -0.01F * amount, 0.07F * amount};

  // A Roman shell is built to one height. Every man kneels alike. The front
  // rank plants its shields upright, the files inside lay theirs flat as roof
  // tiles that lap the rank behind, the flank files tip theirs outward so the
  // roof domes, and the rear rank closes it with a last row that dips over the
  // backs. One shield covers one man: a flank shield held as a side wall leaves
  // his own head bare.
  float const kneeling_shoulder_y = shoulder_y - inputs.kneel_drop;
  constexpr PoseVec3 k_roof_slope{0.0F, 0.174F, -0.985F};
  constexpr PoseVec3 k_shell_blade{0.05F, 0.57F, 0.82F};
  auto const tuck_under_the_roof = [&]() {
    sample.right_hand = {0.24F, kneeling_shoulder_y - 0.25F, -0.03F};
    sample.shoulder_r_delta = {0.0F, -0.04F * amount, 0.03F * amount};
    sample.neck_delta = {0.0F, -0.04F * amount, 0.10F * amount};
    sample.head_delta = {0.0F, -0.05F * amount, 0.08F * amount};
    sample.turns_shield = true;
    sample.blade_direction = k_shell_blade;
  };

  switch (inputs.pose) {
  case ShieldFormationPose::RomanTop:
    tuck_under_the_roof();
    sample.left_hand = {-0.06F, kneeling_shoulder_y + 0.42F, 0.36F};
    sample.shoulder_l_delta = {0.0F, 0.10F * amount, 0.06F * amount};
    sample.shield_up = k_roof_slope;
    sample.shield_right = {1.0F, 0.09F, 0.0F};
    break;
  case ShieldFormationPose::RomanFront:
    if (inputs.kneel_drop > 0.0F) {
      tuck_under_the_roof();
      sample.left_hand = {-0.10F, kneeling_shoulder_y - 0.26F, 0.32F};
      sample.shoulder_l_delta = {0.0F, 0.04F * amount, 0.15F * amount};
      sample.shield_up = {0.0F, 0.995F, -0.10F};
      sample.shield_right = {1.0F, 0.0F, 0.0F};
      break;
    }
    sample.right_hand = {0.20F, shoulder_y - 0.20F, 0.20F};
    sample.left_hand = {-0.08F, shoulder_y - 0.04F, 0.52F};
    sample.shoulder_l_delta = {0.0F, 0.06F * amount, 0.17F * amount};
    sample.shoulder_r_delta = {0.0F, -0.05F * amount, 0.05F * amount};
    sample.neck_delta = {0.0F, -0.02F * amount, 0.11F * amount};
    sample.head_delta = {0.0F, -0.03F * amount, 0.08F * amount};
    break;
  case ShieldFormationPose::CarthageFront:
    sample.right_hand = {0.20F, shoulder_y - 0.08F, 0.26F};
    sample.left_hand = {-0.14F, shoulder_y + 0.26F, 0.34F};
    sample.shoulder_l_delta = {0.0F, 0.06F * amount, 0.18F * amount};
    sample.shoulder_r_delta = {0.0F, -0.03F * amount, 0.08F * amount};
    sample.neck_delta = {0.0F, -0.02F * amount, 0.09F * amount};
    sample.head_delta = {0.0F, -0.02F * amount, 0.06F * amount};
    break;
  case ShieldFormationPose::RomanLeft:
    tuck_under_the_roof();
    sample.left_hand = {-0.04F, kneeling_shoulder_y + 0.40F, 0.36F};
    sample.shoulder_l_delta = {0.0F, 0.10F * amount, 0.06F * amount};
    sample.shield_up = k_roof_slope;
    sample.shield_right = {0.966F, 0.259F, 0.0F};
    break;
  case ShieldFormationPose::RomanRight:
    tuck_under_the_roof();
    sample.left_hand = {-0.09F, kneeling_shoulder_y + 0.40F, 0.36F};
    sample.shoulder_l_delta = {0.0F, 0.10F * amount, 0.06F * amount};
    sample.shield_up = k_roof_slope;
    sample.shield_right = {0.966F, -0.259F, 0.0F};
    break;
  case ShieldFormationPose::RomanRear:
    tuck_under_the_roof();
    sample.left_hand = {-0.06F, kneeling_shoulder_y + 0.40F, 0.20F};
    sample.shoulder_l_delta = {0.0F, 0.10F * amount, 0.04F * amount};
    sample.shield_up = {0.0F, -0.174F, -0.985F};
    sample.shield_right = {1.0F, 0.09F, 0.0F};
    break;
  case ShieldFormationPose::CarthageLeft:
    sample.right_hand = {0.18F, shoulder_y - 0.20F, 0.16F};
    sample.left_hand = {-0.42F, shoulder_y + 0.16F, 0.22F};
    sample.shoulder_l_delta = {-0.06F * amount, 0.05F * amount, 0.06F * amount};
    sample.shoulder_r_delta = {0.0F, -0.04F * amount, 0.05F * amount};
    sample.neck_delta = {-0.02F * amount, -0.02F * amount, 0.05F * amount};
    sample.head_delta = {-0.02F * amount, -0.02F * amount, 0.04F * amount};
    break;
  case ShieldFormationPose::CarthageRight:
    sample.right_hand = {0.22F, shoulder_y - 0.20F, 0.16F};
    sample.left_hand = {0.30F, shoulder_y + 0.16F, 0.22F};
    sample.shoulder_l_delta = {0.08F * amount, 0.05F * amount, 0.06F * amount};
    sample.shoulder_r_delta = {0.02F * amount, -0.04F * amount, 0.05F * amount};
    sample.neck_delta = {0.02F * amount, -0.02F * amount, 0.05F * amount};
    sample.head_delta = {0.02F * amount, -0.02F * amount, 0.04F * amount};
    break;
  case ShieldFormationPose::GuardDefault:
  case ShieldFormationPose::None:
    break;
  }

  return sample;
}

} // namespace Animation
