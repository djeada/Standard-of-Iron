#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <initializer_list>
#include <numeric>
#include <string_view>
#include <vector>

#include "animation/attack_pose_manifest.h"
#include "animation/clip_manifest.h"
#include "animation/rig/humanoid_proportions.h"
#include "render/creature/animation_inputs.h"
#include "render/creature/humanoid/asset/humanoid_manifest.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/runtime/humanoid_pose_policies.h"
#include "render/creature/humanoid/runtime/pose_controller.h"
#include "render/creature/humanoid/runtime/pose_primitives.h"
#include "render/creature/humanoid/runtime/skeleton_evaluator.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"

namespace {

TEST(WeaponPoseContinuity, FireballGestureStartsAndFinishesAtTheUncastPose) {
  auto sample = [](float phase, bool casting) {
    Render::GL::HumanoidPose pose{};
    pose.neck_base = {0.0F, 1.4F, 0.0F};
    pose.head_pos = {0.0F, 1.6F, 0.0F};
    pose.hand_r = {0.25F, 1.0F, 0.0F};
    pose.hand_l = {-0.25F, 1.0F, 0.0F};
    pose.elbow_r = {0.22F, 1.15F, 0.0F};
    pose.elbow_l = {-0.22F, 1.15F, 0.0F};
    Render::GL::HumanoidAnimationContext anim{};
    anim.inputs.is_casting = casting;
    anim.inputs.cast_kind = Render::GL::CastVisualKind::Fireball;
    anim.attack_phase = phase;
    Render::Entity::HumanoidPosePolicyInputs inputs;
    inputs.animation = &anim;
    Render::Entity::apply_humanoid_pose_policy(
        Render::Humanoid::HumanoidPosePolicy::GravePriestCast, inputs, pose);
    return std::array{pose.hand_r,
                      pose.hand_l,
                      pose.elbow_r,
                      pose.elbow_l,
                      pose.head_pos,
                      pose.neck_base};
  };
  auto const rest = sample(0, false);
  for (float phase : {0.0F, 0.00001F, 0.99999F, 1.0F}) {
    auto const pose = sample(phase, true);
    for (std::size_t i = 0; i < rest.size(); ++i) {
      EXPECT_LT((pose[i] - rest[i]).length(), 0.0001F) << phase << ": " << i;
    }
  }
  EXPECT_GT((sample(0.52F, true)[0] - rest[0]).length(), 0.20F);
}

TEST(HumanoidPrepare, EveryPosePolicyResolvesToADefinitionThatMovesThePose) {
  Render::GL::HumanoidPose base{};
  base.neck_base = QVector3D(0.0F, 1.4F, 0.0F);
  base.head_pos = QVector3D(0.0F, 1.6F, 0.0F);
  base.hand_r = QVector3D(0.25F, 1.0F, 0.0F);
  base.hand_l = QVector3D(-0.25F, 1.0F, 0.0F);
  base.elbow_r = QVector3D(0.22F, 1.15F, 0.0F);
  base.elbow_l = QVector3D(-0.22F, 1.15F, 0.0F);

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_casting = true;
  anim.inputs.cast_kind = Render::GL::CastVisualKind::Fireball;
  anim.attack_phase = 0.5F;

  Render::Entity::HumanoidPosePolicyInputs inputs;
  inputs.animation = &anim;

  for (auto const policy : {Render::Humanoid::HumanoidPosePolicy::SkeletonProportions,
                            Render::Humanoid::HumanoidPosePolicy::HealerChannel,
                            Render::Humanoid::HumanoidPosePolicy::HealerStaff,
                            Render::Humanoid::HumanoidPosePolicy::GravePriestCast}) {
    Render::GL::HumanoidPose pose = base;
    Render::Entity::apply_humanoid_pose_policy(policy, inputs, pose);
    EXPECT_NE(pose.head_pos, base.head_pos)
        << "pose policy " << static_cast<int>(policy) << " left the pose untouched";
  }

  Render::GL::HumanoidPose cast = base;
  Render::Entity::apply_humanoid_pose_policy(
      Render::Humanoid::HumanoidPosePolicy::GravePriestCast, inputs, cast);

  Render::GL::HumanoidAnimationContext resting{};
  Render::Entity::HumanoidPosePolicyInputs resting_inputs;
  resting_inputs.animation = &resting;
  Render::GL::HumanoidPose idle = base;
  Render::Entity::apply_humanoid_pose_policy(
      Render::Humanoid::HumanoidPosePolicy::GravePriestCast, resting_inputs, idle);

  EXPECT_GT(cast.hand_r.z(), idle.hand_r.z())
      << "the grave priest must push his casting hand forward";
  EXPECT_GT(cast.hand_r.y(), idle.hand_r.y())
      << "the grave priest must raise his casting hand";
}

template <typename Sample>
void expect_pose_channel_continuity(Sample sample,
                                    std::initializer_list<float> boundaries) {
  for (float const phase : boundaries) {
    auto const before = sample(phase - 0.00001F);
    auto const after = sample(phase + 0.00001F);
    ASSERT_EQ(before.size(), after.size());
    for (std::size_t i = 0; i < before.size(); ++i) {
      EXPECT_NEAR(before[i], after[i], 0.001F) << "phase " << phase << " channel " << i;
      EXPECT_TRUE(std::isfinite(after[i]));
    }
  }
  auto const start = sample(0.0F);
  auto const finish = sample(1.0F);
  for (std::size_t i = 0; i < start.size(); ++i) {
    EXPECT_NEAR(start[i], finish[i], 0.0001F) << "loop channel " << i;
  }
}

TEST(WeaponPoseContinuity, InfantryCutsAndThrustsJoinWithoutHandOrBodyPops) {
  using Kind = Animation::HumanoidWeaponAttackKind;
  for (auto kind : {Kind::SwordSlash,
                    Kind::CombatSwordSlash,
                    Kind::SpearThrust,
                    Kind::SpearThrustFromHold}) {
    for (std::uint8_t variant = 0; variant < 3; ++variant) {
      SCOPED_TRACE(static_cast<int>(kind));
      SCOPED_TRACE(static_cast<int>(variant));
      expect_pose_channel_continuity(
          [&](float phase) {
            auto const s =
                Animation::resolve_humanoid_weapon_attack_pose({.kind = kind,
                                                                .attack_phase = phase,
                                                                .variant = variant,
                                                                .shoulder_y = 1.2F,
                                                                .waist_y = 0.75F});
            return std::array{s.right_hand.x,
                              s.right_hand.y,
                              s.right_hand.z,
                              s.left_hand.x,
                              s.left_hand.y,
                              s.left_hand.z,
                              s.blade_direction.x,
                              s.blade_direction.y,
                              s.blade_direction.z,
                              s.shoulder_r_z_delta,
                              s.shoulder_l_z_delta,
                              s.shoulder_r_y_delta,
                              s.shoulder_l_y_delta,
                              s.pelvis_z_delta,
                              s.pelvis_y_delta,
                              s.head_z_delta,
                              s.foot_r_z_delta,
                              s.foot_l_z_delta};
          },
          {0.10F, 0.18F, 0.32F, 0.34F, 0.42F, 0.58F, 0.62F, 0.76F, 0.90F});
    }
  }
}

TEST(WeaponPoseContinuity, MountedCutsKeepReinHeadAndTorsoThroughRecovery) {
  expect_pose_channel_continuity(
      [](float phase) {
        auto const s =
            Animation::resolve_mounted_sword_strike_pose({.attack_phase = phase});
        return std::array{s.right_hand.forward,
                          s.right_hand.right,
                          s.right_hand.up,
                          s.torso_twist,
                          s.side_lean,
                          s.forward_lean,
                          s.torso_commit,
                          s.counter_lift,
                          s.shoulder_dip,
                          s.left_hand_up_offset,
                          s.head_forward_tilt,
                          s.head_side_tilt};
      },
      {0.22F, 0.42F, 0.68F, 0.84F});
}

TEST(WeaponPoseContinuity, MountedThrustKeepsBothHandsAndHeadThroughRecovery) {
  expect_pose_channel_continuity(
      [](float phase) {
        auto const s =
            Animation::resolve_mounted_spear_thrust_pose({.attack_phase = phase});
        return std::array{s.right_hand.forward,
                          s.right_hand.right,
                          s.right_hand.up,
                          s.left_hand.forward,
                          s.left_hand.right,
                          s.left_hand.up,
                          s.forward_lean,
                          s.torso_twist,
                          s.shoulder_drop,
                          s.torso_compression,
                          s.head_forward_tilt};
      },
      {0.20F, 0.30F, 0.50F, 0.65F});
}

TEST(WeaponPoseContinuity, BowsReleaseBackwardsBeforeReturningToNock) {
  expect_pose_channel_continuity(
      [](float phase) {
        auto const s = Animation::resolve_humanoid_bow_draw_pose(
            {.draw_phase = phase, .jitter_seed = 0.35F, .shoulder_y = 1.2F});
        return std::array{s.right_hand.x,
                          s.right_hand.y,
                          s.right_hand.z,
                          s.string_fingers.x,
                          s.string_fingers.y,
                          s.string_fingers.z,
                          s.shoulder_l_y_delta,
                          s.shoulder_r_y_delta,
                          s.pelvis_z_delta,
                          s.head_z_delta};
      },
      {0.19F, 0.35F, 0.50F, 0.58F, 0.72F, 0.88F});
  expect_pose_channel_continuity(
      [](float phase) {
        auto const s = Animation::resolve_mounted_bow_draw_pose({.draw_phase = phase});
        return std::array{s.right_hand.z,
                          s.right_hand.x,
                          s.right_hand.y,
                          s.string_fingers.z,
                          s.string_fingers.x,
                          s.string_fingers.y,
                          s.shoulder_turn};
      },
      {0.19F, 0.35F, 0.50F, 0.58F, 0.72F, 0.88F});
  auto const draw = Animation::resolve_humanoid_bow_draw_pose({.draw_phase = 0.50F});
  auto const release = Animation::resolve_humanoid_bow_draw_pose({.draw_phase = 0.58F});
  EXPECT_LT(release.string_fingers.z, draw.string_fingers.z);
  auto const mounted_draw =
      Animation::resolve_mounted_bow_draw_pose({.draw_phase = 0.50F});
  auto const mounted_release =
      Animation::resolve_mounted_bow_draw_pose({.draw_phase = 0.58F});
  EXPECT_LT(mounted_release.string_fingers.z, mounted_draw.string_fingers.z);
}

TEST(AnimationCoreAttackPoseManifest, CombatSwordVariantOwnsReachAndBodyDrive) {
  auto const sample = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::CombatSwordSlash,
      .attack_phase = 0.62F,
      .variant = 0U,
      .reach_scale = 1.20F,
      .attack_emphasis = 1.25F,
      .finisher_attack = true,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });

  EXPECT_GT(sample.right_hand.z, 0.25F);
  EXPECT_GT(sample.left_hand.z, 0.25F);
  EXPECT_GT(sample.shoulder_r_z_delta, 0.0F);
  EXPECT_GT(sample.pelvis_z_delta, 0.0F);
  EXPECT_LT(sample.pelvis_y_delta, 0.0F);
  // The rear foot drives by pivoting on its planted ball, not by sliding back.
  EXPECT_LT(sample.foot_pitch_l_delta, 0.0F);
  EXPECT_EQ(sample.foot_l_z_delta, 0.0F);
}

