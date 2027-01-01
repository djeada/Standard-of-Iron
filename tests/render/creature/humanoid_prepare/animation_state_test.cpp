#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>

#include "animation/clip_manifest.h"
#include "animation/combat_manifest.h"
#include "animation/individuality_manifest.h"
#include "animation/intent_manifest.h"
#include "animation/layout_manifest.h"
#include "animation/pose_manifest.h"
#include "animation/selection_manifest.h"
#include "animation/state_manifest.h"

namespace {

TEST(AnimationCoreSelectionManifest, LocomotionCrossfadePicksTheTwoLeadingClips) {
  auto const standing = Animation::resolve_locomotion_crossfade({
      .resolved = Animation::StateId::Idle,
      .locomotion_presence = 0.0F,
      .run_presence = 0.0F,
  });
  EXPECT_FALSE(standing.active);
  EXPECT_EQ(standing.primary, Animation::StateId::Idle);

  auto const walking = Animation::resolve_locomotion_crossfade({
      .resolved = Animation::StateId::Walk,
      .locomotion_presence = 1.0F,
      .run_presence = 0.0F,
  });
  EXPECT_FALSE(walking.active);
  EXPECT_EQ(walking.primary, Animation::StateId::Walk);

  auto const starting = Animation::resolve_locomotion_crossfade({
      .resolved = Animation::StateId::Walk,
      .locomotion_presence = 0.35F,
      .run_presence = 0.0F,
  });
  EXPECT_TRUE(starting.active);
  EXPECT_EQ(starting.primary, Animation::StateId::Walk);
  EXPECT_EQ(starting.secondary, Animation::StateId::Idle);
  EXPECT_NEAR(starting.secondary_weight, 0.65F, 1.0e-4F);

  auto const stopping = Animation::resolve_locomotion_crossfade({
      .resolved = Animation::StateId::Idle,
      .locomotion_presence = 0.80F,
      .run_presence = 0.0F,
  });
  EXPECT_TRUE(stopping.active);
  EXPECT_EQ(stopping.primary, Animation::StateId::Idle);
  EXPECT_EQ(stopping.secondary, Animation::StateId::Walk);
  EXPECT_NEAR(stopping.secondary_weight, 0.80F, 1.0e-4F);

  auto const breaking_into_a_run = Animation::resolve_locomotion_crossfade({
      .resolved = Animation::StateId::Run,
      .locomotion_presence = 1.0F,
      .run_presence = 0.6F,
  });
  EXPECT_TRUE(breaking_into_a_run.active);
  EXPECT_EQ(breaking_into_a_run.primary, Animation::StateId::Run);
  EXPECT_EQ(breaking_into_a_run.secondary, Animation::StateId::Walk);
  EXPECT_NEAR(breaking_into_a_run.secondary_weight, 0.40F, 1.0e-4F);
}

TEST(AnimationCoreIntentManifest, MeleeLockPrioritizesAttackOverLocomotion) {
  auto const intent = Animation::resolve_humanoid_intent({
      .locomotion = Animation::MovementState::Walk,
      .is_attacking = true,
      .is_melee = true,
      .is_in_melee_lock = true,
      .attack_family = Animation::CombatAttackFamily::Sword,
  });

  EXPECT_EQ(intent.semantic.action, Animation::ActionIntent::AttackMelee);
  EXPECT_TRUE(intent.semantic.prioritize_action_over_locomotion);
  EXPECT_EQ(Animation::pose_intent_for_semantic_intent(intent.semantic),
            Animation::PoseIntent::AttackMelee);
}

TEST(AnimationCoreIntentManifest, ChaseMovementKeepsLocomotionUnlessLocked) {
  auto const intent = Animation::resolve_humanoid_intent({
      .locomotion = Animation::MovementState::Walk,
      .has_chase_intent = true,
      .is_attacking = true,
      .is_melee = true,
      .combat_phase = Animation::CombatPhase::Strike,
      .attack_family = Animation::CombatAttackFamily::Sword,
  });

  EXPECT_EQ(intent.semantic.action, Animation::ActionIntent::AttackMelee);
  EXPECT_FALSE(intent.semantic.prioritize_action_over_locomotion);
  EXPECT_EQ(Animation::pose_intent_for_semantic_intent(intent.semantic),
            Animation::PoseIntent::Walk);
}

TEST(AnimationCoreIntentManifest, MountedSwordAndSpearResolveDifferentActions) {
  auto const sword = Animation::resolve_humanoid_intent({
      .is_mounted = true,
      .is_attacking = true,
      .is_melee = true,
      .attack_family = Animation::CombatAttackFamily::Sword,
  });
  EXPECT_EQ(sword.semantic.action, Animation::ActionIntent::AttackMelee);
  EXPECT_TRUE(sword.semantic.prioritize_action_over_locomotion);

  auto const spear = Animation::resolve_humanoid_intent({
      .is_mounted = true,
      .is_attacking = true,
      .is_melee = true,
      .attack_family = Animation::CombatAttackFamily::Spear,
  });
  EXPECT_EQ(spear.semantic.action, Animation::ActionIntent::AttackSpear);
  EXPECT_TRUE(spear.semantic.prioritize_action_over_locomotion);
}

TEST(AnimationCoreIntentManifest, HoldAttackUsesHeldMeleeOrRangedPose) {
  auto const melee = Animation::resolve_humanoid_intent({
      .is_in_hold_mode = true,
      .is_attacking = true,
      .is_melee = true,
      .attack_family = Animation::CombatAttackFamily::None,
  });
  EXPECT_EQ(melee.semantic.action, Animation::ActionIntent::AttackMelee);
  EXPECT_EQ(melee.semantic.stance, Animation::StanceIntent::Hold);

  auto const ranged = Animation::resolve_humanoid_intent({
      .is_in_hold_mode = true,
      .is_attacking = true,
      .is_melee = false,
      .attack_family = Animation::CombatAttackFamily::Bow,
  });
  EXPECT_EQ(ranged.semantic.action, Animation::ActionIntent::AttackRanged);
  EXPECT_EQ(ranged.semantic.stance, Animation::StanceIntent::Hold);
}

TEST(AnimationCoreIntentManifest, LifecycleActionsOverrideCombatIntent) {
  auto const dying = Animation::resolve_humanoid_intent({
      .is_dying = true,
      .is_attacking = true,
      .is_melee = true,
      .attack_family = Animation::CombatAttackFamily::Sword,
  });
  EXPECT_EQ(dying.semantic.action, Animation::ActionIntent::Dying);

  auto const hit = Animation::resolve_humanoid_intent({
      .is_hit_reacting = true,
      .is_attacking = true,
      .is_melee = true,
      .attack_family = Animation::CombatAttackFamily::Sword,
  });
  EXPECT_EQ(hit.semantic.action, Animation::ActionIntent::HitReaction);
}

TEST(AnimationCoreIndividuality, GaitOffsetIsDeterministicAndBounded) {
  Animation::SoldierIndividualityInputs const inputs{
      .soldier_seed = 0x12345678U, .row = 1, .col = 2, .rows = 3, .cols = 4};
  auto const first = Animation::resolve_soldier_individuality(inputs);
  auto const second = Animation::resolve_soldier_individuality(inputs);

  EXPECT_FLOAT_EQ(first.gait_phase_offset, second.gait_phase_offset);
  EXPECT_GE(first.gait_phase_offset, 0.0F);
  EXPECT_LE(first.gait_phase_offset, 0.25F);
}

TEST(AnimationCoreIndividuality, ALoneFigureIsNotDesynchronizedFromAnything) {
  auto const alone = Animation::resolve_soldier_individuality({
      .soldier_seed = 0x12345678U,
      .single_soldier = true,
  });

  EXPECT_FLOAT_EQ(alone.gait_phase_offset, 0.0F);
  EXPECT_FLOAT_EQ(alone.cadence_scale, 1.0F);
  EXPECT_FLOAT_EQ(alone.swing_phase_offset, 0.0F);
  EXPECT_FLOAT_EQ(alone.swing_tempo_scale, 1.0F);
  EXPECT_FLOAT_EQ(alone.swing_plane_offset, 0.0F);
}

TEST(AnimationCoreIndividuality, NeighboursGetGenuinelyDifferentStrideAndSwing) {

  auto const left = Animation::resolve_soldier_individuality(
      {.soldier_seed = 0x11111111U, .row = 0, .col = 0, .rows = 2, .cols = 4});
  auto const right = Animation::resolve_soldier_individuality(
      {.soldier_seed = 0x22222222U, .row = 0, .col = 1, .rows = 2, .cols = 4});

  EXPECT_NE(left.gait_phase_offset, right.gait_phase_offset);
  EXPECT_NE(left.cadence_scale, right.cadence_scale);
  EXPECT_NE(left.swing_phase_offset, right.swing_phase_offset);
  EXPECT_NE(left.swing_plane_offset, right.swing_plane_offset);

  EXPECT_LT(std::abs(left.cadence_scale - right.cadence_scale),
            2.0F * Animation::k_individuality_cadence_spread);
  EXPECT_LT(std::abs(left.swing_plane_offset - right.swing_plane_offset),
            2.0F * Animation::k_individuality_swing_spread);
}

TEST(AnimationCoreLayoutManifest, SingleSoldierPolicyHasNoJitter) {
  auto const policy = Animation::resolve_soldier_layout_policy({
      .idx = 0,
      .row = 0,
      .col = 0,
      .rows = 1,
      .cols = 1,
      .formation_spacing = 1.0F,
      .seed = 0xCAFEBABEU,
      .force_single_soldier = true,
      .melee_attack = false,
      .sample_time = 0.0F,
  });

  EXPECT_EQ(policy.row_index, 0U);
  EXPECT_EQ(policy.col_index, 0U);
  EXPECT_EQ(policy.rank_band, 0U);
  EXPECT_EQ(policy.inst_seed, 0xCAFEBABEU);
  EXPECT_FLOAT_EQ(policy.offset_x_delta, 0.0F);
  EXPECT_FLOAT_EQ(policy.offset_z_delta, 0.0F);
  EXPECT_FLOAT_EQ(policy.vertical_jitter, 0.0F);
  EXPECT_FLOAT_EQ(policy.yaw_delta, 0.0F);
  EXPECT_FLOAT_EQ(policy.individuality.gait_phase_offset, 0.0F);
}

TEST(AnimationCoreLayoutManifest, MultiSoldierPolicyOwnsRankSeedAndJitter) {
  auto const policy = Animation::resolve_soldier_layout_policy({
      .idx = 3,
      .row = 1,
      .col = 1,
      .rows = 3,
      .cols = 2,
      .formation_spacing = 1.25F,
      .seed = 0x12345678U,
      .force_single_soldier = false,
      .melee_attack = false,
      .sample_time = 2.5F,
  });

  EXPECT_EQ(policy.row_index, 1U);
  EXPECT_EQ(policy.col_index, 1U);
  EXPECT_EQ(policy.rank_band, 1U);
  EXPECT_EQ(policy.inst_seed, 0x12345678U ^ std::uint32_t(3 * 9176U));
  EXPECT_NE(policy.vertical_jitter, 0.0F);
  EXPECT_NE(policy.yaw_delta, 0.0F);
  EXPECT_GE(policy.individuality.gait_phase_offset, 0.0F);
  EXPECT_LE(policy.individuality.gait_phase_offset, 0.25F);
}

TEST(AnimationCoreLayoutManifest, MeleeAttackKeepsFormationRootStable) {
  Animation::SoldierLayoutPolicyInputs inputs{};
  inputs.idx = 3;
  inputs.row = 1;
  inputs.col = 1;
  inputs.rows = 2;
  inputs.cols = 2;
  inputs.formation_spacing = 1.25F;
  inputs.seed = 0x12345678U;
  inputs.force_single_soldier = false;
  inputs.sample_time = 2.5F;

  auto const idle = Animation::resolve_soldier_layout_policy(inputs);
  inputs.melee_attack = true;
  auto const melee = Animation::resolve_soldier_layout_policy(inputs);

  EXPECT_FLOAT_EQ(idle.vertical_jitter, melee.vertical_jitter);
  EXPECT_FLOAT_EQ(idle.individuality.gait_phase_offset,
                  melee.individuality.gait_phase_offset);
  EXPECT_FLOAT_EQ(idle.offset_x_delta, melee.offset_x_delta);
  EXPECT_FLOAT_EQ(idle.offset_z_delta, melee.offset_z_delta);
  EXPECT_FLOAT_EQ(idle.yaw_delta, melee.yaw_delta);
}

TEST(AnimationCoreStateManifest, ActionFlagsGateHoldAndGuardTargets) {
  auto const melee_attack_targets = Animation::resolve_humanoid_stance_targets({
      .hold_requested = true,
      .hold_exit_requested = false,
      .raw_guard_requested = true,
      .hold_entry_progress = 0.75F,
      .previous_hold_pose_progress = 0.5F,
      .action =
          {
              .is_attacking = true,
              .is_melee = true,
          },
  });
  EXPECT_FALSE(melee_attack_targets.hold);
  EXPECT_TRUE(melee_attack_targets.exiting_hold);
  EXPECT_FLOAT_EQ(melee_attack_targets.hold_entry_progress, 0.0F);
  EXPECT_FLOAT_EQ(melee_attack_targets.hold_exit_progress, 0.0F);
  EXPECT_FALSE(melee_attack_targets.guard);

  auto const ranged_attack_targets = Animation::resolve_humanoid_stance_targets({
      .hold_requested = true,
      .hold_exit_requested = false,
      .raw_guard_requested = true,
      .hold_entry_progress = 1.25F,
      .action =
          {
              .is_attacking = true,
              .is_melee = false,
          },
  });
  EXPECT_TRUE(ranged_attack_targets.hold);
  EXPECT_FALSE(ranged_attack_targets.exiting_hold);
  EXPECT_FLOAT_EQ(ranged_attack_targets.hold_entry_progress, 1.0F);
  EXPECT_FALSE(ranged_attack_targets.guard);

  auto const spear_attack_targets = Animation::resolve_humanoid_stance_targets({
      .hold_requested = true,
      .hold_entry_progress = 1.0F,
      .action =
          {
              .is_attacking = true,
              .is_melee = true,
              .preserves_hold_pose = true,
          },
  });
  EXPECT_TRUE(spear_attack_targets.hold);
  EXPECT_FALSE(spear_attack_targets.exiting_hold);
  EXPECT_FLOAT_EQ(spear_attack_targets.hold_entry_progress, 1.0F);

  auto const held_hit_targets = Animation::resolve_humanoid_stance_targets({
      .hold_requested = true,
      .hold_entry_progress = 1.0F,
      .action =
          {
              .preserves_hold_pose = true,
              .is_hit_reacting = true,
          },
  });
  EXPECT_TRUE(held_hit_targets.hold);
  EXPECT_FALSE(held_hit_targets.exiting_hold);
}

TEST(AnimationCoreStateManifest, HoldExitRequestCarriesAuthoredExitProgress) {
  auto const targets = Animation::resolve_humanoid_stance_targets({
      .hold_requested = false,
      .hold_exit_requested = true,
      .hold_exit_progress = 1.2F,
  });

  EXPECT_FALSE(targets.hold);
  EXPECT_TRUE(targets.exiting_hold);
  EXPECT_FLOAT_EQ(targets.hold_exit_progress, 1.0F);
}

TEST(AnimationCoreStateManifest, FirstPersistentSampleStartsPoseBlendsAtRest) {
  auto const state = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 3.0F,
      .previous_initialized = false,
      .is_active = false,
      .stance =
          {
              .hold = true,
              .hold_entry_progress = 1.0F,
              .guard = true,
          },
      .guard_enter_duration = 1.0F,
      .guard_exit_duration = 1.0F,
      .hold_enter_duration = 1.5F,
      .hold_exit_duration = 2.0F,
  });

  EXPECT_TRUE(state.initialized);
  EXPECT_FLOAT_EQ(state.last_sample_time, 3.0F);
  EXPECT_TRUE(state.is_guarding);
  EXPECT_TRUE(state.is_in_hold_mode);
  EXPECT_FLOAT_EQ(state.guard_pose_progress, 0.0F);
  EXPECT_FLOAT_EQ(state.hold_pose_progress, 0.0F);
  EXPECT_FLOAT_EQ(state.hold_entry_progress, 0.0F);
  EXPECT_FLOAT_EQ(state.idle_duration, 0.0F);
}

