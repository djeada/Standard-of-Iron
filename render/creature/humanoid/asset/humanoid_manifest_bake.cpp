#include "animation/locomotion_manifest.h"
#include "animation/pose_curve.h"
#include "animation/rig/mounted_seat.h"
#include "render/creature/humanoid/asset/humanoid_gait_detail.h"
#include "render/creature/humanoid/asset/humanoid_manifest_internal.h"

namespace Render::Humanoid {

namespace humanoid_manifest_detail {

void bake_hold_pose(BakeProfile profile,
                    BakerHoldType hold_type,
                    float sample_phase,
                    Render::GL::HumanoidPose& pose) {
  Render::GL::HumanoidAnimationContext anim_ctx{};
  anim_ctx.gait = hold_gait_descriptor();
  anim_ctx.gait.state = Render::GL::HumanoidMotionState::Hold;
  anim_ctx.inputs.is_in_hold_mode = true;
  anim_ctx.inputs.hold_entry_progress = 1.0F;
  anim_ctx.inputs.time = std::clamp(sample_phase, 0.0F, 1.0F) * 1.8F;

  Render::GL::HumanoidPoseController ctrl(pose, anim_ctx);

  float kneel_depth = 0.875F;
  bool kneels = true;
  if (hold_type == BakerHoldType::Bow) {
    kneel_depth = 1.125F;
  } else if (is_defensive_shield_hold(hold_type)) {
    bool const carthaginian = hold_type == BakerHoldType::CarthageShieldWallFront ||
                              hold_type == BakerHoldType::CarthageShieldWallLeft ||
                              hold_type == BakerHoldType::CarthageShieldWallRight;
    kneels = !carthaginian;
    kneel_depth = 0.95F;
  } else if (profile == BakeProfile::SwordReady || profile == BakeProfile::Skeleton) {
    kneel_depth = 0.70F;
  }

  if (hold_type == BakerHoldType::ResourceCarry) {
    ctrl.carry_resource_load();
    return;
  }
  if (hold_type == BakerHoldType::Wade) {
    ctrl.wade_arms_raised(profile == BakeProfile::SwordReady ||
                                  profile == BakeProfile::Skeleton
                              ? Animation::HumanoidHeldPoseKind::WadeSwordShield
                          : profile == BakeProfile::SpearReady
                              ? Animation::HumanoidHeldPoseKind::WadeSpear
                              : Animation::HumanoidHeldPoseKind::WadeHandsHigh);
    return;
  }
  float const standing_shoulder_y = pose.shoulder_l.y();
  if (kneels) {
    ctrl.kneel(kneel_depth);
  }
  if (hold_type == BakerHoldType::Bow) {
    ctrl.hold_bow_ready();
  } else if (is_defensive_shield_hold(hold_type)) {
    ctrl.guard_sword_and_shield_formation(defensive_shield_pose(hold_type),
                                          1.0F,
                                          standing_shoulder_y - pose.shoulder_l.y());
  } else if (profile == BakeProfile::SwordReady || profile == BakeProfile::Skeleton) {
    ctrl.guard_sword_and_shield_formation(Animation::ShieldFormationPose::GuardDefault,
                                          1.0F,
                                          standing_shoulder_y - pose.shoulder_l.y());
  } else {
    ctrl.brace_spear_for_hold();
  }
}

void bake_death_pose(Animation::HumanoidDeathCollapse collapse,
                     float blend,
                     Render::GL::HumanoidPose& pose) {
  Render::GL::HumanoidAnimationContext anim_ctx{};
  anim_ctx.gait.state = Render::GL::HumanoidMotionState::Idle;
  Render::GL::HumanoidPoseController ctrl(pose, anim_ctx);
  ctrl.apply_death_collapse(collapse, std::clamp(blend, 0.0F, 1.0F));
}

[[nodiscard]] auto ready_weapon_for_profile(BakeProfile profile) noexcept
    -> Animation::HumanoidReadyWeapon {
  switch (profile) {
  case BakeProfile::SwordReady:
  case BakeProfile::Skeleton:
    return Animation::HumanoidReadyWeapon::SwordAndShield;
  case BakeProfile::SpearReady:
    return Animation::HumanoidReadyWeapon::Spear;
  case BakeProfile::Default:
  case BakeProfile::Caster:
  case BakeProfile::StaveCaster:
    break;
  }
  return Animation::HumanoidReadyWeapon::None;
}

[[nodiscard]] auto fight_pose(BakerCombatPoseType type,
                              float phase,
                              Animation::HumanoidReadyWeapon weapon) noexcept
    -> Animation::HumanoidFightPoseSample {
  auto const under = [&](Animation::HitReactionKind blow) {
    return Animation::resolve_humanoid_reaction_pose(
        {.kind = blow, .phase = phase, .weapon = weapon});
  };
  switch (type) {
  case BakerCombatPoseType::ReactFlinch:
    return under(Animation::HitReactionKind::Flinch);
  case BakerCombatPoseType::ReactBlock:
    return under(Animation::HitReactionKind::Block);
  case BakerCombatPoseType::ReactEvade:
    return under(Animation::HitReactionKind::Evade);
  case BakerCombatPoseType::ReactStagger:
    return under(Animation::HitReactionKind::Stagger);
  case BakerCombatPoseType::Guard:
    return Animation::resolve_humanoid_guard_stance({.phase = phase, .weapon = weapon});
  case BakerCombatPoseType::GuardStruck:
    return Animation::resolve_humanoid_guard_struck_pose(
        {.phase = phase, .weapon = weapon});
  case BakerCombatPoseType::ReadyStance:
  case BakerCombatPoseType::None:
    break;
  }
  return Animation::resolve_humanoid_ready_stance({.phase = phase, .weapon = weapon});
}

auto apply_ground_stance_for_profile(Render::GL::HumanoidPoseController& ctrl,
                                     BakeProfile profile,
                                     bool moving) -> bool {
  switch (profile) {
  case BakeProfile::SwordReady:
  case BakeProfile::Skeleton:
    ctrl.carry_sword_and_shield();
    return true;
  case BakeProfile::SpearReady:
    ctrl.hold_spear_idle();
    return true;
  case BakeProfile::Caster:

    if (!moving) {
      ctrl.channel_spell_idle();
    }
    break;
  case BakeProfile::StaveCaster:
    ctrl.carry_stave();
    break;
  case BakeProfile::Default:
    break;
  }
  return false;
}

// A spine curls but does not stretch, and a neck has one length. Chest and head
// come back along their own lines.
void restore_trunk_lengths(Render::GL::HumanoidPose& pose) {
  auto const joint = [](HumanoidBone bone) {
    return Render::Humanoid::humanoid_bind_palette()[static_cast<std::size_t>(bone)]
        .column(3)
        .toVector3D();
  };
  static float const neck_length =
      (joint(HumanoidBone::Head) - joint(HumanoidBone::Neck)).length();
  static float const longest_trunk =
      1.03F * (joint(HumanoidBone::Neck) - joint(HumanoidBone::Pelvis)).length();

  auto const neck = (pose.head_pos - pose.neck_base).normalized() * neck_length;
  auto const trunk = pose.neck_base - pose.pelvis_pos;
  auto const back = trunk * std::min(0.0F, longest_trunk / trunk.length() - 1.0F);
  pose.shoulder_l += back;
  pose.shoulder_r += back;
  pose.neck_base += back;
  pose.head_pos = pose.neck_base + neck;
}

void restore_upper_body_lengths(Render::GL::HumanoidPose& pose, bool drawing_bow) {
  using HP = Render::GL::HumanProportions;
  auto const old_l = pose.shoulder_l;
  auto const old_r = pose.shoulder_r;
  restore_trunk_lengths(pose);
  constrain_shoulders(pose);
  auto restore = [&](const QVector3D& old_root,
                     const QVector3D& shoulder,
                     QVector3D& elbow,
                     QVector3D& hand) {
    if ((old_root - shoulder).lengthSquared() < 1.0e-10F &&
        std::abs((elbow - shoulder).length() - HP::UPPER_ARM_LEN) < 0.001F &&
        std::abs((hand - elbow).length() - HP::FORE_ARM_LEN) < 0.001F) {
      return;
    }
    // Keep the original bend plane and grip target as the torso turns.
    auto const axis = (hand - old_root).normalized();
    auto const arm = elbow - old_root;
    auto const pole = arm - axis * QVector3D::dotProduct(arm, axis);
    hand = PosePrimitives::clamp_to_reach(
        shoulder, hand, PosePrimitives::humanoid_arm_reach_limit());
    elbow = PosePrimitives::solve_arm_ik(shoulder,
                                         hand,
                                         {.upper_arm_len = HP::UPPER_ARM_LEN,
                                          .fore_arm_len = HP::FORE_ARM_LEN,
                                          .bend_preference = pole});
  };
  auto const grip = pose.hand_r;
  restore(old_r, pose.shoulder_r, pose.elbow_r, pose.hand_r);
  // The draw is measured from the grip. If the shoulder constraint moves
  // the bow, move the string target with it before solving the other arm.
  if (drawing_bow) {
    pose.hand_l += pose.hand_r - grip;
  }
  restore(old_l, pose.shoulder_l, pose.elbow_l, pose.hand_l);
}

void restore_leg_lengths(Render::GL::HumanoidPose& pose, bool knees_over_toes) {
  using HP = Render::GL::HumanProportions;
  constexpr float k_length_tolerance = 0.002F;
  auto restore = [&](QVector3D& knee,
                     const QVector3D& foot,
                     const QVector3D& hip_delta,
                     float lateral_sign) {
    QVector3D const hip =
        Render::Humanoid::PosePrimitives::hip_position(
            pose.pelvis_pos,
            lateral_sign < 0.0F ? Render::GL::Side::Left : Render::GL::Side::Right) +
        hip_delta;
    auto lengths_hold = [&]() {
      float const thigh = (knee - hip).length() / HP::UPPER_LEG_LEN;
      float const shin = (foot - knee).length() / HP::LOWER_LEG_LEN;
      return std::abs(thigh - 1.0F) <= k_length_tolerance &&
             std::abs(shin - 1.0F) <= k_length_tolerance;
    };
    auto hinges_forward = [&]() {
      QVector3D const line = foot - hip;
      float const t = std::clamp(QVector3D::dotProduct(knee - hip, line) /
                                     std::max(1.0e-6F, line.lengthSquared()),
                                 0.0F,
                                 1.0F);
      QVector3D const off = knee - (hip + line * t);
      constexpr float k_straight_leg_slack = 0.08F;
      return off.z() >= -0.02F &&
             off.x() * lateral_sign <= std::max(k_straight_leg_slack, off.z() * 0.25F);
    };
    if (lengths_hold() && (!knees_over_toes || hinges_forward())) {
      return;
    }

    constexpr float k_min_forward_bend = 0.04F;
    constexpr float k_max_outward_per_forward = 0.25F;
    QVector3D bend = knee - (hip + foot) * 0.5F;
    float const forward = bend.z();
    float const outward = bend.x() * lateral_sign;
    if (!knees_over_toes) {
      if (bend.lengthSquared() < 1.0e-6F) {
        bend = QVector3D(lateral_sign * 0.24F, 0.0F, 0.95F);
      }
    } else if (forward < k_min_forward_bend) {
      bend = QVector3D(lateral_sign * 0.24F, 0.0F, 0.95F);
    } else {
      float const limit = forward * k_max_outward_per_forward;
      bend.setX(lateral_sign * std::clamp(outward, -limit, limit));

      bend.setY(0.0F);
    }
    knee = Render::Humanoid::PosePrimitives::solve_knee_ik(
        hip,
        foot,
        {.upper_leg_len = HP::UPPER_LEG_LEN,
         .lower_leg_len = HP::LOWER_LEG_LEN,
         .knee_floor = HP::GROUND_Y + pose.foot_y_offset * 0.5F,
         .bend_preference = bend});
  };
  restore(pose.knee_l, pose.foot_l, pose.hip_l_delta, -1.0F);
  restore(pose.knee_r, pose.foot_r, pose.hip_r_delta, 1.0F);
}

void orient_shield(const HumanoidClipSpec& clip, Render::GL::HumanoidPose& pose) {
  // The roof and the side ranks have deliberately authored wrist frames.
  if (!pose.shield_right_l.isNull()) {
    return;
  }
  auto const spine = pose.neck_base - pose.pelvis_pos;
  float const along =
      std::clamp(QVector3D::dotProduct(pose.hand_l - pose.pelvis_pos, spine) /
                     std::max(spine.lengthSquared(), 1.0e-6F),
                 0.0F,
                 1.0F);
  auto const reach = pose.hand_l - (pose.pelvis_pos + spine * along);
  // Follow the forearm around the ribs. Keeping the same grip in every
  // clip lets the wrist turn continuously as the arm comes forward.
  float const angle = std::atan2(-reach.x(), reach.z());
  float yaw = std::clamp(angle, 0.65F, 1.04F);
  if (is_defensive_shield_hold(clip.hold_type)) {
    yaw = 0.0F;
  } else if (clip.combat_pose_type != BakerCombatPoseType::None ||
             clip.hold_type == BakerHoldType::Spear) {
    yaw = std::clamp(0.55F * angle, -0.1F, 0.58F);
  } else if (is_rpg_sword_clip(clip) || clip.attack_type == BakerAttackType::Sword ||
             clip.riding_type == BakerRidingType::SwordStrike) {
    yaw = std::clamp(0.70F * angle, 0.12F, 1.02F);
  } else if (clip.showcase_type == BakerShowcaseType::SwordFlourish) {
    yaw = angle;
  }
  pose.shield_right_l = {std::cos(yaw), 0.0F, std::sin(yaw)};
  if (pose.grip_axis_l.isNull()) {
    // Brace with the top edge slightly tucked towards the bearer. Do not
    // copy all of a forward lunge or a flinch into the heavy board.
    // As the wrist turns inward the near corner dips below the sightline.
    float const roll = std::lerp(0.10F, -0.075F, smooth01((yaw - 0.27F) / 0.17F));
    pose.grip_axis_l =
        (QVector3D(roll, 1.0F, -0.06F) + spine.normalized() * 0.22F).normalized();
  }
}

namespace {

// Roll the wrist into the cut, then unwind as the sword returns to guard.
// Rotate about the canted blade so the point follows the same attack trace.
void turn_sword_edge(const HumanoidClipSpec& clip,
                     float phase,
                     Render::GL::WeaponGrip& grip) {
  if (clip.attack_variant > 1U) {
    return;
  }
  bool const reverse = clip.attack_variant == 1U;
  float const army = reverse ? 65.0F : -24.0F;
  float const commander = reverse ? 40.0F : -34.0F;
  float const chamber = is_rpg_sword_clip(clip) ? commander : army;
  float const wind = smooth01((phase - 0.12F) / 0.26F);
  float const cut = smooth01((phase - 0.44F) / 0.14F);
  float const recover = smooth01((phase - 0.64F) / 0.32F);
  float const roll = std::lerp(chamber, reverse ? 86.0F : -76.0F, cut);

  using Kind = HumanoidSocketSpec::Kind;
  static auto const axis =
      weapon_socket_in_hand(Kind::SwordBladeBase).column(1).toVector3D();
  auto const blade = grip.right * axis.x() + grip.up * axis.y() +
                     QVector3D::crossProduct(grip.right, grip.up) * axis.z();
  auto const turn =
      QQuaternion::fromAxisAndAngle(blade, roll * wind * (1.0F - recover));
  grip.up = turn.rotatedVector(grip.up);
  grip.right = turn.rotatedVector(grip.right);
}

void throw_step(Render::GL::HumanoidPose& pose,
                const QVector3D& stride,
                float plant,
                float drive) {
  // Lift the lead sole on the way out and back. Keep it flat through release.
  auto const step = Animation::plant_step(plant);
  pose.foot_l += QVector3D(
      stride.x() * step.travel, stride.y() * step.lift, stride.z() * step.travel);
  pose.foot_pitch_l += 0.16F * step.lift * (2.0F * plant - 1.0F);

  // Roll the rear heel up about a fixed toe. The ankle follows a circular
  // arc, with forward travel equal to the rise times tan(half the angle).
  float const angle = 0.16F * drive;
  float const rise = Animation::humanoid_foot_contact_lift(-angle);
  pose.foot_pitch_r -= angle;
  pose.foot_r += QVector3D(0.0F, rise, rise * std::tan(0.5F * angle));
}

void bake_sling_throw(Render::GL::HumanoidPoseController& ctrl,
                      float phase,
                      Render::GL::HumanoidPose& pose) {
  constexpr float k_pi = std::numbers::pi_v<float>;
  auto const ramp = [phase](float begin, float end) {
    float const t = std::clamp((phase - begin) / (end - begin), 0.0F, 1.0F);
    return t * t * (3.0F - 2.0F * t);
  };
  auto const mix = [](const QVector3D& from, const QVector3D& to, float t) {
    return from * (1.0F - t) + to * t;
  };

  // A Balearic overhead cast: the slinger turns side-on, points the off hand
  // at the target and whirls the sling flat above the head for two
  // accelerating turns. The last turn swings the pouch out round the throwing
  // side, the arm drives forward over the top as the stone leaves at the
  // release marker, and the empty sling whips down across the body.
  auto const markers =
      Animation::authored_humanoid_clip_markers(Animation::k_humanoid_sling_throw_clip);
  float const release = markers.weapon_release;
  // Ranged attacks fade in as an upper-body overlay over roughly the first
  // third of the clip, so the sling only swings out flat once the raised arm
  // carries most of the weight; earlier it would sweep through the head.
  float const set = ramp(0.0F, 0.14F);
  float const spin_out = ramp(0.17F, 0.29F);
  float const cast = ramp(release - 0.09F, release);
  float const follow = ramp(release, release + 0.16F);
  float const recover = ramp(0.66F, 1.0F);
  float const engaged = 1.0F - recover;

  // Two turns that speed up into the release; the pouch points straight at
  // the target on the release frame and keeps the spin's momentum after it.
  constexpr float k_whirl_start = 0.12F;
  constexpr float k_turns = 2.0F;
  float const u =
      std::clamp((phase - k_whirl_start) / (release - k_whirl_start), 0.0F, 1.0F);
  float const swept = 0.40F * u + 0.60F * u * u;
  float const after = std::clamp((phase - release) / 0.10F, 0.0F, 1.0F);
  float const theta =
      0.5F * k_pi - 2.0F * k_pi * k_turns * (1.0F - swept) + 0.55F * k_pi * after;

  QVector3D const rest_hand = pose.hand_r - pose.shoulder_r;
  QVector3D const rest_offhand = pose.hand_l - pose.shoulder_l;
  // Hangs straight from the fist, as it does in the idle and walk clips.
  QVector3D const resting_sling = QVector3D(0.04F, -1.0F, 0.05F).normalized();

  // Side-on set, then the hips and shoulders drive round into the cast.
  float const twist = (-0.46F * set + 0.80F * cast - 0.10F * follow) * engaged;
  QVector3D const spine(pose.pelvis_pos.x(), 0.0F, pose.pelvis_pos.z());
  auto const turn = [&](QVector3D& joint, float angle) {
    float const dx = joint.x() - spine.x();
    float const dz = joint.z() - spine.z();
    float const c = std::cos(angle);
    float const s = std::sin(angle);
    joint = {spine.x() + dx * c - dz * s, joint.y(), spine.z() + dx * s + dz * c};
  };
  for (QVector3D* joint :
       {&pose.shoulder_l, &pose.shoulder_r, &pose.neck_base, &pose.head_pos}) {
    turn(*joint, twist);
  }
  float const hip_twist = 0.55F * twist;
  float const half_span = Render::GL::HumanProportions::HIP_LATERAL_OFFSET;
  pose.hip_r_delta += QVector3D(
      half_span * (std::cos(hip_twist) - 1.0F), 0.0F, half_span * std::sin(hip_twist));
  pose.hip_l_delta -= QVector3D(
      half_span * (std::cos(hip_twist) - 1.0F), 0.0F, half_span * std::sin(hip_twist));

  float const plant = ramp(0.03F, 0.20F) * engaged;
  throw_step(pose, {0.03F, 0.04F, 0.20F}, plant, cast * (1.0F - follow));
  ctrl.crouch((0.030F * set + 0.035F * cast + 0.030F * follow) * engaged);
  ctrl.tilt_torso((-0.05F * set + 0.04F * cast) * engaged,
                  (-0.05F * set + 0.17F * cast + 0.04F * follow) * engaged);

  // Throwing hand: a tight circle high over the head that leads the pouch,
  // then forward over the top and down across to the opposite hip.
  float const circle = 0.080F * spin_out * (1.0F - cast);
  QVector3D right = mix(rest_hand,
                        QVector3D(0.08F + circle * std::cos(theta),
                                  0.50F,
                                  -0.03F + circle * std::sin(theta)),
                        set);
  // Bring the fist around the shoulder on the way up.
  right.setZ(right.z() + 0.24F * (4.0F * set * (1.0F - set)));
  right = mix(right, {0.02F, 0.30F, 0.44F}, cast);
  right = mix(right, {-0.30F, -0.38F, 0.24F}, follow);
  ctrl.place_hand_at(Render::GL::Side::Right,
                     pose.shoulder_r + mix(right, rest_hand, recover));

  // Off hand sights the target along a straight arm, then yanks back to the
  // hip to whip the shoulders round.
  QVector3D left = mix(rest_offhand, {0.05F, 0.05F, 0.52F}, set);
  left = mix(left, {-0.06F, -0.36F, -0.04F}, cast);
  ctrl.place_hand_at(Render::GL::Side::Left,
                     pose.shoulder_l + mix(left, rest_offhand, recover));

  // The sling: hanging, then swung out by the spin on a plane tilted up over
  // the head on the far side and in front of the face, down on the open
  // throwing side and behind the head, finally
  // trailing down across the body after the stone has gone.
  QVector3D const flat(std::cos(theta),
                       -0.08F - 0.30F * std::cos(theta) + 0.16F * std::sin(theta),
                       std::sin(theta));
  QVector3D direction = mix(resting_sling, flat.normalized(), spin_out);
  direction = mix(direction, {-0.30F, -0.92F, 0.26F}, follow);
  direction = mix(direction, resting_sling, recover);
  if (direction.lengthSquared() < 1.0e-4F) {
    direction = resting_sling;
  }
  pose.weapon_grip = {.up = -direction.normalized(), .right = {}};
}

} // namespace

void bake_humanoid_clip_frame(BakeProfile profile,
                              const HumanoidClipSpec& clip,
                              std::uint32_t frame_index,
                              std::vector<QMatrix4x4>& out_palettes,
                              std::vector<QMatrix4x4>& out_sockets) {
  Render::GL::VariationParams variation{};
  variation.height_scale = 1.0F;
  variation.bulk_scale = 1.0F;
  variation.stance_width = 1.0F;
  variation.arm_swing_amp = 1.0F;
  variation.walk_speed_mult = 1.0F;
  variation.posture_slump = 0.0F;
  variation.shoulder_tilt = 0.0F;

  std::string_view const name{clip.name};
  float const phase =
      (!clip.loops && clip.frames > 1U)
          ? static_cast<float>(frame_index) / static_cast<float>(clip.frames - 1U)
          : static_cast<float>(frame_index) / static_cast<float>(clip.frames);

  Render::GL::HumanoidPose pose{};
  bool grip_oriented_by_stance = false;
  QQuaternion head_turn;
  bool const skeletal = profile == BakeProfile::Skeleton;
  if (clip.death_collapse != Animation::HumanoidDeathCollapse::None) {

    Render::GL::HumanoidGaitDescriptor gait{};
    gait.state = Render::GL::HumanoidMotionState::Idle;
    gait.cycle_time = 1.6F;
    gait.cycle_phase = 0.0F;
    gait.speed = 0.0F;
    gait.normalized_speed = 0.0F;
    Render::GL::HumanoidRendererBase::compute_locomotion_pose(
        0U, 0.0F, gait, variation, pose);

    float const death_blend = clip.loops ? 1.0F : phase;
    bake_death_pose(clip.death_collapse, death_blend, pose);
  } else if (clip.attack_type != BakerAttackType::None) {

    Render::GL::HumanoidGaitDescriptor hold_gait{};
    hold_gait.state = Render::GL::HumanoidMotionState::Hold;
    hold_gait.cycle_time = 1.8F;
    hold_gait.cycle_phase = 0.0F;
    hold_gait.speed = 0.0F;
    hold_gait.normalized_speed = 0.0F;
    Render::GL::HumanoidRendererBase::compute_locomotion_pose(
        0U, 0.0F, hold_gait, variation, pose);

    Render::GL::HumanoidAnimationContext anim_ctx{};
    anim_ctx.gait = hold_gait;
    anim_ctx.gait.state = Render::GL::HumanoidMotionState::Attacking;
    anim_ctx.attack_phase = phase;
    anim_ctx.jitter_seed = 0U;
    anim_ctx.inputs.is_attacking = true;
    anim_ctx.inputs.is_in_hold_mode = clip.attack_type == BakerAttackType::BowFromHold;
    anim_ctx.inputs.is_melee = !is_ranged_attack_type(clip.attack_type);
    anim_ctx.inputs.attack_variant = clip.attack_variant;

    Render::GL::HumanoidPoseController ctrl(pose, anim_ctx);
    float const sword_reach_scale = profile == BakeProfile::Skeleton ? 0.88F : 1.0F;
    switch (clip.attack_type) {
    case BakerAttackType::Unarmed:
      ctrl.unarmed_strike(phase, clip.attack_variant);
      break;
    case BakerAttackType::Sword:
      if (is_rpg_sword_clip(clip)) {
        apply_authored_rpg_sword_pose(ctrl, clip, phase, pose);
      } else if (profile == BakeProfile::SwordReady ||
                 profile == BakeProfile::Skeleton) {
        ctrl.combat_sword_slash_variant(phase, clip.attack_variant, sword_reach_scale);
      } else {
        ctrl.sword_slash_variant(phase, clip.attack_variant, sword_reach_scale);
      }
      turn_sword_edge(clip, phase, pose.weapon_grip);
      break;
    case BakerAttackType::Spear:
      if (is_rpg_spear_clip(clip)) {
        apply_authored_rpg_spear_pose(ctrl, clip, phase, pose);
      } else {
        ctrl.spear_thrust_variant(phase, clip.attack_variant);
      }
      break;
    case BakerAttackType::Sling:
      bake_sling_throw(ctrl, phase, pose);
      break;
    case BakerAttackType::Javelin: {
      float const windup = smooth01(phase / 0.34F);
      float const release = smooth01((phase - 0.34F) / 0.12F);
      float const follow = smooth01((phase - 0.46F) / 0.16F);
      float const recover = smooth01((phase - 0.62F) / 0.38F);

      float const plant = smooth01((phase - 0.06F) / 0.24F) * (1.0F - recover);
      throw_step(pose, {-0.03F, 0.032F, 0.18F}, plant, release * (1.0F - follow));
      ctrl.crouch((0.035F * windup + 0.030F * follow) * (1.0F - recover));
      ctrl.tilt_torso((-0.11F * windup + 0.14F * release) * (1.0F - recover),
                      (-0.14F * windup + 0.28F * release) * (1.0F - recover));

      QVector3D const rest_r(0.16F, -0.28F, 0.18F);
      QVector3D const loaded_r(0.20F, 0.18F, -0.32F);
      QVector3D const release_r(0.06F, 0.14F, 0.46F);
      QVector3D const follow_r(-0.08F, -0.16F, 0.38F);
      QVector3D rel_r = rest_r * (1.0F - windup) + loaded_r * windup;
      rel_r = rel_r * (1.0F - release) + release_r * release;
      rel_r = rel_r * (1.0F - follow) + follow_r * follow;
      rel_r = rel_r * (1.0F - recover) + rest_r * recover;
      ctrl.place_hand_at(Render::GL::Side::Right, pose.shoulder_r + rel_r);

      QVector3D const rest_l(-0.08F, -0.26F, 0.20F);
      QVector3D const aim_l(-0.02F, 0.04F, 0.42F);
      QVector3D const pull_l(-0.18F, -0.22F, 0.06F);
      QVector3D rel_l = rest_l * (1.0F - windup) + aim_l * windup;
      rel_l = rel_l * (1.0F - release) + pull_l * release;
      rel_l = rel_l * (1.0F - recover) + rest_l * recover;
      ctrl.place_hand_at(Render::GL::Side::Left, pose.shoulder_l + rel_l);

      QVector3D const jav_dir =
          QVector3D(-0.04F * release, 0.26F - 0.22F * release - 0.18F * follow, 1.0F)
              .normalized();
      pose.weapon_grip = Render::Humanoid::grip_for_weapon_direction(
          jav_dir,
          Render::GL::resolve_spear_direction(Render::GL::AnimationInputs{}),
          true);
      pose.grip_axis_l = QVector3D(0.0F, 1.0F, 0.0F);
      break;
    }
    case BakerAttackType::Bow:
      apply_bow_pose(ctrl, name == "rpg_bow_power", phase, pose);
      break;
    case BakerAttackType::BowMelee:
      ctrl.bow_melee_strike(phase, clip.attack_variant);
      break;
    case BakerAttackType::SpearFromHold:
      ctrl.kneel(0.875F);
      ctrl.spear_thrust_from_hold(phase, 0.875F);
      break;
    case BakerAttackType::BowFromHold:
      ctrl.kneel(1.125F);
      ctrl.aim_bow(phase);
      break;
    default:
      break;
    }
  } else if (clip.combat_pose_type != BakerCombatPoseType::None) {
    Render::GL::HumanoidGaitDescriptor hold_gait{};
    hold_gait.state = Render::GL::HumanoidMotionState::Hold;
    hold_gait.cycle_time = 1.8F;
    hold_gait.cycle_phase = 0.0F;
    hold_gait.speed = 0.0F;
    hold_gait.normalized_speed = 0.0F;
    Render::GL::HumanoidRendererBase::compute_locomotion_pose(
        0U, 0.0F, hold_gait, variation, pose);

    Render::GL::HumanoidAnimationContext anim_ctx{};
    anim_ctx.gait = hold_gait;
    anim_ctx.gait.state = Render::GL::HumanoidMotionState::Attacking;
    anim_ctx.attack_phase = 0.0F;
    anim_ctx.jitter_seed = 0U;
    anim_ctx.inputs.is_attacking = true;
    anim_ctx.inputs.is_melee = true;
    anim_ctx.inputs.attack_variant = 0U;

    Render::GL::HumanoidPoseController ctrl(pose, anim_ctx);
    float const sword_reach_scale = profile == BakeProfile::Skeleton ? 0.88F : 1.0F;
    auto const weapon = ready_weapon_for_profile(profile);
    if (profile == BakeProfile::Default) {
      // Start reactions and the next attack in the same guard as the jab.
      // Dropping the fists to the hips here forces a wrist flip on entry.
      ctrl.unarmed_strike(0.0F, 0U);
    } else if (weapon == Animation::HumanoidReadyWeapon::None) {
      static_cast<void>(apply_ground_stance_for_profile(ctrl, profile));
    }
    float const pose_phase =
        clip.loops ? phase : transition_phase(frame_index, clip.frames);
    ctrl.take_fight_pose(fight_pose(clip.combat_pose_type, pose_phase, weapon),
                         weapon,
                         sword_reach_scale);
  } else if (clip.riding_type != BakerRidingType::None) {
    grip_oriented_by_stance = bake_riding_pose(profile, clip, phase, variation, pose);
  } else {
    Render::GL::HumanoidGaitDescriptor gait{};
    // The poses below bend a man who stands in place.
    auto const stand_still = [&] {
      gait.cycle_phase = 0.0F;
      Render::GL::HumanoidRendererBase::compute_locomotion_pose(
          0U, 0.0F, gait, variation, pose);
      Render::GL::HumanoidAnimationContext standing{};
      standing.gait = gait;
      standing.gait.state = Render::GL::HumanoidMotionState::Idle;
      return standing;
    };
    gait.state = clip.state;
    gait.cycle_time = clip.cycle_time;

    gait.travel_lateral = clip.travel_lateral;
    gait.travel_alignment =
        std::sqrt(std::max(0.0F, 1.0F - (clip.travel_lateral * clip.travel_lateral)));

    switch (clip.state) {
    case Render::GL::HumanoidMotionState::Idle:
      gait.speed = 0.0F;
      gait.normalized_speed = 0.0F;
      break;
    case Render::GL::HumanoidMotionState::Walk:
      gait.speed = 1.5F;
      gait.normalized_speed = 1.0F;
      break;
    case Render::GL::HumanoidMotionState::Run:
      gait.speed = 4.0F;
      gait.normalized_speed = 1.0F;
      break;
    case Render::GL::HumanoidMotionState::Hold:
    default:
      gait.speed = 0.0F;
      gait.normalized_speed = 0.0F;
      break;
    }

    if (clip.work_type == BakerWorkType::CrewPush) {
      gait.speed = k_crew_push_bake_speed;
      gait.cycle_phase = phase;
      Render::GL::HumanoidRendererBase::compute_locomotion_pose(
          0U, phase * clip.cycle_time, gait, variation, pose);
      Render::GL::HumanoidAnimationContext anim_ctx{};
      anim_ctx.gait = gait;
      anim_ctx.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
      anim_ctx.inputs.is_constructing = true;
      Render::GL::HumanoidPoseController ctrl(pose, anim_ctx);
      ctrl.construction_pose(Animation::HumanoidConstructionPoseKind::CrewPush, phase);
    } else if (clip.work_type != BakerWorkType::None) {
      auto anim_ctx = stand_still();
      anim_ctx.inputs.is_constructing = true;
      Render::GL::HumanoidPoseController ctrl(pose, anim_ctx);
      switch (clip.work_type) {
      case BakerWorkType::Hammer:
        ctrl.construction_hammer(phase);
        break;
      case BakerWorkType::Saw:
        ctrl.construction_saw(phase);
        break;
      case BakerWorkType::Chisel:
        ctrl.construction_chisel(phase, false);
        break;
      case BakerWorkType::KneelingChisel:
        ctrl.kneel(0.875F);
        ctrl.construction_chisel(phase, true);
        break;
      case BakerWorkType::Reap:
        ctrl.construction_reap(phase);
        break;
      case BakerWorkType::CrewCrank:
        ctrl.construction_pose(Animation::HumanoidConstructionPoseKind::CrewCrank,
                               phase);
        break;
      case BakerWorkType::CrewHeave:
        ctrl.construction_pose(Animation::HumanoidConstructionPoseKind::CrewHeave,
                               phase);
        break;

      case BakerWorkType::Climb:
        ctrl.climb_ladder(phase);
        break;
      case BakerWorkType::CrewPush:
      case BakerWorkType::None:
        break;
      }
    } else if (clip.traversal != Animation::TraversalMove::None) {
      auto const anim_ctx = stand_still();
      Render::GL::HumanoidPoseController ctrl(pose, anim_ctx);
      ctrl.take_joints(Animation::resolve_traversal_pose(clip.traversal, phase));
    } else if (clip.showcase_type != BakerShowcaseType::None) {
      auto anim_ctx = stand_still();
      Render::GL::HumanoidPoseController ctrl(pose, anim_ctx);
      ctrl.apply_showcase_move(to_showcase_move(clip.showcase_type),
                               transition_phase(frame_index, clip.frames));
    } else if (clip.hold_type != BakerHoldType::None) {
      (void)stand_still();
      bake_hold_pose(profile, clip.hold_type, phase, pose);
    } else if (clip.ambient_idle_type != BakerAmbientIdleType::None) {
      auto anim_ctx = stand_still();
      float const ambient_phase = transition_phase(frame_index, clip.frames);
      anim_ctx.gait.is_airborne = clip.ambient_idle_type == BakerAmbientIdleType::Jump;
      Render::GL::HumanoidPoseController ctrl(pose, anim_ctx);
      // Start and finish on frame zero of this loadout's resting stance.
      // Live breathing continues underneath while the action fades in and out.
      float const idle_phase = 4.0F * ambient_phase * (1.0F - ambient_phase) *
                               clip.cycle_time /
                               Animation::k_humanoid_idle_breath_cycle_time;
      if (name.ends_with("_bow")) {
        ctrl.rest_bow_idle(idle_phase);
        grip_oriented_by_stance = true;
      } else {
        grip_oriented_by_stance = apply_ground_stance_for_profile(ctrl, profile);
      }
      if (!skeletal) {
        ctrl.apply_idle_breath(idle_phase, false);
      }
      head_turn = gait_detail(pose, anim_ctx.gait.state, idle_phase, skeletal);
      ctrl.apply_ambient_idle_explicit(clip.ambient_idle_type, ambient_phase);
      if (clip.ambient_idle_type == BakerAmbientIdleType::InspectWeapon &&
          phase > 0.0F && phase < 1.0F) {
        float const lift = smooth01(phase / 0.32F) * smooth01((1.0F - phase) / 0.28F);
        float const roll =
            15.0F * lift * std::sin(phase * 4.0F * std::numbers::pi_v<float>);
        auto const tilt = QQuaternion::fromEulerAngles(8.0F * lift, 0.0F, roll);
        pose.weapon_grip.up = tilt.rotatedVector(pose.weapon_grip.up);
        pose.weapon_grip.right = tilt.rotatedVector(pose.weapon_grip.right);
        head_turn *=
            QQuaternion::fromEulerAngles(13.0F * lift, 10.0F * lift, -0.3F * roll);
      }
    } else {
      gait.cycle_phase = phase;
      Render::GL::HumanoidRendererBase::compute_locomotion_pose(
          0U, phase * clip.cycle_time, gait, variation, pose);
      Render::GL::HumanoidAnimationContext anim_ctx{};
      anim_ctx.gait = gait;
      anim_ctx.gait.state = clip.state;
      if (clip.state == Render::GL::HumanoidMotionState::Run) {
        anim_ctx.inputs.movement_state = Render::Creature::MovementAnimationState::Run;
      } else if (gait.speed > 0.1F) {
        anim_ctx.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
      } else {
        anim_ctx.inputs.movement_state = Render::Creature::MovementAnimationState::Idle;
      }
      Render::GL::HumanoidPoseController ctrl(pose, anim_ctx);
      std::string_view const clip_name{clip.name};
      if (clip_name == "idle_bow_rest") {
        ctrl.rest_bow_idle(phase);
        grip_oriented_by_stance = true;
      } else if (clip_name.ends_with("_bow")) {
        ctrl.carry_bow();
        grip_oriented_by_stance = true;
      } else {
        grip_oriented_by_stance = apply_ground_stance_for_profile(
            ctrl, profile, clip.state != Render::GL::HumanoidMotionState::Idle);
      }
      if (!skeletal && clip.state == Render::GL::HumanoidMotionState::Idle) {
        ctrl.apply_idle_breath(phase, false);
      }
      head_turn = gait_detail(pose, clip.state, phase, skeletal);
    }
  }

  if (clip.death_collapse == Animation::HumanoidDeathCollapse::None &&
      clip.riding_type == BakerRidingType::None &&
      clip.traversal == Animation::TraversalMove::None &&
      clip.showcase_type == BakerShowcaseType::None) {

    restore_leg_lengths(pose,
                        is_rpg_sword_clip(clip) || is_rpg_spear_clip(clip) ||
                            clip.attack_type != BakerAttackType::None ||
                            clip.combat_pose_type != BakerCombatPoseType::None);
  }

  bool const drawing_bow = clip.attack_type == BakerAttackType::Bow ||
                           clip.attack_type == BakerAttackType::BowFromHold ||
                           clip.riding_type == BakerRidingType::BowShot;
  restore_upper_body_lengths(pose, drawing_bow);
  bool const shield_axis_applied =
      profile == BakeProfile::SwordReady || profile == BakeProfile::Skeleton;
  if (shield_axis_applied) {
    orient_shield(clip, pose);
  }

  auto const seat = pose.pelvis_pos;
  bool const riding_trick = clip.riding_type != BakerRidingType::None &&
                            clip.ambient_idle_type != BakerAmbientIdleType::None;
  float const pitch =
      riding_trick ? apply_riding_trick(clip.ambient_idle_type, phase, pose) : 0.0F;

  if (grip_oriented_by_stance || shield_axis_applied ||
      is_defensive_shield_hold(clip.hold_type) ||
      clip.showcase_type != BakerShowcaseType::None ||
      clip.traversal != Animation::TraversalMove::None || is_rpg_sword_clip(clip) ||
      is_rpg_spear_clip(clip) || clip.work_type != BakerWorkType::None ||
      clip.combat_pose_type != BakerCombatPoseType::None ||
      clip.attack_type == BakerAttackType::Unarmed ||
      clip.attack_type == BakerAttackType::Sword ||
      clip.attack_type == BakerAttackType::BowMelee ||
      clip.attack_type == BakerAttackType::Spear ||
      clip.attack_type == BakerAttackType::SpearFromHold || drawing_bow ||
      clip.attack_type == BakerAttackType::Sling ||
      clip.attack_type == BakerAttackType::Javelin ||
      clip.hold_type == BakerHoldType::Spear || clip.hold_type == BakerHoldType::Bow ||
      clip.hold_type == BakerHoldType::Wade ||
      clip.riding_type == BakerRidingType::IdleBow ||
      clip.riding_type == BakerRidingType::ChargeBow ||
      clip.riding_type == BakerRidingType::ReiningBow ||
      clip.riding_type == BakerRidingType::SwordStrike ||
      clip.riding_type == BakerRidingType::SpearThrust ||
      ((profile == BakeProfile::SwordReady || profile == BakeProfile::Skeleton) &&
       clip.riding_type != BakerRidingType::None)) {
    Render::Humanoid::rebuild_humanoid_frames(pose, QVector3D(1.0F, 1.0F, 1.0F), 1.0F);
  }

  Render::Humanoid::BonePalette palette{};
  Render::Humanoid::evaluate_skeleton(pose, QVector3D(1.0F, 0.0F, 0.0F), palette);
  if (riding_trick) {
    // The rider renderer aligns the root with the live saddle. Leave the
    // root there as the weight passes from the hips to the hand or feet.
    palette[static_cast<std::size_t>(HumanoidBone::Root)].setColumn(
        3, QVector4D(seat, 1.0F));
    palette[static_cast<std::size_t>(HumanoidBone::Pelvis)].rotate(
        pitch, 1.0F, 0.0F, 0.0F);
  }
  auto& head = palette[static_cast<std::size_t>(HumanoidBone::Head)];
  if (drawing_bow || clip.attack_type == BakerAttackType::Sling ||
      clip.attack_type == BakerAttackType::Javelin) {
    // Let the shoulders drive the shot while the eyes stay on target.
    // Express world up in the head frame so this only counters the neck tilt.
    QVector3D const up(0.0F, 1.0F, 0.0F);
    auto const level = QQuaternion::rotationTo(up, head.transposed().mapVector(up));
    float const aim = smooth01(phase / 0.20F) * smooth01((1.0F - phase) / 0.35F);
    head_turn = QQuaternion::slerp({}, level, 0.80F * aim);
  }
  head.rotate(head_turn);
  for (std::size_t b = 0; b < Render::Humanoid::k_bone_count; ++b) {
    out_palettes.push_back(palette[b]);
  }

  for (auto const& spec : k_humanoid_sockets) {
    switch (spec.kind) {
    case HumanoidSocketSpec::Kind::GripFrame:
      if (spec.socket == Render::Humanoid::HumanoidSocket::GripR &&
          pose.body_frames.grip_r.radius > 0.0F) {
        out_sockets.push_back(attachment_frame_matrix(pose.body_frames.grip_r));
        continue;
      }
      if (spec.socket == Render::Humanoid::HumanoidSocket::GripL &&
          pose.body_frames.grip_l.radius > 0.0F) {
        out_sockets.push_back(attachment_frame_matrix(pose.body_frames.grip_l));
        continue;
      }
      break;
    case HumanoidSocketSpec::Kind::SwordBladeBase:
    case HumanoidSocketSpec::Kind::SwordBladeTip:
    case HumanoidSocketSpec::Kind::SpearShaftBase:
    case HumanoidSocketSpec::Kind::SpearShaftTip:
    case HumanoidSocketSpec::Kind::SpearHeadTip:
      out_sockets.push_back(palette[static_cast<std::size_t>(HumanoidBone::HandR)] *
                            weapon_socket_in_hand(spec.kind));
      continue;
    case HumanoidSocketSpec::Kind::TopologySocket:
      break;
    }
    out_sockets.push_back(Render::Humanoid::socket_transform(palette, spec.socket));
  }

  // What moves the whole figure is baked into both skinning and attachment frames,
  // so the trace follows the blade.
  auto const move_figure = [&](const QMatrix4x4& move) {
    auto const move_frame = [&](auto& frames, std::size_t count) {
      for (auto i = frames.size() - count; i < frames.size(); ++i) {
        frames[i] = move * frames[i];
      }
    };
    move_frame(out_palettes, Render::Humanoid::k_bone_count);
    move_frame(out_sockets, k_humanoid_sockets.size());
  };
  if (float const turn_degrees = baked_body_turn_degrees(name, phase);
      turn_degrees != 0.0F) {
    QMatrix4x4 turn;
    turn.translate(pose.foot_l);
    turn.rotate(turn_degrees, 0.0F, 1.0F, 0.0F);
    turn.translate(-pose.foot_l);
    move_figure(turn);
  }
  if (clip.hips_as_standing) {
    auto const hips =
        palette[static_cast<std::size_t>(HumanoidBone::Pelvis)].column(3).toVector3D();
    QMatrix4x4 down;
    down.translate(QVector3D(0.0F, Animation::Rig::MountedSeat::standing_hips_y, 0.0F) -
                   hips);
    move_figure(down);
  }
}

} // namespace humanoid_manifest_detail

auto baked_body_turn_degrees(std::string_view clip_name,
                             float phase) noexcept -> float {
  if (clip_name != "rpg_sword_spin") {
    return 0.0F;
  }
  return 360.0F * humanoid_manifest_detail::smooth01(phase / 0.52F);
}

} // namespace Render::Humanoid
