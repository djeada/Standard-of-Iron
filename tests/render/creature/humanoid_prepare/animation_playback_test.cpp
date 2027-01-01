#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>

#include "animation/action_manifest.h"
#include "animation/clip_manifest.h"
#include "animation/combat_contact.h"
#include "animation/combat_manifest.h"
#include "animation/guard_manifest.h"
#include "animation/micro_variation_manifest.h"
#include "animation/playback_manifest.h"
#include "render/creature/animation_inputs.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/pipeline/humanoid_playback.h"
#include "render/creature/render_request.h"

namespace {

TEST(AnimationCoreClipVariantManifest, RenderClipVariantUsesAnimationCorePolicy) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::humanoid_clip_variant_for_state;

  auto const archetype = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext attack_anim{};
  attack_anim.inputs.attack_variant = 2U;
  EXPECT_EQ(
      humanoid_clip_variant_for_state(
          archetype, attack_anim, AnimationStateId::AttackSword),
      Animation::resolve_humanoid_clip_variant({
          .state = Animation::StateId::AttackSword,
          .attack_variant = 2U,
          .available_variant_count = Animation::k_humanoid_attack_sword_variant_count,
      }));

  Render::GL::HumanoidAnimationContext construction_anim{};
  construction_anim.inputs.is_constructing = true;
  construction_anim.construction_role = Render::GL::ConstructionRole::Saw;
  EXPECT_EQ(
      humanoid_clip_variant_for_state(
          archetype, construction_anim, AnimationStateId::AttackSword),
      Animation::resolve_humanoid_clip_variant({
          .state = Animation::StateId::AttackSword,
          .is_constructing = true,
          .construction_role = Animation::HumanoidConstructionRole::Saw,
          .available_variant_count = Animation::k_humanoid_attack_sword_variant_count,
      }));

  Render::GL::HumanoidAnimationContext idle_anim{};
  idle_anim.ambient_idle_type = Render::GL::AmbientIdleType::PlantFlag;
  EXPECT_EQ(
      humanoid_clip_variant_for_state(archetype, idle_anim, AnimationStateId::Idle),
      Animation::resolve_humanoid_clip_variant({
          .state = Animation::StateId::Idle,
          .ambient_idle = Animation::HumanoidAmbientIdle::PlantFlag,
          .available_variant_count = Animation::k_humanoid_idle_variant_count,
      }));
}

TEST(AnimationCoreClipVariantManifest,
     ConstructionRoleSelectionUsesAnimationCorePolicy) {
  using Animation::HumanoidConstructionRole;

  EXPECT_EQ(Animation::humanoid_construction_role_for_variant_index(0U),
            HumanoidConstructionRole::Hammer);
  EXPECT_EQ(Animation::humanoid_construction_role_for_variant_index(1U),
            HumanoidConstructionRole::Saw);
  EXPECT_EQ(Animation::humanoid_construction_role_for_variant_index(2U),
            HumanoidConstructionRole::Chisel);
  EXPECT_EQ(Animation::humanoid_construction_role_for_variant_index(3U),
            HumanoidConstructionRole::KneelingChisel);
  EXPECT_EQ(Animation::humanoid_construction_role_for_variant_index(4U),
            HumanoidConstructionRole::Hammer);

  EXPECT_EQ(Animation::resolve_humanoid_construction_role({
                .seed = 123U,
                .force_single_soldier = true,
                .variant_table_can_select_roles = true,
                .variant_stride = 4U,
                .variant_is_seed_based = true,
            }),
            HumanoidConstructionRole::Hammer);
  EXPECT_EQ(Animation::resolve_humanoid_construction_role({
                .seed = 123U,
                .variant_table_can_select_roles = false,
                .variant_stride = 4U,
                .variant_is_seed_based = true,
            }),
            HumanoidConstructionRole::Hammer);

  for (std::uint8_t variant_index = 0U; variant_index < 4U; ++variant_index) {
    auto const expected =
        Animation::humanoid_construction_role_for_variant_index(variant_index);
    bool found_seed = false;
    for (std::uint32_t seed = 0U; seed < 1024U && !found_seed; ++seed) {
      found_seed = Animation::resolve_humanoid_construction_role({
                       .seed = seed,
                       .variant_table_can_select_roles = true,
                       .variant_stride = 4U,
                       .variant_is_seed_based = true,
                   }) == expected;
    }
    EXPECT_TRUE(found_seed) << "variant_index=" << unsigned(variant_index);
  }
}

