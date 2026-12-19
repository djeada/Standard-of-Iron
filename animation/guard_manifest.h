#pragma once

#include <cstdint>

namespace Animation {

enum class ShieldFormationPose : std::uint8_t {
  None = 0,
  GuardDefault,
  RomanFront,
  RomanTop,
  CarthageFront,
  RomanLeft,
  RomanRight,
  RomanRear,
  CarthageLeft,
  CarthageRight,
};

enum class GuardShieldFamily : std::uint8_t {
  None = 0,
  Roman,
  Carthage,
};

enum class FormationShieldFacing : std::uint8_t {
  Front = 0,
  Left,
  Right,
  Rear,
  Top,
};

struct HumanoidGuardShieldPoseInputs {
  bool has_left_hand_shield{false};
  bool infantry_formation_unit{false};
  bool formation_active{false};
  bool guard_mode_active{false};
  // The unit's defensive shell is going up, standing, or coming down.
  bool defensive_layout_raised{false};
  GuardShieldFamily shield_family{GuardShieldFamily::None};
  int row{0};
  int col{0};
  int rows{1};
  int cols{1};
};

struct GuardShieldAttachmentProfile {
  float base_yaw_degrees{-90.0F};
  float yaw_degrees{0.0F};
  float pitch_degrees{0.0F};
  float translate_y{0.0F};
  float translate_z{0.0F};
};

[[nodiscard]] constexpr auto resolve_formation_shield_facing(
    int row, int col, int rows, int cols) noexcept -> FormationShieldFacing {

  if (rows <= 1 || row + 1 >= rows) {
    return FormationShieldFacing::Front;
  }
  if (row <= 0) {
    return FormationShieldFacing::Rear;
  }
  if (col <= 0 && cols > 1) {
    return FormationShieldFacing::Left;
  }
  if (cols > 1 && col + 1 >= cols) {
    return FormationShieldFacing::Right;
  }
  return FormationShieldFacing::Top;
}

// A shell goes up from the front rank back and comes down from the rear rank
// forward: each rank takes its own share of the unit's movement, eased at both
// ends. Row 0 is the rear rank.
[[nodiscard]] constexpr auto
formation_shell_rank_amount(float unit_amount, int row, int rows) noexcept -> float {
  constexpr float k_rank_delay = 0.45F;
  float const depth = rows > 1 ? static_cast<float>(rows - 1 - (row < 0 ? 0 : row)) /
                                     static_cast<float>(rows - 1)
                               : 0.0F;
  float const start = k_rank_delay * (depth < 0.0F ? 0.0F : depth);
  float const raw = (unit_amount - start) / (1.0F - k_rank_delay);
  float const t = raw < 0.0F ? 0.0F : (raw > 1.0F ? 1.0F : raw);
  return t * t * (3.0F - 2.0F * t);
}

[[nodiscard]] constexpr auto resolve_humanoid_guard_shield_pose(
    const HumanoidGuardShieldPoseInputs& inputs) noexcept -> ShieldFormationPose {
  if (!inputs.has_left_hand_shield) {
    return ShieldFormationPose::None;
  }

  bool const defensive_layout =
      inputs.infantry_formation_unit && inputs.defensive_layout_raised;
  auto const facing =
      resolve_formation_shield_facing(inputs.row, inputs.col, inputs.rows, inputs.cols);

  switch (inputs.shield_family) {
  case GuardShieldFamily::Roman:
    if (!defensive_layout) {
      return ShieldFormationPose::RomanFront;
    }
    switch (facing) {
    case FormationShieldFacing::Top:
      return ShieldFormationPose::RomanTop;
    case FormationShieldFacing::Left:
      return ShieldFormationPose::RomanLeft;
    case FormationShieldFacing::Right:
      return ShieldFormationPose::RomanRight;
    case FormationShieldFacing::Rear:
      return ShieldFormationPose::RomanRear;
    case FormationShieldFacing::Front:
      break;
    }
    return ShieldFormationPose::RomanFront;
  case GuardShieldFamily::Carthage:
    if (!defensive_layout) {
      return ShieldFormationPose::CarthageFront;
    }
    switch (facing) {
    case FormationShieldFacing::Left:
      return ShieldFormationPose::CarthageLeft;
    case FormationShieldFacing::Right:
      return ShieldFormationPose::CarthageRight;
    case FormationShieldFacing::Front:
    case FormationShieldFacing::Rear:
    case FormationShieldFacing::Top:
      break;
    }
    return ShieldFormationPose::CarthageFront;
  case GuardShieldFamily::None:
    break;
  }
  return ShieldFormationPose::None;
}

// A Roman holds his scutum by one grip whatever his place in the shell, so the
// hand turns the shield and every Roman pose shares the front attachment. A
// shield that changed attachment between poses jumped as the shell went up.
[[nodiscard]] constexpr auto
guard_shield_attachment_pose(ShieldFormationPose pose) noexcept -> ShieldFormationPose {
  switch (pose) {
  case ShieldFormationPose::RomanTop:
  case ShieldFormationPose::RomanLeft:
  case ShieldFormationPose::RomanRight:
  case ShieldFormationPose::RomanRear:
    return ShieldFormationPose::RomanFront;
  case ShieldFormationPose::None:
  case ShieldFormationPose::GuardDefault:
  case ShieldFormationPose::RomanFront:
  case ShieldFormationPose::CarthageFront:
  case ShieldFormationPose::CarthageLeft:
  case ShieldFormationPose::CarthageRight:
    break;
  }
  return pose;
}

[[nodiscard]] constexpr auto guard_shield_attachment_profile(
    ShieldFormationPose pose) noexcept -> GuardShieldAttachmentProfile {
  GuardShieldAttachmentProfile profile{};
  switch (guard_shield_attachment_pose(pose)) {
  case ShieldFormationPose::GuardDefault:
  case ShieldFormationPose::RomanFront:
    profile.yaw_degrees = 180.0F;
    profile.pitch_degrees = -4.0F;
    profile.translate_y = -0.04F;
    profile.translate_z = 0.08F;
    break;
  case ShieldFormationPose::RomanTop:
  case ShieldFormationPose::RomanLeft:
  case ShieldFormationPose::RomanRight:
  case ShieldFormationPose::RomanRear:
    break;
  case ShieldFormationPose::CarthageFront:
    profile.yaw_degrees = 180.0F;
    profile.pitch_degrees = -40.0F;
    profile.translate_y = 0.14F;
    profile.translate_z = 0.03F;
    break;
  case ShieldFormationPose::CarthageLeft:
    profile.yaw_degrees = 125.0F;
    profile.pitch_degrees = -30.0F;
    profile.translate_y = 0.12F;
    profile.translate_z = 0.02F;
    break;
  case ShieldFormationPose::CarthageRight:
    profile.yaw_degrees = 235.0F;
    profile.pitch_degrees = -30.0F;
    profile.translate_y = 0.12F;
    profile.translate_z = 0.02F;
    break;
  case ShieldFormationPose::None:
    break;
  }
  return profile;
}

} // namespace Animation