TEST(AnimationCoreStateManifest, PersistentGuardBlendsInAndOut) {
  auto const entering = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 1.75F,
      .previous_initialized = true,
      .previous_sample_time = 1.0F,
      .previous_guard_pose_progress = 0.0F,
      .stance = {.guard = true},
      .guard_enter_duration = 1.5F,
      .guard_exit_duration = 2.0F,
  });
  EXPECT_TRUE(entering.is_guarding);
  EXPECT_FALSE(entering.is_exiting_guard);
  EXPECT_NEAR(entering.guard_pose_progress, 0.5F, 1.0e-6F);

  auto const exiting = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 3.0F,
      .previous_initialized = true,
      .previous_sample_time = 2.5F,
      .previous_guard_pose_progress = 0.75F,
      .stance = {.guard = false},
      .guard_enter_duration = 1.5F,
      .guard_exit_duration = 2.0F,
  });
  EXPECT_FALSE(exiting.is_guarding);
  EXPECT_TRUE(exiting.is_exiting_guard);
  EXPECT_NEAR(exiting.guard_pose_progress, 0.5F, 1.0e-6F);
}

TEST(AnimationCoreStateManifest, TheShellRisesAndFallsAtItsOwnPace) {
  auto const shell_targets = Animation::resolve_humanoid_stance_targets({
      .defensive_layout_amount = 1.4F,
  });
  EXPECT_FLOAT_EQ(shell_targets.shell, 1.0F);
  EXPECT_FLOAT_EQ(
      Animation::resolve_humanoid_stance_targets({
                                                     .defensive_layout_amount = 1.0F,
                                                     .action = {.is_dying = true},
                                                 })
          .shell,
      0.0F)
      << "a dying man lets his shield go";

  auto const first_seen = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 3.0F,
      .previous_initialized = false,
      .stance = {.shell = 1.0F},
      .shell_raise_duration = 1.0F,
      .shell_lower_duration = 1.0F,
  });
  EXPECT_FLOAT_EQ(first_seen.shell_pose_progress, 1.0F)
      << "a shell that already stands is shown standing, not rising again each "
         "time the camera finds it";

  auto const rising = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 1.25F,
      .previous_initialized = true,
      .previous_sample_time = 1.0F,
      .previous_shell_pose_progress = 0.2F,
      .stance = {.shell = 1.0F},
      .shell_raise_duration = 1.0F,
      .shell_lower_duration = 0.5F,
  });
  EXPECT_NEAR(rising.shell_pose_progress, 0.45F, 1.0e-6F)
      << "a layout that locks in one tick still takes its time on screen";

  auto const following = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 1.25F,
      .previous_initialized = true,
      .previous_sample_time = 1.0F,
      .previous_shell_pose_progress = 0.2F,
      .stance = {.shell = 0.3F},
      .shell_raise_duration = 1.0F,
      .shell_lower_duration = 0.5F,
  });
  EXPECT_NEAR(following.shell_pose_progress, 0.3F, 1.0e-6F)
      << "while the men are still closing up the shields follow them, no faster";

  auto const falling = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 1.25F,
      .previous_initialized = true,
      .previous_sample_time = 1.0F,
      .previous_shell_pose_progress = 1.0F,
      .stance = {.shell = 0.0F},
      .shell_raise_duration = 1.0F,
      .shell_lower_duration = 0.5F,
  });
  EXPECT_NEAR(falling.shell_pose_progress, 0.5F, 1.0e-6F)
      << "a released shell comes down over its own time instead of vanishing";
}

