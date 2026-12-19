#pragma once

#include <cstdint>

#include "combat_contact.h"
#include "pose_manifest.h"

namespace Animation {

enum class HumanoidReadyWeapon : std::uint8_t {
  None = 0,
  SwordAndShield,
  Spear,
};

struct HumanoidReadyStanceInputs {
  float phase{0.0F};
  HumanoidReadyWeapon weapon{HumanoidReadyWeapon::None};
};

struct HumanoidReadyStanceSample {
  float crouch{0.0F};
  float torso_forward{0.0F};
  float torso_side{0.0F};
  float torso_twist{0.0F};
  float hip_twist{0.0F};
  float sway_x{0.0F};
  float sway_z{0.0F};
  float weapon_phase{0.0F};
  float shield_raise{0.0F};
  PoseVec3 foot_l_delta{};
  PoseVec3 foot_r_delta{};
};

struct HumanoidReactionPoseInputs {
  HitReactionKind kind{HitReactionKind::Flinch};
  float phase{0.0F};
  HumanoidReadyWeapon weapon{HumanoidReadyWeapon::None};
};

struct HumanoidReactionPoseSample {
  float envelope{0.0F};
  float crouch{0.0F};
  float torso_forward{0.0F};
  float torso_side{0.0F};
  float torso_twist{0.0F};
  float hip_twist{0.0F};
  float flinch{0.0F};
  float shield_raise{0.0F};
  float head_back{0.0F};
  float weapon_phase{0.0F};
  PoseVec3 pelvis_delta{};
  PoseVec3 foot_l_delta{};
  PoseVec3 foot_r_delta{};
  float foot_pitch_l{0.0F};
  float foot_pitch_r{0.0F};
  PoseVec3 hand_l_delta{};
  PoseVec3 hand_r_delta{};
};

[[nodiscard]] auto resolve_humanoid_ready_stance(
    const HumanoidReadyStanceInputs& inputs) noexcept -> HumanoidReadyStanceSample;

[[nodiscard]] auto resolve_humanoid_reaction_pose(
    const HumanoidReactionPoseInputs& inputs) noexcept -> HumanoidReactionPoseSample;

} // namespace Animation
