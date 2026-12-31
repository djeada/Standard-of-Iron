#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>

#include "animation/combat_root_motion_manifest.h"
#include "animation/reaction_pose_manifest.h"

namespace {

using Animation::CombatAttackFamily;
using Animation::CombatRootMotionInputs;
using Animation::CombatTransactionPhase;
using Animation::HitReactionKind;
using Animation::melee_lunge_offset;
using Animation::MeleeExchangeOutcome;
using Animation::resolve_combat_root_motion;

TEST(CombatRootMotion, ABlockStopsTheWeaponAndTransfersWeightBack) {
  for (auto family : {CombatAttackFamily::Sword, CombatAttackFamily::Spear}) {
    float const hit = family == CombatAttackFamily::Spear ? 0.48F : 0.50F;
    float const stop = Animation::deflected_swing_phase(family, hit);
    EXPECT_LT(stop, hit);
    EXPECT_GT(stop, 0.43F);
    EXPECT_LT(Animation::deflected_swing_phase(family, 0.61F), stop - 0.05F);
    EXPECT_FLOAT_EQ(Animation::deflected_swing_phase(family, 0.30F), 0.30F);
    EXPECT_LT(melee_lunge_offset(family, 0.72F, MeleeExchangeOutcome::Blocked, false),
              0.0F);
    EXPECT_GT(melee_lunge_offset(family, 0.72F, MeleeExchangeOutcome::Clean, false),
              0.10F);
  }
}

TEST(CombatRootMotion, ATurnedStrokeSpringsBackFromWhereItMetTheShield) {
  using Animation::turned_swing_phase;
  constexpr float k_met = 0.52F;
  EXPECT_FLOAT_EQ(turned_swing_phase(0.0F, 0.7F), 0.7F) << "nothing turned this one";
  EXPECT_FLOAT_EQ(turned_swing_phase(k_met, 0.3F), 0.3F);
  EXPECT_FLOAT_EQ(turned_swing_phase(k_met, k_met), k_met);
  float furthest_back = k_met;
  float before = k_met;
  for (int i = 1; i <= 200; ++i) {
    float const phase = std::lerp(k_met, 1.0F, static_cast<float>(i) / 200.0F);
    float const shown = turned_swing_phase(k_met, phase);
    EXPECT_LE(shown, k_met) << "it went on through the shield at " << phase;
    EXPECT_LT(std::abs(shown - before), 0.02F) << "it jumps at " << phase;
    furthest_back = std::min(furthest_back, shown);
    before = shown;
  }
  EXPECT_LT(turned_swing_phase(k_met, 0.66F), k_met - 0.05F) << "nobody would see it";
  EXPECT_LT(furthest_back, 0.12F) << "and it is taken home, not left in the air";
}

TEST(CombatRootMotion, HitReactionsLeadWithTheArmsAndSettleOntoTheFeet) {
  for (auto kind :
       {HitReactionKind::Block, HitReactionKind::Flinch, HitReactionKind::Stagger}) {
    auto const sample = [kind](float q) {
      return Animation::resolve_humanoid_reaction_pose(
          {.kind = kind,
           .phase = q,
           .weapon = Animation::HumanoidReadyWeapon::SwordAndShield});
    };
    float const peak = Animation::impact_peak(kind);
    EXPECT_LT(sample(peak * 0.5F).hand_r_delta.z, 0.75F * sample(peak).hand_r_delta.z);
    EXPECT_LT(sample(peak).crouch, sample(0.32F).crouch);
    EXPECT_NEAR(sample(1.0F).body_delta.z, 0.0F, 1.e-6F);
  }
}

TEST(CombatRootMotion, ASwordCutCarriesTheBodyForwardAndBringsItBack) {
  float peak = 0.0F;
  float peak_phase = 0.0F;
  for (int i = 0; i <= 100; ++i) {
    float const phase = static_cast<float>(i) / 100.0F;
    float const offset = melee_lunge_offset(
        CombatAttackFamily::Sword, phase, MeleeExchangeOutcome::Clean, false);
    if (offset > peak) {
      peak = offset;
      peak_phase = phase;
    }
  }
  EXPECT_GT(peak, 0.18F);
  EXPECT_LT(peak, 0.35F);
  EXPECT_GT(peak_phase, 0.45F);
  EXPECT_LT(peak_phase, 0.70F);
  EXPECT_NEAR(melee_lunge_offset(
                  CombatAttackFamily::Sword, 0.0F, MeleeExchangeOutcome::Clean, false),
              0.0F,
              1.0e-4F);
  EXPECT_NEAR(melee_lunge_offset(
                  CombatAttackFamily::Sword, 1.0F, MeleeExchangeOutcome::Clean, false),
              0.0F,
              1.0e-4F);
  EXPECT_LT(melee_lunge_offset(
                CombatAttackFamily::Sword, 0.12F, MeleeExchangeOutcome::Clean, false),
            0.0F)
      << "the weight loads onto the rear foot before the drive";
}

TEST(CombatRootMotion, AWhiffOverextendsAndFormationRanksStepShorter) {
  float const clean = melee_lunge_offset(
      CombatAttackFamily::Spear, 0.6F, MeleeExchangeOutcome::Clean, false);
  float const whiff = melee_lunge_offset(
      CombatAttackFamily::Spear, 0.6F, MeleeExchangeOutcome::Evaded, false);
  float const ranked = melee_lunge_offset(
      CombatAttackFamily::Spear, 0.6F, MeleeExchangeOutcome::Clean, true);
  EXPECT_GT(whiff, clean);
  EXPECT_LT(ranked, clean);
}

TEST(CombatRootMotion, LungeIsContinuousAcrossThePhase) {
  float previous = melee_lunge_offset(
      CombatAttackFamily::Sword, 0.0F, MeleeExchangeOutcome::Heavy, false);
  for (int i = 1; i <= 400; ++i) {
    float const phase = static_cast<float>(i) / 400.0F;
    float const offset = melee_lunge_offset(
        CombatAttackFamily::Sword, phase, MeleeExchangeOutcome::Heavy, false);
    EXPECT_LT(std::abs(offset - previous), 0.02F) << "step at phase " << phase;
    previous = offset;
  }
}

TEST(CombatRootMotion, ReactionsRecoilAlongTheBlowAndNeverTopple) {
  for (auto const kind : {HitReactionKind::Flinch,
                          HitReactionKind::Block,
                          HitReactionKind::Evade,
                          HitReactionKind::Stagger,
                          HitReactionKind::Recoil}) {
    float peak_back = 0.0F;
    float peak_give = 0.0F;
    for (int i = 0; i <= 40; ++i) {
      CombatRootMotionInputs inputs{};
      inputs.hit_reacting = true;
      inputs.reaction = kind;
      inputs.reaction_progress = static_cast<float>(i) / 40.0F;
      inputs.reaction_intensity = 1.5F;
      inputs.recoil_dir_z = -0.3F;
      auto const sample = resolve_combat_root_motion(inputs);
      EXPECT_LE(sample.world_offset_z, 1.0e-5F) << "recoil must travel with the blow";
      EXPECT_LE(sample.give_z_degrees, 1.0e-5F) << "and so must the trunk";
      EXPECT_NEAR(sample.world_offset_x,
                  0.0F,
                  kind == HitReactionKind::Evade || kind == HitReactionKind::Stagger
                      ? 0.12F
                      : 1.0e-5F);
      EXPECT_FLOAT_EQ(sample.pitch_degrees, 0.0F)
          << "a reaction is a recoil, not a fall: tipping the whole body about its "
             "feet reads as a man going over backwards rather than taking a blow";
      peak_back = std::max(peak_back, -sample.world_offset_z);
      peak_give = std::max(peak_give, -sample.give_z_degrees);
    }
    EXPECT_GT(peak_back, 0.03F);
    EXPECT_LT(peak_give, 40.0F);

    CombatRootMotionInputs done{};
    done.hit_reacting = true;
    done.reaction = kind;
    done.reaction_progress = 1.0F;
    done.recoil_dir_z = -1.0F;
    auto const settled = resolve_combat_root_motion(done);
    EXPECT_NEAR(settled.world_offset_z, 0.0F, 1.0e-4F);
    EXPECT_NEAR(settled.give_z_degrees, 0.0F, 1.0e-3F);
  }
}

TEST(CombatRootMotion, TheHeavierTheReactionTheFurtherTheTrunkGives) {
  auto const give = [](HitReactionKind kind, float strength) {
    CombatRootMotionInputs inputs{};
    inputs.hit_reacting = true;
    inputs.reaction = kind;
    inputs.reaction_progress = Animation::impact_peak(kind);
    inputs.reaction_intensity = strength;
    inputs.recoil_dir_x = 1.0F;
    return resolve_combat_root_motion(inputs).give_x_degrees;
  };
  EXPECT_FLOAT_EQ(give(HitReactionKind::Evade, 1.0F), 0.0F)
      << "a man who got out of the way was not struck";
  EXPECT_GT(give(HitReactionKind::Block, 1.0F), 4.0F);
  EXPECT_GT(give(HitReactionKind::Flinch, 1.0F),
            2.0F * give(HitReactionKind::Block, 1.0F));
  EXPECT_GT(give(HitReactionKind::Stagger, 1.0F),
            1.3F * give(HitReactionKind::Flinch, 1.0F));
  EXPECT_GT(give(HitReactionKind::Flinch, 1.4F), give(HitReactionKind::Flinch, 0.7F));
}

TEST(CombatRootMotion, ACutAcrossHimBringsHisShouldersRound) {
  auto const at_the_height_of_it = [](HitReactionKind kind, float twist, float force) {
    CombatRootMotionInputs inputs{};
    inputs.hit_reacting = true;
    inputs.reaction = kind;
    inputs.reaction_progress = Animation::impact_peak(kind);
    inputs.reaction_intensity = force;
    inputs.recoil_dir_z = -1.0F;
    inputs.recoil_twist = twist;
    return resolve_combat_root_motion(inputs);
  };
  auto const right = at_the_height_of_it(HitReactionKind::Flinch, 1.0F, 1.0F);
  auto const left = at_the_height_of_it(HitReactionKind::Flinch, -1.0F, 1.0F);
  EXPECT_GT(right.turn_degrees, 12.0F);
  EXPECT_FLOAT_EQ(left.turn_degrees, -right.turn_degrees);
  EXPECT_FLOAT_EQ(at_the_height_of_it(HitReactionKind::Flinch, 0.0F, 1.0F).turn_degrees,
                  0.0F);
  EXPECT_LT(at_the_height_of_it(HitReactionKind::Block, 1.0F, 1.0F).turn_degrees,
            0.6F * right.turn_degrees)
      << "a shield takes most of it";

  // However hard it was, a trunk only bends so far.
  auto const crushing = at_the_height_of_it(HitReactionKind::Stagger, 0.0F, 9.0F);
  EXPECT_GT(-crushing.give_z_degrees, 30.0F);
  EXPECT_LE(-crushing.give_z_degrees, 36.0F);
}

TEST(CombatRootMotion, WhatHeDoesOfHisOwnWillStartsAndEndsUpright) {
  using Animation::BodyGesture;
  using Animation::gesture_bow_degrees;
  for (auto const gesture :
       {BodyGesture::Shove, BodyGesture::Charge, BodyGesture::Breath}) {
    EXPECT_FLOAT_EQ(gesture_bow_degrees(gesture, 0.0F), 0.0F);
    EXPECT_FLOAT_EQ(gesture_bow_degrees(gesture, 60.0F), 0.0F);
    float before = 0.0F;
    float furthest = 0.0F;
    for (int frame = 1; frame <= 60; ++frame) {
      float const now = gesture_bow_degrees(gesture, static_cast<float>(frame) / 60.0F);
      EXPECT_LT(std::abs(now - before), 7.0F) << "frame " << frame;
      furthest = std::abs(now) > std::abs(furthest) ? now : furthest;
      before = now;
    }
    bool const leans_back = gesture == BodyGesture::Breath;
    EXPECT_GT(leans_back ? -furthest : furthest, 8.0F) << "nobody would see it";
  }
  EXPECT_FLOAT_EQ(gesture_bow_degrees(BodyGesture::None, 0.1F), 0.0F);
}

TEST(CombatRootMotion, AManNeitherStrikingNorStruckStandsStill) {
  auto const sample = resolve_combat_root_motion({});
  EXPECT_FLOAT_EQ(sample.forward_offset, 0.0F);
  EXPECT_FLOAT_EQ(sample.pitch_degrees, 0.0F);
  EXPECT_FLOAT_EQ(sample.world_offset_x, 0.0F);
  EXPECT_FLOAT_EQ(sample.world_offset_z, 0.0F);
  EXPECT_FLOAT_EQ(sample.give_x_degrees, 0.0F);
  EXPECT_FLOAT_EQ(sample.give_z_degrees, 0.0F);
}

TEST(ReactionPose, ReadyStanceLoopsSeamlesslyAndCrouches) {
  auto const start = Animation::resolve_humanoid_ready_stance(
      {.phase = 0.0F, .weapon = Animation::HumanoidReadyWeapon::SwordAndShield});
  auto const end = Animation::resolve_humanoid_ready_stance(
      {.phase = 1.0F, .weapon = Animation::HumanoidReadyWeapon::SwordAndShield});
  EXPECT_NEAR(start.crouch, end.crouch, 1.0e-4F);
  EXPECT_NEAR(start.weapon_phase, end.weapon_phase, 1.0e-4F);
  EXPECT_GT(start.crouch, 0.02F);
  EXPECT_GT(start.shield_raise, 0.3F);
  EXPECT_LT(start.weapon_phase, 0.08F)
      << "the stance must sit on the opening frame of the swing";
}

TEST(ReactionPose, RearFootPlantsFlatAndUnloadsBeforeTheReturnStep) {
  for (auto const kind : {HitReactionKind::Flinch,
                          HitReactionKind::Block,
                          HitReactionKind::Evade,
                          HitReactionKind::Stagger}) {
    SCOPED_TRACE(static_cast<int>(kind));
    auto const at = [kind](float phase) {
      return Animation::resolve_humanoid_reaction_pose({.kind = kind, .phase = phase});
    };
    auto const planted = at(0.40F);
    for (float const phase : {0.40F, 0.50F, 0.60F, 0.64F}) {
      auto const pose = at(phase);
      EXPECT_FLOAT_EQ(pose.foot_r_delta.x, planted.foot_r_delta.x);
      EXPECT_FLOAT_EQ(pose.foot_r_delta.z, planted.foot_r_delta.z);
      EXPECT_FLOAT_EQ(pose.foot_r_delta.y, 0.0F);
      EXPECT_FLOAT_EQ(pose.foot_pitch_r, 0.0F);
    }
    EXPECT_LT(std::abs(at(0.64F).body_delta.z), 0.5F * std::abs(planted.body_delta.z));
    EXPECT_GT(at(0.79F).foot_r_delta.y, 0.02F);
    EXPECT_LT(at(0.79F).foot_r_delta.y, at(0.17F).foot_r_delta.y);
  }
}

TEST(ReactionPose, EveryBlowMeetsHimInHisGuardAndLeavesHimInIt) {
  using Weapon = Animation::HumanoidReadyWeapon;
  for (auto const weapon : {Weapon::None, Weapon::SwordAndShield, Weapon::Spear}) {
    auto const guard = Animation::resolve_humanoid_ready_stance({.weapon = weapon});
    for (auto const kind : {Animation::HitReactionKind::Flinch,
                            Animation::HitReactionKind::Block,
                            Animation::HitReactionKind::Evade,
                            Animation::HitReactionKind::Stagger}) {
      for (float const phase : {0.0F, 1.0F}) {
        SCOPED_TRACE(::testing::Message()
                     << "blow " << static_cast<int>(kind) << " weapon "
                     << static_cast<int>(weapon) << " phase " << phase);
        auto const pose = Animation::resolve_humanoid_reaction_pose(
            {.kind = kind, .phase = phase, .weapon = weapon});
        EXPECT_NEAR(pose.crouch, guard.crouch, 1.0e-4F)
            << "a man who straightens up to be hit pops out of his stance";
        EXPECT_NEAR(pose.torso_forward, guard.torso_forward, 1.0e-4F);
        EXPECT_NEAR(pose.torso_twist, guard.torso_twist, 1.0e-4F);
        EXPECT_NEAR(pose.hip_twist, guard.hip_twist, 1.0e-4F);
        EXPECT_NEAR(pose.weapon_phase, guard.weapon_phase, 1.0e-4F);
        EXPECT_NEAR(pose.shield_raise, guard.shield_raise, 1.0e-4F);
        EXPECT_NEAR(pose.foot_l_delta.z, guard.foot_l_delta.z, 1.0e-4F);
        EXPECT_NEAR(pose.foot_r_delta.z, guard.foot_r_delta.z, 1.0e-4F);
        EXPECT_NEAR(pose.head_back, 0.0F, 1.0e-4F);
        EXPECT_NEAR(pose.body_delta.z, 0.0F, 1.0e-4F);
        EXPECT_NEAR(pose.hand_r_delta.z, 0.0F, 1.0e-4F);
      }
      auto const mid = Animation::resolve_humanoid_reaction_pose(
          {.kind = kind, .phase = 0.3F, .weapon = weapon});
      EXPECT_GT(mid.crouch, guard.crouch + 0.03F) << "his knees take the blow";
    }
  }
  // The shield stays up through the plant. The evade peaks later.
  auto const block = Animation::resolve_humanoid_reaction_pose(
      {.kind = Animation::HitReactionKind::Block,
       .phase = 0.30F,
       .weapon = Animation::HumanoidReadyWeapon::SwordAndShield});
  EXPECT_GT(block.shield_raise, 0.9F) << "a shielded block raises the shield";
  auto const evade = Animation::resolve_humanoid_reaction_pose(
      {.kind = Animation::HitReactionKind::Evade,
       .phase = 0.38F,
       .weapon = Animation::HumanoidReadyWeapon::Spear});
  EXPECT_GT(evade.crouch, 0.32F) << "a roll needs a compact silhouette, not a fall";
}

TEST(ReactionPose, AGuardIsLowerThanTheReadyStanceAndABlowDrivesItIn) {
  using Weapon = Animation::HumanoidReadyWeapon;
  for (auto const weapon : {Weapon::None, Weapon::SwordAndShield, Weapon::Spear}) {
    SCOPED_TRACE(static_cast<int>(weapon));
    auto const ready = Animation::resolve_humanoid_ready_stance({.weapon = weapon});
    auto const guard = Animation::resolve_humanoid_guard_stance({.weapon = weapon});
    EXPECT_GT(guard.crouch, ready.crouch + 0.05F);
    EXPECT_GT(guard.foot_l_delta.z - guard.foot_r_delta.z,
              ready.foot_l_delta.z - ready.foot_r_delta.z + 0.15F)
        << "he stands wider behind it";

    auto const at = [weapon](float phase) {
      return Animation::resolve_humanoid_guard_struck_pose(
          {.phase = phase, .weapon = weapon});
    };
    for (float const phase : {0.0F, 1.0F}) {
      EXPECT_NEAR(at(phase).crouch, guard.crouch, 1.0e-4F);
      EXPECT_NEAR(at(phase).hand_l_delta.z, guard.hand_l_delta.z, 1.0e-4F);
      EXPECT_NEAR(at(phase).body_delta.z, guard.body_delta.z, 1.0e-4F);
      EXPECT_NEAR(at(phase).foot_r_delta.z, guard.foot_r_delta.z, 1.0e-4F);
    }
    auto const driven_in = at(Animation::impact_peak(HitReactionKind::Block));
    EXPECT_LT(driven_in.hand_l_delta.z, guard.hand_l_delta.z - 0.12F);
    EXPECT_LT(driven_in.body_delta.z, guard.body_delta.z - 0.08F);
    EXPECT_LT(at(0.45F).foot_r_delta.z, guard.foot_r_delta.z - 0.15F)
        << "his rear foot catches him";
  }
}

} // namespace