TEST(AnimationCorePlaybackManifest, RenderHoldAndGuardUseAnimationCorePolicy) {
  Render::GL::AnimationInputs hold_inputs{};
  hold_inputs.is_in_hold_mode = true;
  hold_inputs.hold_entry_progress = 0.5F;
  EXPECT_FLOAT_EQ(Render::GL::hold_transition_amount(hold_inputs),
                  Animation::humanoid_hold_transition_amount({
                      .is_in_hold_mode = true,
                      .hold_entry_progress = 0.5F,
                  }));

  Render::GL::AnimationInputs guard_inputs{};
  guard_inputs.is_guarding = true;
  guard_inputs.guard_pose_progress = 0.25F;
  EXPECT_FLOAT_EQ(Render::GL::guard_pose_amount(guard_inputs),
                  Animation::humanoid_guard_pose_amount({
                      .is_guarding = true,
                      .guard_pose_progress = 0.25F,
                  }));
}

TEST(AnimationCorePlaybackManifest, RenderPlaybackPhaseUsesAnimationCorePolicy) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::MovementAnimationState;
  using Render::Creature::Pipeline::humanoid_phase_for_state;

  Render::GL::HumanoidAnimationContext anim{};

  anim.inputs.death_progress = 1.3F;
  EXPECT_FLOAT_EQ(humanoid_phase_for_state(anim, AnimationStateId::Die),
                  Animation::resolve_humanoid_playback_phase({
                      .state = Animation::StateId::Die,
                      .death_progress = 1.3F,
                  }));

  anim = {};
  anim.inputs.is_in_hold_mode = true;
  anim.inputs.hold_entry_progress = 0.5F;
  EXPECT_FLOAT_EQ(humanoid_phase_for_state(anim, AnimationStateId::Hold),
                  Animation::resolve_humanoid_playback_phase({
                      .state = Animation::StateId::Hold,
                      .is_in_hold_mode = true,
                      .hold_entry_progress = 0.5F,
                  }));

  anim = {};
  anim.inputs.is_constructing = true;
  anim.inputs.construction_progress = 0.8F;
  anim.jitter_seed = 0.45F;
  EXPECT_NEAR(humanoid_phase_for_state(anim, AnimationStateId::AttackSword),
              Animation::resolve_humanoid_playback_phase({
                  .state = Animation::StateId::AttackSword,
                  .is_constructing = true,
                  .construction_progress = 0.8F,
                  .construction_jitter_seed = 0.45F,
              }),
              1.0e-6F);

  anim = {};
  anim.attack_phase = 0.61F;
  EXPECT_FLOAT_EQ(humanoid_phase_for_state(anim, AnimationStateId::AttackSpear),
                  Animation::resolve_humanoid_playback_phase({
                      .state = Animation::StateId::AttackSpear,
                      .attack_phase = 0.61F,
                  }));

  anim = {};
  anim.ambient_idle_type = Render::GL::AmbientIdleType::RaiseWeapon;
  anim.ambient_idle_phase = 0.37F;
  EXPECT_FLOAT_EQ(humanoid_phase_for_state(anim, AnimationStateId::Idle),
                  Animation::resolve_humanoid_playback_phase({
                      .state = Animation::StateId::Idle,
                      .ambient_idle = Animation::HumanoidAmbientIdle::RaiseWeapon,
                      .ambient_idle_phase = 0.37F,
                  }));

  anim = {};
  anim.inputs.is_mounted = true;
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.movement_state = MovementAnimationState::Idle;
  anim.attack_phase = 0.5F;
  EXPECT_FLOAT_EQ(humanoid_phase_for_state(anim, AnimationStateId::RidingCharge),
                  Animation::resolve_humanoid_playback_phase({
                      .state = Animation::StateId::RidingCharge,
                      .is_mounted = true,
                      .is_attacking = true,
                      .is_melee = true,
                      .movement_state = Animation::MovementState::Idle,
                      .attack_phase = 0.5F,
                  }));

  anim = {};
  anim.gait.cycle_phase = 0.82F;
  EXPECT_FLOAT_EQ(humanoid_phase_for_state(anim, AnimationStateId::Walk),
                  Animation::resolve_humanoid_playback_phase({
                      .state = Animation::StateId::Walk,
                      .gait_cycle_phase = 0.82F,
                  }));
}