TEST(AnimationCoreAttackPoseManifest, FrontFootLandsBeforeContactAndStaysPlanted) {
  using Kind = Animation::HumanoidWeaponAttackKind;
  for (auto kind : {Kind::CombatSwordSlash, Kind::SpearThrust}) {
    auto sample = [kind](float phase) {
      return Animation::resolve_humanoid_weapon_attack_pose(
          {.kind = kind, .attack_phase = phase, .shoulder_y = 1.20F, .waist_y = 0.75F});
    };
    EXPECT_GT(sample(0.30F).foot_r_y_delta, 0.05F);
    auto const plant = sample(0.44F);
    EXPECT_GT(plant.foot_r_z_delta, 0.10F);
    for (float phase : {0.44F, 0.52F, 0.60F, 0.65F}) {
      auto const hit = sample(phase);
      EXPECT_FLOAT_EQ(hit.foot_r_y_delta, 0.0F);
      EXPECT_FLOAT_EQ(hit.foot_r_z_delta, plant.foot_r_z_delta);
      EXPECT_FLOAT_EQ(hit.foot_r_x_delta, plant.foot_r_x_delta);
    }
    EXPECT_GT(sample(0.82F).foot_r_y_delta, 0.05F);
    EXPECT_FLOAT_EQ(sample(1.0F).foot_r_z_delta, 0.0F);
  }
}