TEST(AnimationCoreStateManifest, PersistentHoldUsesGameplayAndVisualLimits) {
  auto const entering = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 1.75F,
      .previous_initialized = true,
      .previous_sample_time = 1.0F,
      .previous_hold_pose_progress = 0.25F,
      .stance =
          {
              .hold = true,
              .hold_entry_progress = 0.9F,
          },
      .hold_enter_duration = 1.5F,
      .hold_exit_duration = 2.0F,
  });
  EXPECT_TRUE(entering.is_in_hold_mode);
  EXPECT_FALSE(entering.is_exiting_hold);
  EXPECT_NEAR(entering.hold_pose_progress, 0.75F, 1.0e-6F);
  EXPECT_NEAR(entering.hold_entry_progress, 0.75F, 1.0e-6F);

  auto const exiting = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 3.0F,
      .previous_initialized = true,
      .previous_sample_time = 2.5F,
      .previous_hold_pose_progress = 0.75F,
      .stance = {.exiting_hold = true},
      .hold_enter_duration = 1.5F,
      .hold_exit_duration = 2.0F,
  });
  EXPECT_FALSE(exiting.is_in_hold_mode);
  EXPECT_TRUE(exiting.is_exiting_hold);
  EXPECT_NEAR(exiting.hold_pose_progress, 0.5F, 1.0e-6F);
  EXPECT_FLOAT_EQ(exiting.hold_entry_progress, 0.0F);
  EXPECT_NEAR(exiting.hold_exit_progress, 0.5F, 1.0e-6F);
}