TEST(AnimationCorePlaybackManifest, SettledHoldUsesItsBreathingCycle) {
  EXPECT_FLOAT_EQ(Animation::resolve_humanoid_playback_phase({
                      .state = Animation::StateId::Hold,
                      .is_in_hold_mode = true,
                      .hold_entry_progress = 1.0F,
                      .gait_cycle_phase = 0.37F,
                  }),
                  0.37F);
}

TEST(AnimationCorePlaybackManifest, ConstructionPoseEasesInAndRetainsItsRole) {
  Animation::HumanoidConstructionTransitionState state{};
  auto sample = Animation::resolve_humanoid_construction_transition({
      .state = state,
      .constructing = false,
      .sample_time = 1.0F,
  });

  sample = Animation::resolve_humanoid_construction_transition({
      .state = sample.state,
      .constructing = true,
      .sample_time = 1.10F,
      .construction_phase = 0.42F,
      .role = Animation::HumanoidConstructionRole::Saw,
  });

  EXPECT_GT(sample.pose_weight, 0.0F);
  EXPECT_LT(sample.pose_weight, 1.0F);
  EXPECT_FLOAT_EQ(sample.phase, 0.42F);
  EXPECT_EQ(sample.role, Animation::HumanoidConstructionRole::Saw);
}

TEST(AnimationCorePlaybackManifest, ColdConstructionStateStartsInWorkPose) {
  auto const sample = Animation::resolve_humanoid_construction_transition({
      .constructing = true,
      .sample_time = 3.25F,
      .construction_phase = 0.42F,
      .role = Animation::HumanoidConstructionRole::Hammer,
  });

  EXPECT_FLOAT_EQ(sample.pose_weight, 1.0F);
  EXPECT_FLOAT_EQ(sample.phase, 0.42F);
  EXPECT_EQ(sample.role, Animation::HumanoidConstructionRole::Hammer);
}

TEST(AnimationCorePlaybackManifest, ConstructionPoseEasesOutFromTheLastWorkFrame) {
  Animation::HumanoidConstructionTransitionState state{};
  state.initialized = true;
  state.blend = 1.0F;
  state.last_sample_time = 2.0F;
  state.retained_phase = 0.68F;
  state.retained_role = Animation::HumanoidConstructionRole::Hammer;

  auto const sample = Animation::resolve_humanoid_construction_transition({
      .state = state,
      .constructing = false,
      .sample_time = 2.10F,
  });

  EXPECT_GT(sample.pose_weight, 0.0F);
  EXPECT_LT(sample.pose_weight, 1.0F);
  EXPECT_FLOAT_EQ(sample.phase, 0.68F);
  EXPECT_EQ(sample.role, Animation::HumanoidConstructionRole::Hammer);
}

TEST(AnimationCoreActionManifest, DeathActionSuppressesOtherActionFlags) {
  auto const sample = Animation::resolve_humanoid_action_sample({
      .death =
          {
              .active = true,
              .dying = true,
              .state_time = 0.5F,
              .state_duration = 2.0F,
              .variant = 3U,
          },
      .combat =
          {
              .has_state = true,
              .phase = Animation::CombatPhase::Strike,
              .attack_family = Animation::CombatAttackFamily::Sword,
          },
      .melee_lock = {.in_lock = true, .participates = true},
      .hit_reaction = {.active = true, .intensity = 1.0F},
  });

  EXPECT_TRUE(sample.is_dying);
  EXPECT_FALSE(sample.is_dead);
  EXPECT_FLOAT_EQ(sample.death_progress, 0.25F);
  EXPECT_EQ(sample.death_variant, 3U);
  EXPECT_FALSE(sample.is_attacking);
  EXPECT_FALSE(sample.is_hit_reacting);
  EXPECT_FALSE(sample.is_in_melee_lock);
}