TEST(AnimationCoreAttackPoseManifest, CombatSwordSpendsLateCycleInFollowThrough) {
  auto const early_followthrough = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::CombatSwordSlash,
      .attack_phase = 0.68F,
      .variant = 0U,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });
  auto const late_followthrough = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::CombatSwordSlash,
      .attack_phase = 0.86F,
      .variant = 0U,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });
  auto const brief_recovery = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::CombatSwordSlash,
      .attack_phase = 0.98F,
      .variant = 0U,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });

  EXPECT_GT(
      std::abs(late_followthrough.right_hand.x - early_followthrough.right_hand.x),
      0.02F);
  EXPECT_LT(brief_recovery.right_hand.z, late_followthrough.right_hand.z);
}

TEST(AnimationCoreAttackPoseManifest, SwordSlashVariantCanReverseDirection) {
  auto const right_to_left = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::SwordSlash,
      .attack_phase = 0.58F,
      .variant = 0U,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });
  auto const left_to_right = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::SwordSlash,
      .attack_phase = 0.58F,
      .variant = 1U,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });

  EXPECT_LT(right_to_left.right_hand.x, left_to_right.right_hand.x);
  EXPECT_GT(right_to_left.shoulder_r_z_delta, left_to_right.shoulder_r_z_delta);
}

TEST(AnimationCoreAttackPoseManifest, SpearVariantExposesOffhandGripPolicy) {
  auto const thrust = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::SpearThrust,
      .attack_phase = 0.50F,
      .variant = 1U,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });

  EXPECT_TRUE(thrust.spear_grip.active());

  EXPECT_GT(thrust.right_hand.y, 0.75F);
  EXPECT_LT(thrust.right_hand.y, 1.20F);
  EXPECT_GT(thrust.right_hand.z, 0.40F);
  EXPECT_LT(thrust.right_hand.z, 0.55F);
  EXPECT_GT(thrust.foot_r_z_delta, 0.0F);
  EXPECT_GT(thrust.spear_grip.spacing, 0.25F);
  EXPECT_NEAR(thrust.left_hand.x - thrust.right_hand.x,
              thrust.spear_grip.direction.x * thrust.spear_grip.spacing,
              1e-5F);
}

TEST(AnimationCoreAttackPoseManifest, ArcherMeleeUsesTwoHandedBowDrive) {
  auto const chamber = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::BowMeleeStrike,
      .attack_phase = 0.20F,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });
  auto const contact = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::BowMeleeStrike,
      .attack_phase = 0.60F,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });

  EXPECT_GT(contact.right_hand.z, chamber.right_hand.z + 0.35F);
  EXPECT_GT(contact.left_hand.z, chamber.left_hand.z + 0.35F);
  EXPECT_LT(std::abs(contact.right_hand.x - contact.left_hand.x), 0.45F);
  EXPECT_GT(contact.foot_r_z_delta, 0.0F);
  EXPECT_FALSE(contact.spear_grip.active());
}

TEST(AnimationCoreClipManifest, InfantryAndMountedSpearClipsAreNotCrossWired) {
  auto const infantry = Animation::humanoid_clip_manifest();
  auto const rider = Animation::rider_clip_manifest();
  auto const spear_state = Animation::state_index(Animation::StateId::AttackSpear);

  EXPECT_EQ(infantry.clips[spear_state], Animation::k_humanoid_attack_spear_a_clip);
  EXPECT_EQ(infantry.variant_counts[spear_state],
            Animation::k_humanoid_attack_spear_variant_count);
  EXPECT_EQ(rider.clips[spear_state], Animation::k_humanoid_riding_spear_thrust_clip);
  EXPECT_EQ(rider.variant_counts[spear_state], 1U);
}

TEST(AnimationCoreAttackPoseManifest, SpearVariantOwnsOffhandDirectionDuringStrike) {
  auto const sample = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::SpearThrust,
      .attack_phase = 0.40F,
      .variant = 0U,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });

  EXPECT_TRUE(sample.spear_grip.active());
  EXPECT_LT(std::abs(sample.spear_grip.direction.y), 0.20F);
  EXPECT_GT(sample.spear_grip.direction.z, 0.98F);
}

