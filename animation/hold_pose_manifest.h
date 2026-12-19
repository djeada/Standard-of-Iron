#pragma once

#include <cstdint>

#include "attack_pose_manifest.h"
#include "guard_manifest.h"

namespace Animation {

enum class HumanoidHeldPoseKind : std::uint8_t {
  SpearIdle,
  SpearBrace,
  BowReady,
  BowRest,
  BowCarry,
  SwordShieldCarry,
  CasterChannel,
  StaveCarry,
  ResourceCarry,

  WadeSwordShield,
  WadeSpear,
  WadeHandsHigh,
};

inline constexpr float k_resource_carry_hand_y_from_shoulder = -0.325F;
inline constexpr float k_resource_carry_hand_z = 0.38F;
inline constexpr float k_resource_carry_hand_half_span = 0.21F;
inline constexpr float k_resource_carry_load_y_from_shoulder = -0.245F;
inline constexpr float k_resource_carry_load_z = 0.40F;

struct HumanoidHeldPoseInputs {
  HumanoidHeldPoseKind kind{HumanoidHeldPoseKind::BowReady};
  float shoulder_y{0.0F};
  bool moving{false};
  bool running{false};
  float sample_time{0.0F};
  float cycle_phase{0.0F};
};

struct HumanoidHeldPoseSample {
  PoseVec3 right_hand{};
  PoseVec3 left_hand{};

  bool has_blade_direction{false};
  PoseVec3 blade_direction{};

  bool has_offhand_axis{false};
  PoseVec3 offhand_axis{};
  bool use_offhand_spear_grip{false};
  PoseVec3 offhand_spear_direction{0.05F, 0.55F, 0.85F};
  float offhand_along_offset{0.0F};
  float offhand_y_drop{0.0F};
  float offhand_lateral_offset{0.0F};
  bool clamp_left_hand_x_min{false};
  float left_hand_x_min{0.0F};
  bool clamp_left_hand_y_max{false};
  float left_hand_y_max{0.0F};
  float left_hand_z_delta{0.0F};

  float shoulder_l_x_delta{0.0F};
  float shoulder_r_x_delta{0.0F};
  float shoulder_l_y_delta{0.0F};
  float shoulder_r_y_delta{0.0F};
  float shoulder_l_z_delta{0.0F};
  float shoulder_r_z_delta{0.0F};
  float neck_z_delta{0.0F};
  float head_y_delta{0.0F};
  float head_z_delta{0.0F};
};

struct HumanoidGuardStanceInputs {
  ShieldFormationPose pose{ShieldFormationPose::GuardDefault};
  float amount{1.0F};
  float shoulder_y{0.0F};
  // How far the shoulders have already sunk below standing, for a man who
  // kneels into his place in a shell.
  float kneel_drop{0.0F};
};

struct HumanoidGuardStanceSample {
  bool active{false};
  float blend_amount{0.0F};
  PoseVec3 right_hand{};
  PoseVec3 left_hand{};
  PoseVec3 shoulder_l_delta{};
  PoseVec3 shoulder_r_delta{};
  PoseVec3 neck_delta{};
  PoseVec3 head_delta{};
  // How the shield hand turns its grip in a shell: the shield's long axis and
  // its right edge, in body space. The painted face looks along right x up.
  // Left at zero, the hand keeps the grip its stance gives it.
  bool turns_shield{false};
  PoseVec3 shield_up{};
  PoseVec3 shield_right{};
  PoseVec3 blade_direction{0.28F, 0.45F, 0.85F};
};

[[nodiscard]] auto resolve_humanoid_held_pose(
    const HumanoidHeldPoseInputs& inputs) noexcept -> HumanoidHeldPoseSample;

[[nodiscard]] auto resolve_humanoid_guard_stance_pose(
    const HumanoidGuardStanceInputs& inputs) noexcept -> HumanoidGuardStanceSample;

} // namespace Animation