TEST(AnimationCoreActionManifest, ConstructionProgressWrapsAuthoredCycle) {
  auto const sample = Animation::resolve_humanoid_action_sample({
      .construction =
          {
              .active = true,
              .build_time = 4.0F,
              .time_remaining = 2.5F,
              .cycles_per_second = 1.75F,
          },
  });

  EXPECT_TRUE(sample.is_constructing);
  EXPECT_NEAR(sample.construction_progress, 0.625F, 1.0e-6F);
}

TEST(AnimationCoreActionManifest, CombatStateSetsAttackPhaseAndFamily) {
  auto const sword = Animation::resolve_humanoid_action_sample({
      .combat =
          {
              .has_state = true,
              .phase = Animation::CombatPhase::Recover,
              .phase_time = 0.15F,
              .phase_duration = 0.30F,
              .attack_family = Animation::CombatAttackFamily::Sword,
              .attack_variant = 2U,
              .finisher_attack = true,
              .attack_offset = 0.4F,
          },
  });

  EXPECT_TRUE(sword.is_attacking);
  EXPECT_TRUE(sword.is_melee);
  EXPECT_TRUE(sword.attack_from_combat_state);
  EXPECT_EQ(sword.combat_phase, Animation::CombatPhase::Recover);
  EXPECT_FLOAT_EQ(sword.combat_phase_progress, 0.5F);
  EXPECT_EQ(sword.attack_family, Animation::CombatAttackFamily::Sword);
  EXPECT_EQ(sword.attack_variant, 2U);
  EXPECT_TRUE(sword.finisher_attack);
  EXPECT_TRUE(sword.has_attack_offset);

  auto const fallback = Animation::resolve_humanoid_action_sample({
      .combat =
          {
              .has_state = true,
              .phase = Animation::CombatPhase::Strike,
              .attack_family = Animation::CombatAttackFamily::None,
              .fallback_mode_is_melee = true,
          },
  });
  EXPECT_TRUE(fallback.is_melee);
}

TEST(AnimationCoreActionManifest, MeleeLockCreatesFallbackAttackOnlyWhenNeeded) {
  auto const sample = Animation::resolve_humanoid_action_sample({
      .melee_lock =
          {
              .in_lock = true,
              .participates = true,
              .fallback_attack_family = Animation::CombatAttackFamily::Spear,
          },
  });

  EXPECT_TRUE(sample.is_attacking);
  EXPECT_TRUE(sample.is_melee);
  EXPECT_TRUE(sample.is_in_melee_lock);
  EXPECT_TRUE(sample.attack_from_melee_lock);
  EXPECT_EQ(sample.attack_family, Animation::CombatAttackFamily::Spear);
}

TEST(AnimationCoreActionManifest, AuthoredCombatPhasePreservesPhysicalMeleeLock) {
  auto const sample = Animation::resolve_humanoid_action_sample({
      .combat =
          {
              .has_state = true,
              .phase = Animation::CombatPhase::Strike,
              .attack_family = Animation::CombatAttackFamily::Spear,
          },
      .melee_lock =
          {
              .in_lock = true,
              .participates = true,
              .fallback_attack_family = Animation::CombatAttackFamily::Spear,
          },
  });

  EXPECT_TRUE(sample.is_attacking);
  EXPECT_TRUE(sample.attack_from_combat_state);
  EXPECT_FALSE(sample.attack_from_melee_lock);
  EXPECT_TRUE(sample.is_in_melee_lock);
}