TEST(AnimationCoreAttackPoseManifest, SpearDirectionBlendsHoldAndStrikePolicy) {
  auto const idle = Animation::resolve_humanoid_spear_direction({});
  EXPECT_NEAR(idle.x, 0.0493264F, 0.0001F);
  EXPECT_NEAR(idle.y, 0.542590F, 0.0001F);
  EXPECT_NEAR(idle.z, 0.838548F, 0.0001F);

  auto const held = Animation::resolve_humanoid_spear_direction({
      .hold_blend = 1.0F,
      .is_attacking = true,
      .is_melee = true,
      .attack_phase = 0.40F,
  });
  EXPECT_NEAR(held.x, 0.0453777F, 0.001F);
  EXPECT_NEAR(held.y, 0.4174751F, 0.001F);
  EXPECT_NEAR(held.z, 0.9075546F, 0.001F);
  EXPECT_GT(held.y, 0.30F);
  EXPECT_LT(held.y, idle.y);

  auto const strike = Animation::resolve_humanoid_spear_direction({
      .is_attacking = true,
      .is_melee = true,
      .attack_phase = 0.40F,
  });
  EXPECT_LT(std::abs(strike.y), 0.20F);
  EXPECT_GT(strike.z, 0.98F);
}

TEST(AnimationCoreAttackPoseManifest, SpearDirectionHoldsThroughPiercingContact) {
  auto const before_contact = Animation::resolve_humanoid_spear_direction({
      .is_attacking = true,
      .is_melee = true,
      .attack_phase = 0.49F,
  });
  auto const at_contact = Animation::resolve_humanoid_spear_direction({
      .is_attacking = true,
      .is_melee = true,
      .attack_phase = 0.50F,
  });
  auto const held_contact = Animation::resolve_humanoid_spear_direction({
      .is_attacking = true,
      .is_melee = true,
      .attack_phase = 0.64F,
  });

  EXPECT_NEAR(before_contact.x, at_contact.x, 0.01F);
  EXPECT_NEAR(before_contact.y, at_contact.y, 0.01F);
  EXPECT_NEAR(before_contact.z, at_contact.z, 0.01F);
  EXPECT_GT(at_contact.y, 0.05F);
  EXPECT_GT(at_contact.z, 0.98F);
  EXPECT_GT(held_contact.z, 0.98F);
  EXPECT_GT(held_contact.y, 0.15F);
}

TEST(AnimationCoreAttackPoseManifest, InfantryAndMountedSpearsUseDifferentHeights) {
  auto const infantry = Animation::resolve_humanoid_spear_direction({
      .is_attacking = true,
      .is_melee = true,
      .attack_phase = 0.52F,
  });
  auto const mounted = Animation::resolve_humanoid_spear_direction({
      .is_mounted = true,
      .is_attacking = true,
      .is_melee = true,
      .attack_phase = 0.52F,
  });

  EXPECT_GT(infantry.y, 0.05F);
  EXPECT_LT(mounted.y, -0.25F);
  EXPECT_GT(infantry.z, 0.98F);
  EXPECT_GT(mounted.z, 0.95F);
}

TEST(AnimationCoreAttackPoseManifest, ClassicSpearThrustOwnsBodyDrive) {
  auto const sample = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::SpearThrust,
      .attack_phase = 0.52F,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });

  EXPECT_TRUE(sample.spear_grip.active());
  EXPECT_GT(sample.right_hand.z, 0.40F);
  EXPECT_LT(sample.right_hand.z, 0.55F);
  EXPECT_GT(sample.shoulder_r_z_delta, 0.0F);
  EXPECT_GT(sample.foot_r_z_delta, 0.0F);
  EXPECT_GT(sample.spear_grip.spacing, 0.25F);
  EXPECT_NEAR(sample.left_hand.y - sample.right_hand.y,
              sample.spear_grip.direction.y * sample.spear_grip.spacing,
              1e-5F);
  EXPECT_GT(sample.spear_grip.direction.z, 0.98F);
}

TEST(AnimationCoreAttackPoseManifest, InfantrySpearChambersAtTheHipThenDrivesThrough) {
  auto sample_at = [](float phase) {
    return Animation::resolve_humanoid_weapon_attack_pose({
        .kind = Animation::HumanoidWeaponAttackKind::SpearThrust,
        .attack_phase = phase,
        .shoulder_y = 1.20F,
        .waist_y = 0.75F,
    });
  };

  auto const guard = sample_at(0.0F);
  auto const chamber = sample_at(0.20F);
  auto const contact = sample_at(0.58F);
  auto const recovery = sample_at(0.88F);

  EXPECT_LT(chamber.right_hand.y, guard.right_hand.y - 0.15F);
  EXPECT_LT(chamber.right_hand.z, guard.right_hand.z);
  EXPECT_GT(contact.right_hand.z, chamber.right_hand.z + 0.40F);
  EXPECT_GT(contact.left_hand.z, chamber.left_hand.z + 0.40F);
  EXPECT_GT(contact.right_hand.y, chamber.right_hand.y + 0.10F);
  EXPECT_LT(recovery.right_hand.z, contact.right_hand.z);
  EXPECT_LT(recovery.left_hand.z, contact.left_hand.z);
  EXPECT_GT(contact.foot_r_z_delta, chamber.foot_r_z_delta);
  EXPECT_GT(contact.spear_grip.direction.y, 0.05F);
  EXPECT_LT(std::abs(contact.spear_grip.direction.y - guard.spear_grip.direction.y),
            0.001F);
}

TEST(AnimationCoreAttackPoseManifest, SpearVariantsShareTheInfantryThrustContract) {
  for (std::uint8_t variant = 0U; variant < 3U; ++variant) {
    auto const sample = Animation::resolve_humanoid_weapon_attack_pose({
        .kind = Animation::HumanoidWeaponAttackKind::SpearThrust,
        .attack_phase = 0.58F,
        .variant = variant,
        .shoulder_y = 1.20F,
        .waist_y = 0.75F,
    });
    EXPECT_GT(sample.right_hand.z, 0.40F);
    EXPECT_GT(sample.left_hand.z, sample.right_hand.z);
    EXPECT_GT(sample.spear_grip.direction.y, 0.05F);
  }
}

