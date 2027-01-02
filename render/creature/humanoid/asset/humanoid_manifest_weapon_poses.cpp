#include <QtMath>

#include <array>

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

  // He coils away from the blow behind his shield, throws his weight after the blade
  // and pulls the shield back to his hip as the counterweight. Finish the wind-up in
  // time for the swept blade to cross the target during the action's contact window,
  // on both cuts and the spinning cut.
  static const AuthoredSwordPoseKeys slash_left{{
      rpg_sword_guard_key(0.00F),
      {.phase = 0.16F,
       .right_hand = {0.60F, 1.50F, -0.42F},
       .left_hand = {-0.16F, 1.16F, 0.46F},
       .blade_dir = {0.45F, 0.58F, -0.70F},
       .pelvis_delta = {0.03F, -0.04F, -0.10F},
       .trunk = {-6.0F, 4.0F, -38.0F},
       .knee_r_delta = {0.00F, 0.00F, -0.04F}},
      {.phase = 0.37F,
       .right_hand = {0.56F, 1.58F, -0.06F},
       .left_hand = {-0.26F, 1.08F, 0.50F},
       .blade_dir = {0.30F, 0.80F, -0.52F},
       .pelvis_delta = {0.03F, -0.07F, 0.10F},
       .trunk = {2.0F, 4.0F, -34.0F},
       .knee_r_delta = {0.00F, 0.05F, 0.10F}},
      {.phase = 0.525F,
       .right_hand = {-0.24F, 0.88F, 1.22F},
       .left_hand = {-0.42F, 0.90F, 0.28F},
       .blade_dir = {-0.56F, -0.32F, 0.76F},
       .pelvis_delta = {0.02F, -0.17F, 0.42F},
       .trunk = {24.0F, -6.0F, 40.0F},
       .foot_r_delta = {0.00F, 0.00F, 0.50F},
       .knee_r_delta = {0.00F, 0.02F, 0.32F},
       .knee_l_delta = {0.00F, -0.02F, 0.06F}},
      {.phase = 0.76F,
       .right_hand = {-0.46F, 0.74F, 0.92F},
       .left_hand = {-0.44F, 0.92F, 0.22F},
       .blade_dir = {-0.84F, -0.44F, 0.32F},
       .pelvis_delta = {-0.02F, -0.14F, 0.36F},
       .trunk = {20.0F, -8.0F, 46.0F},
       .knee_r_delta = {0.00F, 0.02F, 0.32F},
       .knee_l_delta = {0.00F, -0.02F, 0.04F}},
      rpg_sword_guard_key(1.00F),
  }};
  static const AuthoredSwordPoseKeys slash_right{{
      rpg_sword_guard_key(0.00F),
      {.phase = 0.16F,
       .right_hand = {-0.34F, 1.40F, 0.16F},
       .left_hand = {-0.46F, 0.98F, 0.06F},
       .blade_dir = {-0.55F, 0.62F, -0.56F},
       .pelvis_delta = {-0.03F, -0.04F, -0.08F},
       .trunk = {-4.0F, -4.0F, 40.0F},
       .knee_l_delta = {0.00F, 0.00F, -0.04F}},
      {.phase = 0.37F,
       .right_hand = {-0.30F, 1.46F, 0.36F},
       .left_hand = {-0.46F, 0.96F, 0.34F},
       .blade_dir = {-0.40F, 0.82F, -0.42F},
       .pelvis_delta = {-0.03F, -0.07F, 0.10F},
       .trunk = {2.0F, -4.0F, 38.0F},
       .knee_l_delta = {0.00F, 0.05F, 0.10F}},
      {.phase = 0.525F,
       .right_hand = {0.50F, 0.90F, 1.10F},
       .left_hand = {-0.40F, 0.90F, 0.90F},
       .blade_dir = {0.56F, -0.32F, 0.76F},
       .pelvis_delta = {-0.02F, -0.17F, 0.42F},
       .trunk = {22.0F, 6.0F, -10.0F},
       .knee_r_delta = {0.00F, -0.02F, 0.06F},
       .foot_l_delta = {0.00F, 0.00F, 0.50F},
       .knee_l_delta = {0.00F, 0.02F, 0.32F}},
      {.phase = 0.76F,
       .right_hand = {0.74F, 0.86F, 0.72F},
       .left_hand = {-0.34F, 0.98F, 0.86F},
       .blade_dir = {0.84F, -0.44F, 0.32F},
       .pelvis_delta = {0.02F, -0.14F, 0.36F},
       .trunk = {18.0F, 8.0F, -34.0F},
       .knee_r_delta = {0.00F, -0.02F, 0.04F},
       .knee_l_delta = {0.00F, 0.02F, 0.32F}},
      rpg_sword_guard_key(1.00F),
  }};
  static const AuthoredSwordPoseKeys overhead{{
      rpg_sword_guard_key(0.00F),
      {.phase = 0.18F,
       .right_hand = {0.48F, 1.56F, -0.36F},
       .left_hand = {-0.14F, 1.24F, 0.34F},
       .blade_dir = {0.10F, 0.72F, -0.68F},
       .pelvis_delta = {0.00F, -0.02F, -0.12F},
       .trunk = {-10.0F, 3.0F, -30.0F},
       .knee_r_delta = {0.00F, 0.00F, -0.04F}},
      {.phase = 0.42F,
       .right_hand = {0.30F, 1.86F, -0.24F},
       .left_hand = {-0.18F, 1.20F, 0.46F},
       .blade_dir = {0.04F, 0.84F, -0.54F},
       .pelvis_delta = {0.00F, -0.05F, 0.04F},
       .trunk = {-14.0F, 3.0F, -26.0F},
       .knee_r_delta = {0.00F, 0.06F, 0.12F}},
      {.phase = 0.60F,
       .right_hand = {0.04F, 0.72F, 1.34F},
       .left_hand = {-0.36F, 0.86F, 0.36F},
       .blade_dir = {-0.04F, -0.50F, 0.87F},
       .pelvis_delta = {0.00F, -0.22F, 0.46F},
       .trunk = {34.0F, -4.0F, 30.0F},
       .foot_r_delta = {0.00F, 0.00F, 0.58F},
       .knee_r_delta = {0.00F, 0.02F, 0.36F},
       .knee_l_delta = {0.00F, -0.03F, 0.06F}},
      {.phase = 0.82F,
       .right_hand = {-0.04F, 0.62F, 0.96F},
       .left_hand = {-0.30F, 0.86F, 0.36F},
       .blade_dir = {-0.10F, -0.78F, 0.62F},
       .pelvis_delta = {0.00F, -0.19F, 0.38F},
       .trunk = {30.0F, -6.0F, 34.0F},
       .knee_r_delta = {0.00F, 0.02F, 0.36F},
       .knee_l_delta = {0.00F, -0.02F, 0.04F}},
      rpg_sword_guard_key(1.00F),
  }};
  static const AuthoredSwordPoseKeys thrust{{
      rpg_sword_guard_key(0.00F),
      {.phase = 0.14F,
       .right_hand = {0.46F, 1.08F, -0.42F},
       .left_hand = {-0.14F, 1.14F, 0.42F},
       .blade_dir = {0.10F, 0.22F, 0.97F},
       .pelvis_delta = {0.02F, -0.05F, -0.12F},
       .trunk = {-2.0F, 3.0F, -42.0F},
       .knee_r_delta = {0.00F, 0.00F, -0.04F}},
      {.phase = 0.34F,
       .right_hand = {0.32F, 1.10F, -0.20F},
       .left_hand = {-0.20F, 1.10F, 0.54F},
       .blade_dir = {0.06F, 0.12F, 0.99F},
       .pelvis_delta = {0.02F, -0.08F, 0.10F},
       .trunk = {8.0F, 2.0F, -38.0F},
       .knee_r_delta = {0.00F, 0.05F, 0.12F}},
      {.phase = 0.48F,
       .right_hand = {0.06F, 1.14F, 1.84F},
       .left_hand = {-0.46F, 0.96F, 0.34F},
       .blade_dir = {0.03F, 0.04F, 1.00F},
       .pelvis_delta = {0.00F, -0.18F, 0.48F},
       .trunk = {24.0F, -2.0F, 52.0F},
       .foot_r_delta = {0.00F, 0.00F, 0.60F},
       .knee_r_delta = {0.00F, 0.02F, 0.38F},
       .knee_l_delta = {0.00F, -0.03F, 0.04F}},
      {.phase = 0.72F,
       .right_hand = {0.12F, 1.04F, 1.14F},
       .left_hand = {-0.42F, 0.96F, 0.36F},
       .blade_dir = {0.06F, 0.20F, 0.97F},
       .pelvis_delta = {0.00F, -0.14F, 0.40F},
       .trunk = {16.0F, -2.0F, 34.0F},
       .knee_r_delta = {0.00F, 0.02F, 0.38F},
       .knee_l_delta = {0.00F, -0.02F, 0.03F}},
      rpg_sword_guard_key(1.00F),
  }};
  static const AuthoredSwordPoseKeys finisher{{
      rpg_sword_guard_key(0.00F),
      {.phase = 0.18F,
       .right_hand = {0.52F, 1.54F, -0.44F},
       .left_hand = {-0.10F, 1.22F, 0.36F},
       .blade_dir = {0.22F, 0.66F, -0.72F},
       .pelvis_delta = {0.02F, -0.06F, -0.16F},
       .trunk = {-14.0F, 5.0F, -46.0F},
       .knee_r_delta = {0.00F, 0.00F, -0.05F}},
      {.phase = 0.50F,
       .right_hand = {0.34F, 1.96F, -0.24F},
       .left_hand = {-0.14F, 1.30F, 0.42F},
       .blade_dir = {0.05F, 0.93F, -0.37F},
       .pelvis_delta = {0.02F, 0.02F, 0.02F},
       .trunk = {-13.0F, 4.0F, -34.0F},
       .knee_r_delta = {0.00F, 0.08F, 0.14F}},
      {.phase = 0.66F,
       .right_hand = {-0.06F, 0.52F, 1.50F},
       .left_hand = {-0.36F, 0.84F, 0.36F},
       .blade_dir = {-0.06F, -0.62F, 0.78F},
       .pelvis_delta = {0.00F, -0.25F, 0.54F},
       .trunk = {38.0F, -6.0F, 36.0F},
       .foot_r_delta = {0.00F, 0.00F, 0.66F},
       .knee_r_delta = {0.00F, 0.02F, 0.42F},
       .knee_l_delta = {0.00F, -0.04F, 0.08F}},
      {.phase = 0.80F,
       .right_hand = {-0.22F, 0.50F, 1.04F},
       .left_hand = {-0.30F, 0.84F, 0.40F},
       .blade_dir = {-0.14F, -0.80F, 0.58F},
       .pelvis_delta = {-0.02F, -0.22F, 0.46F},
       .trunk = {34.0F, -8.0F, 42.0F},
       .knee_r_delta = {0.00F, 0.02F, 0.42F},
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
  auto slopes = [&](Channel channel) {
    return (tangent(segment - 1U, channel) * span * h10) +
           (tangent(segment, channel) * span * h11);
  };
  auto hermite = [&](Channel channel) {
    return (from.*channel * h00) + (to.*channel * h01) + slopes(channel);
  };

  // Interpolate the direction along the arc. A chord between opposing keys
  // passes near zero and makes the edge flip in a single frame. Keep the
  // tangent terms so the wrist carries the cut into the follow-through.
  auto const arc = slerp_dir(from.blade_dir, to.blade_dir, h01);
  auto const blade = normalized_or(arc + slopes(&AuthoredSwordPoseKey::blade_dir), arc);

  // The strike key sets the stride. Lead with the foot, brace through the
  // cut, then step back into guard. The supporting ankle stays grounded.
  auto const& strike = keys[3];
  float const land = std::lerp(keys[2].phase, strike.phase, 0.70F);
  float const advance = smooth01((clamped - keys[1].phase) / (land - keys[1].phase));
  float const recover = smooth01((clamped - keys[4].phase) / (1.0F - keys[4].phase));
  auto const step = Animation::plant_step(advance - recover);
  auto foot = [&](const QVector3D& stride) {
    float const lift = 0.34F * stride.z() * step.lift;
    return stride * step.travel + QVector3D(0.0F, lift, 0.0F);
  };
  auto const foot_r = foot(strike.foot_r_delta);
  auto const foot_l = foot(strike.foot_l_delta);
  QVector3D knee_r = hermite(&AuthoredSwordPoseKey::knee_r_delta);
  QVector3D knee_l = hermite(&AuthoredSwordPoseKey::knee_l_delta);
  knee_r.setY(knee_r.y() + foot_r.y() * 0.55F);
  knee_l.setY(knee_l.y() + foot_l.y() * 0.55F);

  return {
      .phase = clamped,
      .right_hand = hermite(&AuthoredSwordPoseKey::right_hand),
      .left_hand = hermite(&AuthoredSwordPoseKey::left_hand),
      .blade_dir = blade,
      .pelvis_delta = hermite(&AuthoredSwordPoseKey::pelvis_delta),
      .trunk = hermite(&AuthoredSwordPoseKey::trunk),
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
  float const brace = smooth01(phase / 0.26F) - smooth01((phase - 0.72F) / 0.28F);
  // Step with the bow shoulder. Keep the head still through the release.
  pose.foot_r +=
      QVector3D(0.035F * brace, 0.12F * brace * (1.0F - brace), 0.145F * brace);
  ctrl.crouch((power ? 0.038F : 0.022F) * brace);
  ctrl.aim_bow(phase);
}

namespace {

// Bends and turns the trunk over the hips. The hips follow the shoulders round, and
// the leading foot, while the eyes stay on the enemy.
void carry_trunk(Render::GL::HumanoidPose& pose,
                 const QVector3D& pelvis_delta,
                 const QVector3D& trunk,
                 float leading_stride) {
  auto const [lean, side, turn] = std::array{trunk.x(), trunk.y(), trunk.z()};
  QVector3D const old_hips = pose.pelvis_pos;
  QVector3D const hips = old_hips + pelvis_delta;
  QMatrix4x4 bend;
  bend.rotate(-side, 0.0F, 0.0F, 1.0F);
  bend.rotate(lean, 1.0F, 0.0F, 0.0F);
  QMatrix4x4 ribs = bend;
  ribs.rotate(-turn, 0.0F, 1.0F, 0.0F);
  constexpr float k_head_gives = 0.45F;
  QMatrix4x4 nod;
  nod.rotate(-side * k_head_gives, 0.0F, 0.0F, 1.0F);
  nod.rotate(lean * k_head_gives, 1.0F, 0.0F, 0.0F);

  QVector3D const old_neck = pose.neck_base;
  pose.pelvis_pos = hips;
  pose.neck_base = hips + bend.map(old_neck - old_hips);
  pose.head_pos = pose.neck_base + nod.map(pose.head_pos - old_neck);
  for (auto* shoulder : {&pose.shoulder_l, &pose.shoulder_r}) {
    *shoulder = pose.neck_base + ribs.map(*shoulder - old_neck);
  }

  constexpr float k_most_the_hips_turn = 0.55F;
  float const yaw =
      std::clamp((qDegreesToRadians(turn) * 0.35F) + (leading_stride * 0.35F),
                 -k_most_the_hips_turn,
                 k_most_the_hips_turn);
  float const half = Render::GL::HumanProportions::HIP_LATERAL_OFFSET;
  QVector3D const swing(half * (std::cos(yaw) - 1.0F), 0.0F, half * std::sin(yaw));
  pose.hip_r_delta += swing;
  pose.hip_l_delta -= swing;
}

} // namespace

void brace_sword_arms(const HumanoidClipSpec& clip, Render::GL::HumanoidPose& pose) {
  using HP = Render::GL::HumanProportions;
  auto const& grip = pose.weapon_grip;
  if (grip.up.isNull() || grip.right.isNull()) {
    return;
  }
  bool const striking = clip.attack_type == BakerAttackType::Sword;

  // A point target alone can fold the forearm across the pommel. Keep the
  // authored blade direction and edge roll, and solve back from the fist.
  // Local +Y runs through the handle and +Z points through the knuckles.
  auto const palm = QVector3D::crossProduct(grip.right, grip.up).normalized();
  auto const forearm = (pose.hand_r - pose.elbow_r).normalized();
  float const along = QVector3D::dotProduct(forearm, grip.up);
  auto const across = forearm - along * grip.up;
  auto const forward = normalized_or(palm + 0.6F * across, palm);
  // Let the thumb side open into the cut, keeping the wrist straighter
  // at rest. Leave clearance between the pommel and the wrist at full reach.
  float const tilt = std::clamp(striking ? along : 0.5F * along, -0.15F, 0.79F);
  auto const direction = forward * std::sqrt(1.0F - tilt * tilt) + tilt * grip.up;
  auto target = pose.hand_r;
  if (!striking) {
    // Guard and reactions start from a drawn-back attack pose. Carry the
    // sword in front of the shoulder while retaining the flinch or recoil.
    auto const carriage = pose.shoulder_r + QVector3D(0.05F, -0.10F, 0.36F);
    target = blend_vec(target, carriage, 0.72F);
  }

  // Bias the elbow to its original bend side as the grip crosses the chest.
  auto const bend = pose.elbow_r - pose.shoulder_r;
  auto const desired = target - pose.shoulder_r - HP::FORE_ARM_LEN * direction;
  auto upper = HP::UPPER_ARM_LEN * normalized_or(desired + 0.25F * bend, bend);
  if (striking) {
    // Limit excess forward reach in the attack trace. Alternate the depth
    // and length constraints without snapping across the shoulder at full
    // extension. Finish on the length constraint.
    for (int i = 0; i < 2; ++i) {
      auto corrected = upper;
      corrected.setZ(std::min(upper.z(), desired.z()));
      upper = HP::UPPER_ARM_LEN * normalized_or(corrected, upper);
    }
  }
  pose.elbow_r = pose.shoulder_r + upper;
  pose.hand_r = pose.elbow_r + HP::FORE_ARM_LEN * direction;

  // The left elbow must stay behind the board even as the torso lunges
  // past the original shield target during an overhead cut.
  auto const normal =
      QVector3D::crossProduct(pose.shield_right_l, pose.grip_axis_l).normalized();
  auto const support = (pose.hand_l - pose.elbow_l).normalized();
  auto const brace = normalized_or(normal + 0.6F * support, support);
  auto reach = pose.hand_l - pose.shoulder_l;
  if (!striking) {
    reach += QVector3D(0.0F, 0.03F, 0.065F);
  }
  float const depth = QVector3D::dotProduct(reach, normal);
  reach += std::max(0.0F, 0.5F * HP::UPPER_ARM_LEN - depth) * normal;
  auto const elbow = reach - HP::FORE_ARM_LEN * brace;
  auto const old = pose.elbow_l - pose.shoulder_l;
  pose.elbow_l = pose.shoulder_l + HP::UPPER_ARM_LEN * normalized_or(elbow, old);
  pose.hand_l = pose.elbow_l + HP::FORE_ARM_LEN * brace;
}

void apply_authored_rpg_sword_pose(Render::GL::HumanoidPoseController& ctrl,
                                   const HumanoidClipSpec& clip,
                                   float phase,
                                   Render::GL::HumanoidPose& pose) {
  auto sample =
      sample_authored_sword_pose_key(rpg_sword_pose_keys(clip.attack_variant), phase);
  // The spin continues the backhand's torso turn. Take its hip lead from
  // the authored cut before switching the pivot foot, or the hips unwind
  // against the whole-body turn as the right foot lands.
  float const leading_stride = sample.foot_r_delta.z() - sample.foot_l_delta.z();

  float pivot_drop = 0.0F;
  if (std::string_view{clip.name} == "rpg_sword_spin") {
    float const pivot = smooth01(phase / 0.52F);
    float const lift = 4.0F * pivot * (1.0F - pivot);
    pivot_drop = 0.085F * lift;
    ctrl.crouch(pivot_drop);
    // The full-body turn is baked around the left ankle. Plant it for
    // the whole spin, tuck the right foot in and land on that side.
    std::swap(sample.foot_l_delta, sample.foot_r_delta);
    std::swap(sample.knee_l_delta, sample.knee_r_delta);
    pose.foot_r += QVector3D(-0.09F, 0.08F, -0.13F) * lift;
    pose.knee_r += QVector3D(-0.06F, 0.08F, 0.10F) * lift;
  }

  carry_trunk(pose, sample.pelvis_delta, sample.trunk, leading_stride);
  pose.foot_r += sample.foot_r_delta;
  pose.knee_r += sample.knee_r_delta;
  pose.foot_l += sample.foot_l_delta;
  pose.knee_l += sample.knee_l_delta;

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

  carry_trunk(pose,
              q(sample.pelvis_delta),
              q(sample.trunk),
              sample.foot_r_delta.z - sample.foot_l_delta.z);
  pose.foot_r += q(sample.foot_r_delta);
  pose.knee_r += q(sample.knee_r_delta);
  pose.foot_l += q(sample.foot_l_delta);
  pose.knee_l += q(sample.knee_l_delta);

  ctrl.place_spear_grip(q(sample.right_hand), q(sample.spear_dir), 0.44F);
}

} // namespace humanoid_manifest_detail

} // namespace Render::Humanoid