TEST(AnimationCoreActionManifest, AHitKeepsItsStrengthAndDirectionWhileItIsPlayed) {
  auto const sample = Animation::resolve_humanoid_action_sample({
      .hit_reaction =
          {
              .active = true,
              .reaction_time = 0.075F,
              .reaction_duration = 0.30F,
              .intensity = 2.0F,
              .direction_x = 0.6F,
              .direction_z = -0.8F,
              .twist = -0.4F,
          },
  });

  EXPECT_TRUE(sample.is_hit_reacting);
  EXPECT_FLOAT_EQ(sample.hit_reaction_progress, 0.25F);
  EXPECT_FLOAT_EQ(sample.hit_reaction_intensity, 2.0F);
  EXPECT_FLOAT_EQ(sample.hit_recoil_x, 0.6F);
  EXPECT_FLOAT_EQ(sample.hit_recoil_z, -0.8F);
  EXPECT_FLOAT_EQ(sample.hit_twist, -0.4F);
}

TEST(AnimationCoreActionManifest, ALongStaggerIsAsSuddenAsAShortOne) {
  using Kind = Animation::HitReactionKind;
  float const natural = Animation::hit_reaction_duration(Kind::Stagger);
  float const peak = Animation::impact_peak(Kind::Stagger);
  for (float const lasting : {natural, 1.0F, 1.6F}) {
    EXPECT_NEAR(Animation::reaction_phase(Kind::Stagger, peak * natural, lasting),
                peak,
                1.0e-5F);
    EXPECT_NEAR(
        Animation::reaction_phase(Kind::Stagger, lasting, lasting), 1.0F, 1.0e-5F);
    float previous = 0.0F;
    for (float seconds = 0.0F; seconds < lasting; seconds += 1.0F / 60.0F) {
      float const phase = Animation::reaction_phase(Kind::Stagger, seconds, lasting);
      EXPECT_GE(phase, previous);
      previous = phase;
    }
  }
}

TEST(AnimationCoreActionManifest, RangedProjectileAttackCanBecomeCast) {
  auto const fireball = Animation::resolve_humanoid_action_sample({
      .combat =
          {
              .has_state = true,
              .phase = Animation::CombatPhase::Strike,
              .attack_family = Animation::CombatAttackFamily::Bow,
          },
      .cast =
          {
              .has_projectile_cast = true,
              .kind = Animation::CastVisualKind::Fireball,
          },
  });

  EXPECT_TRUE(fireball.is_attacking);
  EXPECT_FALSE(fireball.is_melee);
  EXPECT_TRUE(fireball.is_casting);
  EXPECT_EQ(fireball.cast_kind, Animation::CastVisualKind::Fireball);

  auto const melee = Animation::resolve_humanoid_action_sample({
      .combat =
          {
              .has_state = true,
              .phase = Animation::CombatPhase::Strike,
              .attack_family = Animation::CombatAttackFamily::Sword,
          },
      .cast = {.has_projectile_cast = true,
               .kind = Animation::CastVisualKind::Fireball},
  });
  EXPECT_FALSE(melee.is_casting);
}

TEST(AnimationCoreActionManifest, CommanderFlagRallyPoseOwnsPlantPhase) {
  auto inactive = Animation::resolve_humanoid_commander_flag_rally_pose({
      .has_commander = true,
      .planting = false,
      .animation_timer = 0.5F,
      .cost = 1.0F,
  });
  EXPECT_FALSE(inactive.active);
  EXPECT_FLOAT_EQ(inactive.phase, 0.0F);

  auto const free = Animation::resolve_humanoid_commander_flag_rally_pose({
      .has_commander = true,
      .planting = true,
      .animation_timer = 9.0F,
      .cost = 0.0F,
  });
  EXPECT_TRUE(free.active);
  EXPECT_FLOAT_EQ(free.phase, 1.0F);

  auto const clamped = Animation::resolve_humanoid_commander_flag_rally_pose({
      .has_commander = true,
      .planting = true,
      .animation_timer = 0.25F,
      .cost = 1.0F,
  });
  EXPECT_TRUE(clamped.active);
  EXPECT_FLOAT_EQ(clamped.phase, 0.75F);
}