TEST(AnimationCoreAttackPoseManifest, HoldSpearThrustAppliesHoldDepth) {
  auto const upright = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::SpearThrustFromHold,
      .attack_phase = 0.45F,
      .hold_depth = 0.0F,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });
  auto const crouched = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::SpearThrustFromHold,
      .attack_phase = 0.45F,
      .hold_depth = 1.0F,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });

  EXPECT_TRUE(crouched.spear_grip.active());
  EXPECT_LT(crouched.right_hand.y, upright.right_hand.y);
  EXPECT_GT(crouched.right_hand.z, 0.55F);
  EXPECT_LT(crouched.right_hand.z, 0.70F);
  EXPECT_GT(crouched.shoulder_r_z_delta, 0.0F);
  EXPECT_LT(crouched.spear_grip.spacing, -0.20F);
  EXPECT_LT(crouched.left_hand.z, crouched.right_hand.z);
}

TEST(HumanoidPoseController, SpearAttackStaysWithinReachAndKeepsBodyPlanted) {
  using HP = Render::GL::HumanProportions;
  float const k_max_arm_reach =
      Render::Humanoid::PosePrimitives::humanoid_arm_reach_limit(
          1.0F, Render::Humanoid::PosePrimitives::k_braced_arm_reach_fraction);
  std::vector<float> const phases{
      0.0F, 0.10F, 0.20F, 0.30F, 0.40F, 0.50F, 0.60F, 0.70F, 0.84F, 1.0F};

  auto neutral_pose = [] {
    Render::GL::HumanoidPose pose{};
    pose.head_pos = {0.0F, HP::HEAD_CENTER_Y, 0.0F};
    pose.neck_base = {0.0F, HP::NECK_BASE_Y, 0.0F};
    pose.shoulder_l = {-HP::SHOULDER_WIDTH * 0.5F, HP::SHOULDER_Y, 0.0F};
    pose.shoulder_r = {HP::SHOULDER_WIDTH * 0.5F, HP::SHOULDER_Y, 0.0F};
    pose.pelvis_pos = {0.0F, HP::WAIST_Y, 0.0F};
    return pose;
  };

  Render::GL::HumanoidAnimationContext const anim{};
  for (std::uint8_t variant = 0; variant < 3; ++variant) {
    for (float const phase : phases) {
      auto pose = neutral_pose();
      Render::GL::HumanoidPoseController controller(pose, anim);
      controller.spear_thrust_variant(phase, variant);

      EXPECT_LE((pose.hand_r - pose.shoulder_r).length(), k_max_arm_reach + 1.0e-5F)
          << "variant=" << unsigned(variant) << " phase=" << phase;
      EXPECT_LE((pose.hand_l - pose.shoulder_l).length(), k_max_arm_reach + 1.0e-5F)
          << "variant=" << unsigned(variant) << " phase=" << phase;
      Render::Humanoid::BonePalette palette{};
      Render::Humanoid::evaluate_skeleton(pose, QVector3D(1.0F, 0.0F, 0.0F), palette);
      auto const shoulder_l =
          static_cast<std::size_t>(Render::Humanoid::HumanoidBone::ShoulderL);
      auto const hand_l =
          static_cast<std::size_t>(Render::Humanoid::HumanoidBone::HandL);
      auto const shoulder_r =
          static_cast<std::size_t>(Render::Humanoid::HumanoidBone::ShoulderR);
      auto const hand_r =
          static_cast<std::size_t>(Render::Humanoid::HumanoidBone::HandR);
      EXPECT_LE((palette[hand_l].column(3).toVector3D() -
                 palette[shoulder_l].column(3).toVector3D())
                    .length(),
                k_max_arm_reach + 1.0e-5F);
      EXPECT_LE((palette[hand_r].column(3).toVector3D() -
                 palette[shoulder_r].column(3).toVector3D())
                    .length(),
                k_max_arm_reach + 1.0e-5F);
      EXPECT_LT(std::abs(pose.head_pos.z() - pose.pelvis_pos.z()), 0.12F)
          << "variant=" << unsigned(variant) << " phase=" << phase;
      EXPECT_GT(pose.head_pos.y(), pose.shoulder_l.y() + 0.12F)
          << "variant=" << unsigned(variant) << " phase=" << phase;
    }
  }

  auto contact_pose = neutral_pose();
  Render::GL::HumanoidPoseController controller(contact_pose, anim);
  controller.spear_thrust_variant(0.55F, 0U);
  EXPECT_GT(contact_pose.hand_l.z() - contact_pose.hand_r.z(), 0.0F);
}

TEST(AnimationCoreAttackPoseManifest, BasicMeleeStrikeOwnsGenericHitCurve) {
  auto const guard = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::BasicMeleeStrike,
      .attack_phase = 0.0F,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });
  EXPECT_GT(guard.left_hand.y, 1.25F);
  EXPECT_GT(guard.right_hand.y, 1.25F);
  EXPECT_GT(guard.left_hand.z, 0.20F);
  EXPECT_GT(guard.right_hand.z, 0.20F);
  EXPECT_LT(guard.pelvis_y_delta, 0.0F);
  EXPECT_GT(guard.foot_l_z_delta, guard.foot_r_z_delta);

  auto contact = [](std::uint8_t variant) {
    return Animation::resolve_humanoid_weapon_attack_pose({
        .kind = Animation::HumanoidWeaponAttackKind::BasicMeleeStrike,
        .attack_phase = 0.50F,
        .variant = variant,
        .shoulder_y = 1.20F,
        .waist_y = 0.75F,
    });
  };
  auto const jab = contact(0U);
  auto const cross = contact(1U);
  auto const hook = contact(2U);

  EXPECT_GT(jab.left_hand.z, 0.70F);
  EXPECT_LT(jab.right_hand.z, 0.35F);
  EXPECT_GT(cross.right_hand.z, 0.74F);
  EXPECT_LT(cross.left_hand.z, 0.35F);
  EXPECT_GT(cross.shoulder_r_z_delta - cross.shoulder_l_z_delta, 0.10F);
  EXPECT_GT(hook.left_hand.x, 0.08F);
  EXPECT_GT(hook.left_hand.z, 0.50F);
  EXPECT_LT(hook.left_hand.z, jab.left_hand.z);

  auto const recovered = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::BasicMeleeStrike,
      .attack_phase = 1.0F,
      .variant = 2U,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });
  EXPECT_NEAR(recovered.left_hand.x, guard.left_hand.x, 0.0001F);
  EXPECT_NEAR(recovered.left_hand.y, guard.left_hand.y, 0.0001F);
  EXPECT_NEAR(recovered.left_hand.z, guard.left_hand.z, 0.0001F);
  EXPECT_NEAR(recovered.right_hand.x, guard.right_hand.x, 0.0001F);
  EXPECT_NEAR(recovered.right_hand.y, guard.right_hand.y, 0.0001F);
  EXPECT_NEAR(recovered.right_hand.z, guard.right_hand.z, 0.0001F);
}