TEST(AnimationCoreStateManifest, IdleDurationTracksInactiveTimeOnly) {
  auto const inactive = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 4.5F,
      .previous_initialized = true,
      .previous_sample_time = 3.0F,
      .previous_idle_duration = 2.0F,
      .is_active = false,
  });
  EXPECT_FLOAT_EQ(inactive.idle_duration, 3.5F);

  auto const active = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 4.5F,
      .previous_initialized = true,
      .previous_sample_time = 3.0F,
      .previous_idle_duration = 2.0F,
      .is_active = true,
  });
  EXPECT_FLOAT_EQ(active.idle_duration, 0.0F);
}

TEST(AnimationCoreStateManifest, TimeRegressionResetsPersistentPoseState) {
  auto const state = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 1.0F,
      .previous_initialized = true,
      .previous_sample_time = 2.0F,
      .previous_idle_duration = 5.0F,
      .previous_guard_pose_progress = 1.0F,
      .previous_hold_pose_progress = 1.0F,
      .stance =
          {
              .hold = true,
              .hold_entry_progress = 1.0F,
              .guard = true,
          },
      .guard_enter_duration = 1.0F,
      .guard_exit_duration = 1.0F,
      .hold_enter_duration = 1.0F,
      .hold_exit_duration = 1.0F,
  });

  EXPECT_TRUE(state.initialized);
  EXPECT_FLOAT_EQ(state.last_sample_time, 1.0F);
  EXPECT_FLOAT_EQ(state.idle_duration, 0.0F);
  EXPECT_FLOAT_EQ(state.guard_pose_progress, 0.0F);
  EXPECT_FLOAT_EQ(state.hold_pose_progress, 0.0F);
}