TEST(AnimationCoreActionManifest, ApproximateAttackPhaseUsesIdleWrapOrPhaseWindow) {
  EXPECT_NEAR(Animation::approximate_humanoid_attack_phase({
                  .is_attacking = true,
                  .combat_phase = Animation::CombatPhase::Idle,
                  .sample_time = 1.75F,
                  .attack_offset = 0.5F,
                  .has_attack_offset = true,
              }),
              0.25F,
              1.0e-6F);

  auto const window =
      Animation::attack_phase_window(Animation::CombatPhase::Strike, false, true);
  EXPECT_NEAR(Animation::approximate_humanoid_attack_phase({
                  .is_attacking = true,
                  .combat_phase = Animation::CombatPhase::Strike,
                  .combat_phase_progress = 0.25F,
                  .finisher_attack = true,
              }),
              window.start + (window.end - window.start) * 0.25F,
              1.0e-6F);
}

TEST(AnimationCoreMicroVariationManifest,
     DisabledWithoutAuthoritativeMultiSoldierCombat) {
  Animation::HumanoidCombatMicroVariationInputs inputs{};
  inputs.lane = Animation::SoldierCombatLane::LeadStrike;
  inputs.combat_phase = Animation::CombatPhase::Impact;
  inputs.is_attacking = true;
  inputs.attack_phase = 0.55F;
  inputs.sample_time = 1.0F;

  auto disabled = Animation::resolve_humanoid_combat_micro_variation(inputs);
  EXPECT_FALSE(disabled.active);
  EXPECT_FLOAT_EQ(disabled.torso_lean, 0.0F);
  EXPECT_FLOAT_EQ(disabled.impact_stagger, 0.0F);

  inputs.multi_soldier_unit = true;
  disabled = Animation::resolve_humanoid_combat_micro_variation(inputs);
  EXPECT_FALSE(disabled.active);

  inputs.authoritative_combat = true;
  inputs.is_dying = true;
  disabled = Animation::resolve_humanoid_combat_micro_variation(inputs);
  EXPECT_FALSE(disabled.active);

  inputs.is_dying = false;
  inputs.is_dead = true;
  disabled = Animation::resolve_humanoid_combat_micro_variation(inputs);
  EXPECT_FALSE(disabled.active);
}

TEST(AnimationCoreMicroVariationManifest,
     LeadStrikeUsesAttackPressureAndImpactStagger) {
  auto const variation = Animation::resolve_humanoid_combat_micro_variation({
      .multi_soldier_unit = true,
      .authoritative_combat = true,
      .lane = Animation::SoldierCombatLane::LeadStrike,
      .combat_phase = Animation::CombatPhase::Strike,
      .is_attacking = true,
      .attack_phase = 0.55F,
      .sample_time = 1.0F,
      .inst_seed = 0U,
  });

  EXPECT_TRUE(variation.active);
  EXPECT_FLOAT_EQ(variation.lane_sign, -1.0F);
  EXPECT_NEAR(variation.breath, std::sin(5.3F) * 0.004F, 1.0e-6F);
  EXPECT_FLOAT_EQ(variation.torso_lean, 0.030F);
  EXPECT_FLOAT_EQ(variation.shoulder_delay, 0.018F);
  EXPECT_FLOAT_EQ(variation.wrist_angle, 0.014F);
  EXPECT_FLOAT_EQ(variation.foot_adjust, 0.022F);
  EXPECT_FLOAT_EQ(variation.head_tracking, 0.010F);
  EXPECT_FLOAT_EQ(variation.impact_stagger, 0.016F);
}