TEST(AnimationCoreAttackPoseManifest, HumanoidBowDrawStartsAtAimPose) {
  auto const sample = Animation::resolve_humanoid_bow_draw_pose({
      .draw_phase = 0.0F,
      .jitter_seed = 0.35F,
      .shoulder_y = 1.20F,
  });

  EXPECT_GT(sample.bow_up.z, 0.24F);
  EXPECT_GT(sample.bow_up.y, 0.92F);
  EXPECT_LT(sample.right_hand.y, sample.string_fingers.y);
  EXPECT_LT(sample.string_fingers.y, 1.20F);
  EXPECT_GT(sample.right_hand.z, 0.55F);
  EXPECT_GT(sample.string_fingers.z, 0.25F);
  EXPECT_GT(sample.shoulder_turn, 0.2F);
  EXPECT_FLOAT_EQ(Animation::bow_nock_depth(0.0F), Animation::k_bow_ready_depth);
  EXPECT_FLOAT_EQ(sample.pelvis_z_delta, 0.0F);
  EXPECT_LT(sample.string_elbow_pole.y, 0.0F);
}

TEST(AnimationCoreAttackPoseManifest, HumanoidBowDrawBuildsTension) {
  auto const sample = Animation::resolve_humanoid_bow_draw_pose({
      .draw_phase = 0.35F,
      .jitter_seed = 0.0F,
      .shoulder_y = 1.20F,
  });

  EXPECT_GT(sample.string_fingers.z, 0.05F);
  EXPECT_LT(sample.string_fingers.z, 0.44F);
  EXPECT_GT(sample.string_fingers.y, 1.30F);
  EXPECT_GT(sample.right_hand.z, 0.60F);
  EXPECT_LT(sample.shoulder_r_y_delta, 0.0F);
  EXPECT_GT(sample.shoulder_turn, 0.40F);
  EXPECT_GT(Animation::bow_nock_depth(0.35F), 0.45F);
  EXPECT_GT(sample.neck_z_delta, 0.0F);
  EXPECT_LT(sample.pelvis_z_delta, 0.0F);
}

TEST(AnimationCoreAttackPoseManifest, HumanoidBowDrawAnchorsTheStringHandAtTheFace) {
  constexpr float k_shoulder_y = 1.20F;
  auto const nocked = Animation::resolve_humanoid_bow_draw_pose(
      {.draw_phase = 0.0F, .shoulder_y = k_shoulder_y});
  auto const full = Animation::resolve_humanoid_bow_draw_pose(
      {.draw_phase = 0.50F, .shoulder_y = k_shoulder_y});
  auto const loosed = Animation::resolve_humanoid_bow_draw_pose(
      {.draw_phase = 0.58F, .shoulder_y = k_shoulder_y});

  auto const travel = [](Animation::PoseVec3 a, Animation::PoseVec3 b) {
    float const dx = a.x - b.x;
    float const dy = a.y - b.y;
    float const dz = a.z - b.z;
    return std::sqrt((dx * dx) + (dy * dy) + (dz * dz));
  };
  EXPECT_GT(travel(nocked.string_fingers, full.string_fingers), 0.35F);
  EXPECT_LT(full.string_fingers.z, 0.10F);
  EXPECT_GT(full.string_fingers.y, k_shoulder_y + 0.10F);
  EXPECT_LT(full.string_fingers.x, 0.0F);
  EXPECT_GT(full.right_hand.y, nocked.right_hand.y + 0.10F);
  EXPECT_LT(full.string_elbow_pole.y, 0.0F);
  EXPECT_LT(full.string_elbow_pole.z, 0.0F);
  EXPECT_LT(loosed.string_fingers.z, full.string_fingers.z - 0.10F);
}

TEST(AnimationCoreAttackPoseManifest, ArcherMeleeVariantsAreDistinctBowStrikes) {
  auto const sample = [](std::uint8_t variant, float phase) {
    return Animation::resolve_humanoid_weapon_attack_pose({
        .kind = Animation::HumanoidWeaponAttackKind::BowMeleeStrike,
        .attack_phase = phase,
        .variant = variant,
        .shoulder_y = 1.20F,
        .waist_y = 0.75F,
    });
  };
  for (std::uint8_t variant = 0U; variant < 3U; ++variant) {
    auto const strike = sample(variant, 0.50F);
    EXPECT_TRUE(strike.has_blade_direction) << int(variant);
    EXPECT_FALSE(strike.spear_grip.active()) << int(variant);
  }

  auto const sweep_chamber = sample(1U, 0.30F);
  auto const sweep_strike = sample(1U, 0.50F);
  EXPECT_GT(sweep_chamber.right_hand.x, 0.25F);
  EXPECT_LT(sweep_strike.right_hand.x, 0.0F);
  EXPECT_GT(sweep_chamber.blade_direction.x, 0.3F);
  EXPECT_LT(sweep_strike.blade_direction.x, -0.5F);

  auto const chop_chamber = sample(2U, 0.30F);
  auto const chop_strike = sample(2U, 0.50F);
  EXPECT_GT(chop_chamber.right_hand.y, 1.20F + 0.30F);
  EXPECT_LT(chop_strike.right_hand.y, 1.20F);
  EXPECT_LT(chop_chamber.blade_direction.z, -0.5F);
  EXPECT_LT(chop_strike.blade_direction.y, 0.0F);
  EXPECT_GT(chop_strike.blade_direction.z, 0.8F);

  auto const ram_strike = sample(0U, 0.50F);
  EXPECT_GT(std::abs(ram_strike.blade_direction.x), 0.9F);
  EXPECT_GT(ram_strike.right_hand.z, 0.55F);
}

