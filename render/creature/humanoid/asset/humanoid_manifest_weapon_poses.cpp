#include "render/creature/humanoid/asset/humanoid_manifest_internal.h"

namespace Render::Humanoid {

namespace humanoid_manifest_detail {

auto blend_vec(const QVector3D& from, const QVector3D& to, float t) -> QVector3D {
  return from * (1.0F - t) + to * t;
}

auto normalized_or(const QVector3D& value, const QVector3D& fallback) -> QVector3D {
  QVector3D out = value;
  if (out.lengthSquared() <= 1.0e-6F) {
    out = fallback;
  }
  if (out.lengthSquared() <= 1.0e-6F) {
    return {0.0F, 1.0F, 0.0F};
  }
  out.normalize();
  return out;
}

auto attachment_frame_matrix(const Render::GL::AttachmentFrame& frame) -> QMatrix4x4 {
  QMatrix4x4 out;
  out.setColumn(
      0, QVector4D(normalized_or(frame.right, QVector3D(1.0F, 0.0F, 0.0F)), 0.0F));
  out.setColumn(1,
                QVector4D(normalized_or(frame.up, QVector3D(0.0F, 1.0F, 0.0F)), 0.0F));
  out.setColumn(
      2, QVector4D(normalized_or(frame.forward, QVector3D(0.0F, 0.0F, 1.0F)), 0.0F));
  out.setColumn(3, QVector4D(frame.origin, 1.0F));
  return out;
}

// Use the very same bind pose and offsets as the equipment meshes. The
// animated hand already includes the aim of the blade, thrust or sweep.
auto weapon_socket_in_hand(HumanoidSocketSpec::Kind kind) -> QMatrix4x4 {
  using Kind = HumanoidSocketSpec::Kind;
  namespace Weapon = Animation::Rig::IssueWeapon;
  static auto const inverse_hand =
      humanoid_bind_palette()[static_cast<std::size_t>(HumanoidBone::HandR)].inverted();
  static auto const& grip = humanoid_bind_body_frames().grip_r;
  static auto const blade =
      inverse_hand * attachment_frame_matrix(grip) *
      Render::GL::sword_local_pose(Render::GL::k_sword_blade_axis_in_grip);
  static auto const shaft = [] {
    QVector3D const axis =
        Render::GL::resolve_spear_direction(Render::GL::AnimationInputs{});
    QVector3D const right =
        (grip.right - axis * QVector3D::dotProduct(grip.right, axis)).normalized();
    QMatrix4x4 frame;
    frame.setColumn(0, QVector4D(right, 0.0F));
    frame.setColumn(1, QVector4D(axis, 0.0F));
    frame.setColumn(2, QVector4D(QVector3D::crossProduct(right, axis), 0.0F));
    frame.setColumn(3, QVector4D(grip.origin, 1.0F));
    return inverse_hand * frame;
  }();

  auto along = [](QMatrix4x4 frame, float distance) {
    frame.translate(0.0F, distance, 0.0F);
    return frame;
  };
  switch (kind) {
  case Kind::SwordBladeBase:
    return blade;
  case Kind::SwordBladeTip:
    return along(blade, Weapon::sword_blade_length);
  case Kind::SpearShaftBase:
    return along(shaft, -Weapon::spear_butt_behind_grip);
  case Kind::SpearShaftTip:
    return along(shaft, Weapon::spear_shaft_length);
  case Kind::SpearHeadTip:
    return along(shaft, Weapon::spear_length);
  case Kind::TopologySocket:
  case Kind::GripFrame:
    break;
  }
  return {};
}

auto transition_phase(std::uint32_t frame_index, std::uint32_t frame_count) -> float {
  if (frame_count <= 1U) {
    return 1.0F;
  }
  return std::clamp(static_cast<float>(frame_index) /
                        static_cast<float>(frame_count - 1U),
                    0.0F,
                    1.0F);
}

auto hold_gait_descriptor() -> Render::GL::HumanoidGaitDescriptor {
  Render::GL::HumanoidGaitDescriptor gait{};
  gait.state = Render::GL::HumanoidMotionState::Hold;
  gait.cycle_time = 1.8F;
  gait.cycle_phase = 0.0F;
  gait.speed = 0.0F;
  gait.normalized_speed = 0.0F;
  return gait;
}

auto rpg_sword_guard_key(float phase) -> AuthoredSwordPoseKey {
  return {.phase = phase,
          .right_hand = k_rpg_sword_guard_right_hand,
          .left_hand = k_rpg_sword_guard_left_hand,
          .blade_dir = k_rpg_sword_guard_blade_dir,
          .pelvis_delta = {0.00F, -0.035F, 0.00F}};
}

auto rpg_sword_pose_keys(std::uint8_t variant) -> const AuthoredSwordPoseKeys& {

  // Finish the wind-up in time for the swept blade to cross the target
  // during the action's contact window, on both cuts and the spinning cut.
  static const AuthoredSwordPoseKeys slash_left{{
      rpg_sword_guard_key(0.00F),
      {.phase = 0.16F,
       .right_hand = {0.58F, 1.57F, -0.28F},
       .left_hand = {-0.30F, 0.94F, 0.365F},
       .blade_dir = {0.46F, 0.74F, -0.49F},
       .pelvis_delta = {0.03F, -0.02F, -0.08F},
       .shoulder_r_delta = {0.10F, 0.03F, -0.16F},
       .shoulder_l_delta = {-0.06F, -0.01F, 0.08F},
       .neck_delta = {0.02F, 0.00F, -0.05F},
       .head_delta = {0.02F, 0.00F, -0.04F},
       .foot_r_delta = {0.00F, 0.00F, -0.06F},
       .knee_r_delta = {0.00F, 0.00F, -0.04F}},

      {.phase = 0.37F,
       .right_hand = {0.46F, 1.54F, -0.14F},
       .left_hand = {-0.29F, 0.93F, 0.42F},
       .blade_dir = {0.32F, 0.90F, -0.30F},
       .pelvis_delta = {0.03F, -0.04F, 0.00F},
       .shoulder_r_delta = {0.14F, 0.04F, -0.18F},
       .shoulder_l_delta = {-0.08F, -0.02F, 0.10F},
       .neck_delta = {0.02F, -0.01F, -0.03F},
       .head_delta = {0.02F, -0.01F, -0.02F},
       .foot_r_delta = {0.00F, 0.06F, 0.10F},
       .knee_r_delta = {0.00F, 0.05F, 0.10F}},
      {.phase = 0.525F,
       .right_hand = {-0.30F, 0.80F, 1.10F},
       .left_hand = {-0.39F, 0.865F, 0.40F},
       .blade_dir = {-0.56F, -0.32F, 0.76F},
       .pelvis_delta = {0.02F, -0.13F, 0.34F},
       .shoulder_r_delta = {-0.16F, -0.18F, 0.44F},
       .shoulder_l_delta = {-0.14F, 0.02F, 0.10F},
       .neck_delta = {-0.02F, -0.10F, 0.24F},
       .head_delta = {-0.02F, -0.08F, 0.18F},
       .foot_r_delta = {0.00F, 0.00F, 0.44F},
       .knee_r_delta = {0.00F, 0.02F, 0.28F},
       .foot_l_delta = {0.00F, 0.00F, 0.02F},
       .knee_l_delta = {0.00F, -0.02F, 0.06F}},
      {.phase = 0.76F,
       .right_hand = {-0.44F, 0.68F, 0.92F},
       .left_hand = {-0.38F, 0.875F, 0.375F},
       .blade_dir = {-0.84F, -0.44F, 0.32F},
       .pelvis_delta = {-0.02F, -0.10F, 0.28F},
       .shoulder_r_delta = {-0.22F, -0.14F, 0.30F},
       .shoulder_l_delta = {-0.08F, 0.00F, 0.02F},
       .neck_delta = {-0.03F, -0.07F, 0.16F},
       .head_delta = {-0.03F, -0.05F, 0.12F},
       .foot_r_delta = {0.00F, 0.00F, 0.44F},
       .knee_r_delta = {0.00F, 0.02F, 0.28F},
       .knee_l_delta = {0.00F, -0.02F, 0.04F}},
      rpg_sword_guard_key(1.00F),
  }};
  static const AuthoredSwordPoseKeys slash_right{{
      rpg_sword_guard_key(0.00F),
      {.phase = 0.16F,
       .right_hand = {-0.32F, 1.44F, -0.36F},
       .left_hand = {-0.37F, 0.915F, 0.22F},
       .blade_dir = {-0.46F, 0.74F, -0.49F},
       .pelvis_delta = {-0.03F, -0.02F, -0.08F},
       .shoulder_r_delta = {-0.08F, 0.03F, 0.02F},
       .shoulder_l_delta = {0.10F, -0.02F, -0.16F},
       .neck_delta = {-0.02F, 0.00F, -0.05F},
       .head_delta = {-0.02F, 0.00F, -0.04F},
       .foot_l_delta = {0.00F, 0.00F, -0.06F},
       .knee_l_delta = {0.00F, 0.00F, -0.04F}},
      {.phase = 0.37F,
       .right_hand = {-0.26F, 1.52F, -0.12F},
       .left_hand = {-0.39F, 0.90F, 0.195F},
       .blade_dir = {-0.32F, 0.90F, -0.30F},
       .pelvis_delta = {-0.03F, -0.04F, 0.00F},
       .shoulder_r_delta = {-0.10F, 0.04F, 0.04F},
       .shoulder_l_delta = {0.14F, -0.02F, -0.18F},
       .neck_delta = {-0.02F, -0.01F, -0.03F},
       .head_delta = {-0.02F, -0.01F, -0.02F},
       .foot_l_delta = {0.00F, 0.06F, 0.10F},
       .knee_l_delta = {0.00F, 0.05F, 0.10F}},
      {.phase = 0.525F,
       .right_hand = {0.66F, 0.82F, 1.08F},
       .left_hand = {-0.3F, 0.91F, 0.465F},
       .blade_dir = {0.56F, -0.32F, 0.76F},
       .pelvis_delta = {-0.02F, -0.13F, 0.34F},
       .shoulder_r_delta = {0.20F, -0.16F, 0.42F},
       .shoulder_l_delta = {0.14F, 0.02F, 0.12F},
       .neck_delta = {0.02F, -0.10F, 0.24F},
       .head_delta = {0.02F, -0.08F, 0.18F},
       .foot_r_delta = {0.00F, 0.00F, 0.02F},
       .knee_r_delta = {0.00F, -0.02F, 0.06F},
       .foot_l_delta = {0.00F, 0.00F, 0.44F},
       .knee_l_delta = {0.00F, 0.02F, 0.28F}},
      {.phase = 0.76F,
       .right_hand = {0.72F, 0.72F, 0.90F},
       .left_hand = {-0.29F, 0.905F, 0.415F},
       .blade_dir = {0.84F, -0.44F, 0.32F},
       .pelvis_delta = {0.02F, -0.10F, 0.28F},
       .shoulder_r_delta = {0.26F, -0.12F, 0.28F},
       .shoulder_l_delta = {0.08F, 0.00F, 0.04F},
       .neck_delta = {0.03F, -0.07F, 0.16F},
       .head_delta = {0.03F, -0.05F, 0.12F},
       .knee_r_delta = {0.00F, -0.02F, 0.04F},
       .foot_l_delta = {0.00F, 0.00F, 0.44F},
       .knee_l_delta = {0.00F, 0.02F, 0.28F}},
      rpg_sword_guard_key(1.00F),
  }};
  static const AuthoredSwordPoseKeys overhead{{
      rpg_sword_guard_key(0.00F),
      {.phase = 0.18F,
       .right_hand = {0.20F, 1.62F, -0.44F},
       .left_hand = {-0.32F, 0.91F, 0.27F},
       .blade_dir = {0.10F, 0.97F, -0.22F},
       .pelvis_delta = {0.00F, -0.01F, -0.10F},
       .shoulder_r_delta = {0.06F, 0.10F, -0.14F},
       .shoulder_l_delta = {-0.04F, 0.015F, -0.035F},
       .neck_delta = {0.00F, 0.02F, -0.08F},
       .head_delta = {0.00F, 0.02F, -0.06F},
       .foot_r_delta = {0.00F, 0.00F, -0.06F},
       .knee_r_delta = {0.00F, 0.00F, -0.04F}},
      {.phase = 0.42F,
       .right_hand = {0.10F, 1.80F, -0.16F},
       .left_hand = {-0.31F, 0.90F, 0.26F},
       .blade_dir = {0.04F, 0.99F, -0.10F},
       .pelvis_delta = {0.00F, -0.03F, -0.02F},
       .shoulder_r_delta = {0.06F, 0.16F, -0.10F},
       .shoulder_l_delta = {-0.04F, 0.015F, -0.035F},
       .neck_delta = {0.00F, 0.04F, -0.06F},
       .head_delta = {0.00F, 0.04F, -0.04F},
       .foot_r_delta = {0.00F, 0.08F, 0.12F},
       .knee_r_delta = {0.00F, 0.06F, 0.12F}},
      {.phase = 0.60F,
       .right_hand = {0.02F, 0.70F, 1.46F},
       .left_hand = {-0.38F, 0.83F, 0.515F},
       .blade_dir = {-0.04F, -0.50F, 0.87F},
       .pelvis_delta = {0.00F, -0.18F, 0.38F},
       .shoulder_r_delta = {0.04F, -0.30F, 0.46F},
       .shoulder_l_delta = {-0.04F, -0.14F, 0.30F},
       .neck_delta = {0.00F, -0.18F, 0.32F},
       .head_delta = {0.00F, -0.14F, 0.24F},
       .foot_r_delta = {0.00F, 0.00F, 0.50F},
       .knee_r_delta = {0.00F, 0.02F, 0.32F},
       .knee_l_delta = {0.00F, -0.03F, 0.06F}},
      {.phase = 0.82F,
       .right_hand = {-0.02F, 0.56F, 0.84F},
       .left_hand = {-0.36F, 0.845F, 0.49F},
       .blade_dir = {-0.10F, -0.78F, 0.62F},
       .pelvis_delta = {0.00F, -0.14F, 0.30F},
       .shoulder_r_delta = {0.02F, -0.24F, 0.30F},
       .shoulder_l_delta = {-0.02F, -0.12F, 0.20F},
       .neck_delta = {0.00F, -0.14F, 0.22F},
       .head_delta = {0.00F, -0.10F, 0.16F},
       .foot_r_delta = {0.00F, 0.00F, 0.50F},
       .knee_r_delta = {0.00F, 0.02F, 0.32F},
       .knee_l_delta = {0.00F, -0.02F, 0.04F}},
      rpg_sword_guard_key(1.00F),
  }};
  static const AuthoredSwordPoseKeys thrust{{
      rpg_sword_guard_key(0.00F),
      {.phase = 0.14F,
       .right_hand = {0.32F, 1.16F, -0.42F},
       .left_hand = {-0.285F, 0.92F, 0.34F},
       .blade_dir = {0.22F, 0.66F, 0.72F},
       .pelvis_delta = {0.02F, -0.02F, -0.10F},
       .shoulder_r_delta = {0.06F, 0.00F, -0.16F},
       .shoulder_l_delta = {-0.04F, 0.00F, 0.02F},
       .neck_delta = {0.00F, 0.00F, -0.06F},
       .head_delta = {0.00F, 0.00F, -0.04F},
       .foot_r_delta = {0.00F, 0.00F, -0.06F},
       .knee_r_delta = {0.00F, 0.00F, -0.04F}},
      {.phase = 0.34F,
       .right_hand = {0.20F, 1.10F, 0.14F},
       .left_hand = {-0.285F, 0.90F, 0.40F},
       .blade_dir = {0.10F, 0.32F, 0.94F},
       .pelvis_delta = {0.02F, -0.04F, 0.02F},
       .shoulder_r_delta = {0.04F, -0.02F, -0.04F},
       .foot_r_delta = {0.00F, 0.06F, 0.12F},
       .knee_r_delta = {0.00F, 0.05F, 0.12F}},
      {.phase = 0.48F,
       .right_hand = {0.06F, 1.12F, 1.84F},
       .left_hand = {-0.34F, 0.89F, 0.54F},
       .blade_dir = {0.03F, 0.08F, 1.00F},
       .pelvis_delta = {0.00F, -0.14F, 0.44F},
       .shoulder_r_delta = {0.00F, -0.10F, 0.56F},
       .shoulder_l_delta = {0.00F, -0.04F, 0.18F},
       .neck_delta = {0.00F, -0.08F, 0.26F},
       .head_delta = {0.00F, -0.06F, 0.18F},
       .foot_r_delta = {0.00F, 0.00F, 0.54F},
       .knee_r_delta = {0.00F, 0.02F, 0.34F},
       .foot_l_delta = {0.00F, 0.00F, -0.04F},
       .knee_l_delta = {0.00F, -0.03F, 0.04F}},
      {.phase = 0.72F,
       .right_hand = {0.08F, 1.00F, 1.16F},
       .left_hand = {-0.345F, 0.885F, 0.45F},
       .blade_dir = {0.06F, 0.28F, 0.96F},
       .pelvis_delta = {0.00F, -0.10F, 0.34F},
       .shoulder_r_delta = {0.00F, -0.06F, 0.36F},
       .shoulder_l_delta = {0.00F, -0.02F, 0.12F},
       .neck_delta = {0.00F, -0.05F, 0.18F},
       .head_delta = {0.00F, -0.04F, 0.12F},
       .foot_r_delta = {0.00F, 0.00F, 0.54F},
       .knee_r_delta = {0.00F, 0.02F, 0.34F},
       .knee_l_delta = {0.00F, -0.02F, 0.03F}},
      rpg_sword_guard_key(1.00F),
  }};
  static const AuthoredSwordPoseKeys finisher{{
      rpg_sword_guard_key(0.00F),
      {.phase = 0.18F,
       .right_hand = {0.30F, 1.70F, -0.56F},
       .left_hand = {-0.315F, 0.91F, 0.25F},
       .blade_dir = {0.14F, 0.96F, -0.24F},
       .pelvis_delta = {0.02F, -0.02F, -0.14F},
       .shoulder_r_delta = {0.08F, 0.12F, -0.20F},
       .shoulder_l_delta = {-0.04F, 0.015F, -0.035F},
       .neck_delta = {0.00F, 0.02F, -0.10F},
       .head_delta = {0.00F, 0.02F, -0.08F},
       .foot_r_delta = {0.00F, 0.00F, -0.08F},
       .knee_r_delta = {0.00F, 0.00F, -0.05F}},
      {.phase = 0.50F,
       .right_hand = {0.14F, 1.92F, -0.28F},
       .left_hand = {-0.315F, 0.905F, 0.25F},
       .blade_dir = {0.06F, 0.99F, -0.12F},
       .pelvis_delta = {0.02F, -0.05F, -0.04F},
       .shoulder_r_delta = {0.10F, 0.20F, -0.16F},
       .shoulder_l_delta = {-0.04F, 0.015F, -0.035F},
       .neck_delta = {0.00F, 0.06F, -0.08F},
       .head_delta = {0.00F, 0.06F, -0.06F},
       .foot_r_delta = {0.00F, 0.10F, 0.14F},
       .knee_r_delta = {0.00F, 0.08F, 0.14F}},
      {.phase = 0.66F,
       .right_hand = {-0.10F, 0.48F, 1.66F},
       .left_hand = {-0.41F, 0.80F, 0.57F},
       .blade_dir = {-0.06F, -0.62F, 0.78F},
       .pelvis_delta = {0.00F, -0.24F, 0.46F},
       .shoulder_r_delta = {0.02F, -0.40F, 0.56F},
       .shoulder_l_delta = {-0.06F, -0.20F, 0.36F},
       .neck_delta = {0.00F, -0.26F, 0.40F},
       .head_delta = {0.00F, -0.20F, 0.30F},
       .foot_r_delta = {0.00F, 0.00F, 0.60F},
       .knee_r_delta = {0.00F, 0.02F, 0.38F},
       .knee_l_delta = {0.00F, -0.04F, 0.08F}},
      {.phase = 0.80F,
       .right_hand = {-0.26F, 0.46F, 0.92F},
       .left_hand = {-0.385F, 0.82F, 0.52F},
       .blade_dir = {-0.14F, -0.86F, 0.48F},
       .pelvis_delta = {-0.02F, -0.18F, 0.36F},
       .shoulder_r_delta = {-0.06F, -0.32F, 0.38F},
       .shoulder_l_delta = {-0.04F, -0.16F, 0.24F},
       .neck_delta = {0.00F, -0.20F, 0.28F},
       .head_delta = {0.00F, -0.14F, 0.20F},
       .foot_r_delta = {0.00F, 0.00F, 0.60F},
       .knee_r_delta = {0.00F, 0.02F, 0.38F},
       .knee_l_delta = {0.00F, -0.03F, 0.06F}},
      rpg_sword_guard_key(1.00F),
  }};

  switch (variant) {
  case 1U:
    return slash_right;
  case 3U:
    return overhead;
  case 4U:
    return thrust;
  case 5U:
    return finisher;
  case 0U:
  default:
    return slash_left;
  }
}

auto slerp_dir(const QVector3D& from, const QVector3D& to, float t) -> QVector3D {
  if (from.lengthSquared() < 1.0e-8F || to.lengthSquared() < 1.0e-8F) {
    return blend_vec(from, to, t);
  }
  QVector3D const a = from.normalized();
  QVector3D const b = to.normalized();
  float const dot = std::clamp(QVector3D::dotProduct(a, b), -1.0F, 1.0F);
  if (dot > 0.9995F) {
    QVector3D const straight = blend_vec(a, b, t);
    return straight.lengthSquared() > 1.0e-8F ? straight.normalized() : a;
  }
  QVector3D ortho = b - (a * dot);
  if (ortho.lengthSquared() < 1.0e-8F) {

    ortho = QVector3D::crossProduct(a, QVector3D(0.0F, 1.0F, 0.0F));
    if (ortho.lengthSquared() < 1.0e-8F) {
      ortho = QVector3D::crossProduct(a, QVector3D(1.0F, 0.0F, 0.0F));
    }
  }
  ortho.normalize();
  float const theta = std::acos(dot) * std::clamp(t, 0.0F, 1.0F);
  return (a * std::cos(theta)) + (ortho * std::sin(theta));
}

auto sample_authored_sword_pose_key(const AuthoredSwordPoseKeys& keys,
                                    float phase) -> AuthoredSwordPoseKey {
  float const clamped = std::clamp(phase, 0.0F, 1.0F);
  std::size_t segment = 1U;
  while (segment + 1U < keys.size() && clamped > keys[segment].phase) {
    ++segment;
  }
  auto const& from = keys[segment - 1U];
  auto const& to = keys[segment];
  float const span = std::max(0.001F, to.phase - from.phase);
  float const t = std::clamp((clamped - from.phase) / span, 0.0F, 1.0F);

  using Channel = QVector3D AuthoredSwordPoseKey::*;
  auto tangent = [&keys](std::size_t index, Channel channel) -> QVector3D {
    if (index == 0U || index + 1U >= keys.size()) {
      return {};
    }
    float const window =
        std::max(0.001F, keys[index + 1U].phase - keys[index - 1U].phase);
    return (keys[index + 1U].*channel - keys[index - 1U].*channel) / window;
  };

  float const t2 = t * t;
  float const t3 = t2 * t;
  float const h00 = (2.0F * t3) - (3.0F * t2) + 1.0F;
  float const h10 = t3 - (2.0F * t2) + t;
  float const h01 = (-2.0F * t3) + (3.0F * t2);
  float const h11 = t3 - t2;
  auto hermite = [&](Channel channel) -> QVector3D {
    if (channel == &AuthoredSwordPoseKey::foot_r_delta ||
        channel == &AuthoredSwordPoseKey::foot_l_delta) {

      return {Animation::sample_pose_channel(
                  keys, clamped, [&](auto const& k) { return (k.*channel).x(); }),
              Animation::sample_pose_channel(
                  keys, clamped, [&](auto const& k) { return (k.*channel).y(); }),
              Animation::sample_pose_channel(
                  keys, clamped, [&](auto const& k) { return (k.*channel).z(); })};
    }
    return (from.*channel * h00) + (tangent(segment - 1U, channel) * span * h10) +
           (to.*channel * h01) + (tangent(segment, channel) * span * h11);
  };

  QVector3D blade = hermite(&AuthoredSwordPoseKey::blade_dir);
  blade = blade.lengthSquared() > 1.0e-6F ? blade.normalized()
                                          : slerp_dir(from.blade_dir, to.blade_dir, t);

  auto step_lift = [&](Channel channel) -> float {
    constexpr float epsilon = 0.0001F;
    auto speed_on_axis = [&](int axis) {
      auto value = [&](auto const& k) {
        return (k.*channel)[axis];
      };
      return (Animation::sample_pose_channel(keys, clamped + epsilon, value) -
              Animation::sample_pose_channel(keys, clamped - epsilon, value)) /
             (2.0F * epsilon);
    };

    constexpr float k_full_lift_speed = 0.95F;
    constexpr float k_max_lift = 0.115F;
    float const speed = std::hypot(speed_on_axis(0), speed_on_axis(2));
    return std::clamp(speed / k_full_lift_speed, 0.0F, 1.0F) * k_max_lift;
  };

  QVector3D foot_r = hermite(&AuthoredSwordPoseKey::foot_r_delta);
  QVector3D foot_l = hermite(&AuthoredSwordPoseKey::foot_l_delta);
  QVector3D knee_r = hermite(&AuthoredSwordPoseKey::knee_r_delta);
  QVector3D knee_l = hermite(&AuthoredSwordPoseKey::knee_l_delta);
  float const lift_r = step_lift(&AuthoredSwordPoseKey::foot_r_delta);
  float const lift_l = step_lift(&AuthoredSwordPoseKey::foot_l_delta);
  foot_r.setY(foot_r.y() + lift_r);
  foot_l.setY(foot_l.y() + lift_l);
  knee_r.setY(knee_r.y() + lift_r * 0.55F);
  knee_l.setY(knee_l.y() + lift_l * 0.55F);

  return {
      .phase = clamped,
      .right_hand = hermite(&AuthoredSwordPoseKey::right_hand),
      .left_hand = hermite(&AuthoredSwordPoseKey::left_hand),
      .blade_dir = blade,
      .pelvis_delta = hermite(&AuthoredSwordPoseKey::pelvis_delta),
      .shoulder_r_delta = hermite(&AuthoredSwordPoseKey::shoulder_r_delta),
      .shoulder_l_delta = hermite(&AuthoredSwordPoseKey::shoulder_l_delta),
      .neck_delta = hermite(&AuthoredSwordPoseKey::neck_delta),
      .head_delta = hermite(&AuthoredSwordPoseKey::head_delta),
      .foot_r_delta = foot_r,
      .knee_r_delta = knee_r,
      .foot_l_delta = foot_l,
      .knee_l_delta = knee_l,
  };
}

void apply_bow_pose(Render::GL::HumanoidPoseController& ctrl,
                    bool power,
                    float phase,
                    Render::GL::HumanoidPose& pose) {
  float const tension = power ? 1.8F : 1.0F;
  float const brace = smooth01(phase / 0.26F) - smooth01((phase - 0.72F) / 0.28F);
  float const recoil =
      smooth01((phase - 0.50F) / 0.09F) - smooth01((phase - 0.59F) / 0.36F);
  pose.foot_l +=
      QVector3D(-0.045F * brace, 0.20F * brace * (1.0F - brace), 0.11F * brace);
  ctrl.crouch(tension * (0.045F * brace - 0.020F * recoil));
  ctrl.tilt_torso(tension * (0.045F * brace - 0.13F * recoil),
                  -0.12F * tension * brace);
  ctrl.aim_bow(phase);
}

void apply_authored_rpg_sword_pose(Render::GL::HumanoidPoseController& ctrl,
                                   const HumanoidClipSpec& clip,
                                   float phase,
                                   Render::GL::HumanoidPose& pose) {
  float pivot_drop = 0.0F;
  if (std::string_view{clip.name} == "rpg_sword_spin") {
    float const pivot = smooth01(phase / 0.52F);
    float const lift = 4.0F * pivot * (1.0F - pivot);
    pivot_drop = 0.085F * lift;
    ctrl.crouch(pivot_drop);
    pose.foot_r += QVector3D(-0.09F, 0.16F, -0.13F) * lift;
    pose.knee_r += QVector3D(-0.06F, 0.15F, 0.10F) * lift;
  }

  auto const sample =
      sample_authored_sword_pose_key(rpg_sword_pose_keys(clip.attack_variant), phase);

  pose.pelvis_pos += sample.pelvis_delta;
  pose.shoulder_r += sample.shoulder_r_delta;
  pose.shoulder_l += sample.shoulder_l_delta;
  pose.neck_base += sample.neck_delta;
  pose.head_pos += sample.head_delta;
  pose.foot_r += sample.foot_r_delta;
  pose.knee_r += sample.knee_r_delta;
  pose.foot_l += sample.foot_l_delta;
  pose.knee_l += sample.knee_l_delta;

  float const hip_yaw =
      std::clamp(0.55F * (sample.shoulder_r_delta.z() - sample.shoulder_l_delta.z()) +
                     0.35F * (sample.foot_r_delta.z() - sample.foot_l_delta.z()),
                 -0.55F,
                 0.55F);
  float const half_hip = Render::GL::HumanProportions::HIP_LATERAL_OFFSET;
  pose.hip_r_delta += QVector3D(
      half_hip * (std::cos(hip_yaw) - 1.0F), 0.0F, half_hip * std::sin(hip_yaw));
  pose.hip_l_delta += QVector3D(
      -half_hip * (std::cos(hip_yaw) - 1.0F), 0.0F, -half_hip * std::sin(hip_yaw));

  ctrl.place_hand_at(Render::GL::Side::Right, sample.right_hand);
  // The shield follows the hips down into the pivot instead of rising
  // towards the cheek as the head dips.
  auto const shield_hand = sample.left_hand - QVector3D(0.0F, pivot_drop, 0.0F);
  ctrl.place_hand_at(Render::GL::Side::Left, shield_hand);
  pose.weapon_grip = Render::Humanoid::grip_for_weapon_direction(
      sample.blade_dir, Render::GL::baked_sword_direction(), true);
}

void apply_authored_rpg_spear_pose(Render::GL::HumanoidPoseController& ctrl,
                                   const HumanoidClipSpec& clip,
                                   float phase,
                                   Render::GL::HumanoidPose& pose) {
  if (std::string_view{clip.name} == "rpg_spear_step") {
    float const load = smooth01(phase / 0.22F) - smooth01((phase - 0.22F) / 0.24F);
    float const drive =
        smooth01((phase - 0.15F) / 0.26F) - smooth01((phase - 0.66F) / 0.34F);
    ctrl.crouch(0.11F * load + 0.065F * drive);
    pose.foot_r += QVector3D(0.09F * drive, 0.11F * load, 0.0F);
    pose.knee_r += QVector3D(0.07F * drive, 0.10F * load, 0.11F * load);
    ctrl.tilt_torso(0.15F * drive, -0.22F * load);
  }

  auto const q = [](Animation::PoseVec3 v) {
    return QVector3D(v.x, v.y, v.z);
  };
  auto const sample = Animation::resolve_commander_spear_pose(
      commander_spear_move_for_variant(clip.attack_variant), phase);

  pose.pelvis_pos += q(sample.pelvis_delta);
  pose.shoulder_r += q(sample.shoulder_r_delta);
  pose.shoulder_l += q(sample.shoulder_l_delta);
  pose.neck_base += q(sample.neck_delta);
  pose.head_pos += q(sample.head_delta);
  pose.foot_r += q(sample.foot_r_delta);
  pose.knee_r += q(sample.knee_r_delta);
  pose.foot_l += q(sample.foot_l_delta);
  pose.knee_l += q(sample.knee_l_delta);

  float const spear_hip_yaw =
      std::clamp(0.55F * (sample.shoulder_r_delta.z - sample.shoulder_l_delta.z) +
                     0.35F * (sample.foot_r_delta.z - sample.foot_l_delta.z),
                 -0.55F,
                 0.55F);
  float const spear_half_hip = Render::GL::HumanProportions::HIP_LATERAL_OFFSET;
  pose.hip_r_delta += QVector3D(spear_half_hip * (std::cos(spear_hip_yaw) - 1.0F),
                                0.0F,
                                spear_half_hip * std::sin(spear_hip_yaw));
  pose.hip_l_delta += QVector3D(-spear_half_hip * (std::cos(spear_hip_yaw) - 1.0F),
                                0.0F,
                                -spear_half_hip * std::sin(spear_hip_yaw));

  ctrl.place_spear_grip(q(sample.right_hand), q(sample.spear_dir), 0.44F);
}

} // namespace humanoid_manifest_detail

} // namespace Render::Humanoid