TEST(AnimationCoreMicroVariationManifest, ShieldBraceUsesLaneSignAndShieldReaction) {
  auto const variation = Animation::resolve_humanoid_combat_micro_variation({
      .multi_soldier_unit = true,
      .authoritative_combat = true,
      .lane = Animation::SoldierCombatLane::ShieldBrace,
      .combat_phase = Animation::CombatPhase::Idle,
      .is_attacking = false,
      .attack_phase = 0.25F,
      .sample_time = 1.0F,
      .inst_seed = 0U,
  });

  EXPECT_TRUE(variation.active);
  EXPECT_FLOAT_EQ(variation.lane_sign, -1.0F);
  EXPECT_FLOAT_EQ(variation.lateral_tilt, 0.018F);
  EXPECT_FLOAT_EQ(variation.shield_reaction, 0.020F);
  EXPECT_FLOAT_EQ(variation.foot_adjust, -0.010F);
  EXPECT_FLOAT_EQ(variation.head_tracking, -0.006F);
  EXPECT_FLOAT_EQ(variation.impact_stagger, 0.0F);
}

TEST(AnimationCoreMicroVariationManifest, RangedReloadOffsetsReloadSide) {
  auto const variation = Animation::resolve_humanoid_combat_micro_variation({
      .multi_soldier_unit = true,
      .authoritative_combat = true,
      .lane = Animation::SoldierCombatLane::RangedReload,
      .combat_phase = Animation::CombatPhase::Recover,
      .is_attacking = false,
      .attack_phase = 0.25F,
      .sample_time = 1.0F,
      .inst_seed = 128U,
  });

  EXPECT_TRUE(variation.active);
  EXPECT_FLOAT_EQ(variation.lane_sign, 1.0F);
  EXPECT_FLOAT_EQ(variation.torso_lean, -0.014F);
  EXPECT_FLOAT_EQ(variation.shoulder_delay, -0.012F);
  EXPECT_FLOAT_EQ(variation.wrist_angle, -0.010F);
  EXPECT_FLOAT_EQ(variation.foot_adjust, -0.012F);
}

TEST(AnimationCoreGuardManifest, ShieldlessAndUnknownFamiliesResolveNone) {
  EXPECT_EQ(Animation::resolve_humanoid_guard_shield_pose({
                .has_left_hand_shield = false,
                .shield_family = Animation::GuardShieldFamily::Roman,
            }),
            Animation::ShieldFormationPose::None);

  EXPECT_EQ(Animation::resolve_humanoid_guard_shield_pose({
                .has_left_hand_shield = true,
                .shield_family = Animation::GuardShieldFamily::None,
            }),
            Animation::ShieldFormationPose::None);
}

TEST(AnimationCoreGuardManifest, RomanInteriorFormationUsesTopShield) {
  auto const pose = Animation::resolve_humanoid_guard_shield_pose({
      .has_left_hand_shield = true,
      .infantry_formation_unit = true,
      .formation_active = true,
      .defensive_layout_raised = true,
      .shield_family = Animation::GuardShieldFamily::Roman,
      .row = 1,
      .col = 1,
      .rows = 3,
      .cols = 3,
  });

  EXPECT_EQ(pose, Animation::ShieldFormationPose::RomanTop);
}

TEST(AnimationCoreGuardManifest, TheShieldRoofBelongsToTheShellNotToTheGuardOrder) {
  auto const inputs_for = [](bool guarding, bool raised) {
    return Animation::HumanoidGuardShieldPoseInputs{
        .has_left_hand_shield = true,
        .infantry_formation_unit = true,
        .formation_active = guarding,
        .guard_mode_active = guarding,
        .defensive_layout_raised = raised,
        .shield_family = Animation::GuardShieldFamily::Roman,
        .row = 1,
        .col = 1,
        .rows = 3,
        .cols = 3,
    };
  };

  EXPECT_EQ(Animation::resolve_humanoid_guard_shield_pose(inputs_for(true, false)),
            Animation::ShieldFormationPose::RomanFront)
      << "guard mode alone must not raise shields overhead";
  EXPECT_EQ(Animation::resolve_humanoid_guard_shield_pose(inputs_for(true, true)),
            Animation::ShieldFormationPose::RomanTop);
  EXPECT_EQ(Animation::resolve_humanoid_guard_shield_pose(inputs_for(false, true)),
            Animation::ShieldFormationPose::RomanTop)
      << "a man keeps his place in the roof while the shell comes down, after the "
         "guard order that raised it has ended; dropping to the front pose there "
         "snapped every roof shield in one frame";
}