TEST(AnimationCoreSelectionManifest, VariantTableOverrideUsesAnimationCorePolicy) {
  Animation::ArchetypeVariantTable table{};
  auto const idle_idx = static_cast<std::size_t>(Animation::PoseIntent::Idle);
  table.archetype_for_pose[idle_idx] = 7U;
  table.state_for_pose[idle_idx] = Animation::StateId::AttackSpear;

  auto const pose_override = Animation::resolve_archetype_variant_override({
      .table = &table,
      .pose_intent = Animation::PoseIntent::Idle,
      .seed = 12U,
  });
  EXPECT_TRUE(pose_override.changed());
  EXPECT_TRUE(pose_override.archetype_changed);
  EXPECT_TRUE(pose_override.state_changed);
  EXPECT_EQ(pose_override.archetype, 7U);
  EXPECT_EQ(pose_override.state, Animation::StateId::AttackSpear);

  table.variant_trigger_pose = Animation::PoseIntent::Count;
  table.variant_stride = 4U;
  table.variant_is_seed_based = true;
  table.archetype_for_variant[2] = 19U;
  table.state_for_variant[2] = Animation::StateId::Hold;

  std::uint32_t seed_for_variant_2 = 0U;
  for (; seed_for_variant_2 < 512U; ++seed_for_variant_2) {
    if (Animation::seeded_visual_variant_index(seed_for_variant_2, 4U) == 2U) {
      break;
    }
  }
  ASSERT_LT(seed_for_variant_2, 512U);

  auto const seeded_override = Animation::resolve_archetype_variant_override({
      .table = &table,
      .pose_intent = Animation::PoseIntent::Walk,
      .seed = seed_for_variant_2,
  });
  EXPECT_TRUE(seeded_override.changed());
  EXPECT_EQ(seeded_override.archetype, 19U);
  EXPECT_EQ(seeded_override.state, Animation::StateId::Hold);

  table.variant_is_seed_based = false;
  table.state_for_variant[3] = Animation::StateId::Cast;
  auto const hinted_override = Animation::resolve_archetype_variant_override({
      .table = &table,
      .pose_intent = Animation::PoseIntent::Walk,
      .variant_index_hint = 99U,
      .has_variant_index_hint = true,
  });
  EXPECT_TRUE(hinted_override.state_changed);
  EXPECT_EQ(hinted_override.state, Animation::StateId::Cast);
}

