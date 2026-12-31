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

struct HumanoidReactionPoseInputs {
  HitReactionKind kind{HitReactionKind::Flinch};
  float phase{0.0F};
  HumanoidReadyWeapon weapon{HumanoidReadyWeapon::None};
};

// How a man holds himself while he fights: in his guard between the blows, or under
// a blow that disturbs it.
struct HumanoidFightPoseSample {
  float weapon_phase{0.0F};
  float shield_raise{0.0F};
  float flinch{0.0F};
  float crouch{0.0F};
  float torso_forward{0.0F};
  float torso_side{0.0F};
  float torso_twist{0.0F};
  float hip_twist{0.0F};
  float head_back{0.0F};
  // The hips alone, under a still chest.
  PoseVec3 hip_sway{};
  // The whole trunk over the feet.
  PoseVec3 body_delta{};
  PoseVec3 foot_l_delta{};
  PoseVec3 foot_r_delta{};
  float foot_pitch_l{0.0F};
  float foot_pitch_r{0.0F};
  PoseVec3 hand_l_delta{};
  PoseVec3 hand_r_delta{};
};

[[nodiscard]] auto resolve_humanoid_ready_stance(
    const HumanoidReadyStanceInputs& inputs) noexcept -> HumanoidFightPoseSample;

// Behind his guard, on bent knees. `driven_in` is how far a blow he stops with it has
// driven it back at him, from 0 to 1.
[[nodiscard]] auto resolve_humanoid_guard_stance(
    const HumanoidReadyStanceInputs& inputs,
    float driven_in = 0.0F) noexcept -> HumanoidFightPoseSample;

// The blow comes in on his guard at the start of the phase and he has it up again at
// the end.
[[nodiscard]] auto resolve_humanoid_guard_struck_pose(
    const HumanoidReadyStanceInputs& inputs) noexcept -> HumanoidFightPoseSample;

// Every blow meets him in his guard and leaves him in it.
[[nodiscard]] auto resolve_humanoid_reaction_pose(
    const HumanoidReactionPoseInputs& inputs) noexcept -> HumanoidFightPoseSample;

} // namespace Animation