TEST(AnimationCoreGuardManifest, TheShellGoesUpFromTheFrontRankBack) {
  using Animation::formation_shell_rank_amount;
  constexpr int k_rows = 4;
  constexpr int k_front = k_rows - 1;
  constexpr int k_rear = 0;

  for (int row = 0; row < k_rows; ++row) {
    EXPECT_FLOAT_EQ(formation_shell_rank_amount(0.0F, row, k_rows), 0.0F);
    EXPECT_FLOAT_EQ(formation_shell_rank_amount(1.0F, row, k_rows), 1.0F)
        << "a formed shell is whole in every rank";
  }

  EXPECT_GT(formation_shell_rank_amount(0.3F, k_front, k_rows), 0.1F);
  EXPECT_FLOAT_EQ(formation_shell_rank_amount(0.3F, k_rear, k_rows), 0.0F)
      << "the rear rank waits while the front rank plants its shields";
  for (float amount = 0.05F; amount < 1.0F; amount += 0.05F) {
    float previous_rank = 2.0F;
    for (int row = k_front; row >= k_rear; --row) {
      float const here = formation_shell_rank_amount(amount, row, k_rows);
      EXPECT_LE(here, previous_rank + 1.0e-6F)
          << "no rank is further up than the rank in front of it";
      EXPECT_GE(here,
                formation_shell_rank_amount(amount - 0.05F, row, k_rows) - 1.0e-6F)
          << "and no rank goes backwards while the shell rises";
      previous_rank = here;
    }
  }

  EXPECT_FLOAT_EQ(formation_shell_rank_amount(0.5F, 0, 1),
                  formation_shell_rank_amount(0.5F, k_front, k_rows))
      << "a single rank moves like a front rank";
}

TEST(AnimationCoreGuardManifest, GuardFallbackUsesNationFrontShield) {
  EXPECT_EQ(Animation::resolve_humanoid_guard_shield_pose({
                .has_left_hand_shield = true,
                .infantry_formation_unit = false,
                .formation_active = false,
                .guard_mode_active = false,
                .shield_family = Animation::GuardShieldFamily::Roman,
            }),
            Animation::ShieldFormationPose::RomanFront);

  EXPECT_EQ(Animation::resolve_humanoid_guard_shield_pose({
                .has_left_hand_shield = true,
                .infantry_formation_unit = true,
                .formation_active = true,
                .shield_family = Animation::GuardShieldFamily::Carthage,
                .row = 1,
                .col = 1,
                .rows = 3,
                .cols = 3,
            }),
            Animation::ShieldFormationPose::CarthageFront);
}

TEST(AnimationCoreGuardManifest, EveryRankOfAShieldFormationSharesOneGrip) {
  using Pose = Animation::ShieldFormationPose;
  auto const roman = Animation::guard_shield_pitch_degrees(Pose::RomanFront);
  auto const carthage = Animation::guard_shield_pitch_degrees(Pose::CarthageFront);
  EXPECT_GT(roman, -25.0F);
  EXPECT_LT(roman, 0.0F);
  EXPECT_LT(carthage, roman);
  for (auto const pose : {Pose::RomanFront,
                          Pose::RomanTop,
                          Pose::RomanLeft,
                          Pose::RomanRight,
                          Pose::RomanRear}) {
    EXPECT_EQ(Animation::guard_shield_attachment_pose(pose), Pose::RomanFront);
    EXPECT_FLOAT_EQ(Animation::guard_shield_pitch_degrees(pose), roman);
  }
  for (auto const pose :
       {Pose::CarthageFront, Pose::CarthageLeft, Pose::CarthageRight}) {
    EXPECT_EQ(Animation::guard_shield_attachment_pose(pose), Pose::CarthageFront);
    EXPECT_FLOAT_EQ(Animation::guard_shield_pitch_degrees(pose), carthage);
  }
}

} // namespace