TEST(AnimationCoreAttackPoseManifest, HumanoidBowDrawRecoversToAimPose) {
  auto const sample = Animation::resolve_humanoid_bow_draw_pose({
      .draw_phase = 1.0F,
      .jitter_seed = 0.15F,
      .shoulder_y = 1.20F,
  });

  auto const ready = Animation::resolve_humanoid_bow_draw_pose({.shoulder_y = 1.20F});
  EXPECT_FLOAT_EQ(sample.string_fingers.x, ready.string_fingers.x);
  EXPECT_FLOAT_EQ(sample.string_fingers.y, ready.string_fingers.y);
  EXPECT_FLOAT_EQ(sample.string_fingers.z, ready.string_fingers.z);
  EXPECT_FLOAT_EQ(sample.right_hand.x, ready.right_hand.x);
  EXPECT_FLOAT_EQ(sample.right_hand.y, ready.right_hand.y);
  EXPECT_FLOAT_EQ(sample.right_hand.z, ready.right_hand.z);
  EXPECT_FLOAT_EQ(sample.shoulder_turn, ready.shoulder_turn);
  EXPECT_FLOAT_EQ(Animation::bow_nock_depth(1.0F), 0.0F);
  EXPECT_NEAR(sample.head_z_delta, 0.0F, 0.0001F);
}

TEST(AnimationCoreAttackPoseManifest, ConstructionSawOwnsGripAndBodyDeltas) {
  auto const sample = Animation::resolve_humanoid_construction_pose({
      .kind = Animation::HumanoidConstructionPoseKind::Saw,
      .work_phase = 0.25F,
      .jitter_seed = 0.0F,
      .shoulder_y = 1.20F,
  });

  EXPECT_TRUE(sample.use_two_handed_grip);
  EXPECT_NEAR(sample.grip_center.x, 0.04F, 0.0001F);
  EXPECT_NEAR(sample.grip_center.y, 1.086F, 0.0001F);
  EXPECT_NEAR(sample.grip_center.z, 0.632F, 0.0001F);
  EXPECT_NEAR(sample.hand_separation, 0.25F, 0.0001F);
  EXPECT_NEAR(sample.shoulder_r_z_delta, 0.095F, 0.0001F);
  EXPECT_NEAR(sample.shoulder_l_y_delta, -0.04F, 0.0001F);
  EXPECT_NEAR(sample.pelvis_x_delta, 0.018F, 0.0001F);
  EXPECT_LT(sample.pelvis_y_delta, 0.0F);
  EXPECT_LT(sample.pelvis_z_delta, 0.0F);
  EXPECT_FLOAT_EQ(sample.foot_l_z_delta, -0.030F);
  EXPECT_FLOAT_EQ(sample.foot_r_z_delta, 0.045F);
}

TEST(AnimationCoreAttackPoseManifest, ConstructionChiselOwnsStandingStrikePose) {
  auto const sample = Animation::resolve_humanoid_construction_pose({
      .kind = Animation::HumanoidConstructionPoseKind::Chisel,
      .work_phase = 0.47F,
      .shoulder_y = 1.20F,
  });

  EXPECT_FALSE(sample.use_two_handed_grip);
  EXPECT_FLOAT_EQ(sample.left_hand.x, -0.05F);
  EXPECT_FLOAT_EQ(sample.left_hand.y, 1.06F);
  EXPECT_FLOAT_EQ(sample.left_hand.z, 0.48F);
  EXPECT_NEAR(sample.right_hand.x, 0.12F, 0.0001F);
  EXPECT_NEAR(sample.right_hand.y, 1.165F, 0.0001F);
  EXPECT_NEAR(sample.right_hand.z, 0.38F, 0.0001F);
  EXPECT_NEAR(sample.shoulder_r_y_delta, 0.02F, 0.0001F);
  EXPECT_NEAR(sample.shoulder_l_z_delta, 0.0525F, 0.0001F);
  EXPECT_FLOAT_EQ(sample.foot_r_z_delta, 0.03F);
}

TEST(AnimationCoreAttackPoseManifest, ConstructionChiselOwnsKneelingStrikePose) {
  auto const sample = Animation::resolve_humanoid_construction_pose({
      .kind = Animation::HumanoidConstructionPoseKind::KneelingChisel,
      .work_phase = 0.60F,
      .shoulder_y = 1.20F,
  });

  EXPECT_FLOAT_EQ(sample.left_hand.y, 1.01F);
  EXPECT_FLOAT_EQ(sample.right_hand.x, 0.09F);
  EXPECT_FLOAT_EQ(sample.right_hand.y, 1.04F);
  EXPECT_FLOAT_EQ(sample.right_hand.z, 0.58F);
  EXPECT_NEAR(sample.shoulder_l_y_delta, -0.02F, 0.0001F);
  EXPECT_NEAR(sample.shoulder_r_y_delta, 0.02F, 0.0001F);
  EXPECT_NEAR(sample.shoulder_r_z_delta, 0.12F, 0.0001F);
  EXPECT_FLOAT_EQ(sample.foot_r_z_delta, 0.0F);
}