TEST(AnimationCoreSelectionManifest, CombatLayerPolicyOwnsBlendAndOverlayRules) {
  auto const moving_overlay = Animation::resolve_combat_playback_layer_policy({
      .has_authoritative_combat = true,
      .phase = Animation::CombatTransactionPhase::Strike,
      .phase_progress = 0.5F,
      .attack_emphasis = 1.0F,
      .moving = true,
      .action_state_differs_from_base = true,
  });
  EXPECT_TRUE(moving_overlay.use_base_selection);
  EXPECT_EQ(moving_overlay.upper_body_source, Animation::PlaybackLayerSource::Action);
  EXPECT_EQ(moving_overlay.full_body_source, Animation::PlaybackLayerSource::None);
  EXPECT_FALSE(moving_overlay.overlay_includes_legs);
  EXPECT_GT(moving_overlay.upper_body_weight, 0.7F);

  auto const rooted_overlay = Animation::resolve_combat_playback_layer_policy({
      .has_authoritative_combat = true,
      .phase = Animation::CombatTransactionPhase::Strike,
      .phase_progress = 0.5F,
      .attack_emphasis = 1.0F,
      .rooted_action = true,
      .action_state_differs_from_base = true,
  });
  EXPECT_TRUE(rooted_overlay.use_base_selection);
  EXPECT_EQ(rooted_overlay.upper_body_source, Animation::PlaybackLayerSource::Action);
  EXPECT_EQ(rooted_overlay.full_body_source, Animation::PlaybackLayerSource::None);
  EXPECT_TRUE(rooted_overlay.overlay_includes_legs);

  auto const held_overlay = Animation::resolve_combat_playback_layer_policy({
      .has_authoritative_combat = true,
      .phase = Animation::CombatTransactionPhase::Strike,
      .phase_progress = 0.5F,
      .attack_emphasis = 1.0F,
      .preserve_base_stance = true,
      .action_state_differs_from_base = true,
  });
  EXPECT_TRUE(held_overlay.use_base_selection);
  EXPECT_EQ(held_overlay.upper_body_source, Animation::PlaybackLayerSource::None);
  EXPECT_EQ(held_overlay.full_body_source, Animation::PlaybackLayerSource::None);

  auto const enter_blend = Animation::resolve_combat_playback_layer_policy({
      .has_authoritative_combat = true,
      .phase = Animation::CombatTransactionPhase::Anticipation,
      .phase_progress = 0.25F,
      .attack_emphasis = 1.0F,
      .selection_state_differs_from_base = true,
  });
  EXPECT_FALSE(enter_blend.use_base_selection);
  EXPECT_EQ(enter_blend.full_body_source, Animation::PlaybackLayerSource::Base);
  EXPECT_NEAR(enter_blend.full_body_weight, 1.0F - enter_blend.combat_weight, 1.0e-6F);

  auto const settled_exit = Animation::resolve_combat_playback_layer_policy({
      .has_authoritative_combat = true,
      .phase = Animation::CombatTransactionPhase::ExitBlend,
      .exit_blend_progress = 1.0F,
      .attack_emphasis = 1.0F,
  });
  EXPECT_TRUE(settled_exit.use_base_selection);
  EXPECT_EQ(settled_exit.full_body_source, Animation::PlaybackLayerSource::None);
  EXPECT_EQ(settled_exit.upper_body_source, Animation::PlaybackLayerSource::None);
}

} // namespace