TEST(HumanoidBake, NoClipStretchesTheNeckOrTheSpine) {
  using Bone = Render::Humanoid::HumanoidBone;
  auto const at = [](auto const& palette, Bone bone) {
    return palette[static_cast<std::size_t>(bone)].column(3).toVector3D();
  };
  auto const bind = Render::Humanoid::humanoid_bind_palette();
  float const neck = (at(bind, Bone::Head) - at(bind, Bone::Neck)).length();
  float const spine = (at(bind, Bone::Neck) - at(bind, Bone::Pelvis)).length();
  std::vector<QMatrix4x4> palette;
  for (auto const profile : Render::Humanoid::humanoid_bake_profiles()) {
    auto const& recipe = Render::Humanoid::humanoid_bake_recipe(profile);
    for (std::size_t i = 0; i < recipe.clips.size(); ++i) {
      for (std::uint32_t frame = 0; frame < recipe.clips[i].frame_count; ++frame) {
        palette.clear();
        recipe.bake_clip_frame(i, frame, palette, nullptr);
        SCOPED_TRACE(::testing::Message() << recipe.clips[i].name << " frame " << frame
                                          << " profile " << static_cast<int>(profile));
        ASSERT_NEAR(
            (at(palette, Bone::Head) - at(palette, Bone::Neck)).length(), neck, 0.001F);
        ASSERT_LT((at(palette, Bone::Neck) - at(palette, Bone::Pelvis)).length(),
                  spine * 1.031F);
      }
    }
  }
}

struct SwingSample {
  QVector3D hand;
  QVector3D blade_axis;
  QVector3D lead_foot;
};

auto bake_sword_swing(std::string_view clip_name) -> std::vector<SwingSample> {
  auto const& manifest =
      Render::Humanoid::humanoid_bake_recipe(Render::Humanoid::BakeProfile::SwordReady);
  std::size_t clip_index = manifest.clips.size();
  for (std::size_t i = 0; i < manifest.clips.size(); ++i) {
    if (manifest.clips[i].name == clip_name) {
      clip_index = i;
      break;
    }
  }
  if (clip_index >= manifest.clips.size() || manifest.bake_clip_frame == nullptr) {
    return {};
  }

  constexpr auto k_hand_r =
      static_cast<std::size_t>(Render::Humanoid::HumanoidBone::HandR);
  auto const lead_foot = static_cast<std::size_t>(
      clip_name == "rpg_sword_slash_right" ? Render::Humanoid::HumanoidBone::FootL
                                           : Render::Humanoid::HumanoidBone::FootR);
  std::vector<SwingSample> samples;
  samples.reserve(manifest.clips[clip_index].frame_count);
  for (std::uint32_t frame = 0; frame < manifest.clips[clip_index].frame_count;
       ++frame) {
    std::vector<QMatrix4x4> palettes;
    manifest.bake_clip_frame(clip_index, frame, palettes, nullptr);
    if (palettes.size() <= std::max(k_hand_r, lead_foot)) {
      return {};
    }
    samples.push_back({palettes[k_hand_r].column(3).toVector3D(),
                       palettes[k_hand_r].column(1).toVector3D().normalized(),
                       palettes[lead_foot].column(3).toVector3D()});
  }
  return samples;
}

auto angle_between(const QVector3D& a, const QVector3D& b) -> float {
  return std::acos(std::clamp(QVector3D::dotProduct(a, b), -1.0F, 1.0F));
}

TEST(HumanoidSwordSwing, RpgCutsPlantTheLeadFootThroughContact) {
  for (auto const* clip : {"rpg_sword_slash_left", "rpg_sword_slash_right"}) {
    auto const samples = bake_sword_swing(clip);
    ASSERT_GE(samples.size(), 8U);
    std::size_t const start = static_cast<std::size_t>(
        std::ceil(0.56F * static_cast<float>(samples.size() - 1)));
    std::size_t const end = static_cast<std::size_t>(
        std::floor(0.74F * static_cast<float>(samples.size() - 1)));
    ASSERT_GT(end, start);
    for (std::size_t i = start + 1; i <= end; ++i) {
      EXPECT_LT((samples[i].lead_foot - samples[start].lead_foot).length(), 0.002F)
          << clip << " frame " << i;
    }
  }
}

TEST(HumanoidSwordSwing, RpgCutsSweepWithoutStallingOnAKey) {
  for (auto const* clip : {"rpg_sword_slash_left",
                           "rpg_sword_slash_right",
                           "rpg_sword_overhead",
                           "rpg_sword_finisher"}) {
    auto const samples = bake_sword_swing(clip);
    ASSERT_GE(samples.size(), 8U) << clip;

    std::vector<float> steps;
    steps.reserve(samples.size());
    for (std::size_t i = 1; i + 1 < samples.size(); ++i) {
      steps.push_back(angle_between(samples[i - 1U].blade_axis, samples[i].blade_axis));
    }
    auto const total = std::accumulate(steps.begin(), steps.end(), 0.0F);
    auto const mean = total / static_cast<float>(steps.size());
    auto const slowest = *std::min_element(steps.begin(), steps.end());
    auto const fastest = *std::max_element(steps.begin(), steps.end());

    EXPECT_GT(slowest, mean * 0.05F) << clip << ": blade stalls mid-swing";
    EXPECT_LT(fastest, mean * 6.0F) << clip << ": blade whips through one frame";
  }
}

TEST(HumanoidSwordSwing, RpgCutsReturnToTheGuardTheyStartedFrom) {
  for (auto const* clip : {"rpg_sword_slash_left",
                           "rpg_sword_slash_right",
                           "rpg_sword_overhead",
                           "rpg_sword_thrust",
                           "rpg_sword_finisher"}) {
    auto const samples = bake_sword_swing(clip);
    ASSERT_GE(samples.size(), 8U) << clip;

    EXPECT_LT((samples.front().hand - samples.back().hand).length(), 0.08F) << clip;
    EXPECT_LT(angle_between(samples.front().blade_axis, samples.back().blade_axis),
              0.20F)
        << clip;
  }
}

} // namespace
