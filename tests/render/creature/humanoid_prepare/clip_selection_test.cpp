#include <cstddef>
#include <gtest/gtest.h>

#include "animation/bpat/bpat_format.h"
#include "animation/clip_manifest.h"
#include "animation/guard_manifest.h"
#include "animation/locomotion_manifest.h"
#include "animation/pose_manifest.h"
#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/session/session_context.h"
#include "game/units/spawn_type.h"
#include "render/creature/animation_inputs.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/combat_visual_state.h"
#include "render/creature/humanoid/humanoid_animation_state.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/pipeline/humanoid_playback.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/prepare.h"
#include "render/creature/humanoid_clip_ids.h"
#include "render/creature/movement_state.h"
#include "render/creature/pipeline/creature_asset.h"
#include "render/creature/pipeline/humanoid_animation_selection.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/creature/pose_intent.h"
#include "render/creature/render_request.h"
#include "render/frame/draw_context.h"
#include "render/frame/world_view.h"
#include "tests/render/creature/humanoid_prepare/prepare_test_support.h"

namespace {

using HumanoidTest::find_archetype_id;
using HumanoidTest::test_runtime;

TEST(HumanoidPrepare, IdleBreathingAdvancesEveryFrameAcrossTheLoopSeam) {
  using Render::Creature::Pipeline::humanoid_idle_breath_phase;
  constexpr float step = 1.0F / 60.0F;
  constexpr float cycle = Animation::k_humanoid_idle_breath_cycle_time;
  for (auto seed : {17U, 42U}) {
    float previous = Animation::humanoid_idle_breath_offset(seed);
    for (int frame = 1; frame <= static_cast<int>(cycle * 60.0F); ++frame) {
      float const phase =
          humanoid_idle_breath_phase(static_cast<float>(frame) * step, seed, false);
      EXPECT_NEAR(
          Animation::wrap_locomotion_phase(phase - previous), step / cycle, 1.0e-6F);
      previous = phase;
    }
    EXPECT_FLOAT_EQ(humanoid_idle_breath_phase(0.37F, seed, true), 0.37F);
    EXPECT_FLOAT_EQ(humanoid_idle_breath_phase(1.0F, seed, true), 0.0F);
  }
}

TEST(HumanoidPrepare, AmbientActionsBlendOverTheCorrectRestClipAndClock) {
  using namespace Render::Creature;
  using namespace Render::Creature::Pipeline;
  using Idle = Animation::HumanoidAmbientIdle;
  for (bool mounted : {false, true}) {
    Render::GL::HumanoidAnimationContext anim{};
    anim.inputs.is_mounted = mounted;
    anim.idle_breath_phase = 0.63F;
    anim.ambient_idle_type = mounted ? Idle::RidingHandstand : Idle::InspectWeapon;
    anim.ambient_idle_phase = 0.12F;
    anim.ambient_idle_blend = 0.7F;
    UnitVisualSpec spec{};
    spec.kind = CreatureKind::Humanoid;
    spec.archetype_id =
        mounted ? ArchetypeRegistry::k_rider_base : ArchetypeRegistry::k_humanoid_base;
    auto const rest = mounted ? Animation::k_humanoid_riding_idle_clip
                              : Animation::k_humanoid_idle_clip;
    auto const action = mounted ? Animation::k_humanoid_riding_handstand_clip
                                : Animation::k_humanoid_idle_inspect_clip;
    auto const blend = resolve_humanoid_animation_selection(spec, anim, 3U);
    EXPECT_EQ(blend.clip_id, rest);
    EXPECT_FLOAT_EQ(blend.phase, anim.idle_breath_phase);
    EXPECT_EQ(blend.full_body_blend.clip_id, action);
    EXPECT_FLOAT_EQ(blend.full_body_blend.weight, anim.ambient_idle_blend);
    EXPECT_FLOAT_EQ(blend.full_body_blend.phase, anim.ambient_idle_phase);
    anim.ambient_idle_blend = 1.0F;
    auto const full = resolve_humanoid_animation_selection(spec, anim, 3U);
    EXPECT_EQ(full.clip_id, action);
    EXPECT_FLOAT_EQ(full.phase, anim.ambient_idle_phase);
  }
}

TEST(HumanoidPrepare, AmbientIdleVariantsAreSuppressedWhenIdleIsRemapped) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::Pipeline::humanoid_clip_variant_for_state;
  auto& registry = Render::Creature::ArchetypeRegistry::instance();

  Render::GL::HumanoidAnimationContext anim{};
  anim.ambient_idle_type = Render::GL::AmbientIdleType::SitDown;
  anim.ambient_idle_blend = 1.0F;

  auto const base_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  ASSERT_EQ(registry.bpat_clip(base_id, AnimationStateId::Idle),
            Render::Creature::k_humanoid_idle_clip);
  EXPECT_EQ(humanoid_clip_variant_for_state(base_id, anim, AnimationStateId::Idle),
            Render::GL::ambient_idle_clip_variant(Render::GL::AmbientIdleType::SitDown))
      << "a plain humanoid should still get its ambient idle variant";

  auto const archer_id = find_archetype_id("troops/roman/archer");
  ASSERT_NE(archer_id, Render::Creature::k_invalid_archetype);
  ASSERT_NE(registry.bpat_clip(archer_id, AnimationStateId::Idle),
            Render::Creature::k_humanoid_idle_clip)
      << "test premise: archers remap Idle away from the idle clip";
  EXPECT_EQ(humanoid_clip_variant_for_state(archer_id, anim, AnimationStateId::Idle),
            0U)
      << "archers must fall back to variant 0 instead of indexing off the bow clip";

  auto const rider_id = Render::Creature::ArchetypeRegistry::k_rider_base;
  if (registry.bpat_clip(rider_id, AnimationStateId::Idle) !=
      Render::Creature::k_humanoid_idle_clip) {
    EXPECT_EQ(humanoid_clip_variant_for_state(rider_id, anim, AnimationStateId::Idle),
              0U)
        << "riders must not index ambient variants off the riding idle clip";
  }
}

TEST(HumanoidPrepare, AComboLinkFadesOutOfTheActionItInterrupted) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/combo_link_selection";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  auto const& registry = ArchetypeRegistry::instance();
  auto const outgoing = registry.bpat_clip(ArchetypeRegistry::k_humanoid_base,
                                           AnimationStateId::RpgSwordSlashRight);
  auto const incoming = registry.bpat_clip(ArchetypeRegistry::k_humanoid_base,
                                           AnimationStateId::RpgSwordSlashLeft);
  ASSERT_NE(outgoing, incoming);

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Sword;
  anim.inputs.has_sword_attack_animation = true;
  anim.inputs.sword_attack_animation = Animation::SwordAttackAnimation::RpgSlashLeft;
  anim.inputs.has_authored_action_phase = true;
  anim.inputs.authored_action_phase = 0.05F;

  auto const without_link = resolve_humanoid_animation_selection(spec, anim, 7U);
  ASSERT_TRUE(without_link.clip_id.has_value());
  EXPECT_EQ(*without_link.clip_id, incoming);
  EXPECT_FALSE(without_link.full_body_blend.active())
      << "nothing to blend when no action was interrupted";

  auto linked = without_link;
  Render::Creature::Pipeline::blend_out_interrupted_clip(
      linked, outgoing, 0.82F, 0.75F);
  ASSERT_TRUE(linked.clip_id.has_value());
  EXPECT_EQ(*linked.clip_id, incoming) << "the incoming action still leads";
  ASSERT_TRUE(linked.full_body_blend.active())
      << "the interrupted action has to be blended out from under it";
  ASSERT_TRUE(linked.full_body_blend.clip_id.has_value());
  EXPECT_EQ(*linked.full_body_blend.clip_id, outgoing);
  EXPECT_FLOAT_EQ(linked.full_body_blend.phase, 0.82F)
      << "the outgoing clip is held at the phase it was cut on";
  EXPECT_FLOAT_EQ(linked.full_body_blend.weight, 0.75F);

  auto self_link = without_link;
  Render::Creature::Pipeline::blend_out_interrupted_clip(
      self_link, incoming, 0.82F, 0.75F);
  EXPECT_FALSE(self_link.full_body_blend.active());
}

TEST(HumanoidPrepare, HealingSelectionStillUsesIdleClipFamily) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/healing_selection";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_healing = true;
  anim.inputs.healing_target_dx = 1.0F;
  anim.inputs.healing_target_dz = -0.25F;
  anim.gait.cycle_phase = 0.37F;
  anim.idle_breath_phase = 0.37F;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 11U);

  EXPECT_EQ(selection.pose.intent, Render::Creature::PoseIntent::Healing);
  EXPECT_EQ(selection.state, AnimationStateId::Idle);
  EXPECT_FLOAT_EQ(selection.phase, 0.37F);
  EXPECT_EQ(selection.clip_variant, 0U);
  ASSERT_TRUE(selection.clip_id.has_value());
  EXPECT_EQ(*selection.clip_id,
            ArchetypeRegistry::instance().bpat_clip(ArchetypeRegistry::k_humanoid_base,
                                                    AnimationStateId::Idle));
}

TEST(HumanoidPrepare, WalkingCarrierKeepsWalkLegsAndOverlaysCarryArms) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/resource_carry_selection";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.time = 0.9F;
  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  anim.inputs.is_carrying_load = true;
  anim.gait.state = Render::GL::HumanoidMotionState::Walk;
  anim.gait.cycle_phase = 0.4F;
  anim.gait.locomotion_presence = 1.0F;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 13U);

  EXPECT_EQ(selection.state, AnimationStateId::Walk);
  ASSERT_TRUE(selection.upper_body_overlay.active());
  ASSERT_TRUE(selection.upper_body_overlay.clip_id.has_value());
  EXPECT_EQ(*selection.upper_body_overlay.clip_id,
            Animation::k_humanoid_resource_carry_clip);
  EXPECT_EQ(selection.upper_body_overlay.mode,
            Render::Creature::PlaybackLayerMode::UpperBodyOverlay);
}

TEST(HumanoidPrepare, HitReactionSelectionPlaysTheReactionClip) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/hit_reaction_selection";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_hit_reacting = true;
  anim.inputs.hit_reaction_intensity = 0.8F;
  anim.gait.cycle_phase = 0.61F;
  anim.idle_breath_phase = 0.61F;

  anim.inputs.hit_reaction_progress = 0.35F;
  anim.inputs.hit_reaction_kind = Engine::Core::HitReactionKind::Flinch;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 19U);

  EXPECT_EQ(selection.pose.intent, Render::Creature::PoseIntent::HitReaction);
  EXPECT_EQ(selection.state, AnimationStateId::Idle);
  EXPECT_FLOAT_EQ(selection.phase, 0.35F)
      << "a reaction clip plays on the reaction's own progress";
  EXPECT_EQ(selection.clip_variant, 0U);
  ASSERT_TRUE(selection.clip_id.has_value());
  EXPECT_EQ(*selection.clip_id, Animation::k_humanoid_react_flinch_clip);

  anim.inputs.hit_reaction_kind = Engine::Core::HitReactionKind::Block;
  auto const block = resolve_humanoid_animation_selection(spec, anim, 19U);
  ASSERT_TRUE(block.clip_id.has_value());
  EXPECT_EQ(*block.clip_id, Animation::k_humanoid_react_block_clip);

  anim.inputs.is_guarding = true;
  anim.inputs.guard_pose_progress = 1.0F;
  anim.inputs.is_commander = true;
  auto const on_guard = resolve_humanoid_animation_selection(spec, anim, 19U);
  EXPECT_EQ(on_guard.clip_id, Animation::k_humanoid_guard_struck_clip)
      << "the blow goes into the guard he already has up";
  anim.inputs.is_commander = false;
  anim.inputs.is_guarding = false;
  anim.inputs.guard_pose_progress = 0.0F;

  anim.inputs.hit_reaction_kind = Engine::Core::HitReactionKind::Stagger;
  auto const stagger = resolve_humanoid_animation_selection(spec, anim, 19U);
  ASSERT_TRUE(stagger.clip_id.has_value());
  EXPECT_EQ(*stagger.clip_id, Animation::k_humanoid_react_stagger_clip);

  anim.inputs.is_mounted = true;
  auto const mounted = resolve_humanoid_animation_selection(spec, anim, 19U);
  ASSERT_TRUE(mounted.clip_id.has_value());
  EXPECT_NE(*mounted.clip_id, Animation::k_humanoid_react_stagger_clip)
      << "riders keep the saddle pose through a hit";
}

TEST(HumanoidPrepare, VariantTableOverrideRecomputesPhaseAndClipVariant) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::ArchetypeVariantTable;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  static const ArchetypeVariantTable k_variant_table = [] {
    ArchetypeVariantTable table{};
    table.state_for_pose[static_cast<std::size_t>(Render::Creature::PoseIntent::Idle)] =
        AnimationStateId::Hold;
    return table;
  }();

  UnitVisualSpec baseline_spec{};
  baseline_spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  baseline_spec.debug_name = "tests/selection_baseline";
  baseline_spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  UnitVisualSpec override_spec = baseline_spec;
  override_spec.debug_name = "tests/selection_override";
  override_spec.animation_manifest.variant_table = &k_variant_table;

  Render::GL::HumanoidAnimationContext anim{};
  anim.ambient_idle_type = Render::GL::AmbientIdleType::Jump;
  anim.ambient_idle_phase = 0.5F;

  anim.ambient_idle_blend = 1.0F;

  auto const baseline = resolve_humanoid_animation_selection(baseline_spec, anim, 5U);
  auto const override = resolve_humanoid_animation_selection(override_spec, anim, 5U);

  EXPECT_EQ(baseline.pose.intent, Render::Creature::PoseIntent::Idle);
  EXPECT_EQ(baseline.state, AnimationStateId::Idle);
  EXPECT_FLOAT_EQ(baseline.phase, 0.5F);
  EXPECT_EQ(baseline.clip_variant,
            Render::GL::ambient_idle_clip_variant(Render::GL::AmbientIdleType::Jump));

  EXPECT_TRUE(override.variant_table_changed);
  EXPECT_EQ(override.pose.intent, Render::Creature::PoseIntent::Idle);
  EXPECT_EQ(override.state, AnimationStateId::Hold);
  EXPECT_FLOAT_EQ(override.phase, 0.0F);
  EXPECT_EQ(override.clip_variant, 0U);
  ASSERT_TRUE(override.clip_id.has_value());
  EXPECT_EQ(*override.clip_id,
            ArchetypeRegistry::instance().bpat_clip(ArchetypeRegistry::k_humanoid_base,
                                                    AnimationStateId::Hold));
}

TEST(HumanoidPrepare, VariantTableCanUseFacialHairStyleIndexForOverrides) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::ArchetypeVariantTable;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  static const ArchetypeVariantTable k_variant_table = [] {
    ArchetypeVariantTable table{};
    table.variant_trigger_pose = Render::Creature::PoseIntent::Idle;
    table.variant_stride = 4;
    table.variant_is_seed_based = false;
    table.state_for_variant[3] = AnimationStateId::Hold;
    return table;
  }();

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/facial_hair_variant_override";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;
  spec.animation_manifest.variant_table = &k_variant_table;

  Render::GL::HumanoidAnimationContext const anim{};
  Render::GL::HumanoidVariant variant{};
  variant.facial_hair.style = Render::GL::FacialHairStyle::FullBeard;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 7U, &variant);

  EXPECT_TRUE(selection.variant_table_changed);
  EXPECT_EQ(selection.pose.intent, Render::Creature::PoseIntent::Idle);
  EXPECT_EQ(selection.state, AnimationStateId::Hold);
  EXPECT_EQ(selection.clip_variant, 0U);
  ASSERT_TRUE(selection.clip_id.has_value());
  EXPECT_EQ(*selection.clip_id,
            ArchetypeRegistry::instance().bpat_clip(ArchetypeRegistry::k_humanoid_base,
                                                    AnimationStateId::Hold));
}

TEST(HumanoidPrepare, MovingCombatSelectionProducesUpperBodyOverlay) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CombatVisualTransactionPhase;
  using Render::Creature::PlaybackLayerMode;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/moving_overlay_selection";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Sword;
  anim.gait.cycle_phase = 0.21F;
  anim.inputs.combat_visual.authoritative = true;
  anim.inputs.combat_visual.active = true;
  anim.inputs.combat_visual.prioritize_action_over_locomotion = true;
  anim.inputs.combat_visual.is_melee = true;
  anim.inputs.combat_visual.phase = CombatVisualTransactionPhase::Strike;
  anim.inputs.combat_visual.phase_progress = 0.5F;
  anim.inputs.combat_visual.attack_family = Animation::CombatAttackFamily::Sword;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 29U);

  EXPECT_EQ(selection.state, AnimationStateId::Walk);
  EXPECT_TRUE(selection.upper_body_overlay.active());
  EXPECT_EQ(selection.upper_body_overlay.mode, PlaybackLayerMode::UpperBodyOverlay);
  EXPECT_NE(selection.upper_body_overlay.state, selection.state);
  EXPECT_GT(selection.upper_body_overlay.weight, 0.7F);
}

TEST(HumanoidPrepare, APhaseWithoutAGaitSamplePreservesTheRequestedStride) {
  using Animation::StateId;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  for (auto movement :
       {Animation::MovementState::Walk, Animation::MovementState::Run}) {
    Render::GL::HumanoidAnimationContext anim{};
    anim.inputs.movement_state = movement;
    anim.gait.cycle_phase = 0.42F;
    anim.idle_breath_phase = 0.81F;
    auto const requested = resolve_humanoid_animation_selection(spec, anim, 7U);
    EXPECT_EQ(requested.state, Animation::state_for_movement(movement));
    EXPECT_FLOAT_EQ(requested.phase, anim.gait.cycle_phase);

    anim.gait.cycle_time = 1.3F;
    auto const stopped = resolve_humanoid_animation_selection(spec, anim, 7U);
    EXPECT_EQ(stopped.state, StateId::Idle);
    EXPECT_FLOAT_EQ(stopped.phase, anim.idle_breath_phase);
  }
}

TEST(HumanoidPrepare, SideStepsKeepTheirPhaseFromTheFirstStepThroughAChangeOfPace) {
  using Animation::StateId;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.visual_movement.facing_independent_of_travel = true;
  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  anim.gait.turn_amount = -1.0F;
  anim.gait.cycle_phase = 0.37F;
  anim.idle_breath_phase = 0.81F;

  for (float presence : {0.49F, 0.51F, 1.0F}) {
    anim.gait.locomotion_presence = presence;
    auto const step = resolve_humanoid_animation_selection(spec, anim, 29U);
    EXPECT_EQ(step.clip_id, Animation::k_humanoid_walk_strafe_left_clip);
    EXPECT_EQ(step.pose.motion_state, Animation::HumanoidMotionState::Walk);
    EXPECT_FLOAT_EQ(step.phase, anim.gait.cycle_phase);
    EXPECT_NEAR(step.full_body_blend.weight, 1.0F - presence, 1.0e-5F);
    if (presence < 1.0F) {
      EXPECT_EQ(step.full_body_blend.state, StateId::Idle);
      EXPECT_FLOAT_EQ(step.full_body_blend.phase, anim.idle_breath_phase);
    }
  }

  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Run;
  anim.gait.run_presence = 0.65F;
  auto const faster = resolve_humanoid_animation_selection(spec, anim, 29U);
  EXPECT_EQ(faster.state, StateId::RunStrafeLeft);
  EXPECT_EQ(faster.pose.motion_state, Animation::HumanoidMotionState::Run);
  EXPECT_EQ(faster.full_body_blend.state, StateId::WalkStrafeLeft);
  EXPECT_FLOAT_EQ(faster.phase, anim.gait.cycle_phase);
  EXPECT_FLOAT_EQ(faster.full_body_blend.phase, faster.phase);
  EXPECT_NEAR(faster.full_body_blend.weight, 0.35F, 1.0e-5F);
}

TEST(HumanoidPrepare, TracedBlowKeepsItsHandPathWhileTheFeetStep) {
  using Render::Creature::CombatVisualTransactionPhase;
  using Render::Creature::MovementAnimationState;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/traced_blow_selection";
  spec.archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;

  // The simulation traces this blow from the right-slash clip on the action's
  // own clock. A hand drawn from anything else lands the blow somewhere the
  // player did not see it go.
  auto drawn_while = [&](MovementAnimationState feet,
                         CombatVisualTransactionPhase phase,
                         bool direct = false,
                         bool reverse = false,
                         float lateral = -0.85F,
                         float run_share = 1.0F) {
    Render::GL::HumanoidAnimationContext anim{};
    anim.gait.reverse_gait = reverse;
    anim.inputs.movement_state = feet;
    anim.inputs.visual_movement.facing_independent_of_travel = direct;
    anim.gait.locomotion_presence = direct ? 1.0F : 0.0F;
    anim.gait.run_presence =
        Render::Creature::is_running_animation(feet) ? run_share : 0.0F;
    anim.gait.turn_amount = direct ? lateral : 0.0F;
    anim.inputs.is_attacking = true;
    anim.inputs.is_melee = true;
    anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Sword;
    anim.inputs.has_sword_attack_animation = true;
    anim.inputs.sword_attack_animation = Animation::SwordAttackAnimation::RpgSlashRight;
    anim.inputs.has_authored_action_phase = true;
    anim.inputs.authored_action_phase =
        phase == CombatVisualTransactionPhase::Strike ? 0.45F : 0.87F;
    anim.inputs.has_authored_action_clip = true;
    anim.inputs.authored_action_clip = Animation::k_humanoid_rpg_sword_slash_right_clip;
    anim.gait.cycle_phase = 0.21F;
    anim.inputs.combat_visual.authoritative = true;
    anim.inputs.combat_visual.active = true;
    anim.inputs.combat_visual.prioritize_action_over_locomotion = true;
    anim.inputs.combat_visual.is_melee = true;
    anim.inputs.combat_visual.phase = phase;
    anim.inputs.combat_visual.phase_progress = 0.5F;
    anim.inputs.combat_visual.attack_family = Animation::CombatAttackFamily::Sword;
    EXPECT_TRUE(anim.inputs.action_owns_the_body());
    return resolve_humanoid_animation_selection(spec, anim, 29U);
  };

  auto const strike = CombatVisualTransactionPhase::Strike;
  auto const standing = drawn_while(MovementAnimationState::Idle, strike);
  auto const walking = drawn_while(MovementAnimationState::Walk, strike);

  auto const strafing = drawn_while(MovementAnimationState::Walk, strike, true);
  EXPECT_EQ(strafing.clip_id, standing.clip_id);
  EXPECT_FLOAT_EQ(strafing.phase, standing.phase);
  ASSERT_TRUE(strafing.upper_body_overlay.active());
  EXPECT_EQ(strafing.upper_body_overlay.mode,
            Render::Creature::PlaybackLayerMode::LegsOverlay);
  EXPECT_EQ(strafing.upper_body_overlay.state,
            Render::Creature::AnimationStateId::WalkStrafeLeft);
  EXPECT_FLOAT_EQ(strafing.upper_body_overlay.phase, 0.21F);
  auto const retreat = drawn_while(MovementAnimationState::Walk, strike, true, true);
  EXPECT_EQ(retreat.upper_body_overlay.state,
            Render::Creature::AnimationStateId::WalkStrafeRight);
  EXPECT_EQ(retreat.clip_id, standing.clip_id);
  EXPECT_FLOAT_EQ(retreat.phase, standing.phase);

  auto const diagonal =
      drawn_while(MovementAnimationState::Walk, strike, true, false, -0.49F);
  auto const side =
      drawn_while(MovementAnimationState::Walk, strike, true, false, -0.51F);
  ASSERT_TRUE(diagonal.upper_body_overlay.active());
  ASSERT_TRUE(side.upper_body_overlay.active());
  EXPECT_EQ(diagonal.upper_body_overlay.stride_blend.direction.clip_id,
            side.upper_body_overlay.clip_id);
  EXPECT_EQ(side.upper_body_overlay.stride_blend.direction.clip_id,
            diagonal.upper_body_overlay.clip_id);
  EXPECT_NEAR(
      diagonal.upper_body_overlay.stride_blend.direction_weight, 0.49F, 0.0001F);
  EXPECT_NEAR(side.upper_body_overlay.stride_blend.direction_weight, 0.49F, 0.0001F);

  for (float run : {0.49F, 0.51F}) {
    using State = Render::Creature::AnimationStateId;
    auto const changing =
        drawn_while(MovementAnimationState::Run, strike, true, false, -0.5F, run);
    auto const& legs = changing.upper_body_overlay;
    auto const& mix = legs.stride_blend;
    EXPECT_EQ(legs.state, run < 0.5F ? State::Walk : State::Run);
    EXPECT_EQ(mix.direction.state,
              run < 0.5F ? State::WalkStrafeLeft : State::RunStrafeLeft);
    EXPECT_EQ(mix.pace.state, run < 0.5F ? State::Run : State::Walk);
    EXPECT_EQ(mix.pace_direction.state,
              run < 0.5F ? State::RunStrafeLeft : State::WalkStrafeLeft);
    EXPECT_FLOAT_EQ(mix.direction_weight, 0.5F);
    EXPECT_NEAR(mix.pace_weight, 0.49F, 1.0e-5F);
    EXPECT_FLOAT_EQ(changing.phase, standing.phase);
  }

  ASSERT_TRUE(walking.clip_id.has_value());
  EXPECT_EQ(*walking.clip_id, Animation::k_humanoid_rpg_sword_slash_right_clip);
  EXPECT_FALSE(walking.upper_body_overlay.active())
      << "the blow is not an overlay on a walk: the walk moves the hand";
  ASSERT_TRUE(standing.clip_id.has_value());
  EXPECT_EQ(*standing.clip_id, *walking.clip_id);
  EXPECT_EQ(standing.state, walking.state)
      << "feet that stop mid-swing must not start a new picture to ease into";
  EXPECT_EQ(standing.full_body_blend.active(), walking.full_body_blend.active());

  for (auto const phase : {CombatVisualTransactionPhase::Recover,
                           CombatVisualTransactionPhase::ExitBlend}) {
    auto const recovery = drawn_while(MovementAnimationState::Run, phase, true);
    EXPECT_EQ(recovery.clip_id, standing.clip_id);
    ASSERT_TRUE(recovery.upper_body_overlay.active());
    EXPECT_EQ(recovery.upper_body_overlay.state,
              Render::Creature::AnimationStateId::RunStrafeLeft);
    EXPECT_FLOAT_EQ(recovery.phase, 0.87F);
    EXPECT_FLOAT_EQ(recovery.upper_body_overlay.phase, 0.21F);
    EXPECT_FALSE(
        drawn_while(MovementAnimationState::Idle, phase).upper_body_overlay.active());
  }
}

// Walking used to win over everything his arms did: a player who struck a man on the
// move saw nothing of it, and his own guard only came up once he stood still.
TEST(HumanoidPrepare, UnderAPlayersHandTheArmsDoWalkingWhatTheyDoStanding) {
  using Render::Creature::MovementAnimationState;
  using Render::Creature::PlaybackLayerMode;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::GL::AnimationInputs;

  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/arms_and_feet_apart";
  spec.archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  spec.creature_asset_id = Render::Creature::Pipeline::k_humanoid_sword_asset;

  auto const drawn = [&](MovementAnimationState feet, void (*does)(AnimationInputs&)) {
    Render::GL::HumanoidAnimationContext anim{};
    anim.inputs.movement_state = feet;
    anim.inputs.visual_movement.facing_independent_of_travel = true;
    bool const goes = Render::Creature::is_moving_animation(feet);
    anim.gait.locomotion_presence = goes ? 1.0F : 0.0F;
    anim.gait.run_presence = Render::Creature::is_running_animation(feet) ? 1.0F : 0.0F;
    anim.gait.cycle_phase = 0.21F;
    does(anim.inputs);
    return resolve_humanoid_animation_selection(spec, anim, 29U);
  };
  auto const guards = [](AnimationInputs& in) {
    in.is_guarding = true;
    in.guard_pose_progress = 1.0F;
  };
  auto const is_struck = [](AnimationInputs& in) {
    in.is_hit_reacting = true;
    in.hit_reaction_kind = Engine::Core::HitReactionKind::Flinch;
    in.hit_reaction_progress = 0.3F;
    in.hit_reaction_intensity = 1.0F;
  };
  auto const dodges = [](AnimationInputs& in) {
    in.is_hit_reacting = true;
    in.hit_reaction_kind = Engine::Core::HitReactionKind::Evade;
    in.hit_reaction_progress = 0.3F;
    in.hit_reaction_intensity = 1.0F;
  };
  auto const is_ready = [](AnimationInputs& in) {
    in.in_direct_fight = true;
  };

  auto const walk = MovementAnimationState::Walk;
  auto const idle = drawn(MovementAnimationState::Idle, [](AnimationInputs&) {});
  for (auto const does : {+guards, +is_struck, +is_ready}) {
    auto const standing = drawn(MovementAnimationState::Idle, does);
    auto const walking = drawn(walk, does);
    EXPECT_NE(standing.clip_id, idle.clip_id);
    EXPECT_EQ(walking.clip_id, standing.clip_id);
    EXPECT_FLOAT_EQ(walking.phase, standing.phase);
    ASSERT_TRUE(walking.upper_body_overlay.active());
    EXPECT_EQ(walking.upper_body_overlay.mode, PlaybackLayerMode::LegsOverlay);
    EXPECT_FLOAT_EQ(walking.upper_body_overlay.phase, 0.21F);
  }
  auto const stepping_aside = drawn(walk, dodges);
  EXPECT_NE(stepping_aside.upper_body_overlay.mode, PlaybackLayerMode::LegsOverlay)
      << "a dodge takes the legs along";
  EXPECT_EQ(drawn(MovementAnimationState::Run, is_ready).clip_id,
            drawn(MovementAnimationState::Run, [](AnimationInputs&) {}).clip_id)
      << "a man who runs swings his arms";
}

// The saddle has his hips and his legs. What he does with the rest is what he would do
// on his feet, and only his hands' rest is another one: they hold the reins.
TEST(HumanoidPrepare, InTheSaddleTheArmsDoWhatTheyDoOnFoot) {
  using Render::Creature::PlaybackLayerMode;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::GL::AnimationInputs;

  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/arms_and_saddle_apart";
  spec.archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  spec.creature_asset_id = Render::Creature::Pipeline::k_humanoid_sword_asset;

  auto const drawn = [&](bool astride, float gallop, void (*does)(AnimationInputs&)) {
    Render::GL::HumanoidAnimationContext anim{};
    anim.inputs.astride = astride;
    anim.inputs.off_his_feet = astride;
    anim.inputs.visual_movement.facing_independent_of_travel = true;
    anim.gait.run_presence = gallop;
    anim.gait.cycle_phase = 0.21F;
    does(anim.inputs);
    return resolve_humanoid_animation_selection(spec, anim, 29U);
  };
  auto const rests = [](AnimationInputs&) {
  };
  auto const guards = [](AnimationInputs& in) {
    in.is_guarding = true;
    in.guard_pose_progress = 1.0F;
  };
  auto const is_struck = [](AnimationInputs& in) {
    in.is_hit_reacting = true;
    in.hit_reaction_kind = Engine::Core::HitReactionKind::Flinch;
    in.hit_reaction_progress = 0.3F;
    in.hit_reaction_intensity = 1.0F;
  };

  for (auto const does : {+rests, +guards, +is_struck}) {
    for (float const gallop : {0.0F, 1.0F}) {
      auto const legs = drawn(true, gallop, does).upper_body_overlay;
      ASSERT_TRUE(legs.active());
      EXPECT_EQ(legs.mode, PlaybackLayerMode::SeatOverlay);
      EXPECT_EQ(legs.clip_id, Animation::k_humanoid_astride_idle_clip);
      EXPECT_FLOAT_EQ(legs.weight, 1.0F);
    }
  }
  for (auto const does : {+guards, +is_struck}) {
    EXPECT_EQ(drawn(true, 0.0F, does).clip_id, drawn(false, 0.0F, does).clip_id);
    EXPECT_EQ(drawn(true, 1.0F, does).clip_id, drawn(false, 0.0F, does).clip_id)
        << "a gallop does not take the shield out of his hand";
  }
  auto const easy = drawn(true, 0.0F, rests);
  EXPECT_EQ(easy.clip_id, Animation::k_humanoid_astride_idle_clip);
  EXPECT_FLOAT_EQ(easy.full_body_blend.weight, 0.0F);
  auto const hard = drawn(true, 1.0F, rests);
  EXPECT_EQ(hard.clip_id, Animation::k_humanoid_astride_idle_clip)
      << "the pace changes the blend and not the clip, so nothing starts anew";
  EXPECT_EQ(hard.full_body_blend.clip_id, Animation::k_humanoid_astride_gallop_clip);
  EXPECT_FLOAT_EQ(hard.full_body_blend.weight, 1.0F);
  EXPECT_FLOAT_EQ(hard.full_body_blend.phase, 0.21F) << "he goes with the stride";
}

TEST(HumanoidPrepare, BothDefensiveDoctrinesUseBakedUpperBodyPosesWhileWalking) {
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::PlaybackLayerMode;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/defensive_layout_overlay";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  auto overlay_clip_for = [&](Render::GL::ShieldFormationPose pose, float amount) {
    Render::GL::HumanoidAnimationContext anim{};
    anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
    anim.inputs.is_guarding = true;
    anim.inputs.guard_pose_progress = 1.0F;
    anim.inputs.defensive_layout_amount = amount;
    anim.inputs.shield_formation_pose = pose;
    anim.gait.cycle_phase = 0.35F;
    auto const selection = resolve_humanoid_animation_selection(spec, anim, 29U);
    EXPECT_TRUE(selection.upper_body_overlay.active());
    EXPECT_EQ(selection.upper_body_overlay.mode, PlaybackLayerMode::UpperBodyOverlay);
    EXPECT_NEAR(selection.upper_body_overlay.weight, amount, 1.e-5F);
    return selection.upper_body_overlay.clip_id;
  };

  using Pose = Render::GL::ShieldFormationPose;
  for (float amount : {0.01F, 0.49F, 0.50F, 0.51F, 0.9F, 1.0F}) {
    EXPECT_EQ(overlay_clip_for(Pose::RomanTop, amount),
              Animation::k_humanoid_testudo_top_clip);
    EXPECT_EQ(overlay_clip_for(Pose::CarthageFront, amount),
              Animation::k_humanoid_carthage_shield_wall_front_clip);
    EXPECT_EQ(overlay_clip_for(Pose::CarthageLeft, amount),
              Animation::k_humanoid_carthage_shield_wall_left_clip);
  }
}

TEST(HumanoidPrepare, ShieldGuardEasesInAndOutWhileStandingAndStepping) {
  using namespace Render::Creature;
  using namespace Render::Creature::Pipeline;
  UnitVisualSpec spec{};
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;
  spec.creature_asset_id = k_humanoid_sword_asset;
  for (bool lowering : {false, true}) {
    Render::GL::HumanoidAnimationContext anim{};
    anim.inputs.is_guarding = !lowering;
    anim.inputs.is_exiting_guard = lowering;
    anim.inputs.guard_pose_progress = 0.5F;
    auto const standing = resolve_humanoid_animation_selection(spec, anim, 29U);
    EXPECT_TRUE(standing.full_body_blend.active());
    EXPECT_EQ(standing.full_body_blend.clip_id, Animation::k_humanoid_hold_clip);
    EXPECT_NEAR(standing.full_body_blend.weight, 0.5F, 1.e-5F);
    anim.inputs.movement_state = MovementAnimationState::Walk;
    anim.gait.locomotion_presence = 1.0F;
    anim.gait.state = Render::GL::HumanoidMotionState::Walk;
    anim.inputs.visual_movement.measured_from_ground = true;
    auto const walking = resolve_humanoid_animation_selection(spec, anim, 29U);
    EXPECT_TRUE(walking.upper_body_overlay.active());
    EXPECT_EQ(walking.upper_body_overlay.mode, PlaybackLayerMode::ArmsOverlay);
    EXPECT_EQ(walking.upper_body_overlay.clip_id, Animation::k_humanoid_hold_clip);
    EXPECT_NEAR(walking.upper_body_overlay.weight, 0.5F, 1.e-5F);
  }
}

TEST(HumanoidPrepare, AManStruckUnderHisShieldStaysInTheShell) {
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/defensive_layout_hit";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_guarding = true;
  anim.inputs.guard_pose_progress = 1.0F;
  anim.inputs.defensive_layout_amount = 1.0F;
  anim.inputs.shield_formation_pose = Render::GL::ShieldFormationPose::RomanTop;
  auto const steady = resolve_humanoid_animation_selection(spec, anim, 29U);
  ASSERT_TRUE(steady.clip_id.has_value());
  EXPECT_EQ(*steady.clip_id, Animation::k_humanoid_testudo_top_clip);
  EXPECT_FALSE(steady.upper_body_overlay.active());
  EXPECT_FALSE(steady.full_body_blend.active());

  anim.inputs.is_hit_reacting = true;
  anim.inputs.hit_reaction_intensity = 0.8F;
  anim.inputs.hit_reaction_progress = 0.3F;
  auto const struck = resolve_humanoid_animation_selection(spec, anim, 29U);
  ASSERT_TRUE(struck.clip_id.has_value());
  EXPECT_EQ(*struck.clip_id, Animation::k_humanoid_testudo_top_clip)
      << "an arrow on the roof used to drop the man to his standing idle for the "
         "length of the flinch, so men kept popping up out of the testudo";
  EXPECT_FALSE(struck.upper_body_overlay.active());
  EXPECT_FALSE(struck.full_body_blend.active());
}

TEST(HumanoidPrepare, AHalfRaisedShellBlendsTowardItsPoseInsteadOfSnapping) {
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::PlaybackLayerMode;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/defensive_layout_rise";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  auto const standing_at = [&](float amount) {
    Render::GL::HumanoidAnimationContext anim{};
    anim.inputs.is_guarding = true;
    anim.inputs.guard_pose_progress = 1.0F;
    anim.inputs.defensive_layout_amount = amount;
    anim.inputs.shield_formation_pose = Render::GL::ShieldFormationPose::RomanTop;
    return resolve_humanoid_animation_selection(spec, anim, 29U);
  };

  auto const rising = standing_at(0.4F);
  ASSERT_TRUE(rising.clip_id.has_value());
  EXPECT_NE(*rising.clip_id, Animation::k_humanoid_testudo_top_clip)
      << "he still stands in his guard underneath";
  ASSERT_TRUE(rising.full_body_blend.active());
  EXPECT_EQ(rising.full_body_blend.mode, PlaybackLayerMode::FullBodyBlend);
  ASSERT_TRUE(rising.full_body_blend.clip_id.has_value());
  EXPECT_EQ(*rising.full_body_blend.clip_id, Animation::k_humanoid_testudo_top_clip);
  EXPECT_NEAR(rising.full_body_blend.weight, 0.4F, 1.0e-5F)
      << "the shell pose arrives with the amount, so ranks can go up in turn";

  auto const formed = standing_at(1.0F);
  ASSERT_TRUE(formed.clip_id.has_value());
  EXPECT_EQ(*formed.clip_id, Animation::k_humanoid_testudo_top_clip);
  EXPECT_FALSE(formed.full_body_blend.active());

  auto const at_ease = standing_at(0.0F);
  EXPECT_FALSE(at_ease.full_body_blend.active())
      << "no shell, no shell pose: a guard without one is only a guard";
}

TEST(HumanoidPrepare, HeldSpearCombatPlaysTheKneelingThrustClip) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CombatVisualTransactionPhase;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/held_spear_overlay";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_in_hold_mode = true;
  anim.inputs.hold_entry_progress = 1.0F;
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Spear;
  anim.inputs.combat_visual.authoritative = true;
  anim.inputs.combat_visual.active = true;
  anim.inputs.combat_visual.is_melee = true;
  anim.inputs.combat_visual.phase = CombatVisualTransactionPhase::Strike;
  anim.inputs.combat_visual.phase_progress = 0.5F;
  anim.inputs.combat_visual.attack_family = Animation::CombatAttackFamily::Spear;
  anim.attack_phase = 0.44F;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 41U);

  EXPECT_EQ(selection.state, AnimationStateId::AttackMelee);
  ASSERT_TRUE(selection.clip_id.has_value());
  EXPECT_EQ(*selection.clip_id, Animation::k_humanoid_hold_spear_attack_clip);
  EXPECT_FLOAT_EQ(selection.phase, 0.44F);

  // In a melee the thrust plays over the kneel, legs included.
  anim.inputs.is_in_melee_lock = true;
  auto const locked = resolve_humanoid_animation_selection(spec, anim, 41U);
  EXPECT_EQ(locked.state, AnimationStateId::Hold);
  ASSERT_TRUE(locked.upper_body_overlay.active());
  EXPECT_EQ(locked.upper_body_overlay.mode,
            Render::Creature::PlaybackLayerMode::UpperBodyAndLegsOverlay);
}

TEST(HumanoidPrepare, KneelingSoldierRisesAndSinksOverHisStride) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/held_step";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_in_hold_mode = true;
  anim.inputs.hold_entry_progress = 1.0F;
  anim.inputs.visual_movement.measured_from_ground = true;
  anim.gait.locomotion_presence = 0.2F;

  auto const kneeling = resolve_humanoid_animation_selection(spec, anim, 41U);
  EXPECT_EQ(kneeling.state, AnimationStateId::Hold);
  EXPECT_EQ(kneeling.full_body_blend.state, AnimationStateId::Walk);
  EXPECT_FLOAT_EQ(kneeling.full_body_blend.weight, 0.2F);

  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  auto const stepping = resolve_humanoid_animation_selection(spec, anim, 41U);
  EXPECT_EQ(stepping.state, AnimationStateId::Walk);
  EXPECT_EQ(stepping.full_body_blend.state, AnimationStateId::Hold);
  EXPECT_FLOAT_EQ(stepping.full_body_blend.weight, 0.8F);

  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Idle;
  anim.gait.locomotion_presence = 0.0F;
  EXPECT_FALSE(
      resolve_humanoid_animation_selection(spec, anim, 41U).full_body_blend.active());
}

TEST(HumanoidPrepare, HeldBowCombatPlaysTheKneelingDrawClip) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CombatVisualTransactionPhase;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/held_bow_overlay";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_in_hold_mode = true;
  anim.inputs.hold_entry_progress = 1.0F;
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = false;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Bow;
  anim.inputs.combat_visual.authoritative = true;
  anim.inputs.combat_visual.active = true;
  anim.inputs.combat_visual.is_melee = false;
  anim.inputs.combat_visual.phase = CombatVisualTransactionPhase::Strike;
  anim.inputs.combat_visual.phase_progress = 0.5F;
  anim.inputs.combat_visual.attack_family = Animation::CombatAttackFamily::Bow;
  anim.attack_phase = 0.52F;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 43U);

  EXPECT_EQ(selection.state, AnimationStateId::AttackRanged);
  ASSERT_TRUE(selection.clip_id.has_value());
  EXPECT_EQ(*selection.clip_id, Animation::k_humanoid_hold_bow_attack_clip);
  EXPECT_FLOAT_EQ(selection.phase, 0.52F);
  EXPECT_FALSE(selection.upper_body_overlay.active());
}

TEST(HumanoidPrepare, StationaryFormationMeleeStepsInsideTheAttackPose) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CombatVisualTransactionPhase;
  using Render::Creature::PlaybackLayerMode;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/rooted_formation_melee";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Idle;
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.is_in_melee_lock = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Spear;
  anim.inputs.combat_visual.authoritative = true;
  anim.inputs.combat_visual.active = true;
  anim.inputs.combat_visual.prioritize_action_over_locomotion = true;
  anim.inputs.combat_visual.is_melee = true;
  anim.inputs.combat_visual.phase = CombatVisualTransactionPhase::Strike;
  anim.inputs.combat_visual.phase_progress = 0.5F;
  anim.inputs.combat_visual.attack_family = Animation::CombatAttackFamily::Spear;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 41U);

  EXPECT_EQ(selection.state, AnimationStateId::Idle);
  EXPECT_FALSE(selection.full_body_blend.active());
  ASSERT_TRUE(selection.upper_body_overlay.active());
  EXPECT_EQ(selection.upper_body_overlay.mode,
            PlaybackLayerMode::UpperBodyAndLegsOverlay);
  EXPECT_EQ(selection.upper_body_overlay.state, AnimationStateId::AttackSpear);
  EXPECT_GT(selection.upper_body_overlay.weight, 0.7F);
}

TEST(HumanoidPrepare, AStrikingSoldierWhoIsShovedWalksUnderHisSwing) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CombatVisualTransactionPhase;
  using Render::Creature::PlaybackLayerMode;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/stepping_formation_melee";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  anim.inputs.visual_movement.measured_from_ground = true;
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.is_in_melee_lock = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Spear;
  anim.inputs.combat_visual.authoritative = true;
  anim.inputs.combat_visual.active = true;
  anim.inputs.combat_visual.prioritize_action_over_locomotion = true;
  anim.inputs.combat_visual.is_melee = true;
  anim.inputs.combat_visual.attack_family = Animation::CombatAttackFamily::Spear;
  anim.gait.locomotion_presence = 0.3F;

  for (auto const phase :
       {CombatVisualTransactionPhase::Strike, CombatVisualTransactionPhase::Recover}) {
    anim.inputs.combat_visual.phase = phase;
    anim.inputs.combat_visual.phase_progress = 0.5F;
    auto const selection = resolve_humanoid_animation_selection(spec, anim, 41U);

    EXPECT_EQ(selection.state, AnimationStateId::Walk)
        << "the legs follow the ground whatever the arms are doing";
    ASSERT_TRUE(selection.upper_body_overlay.active());
    EXPECT_EQ(selection.upper_body_overlay.mode, PlaybackLayerMode::UpperBodyOverlay);
    EXPECT_EQ(selection.upper_body_overlay.state, AnimationStateId::AttackSpear);
    ASSERT_TRUE(selection.full_body_blend.active())
        << "a shuffle is a short stride: the walk is blended with the stance";
    EXPECT_NEAR(selection.full_body_blend.weight, 0.7F, 0.01F);
    EXPECT_EQ(selection.full_body_blend.clip_id,
              Animation::k_humanoid_combat_ready_clip);
  }
}

TEST(HumanoidPrepare, AReadySoldierWhoIsShovedStepsWithHisWeaponUp) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::PlaybackLayerMode;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/stepping_formation_ready";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  anim.inputs.visual_movement.measured_from_ground = true;
  anim.inputs.is_melee = true;
  anim.inputs.is_in_melee_lock = true;
  anim.gait.locomotion_presence = 1.0F;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 41U);
  EXPECT_EQ(selection.state, AnimationStateId::Walk);
  ASSERT_TRUE(selection.upper_body_overlay.active());
  // Arms only: the spine and chest keep the walk's counter-rotation of the pelvis.
  EXPECT_EQ(selection.upper_body_overlay.mode, PlaybackLayerMode::ArmsOverlay);
  EXPECT_EQ(selection.upper_body_overlay.clip_id,
            Animation::k_humanoid_combat_ready_clip);

  anim.inputs.is_guarding = true;
  anim.inputs.guard_pose_progress = 1.0F;
  auto const guard = resolve_humanoid_animation_selection(spec, anim, 41U);
  EXPECT_EQ(guard.state, AnimationStateId::Walk);
  ASSERT_TRUE(guard.upper_body_overlay.active());
  EXPECT_EQ(guard.upper_body_overlay.mode, PlaybackLayerMode::ArmsOverlay);
  EXPECT_EQ(guard.upper_body_overlay.state, AnimationStateId::Hold);
  EXPECT_EQ(guard.upper_body_overlay.clip_id, Animation::k_humanoid_hold_clip);
  anim.inputs.is_commander = true;
  EXPECT_EQ(
      resolve_humanoid_animation_selection(spec, anim, 41U).upper_body_overlay.clip_id,
      Animation::k_humanoid_guard_clip)
      << "one man alone covers himself with his whole body";
  anim.inputs.is_commander = false;
  anim.inputs.is_guarding = false;
  anim.inputs.guard_pose_progress = 0.0F;

  anim.inputs.visual_movement.measured_from_ground = false;
  auto const unmeasured = resolve_humanoid_animation_selection(spec, anim, 41U);
  EXPECT_FALSE(unmeasured.upper_body_overlay.active())
      << "only a measured step is trusted inside a melee lock";
}

TEST(HumanoidPrepare, AmbientIdleContextSelectsCorrectIdleClipVariant) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::Pipeline::humanoid_bpat_playback_for_anim;
  using Render::GL::AmbientIdleType;

  auto const archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  Render::GL::HumanoidAnimationContext idle_no_ambient{};
  idle_no_ambient.ambient_idle_type = AmbientIdleType::None;
  auto const no_ambient = humanoid_bpat_playback_for_anim(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, idle_no_ambient);
  ASSERT_TRUE(no_ambient.has_value());
  EXPECT_EQ(no_ambient->clip_id, Render::Creature::k_humanoid_idle_clip);

  Render::GL::HumanoidAnimationContext idle_squat{};
  idle_squat.ambient_idle_type = AmbientIdleType::SitDown;
  idle_squat.ambient_idle_phase = 0.5F;
  auto const squat = humanoid_bpat_playback_for_anim(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, idle_squat);
  ASSERT_TRUE(squat.has_value());
  EXPECT_EQ(squat->clip_id, Render::Creature::k_humanoid_idle_squat_clip);

  Render::GL::HumanoidAnimationContext idle_jump{};
  idle_jump.ambient_idle_type = AmbientIdleType::Jump;
  idle_jump.ambient_idle_phase = 0.5F;
  auto const jump = humanoid_bpat_playback_for_anim(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, idle_jump);
  ASSERT_TRUE(jump.has_value());
  EXPECT_EQ(jump->clip_id, Render::Creature::k_humanoid_idle_jump_clip);

  Render::GL::HumanoidAnimationContext idle_weapon{};
  idle_weapon.ambient_idle_type = AmbientIdleType::RaiseWeapon;
  idle_weapon.ambient_idle_phase = 0.5F;
  auto const weapon = humanoid_bpat_playback_for_anim(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, idle_weapon);
  ASSERT_TRUE(weapon.has_value());
  EXPECT_EQ(weapon->clip_id, Render::Creature::k_humanoid_idle_weapon_clip);

  Render::GL::HumanoidAnimationContext idle_weave{};
  idle_weave.ambient_idle_type = AmbientIdleType::ShiftWeight;
  idle_weave.ambient_idle_phase = 0.5F;
  auto const weave = humanoid_bpat_playback_for_anim(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, idle_weave);
  ASSERT_TRUE(weave.has_value());
  EXPECT_EQ(weave->clip_id, Render::Creature::k_humanoid_idle_weave_clip);
}

TEST(HumanoidPrepare, SwordAttackRecoveryStaysOnOutgoingClipBeforeIdle) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(42);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  auto* persistent =
      entity.add_component<Render::Creature::HumanoidAnimationStateComponent>();
  ASSERT_NE(persistent, nullptr);
  ctx.entity = &entity;

  Render::GL::AnimationInputs attack_anim{};
  attack_anim.time = 2.5F;
  attack_anim.is_attacking = true;
  attack_anim.is_melee = true;
  attack_anim.attack_family = Engine::Core::CombatAttackFamily::Sword;
  attack_anim.combat_phase = Render::GL::CombatAnimPhase::Recover;
  attack_anim.combat_phase_progress = 0.35F;

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, attack_anim, test_runtime(0U), prep);

  auto const& attack_requests = prep.bodies.requests();
  ASSERT_EQ(attack_requests.size(), 1U);
  EXPECT_EQ(attack_requests.front().state,
            Render::Creature::AnimationStateId::AttackSword);
  float const attack_phase = attack_requests.front().phase;

  Render::GL::AnimationInputs recover_anim = attack_anim;
  recover_anim.time += 0.06F;
  recover_anim.is_attacking = false;
  recover_anim.combat_phase = Render::GL::CombatAnimPhase::Idle;
  recover_anim.combat_phase_progress = 0.0F;

  prep.clear();
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, recover_anim, test_runtime(1U), prep);

  auto const& recover_requests = prep.bodies.requests();
  ASSERT_EQ(recover_requests.size(), 1U);
  EXPECT_EQ(recover_requests.front().state,
            Render::Creature::AnimationStateId::AttackSword);
  EXPECT_GT(recover_requests.front().phase, attack_phase);

  Render::GL::AnimationInputs idle_anim = recover_anim;
  idle_anim.time += 0.28F;

  prep.clear();
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, idle_anim, test_runtime(2U), prep);

  auto const& idle_requests = prep.bodies.requests();
  ASSERT_EQ(idle_requests.size(), 1U);
  EXPECT_EQ(idle_requests.front().state,
            Render::Creature::AnimationStateId::AttackSword);
  EXPECT_TRUE(persistent->combat_visual.active);

  Render::GL::AnimationInputs settled_anim = idle_anim;
  settled_anim.time += 0.20F;

  prep.clear();
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, settled_anim, test_runtime(3U), prep);

  auto const& settled_requests = prep.bodies.requests();
  ASSERT_EQ(settled_requests.size(), 1U);
  EXPECT_EQ(settled_requests.front().state, Render::Creature::AnimationStateId::Idle);
}

TEST(HumanoidPrepare, WadingArmsFollowTheStrideInsteadOfWallClockTime) {
  using namespace Render::Creature::Pipeline;
  UnitVisualSpec spec{};
  spec.kind = CreatureKind::Humanoid;
  spec.archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_wading = true;
  anim.inputs.wade_amount = 0.75F;
  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  anim.gait.state = Render::GL::HumanoidMotionState::Walk;
  anim.gait.locomotion_presence = 1.0F;
  anim.gait.cycle_phase = 0.37F;
  anim.inputs.time = 30.0F;
  const auto first = resolve_humanoid_animation_selection(spec, anim, 1U);
  ASSERT_EQ(first.upper_body_overlay.clip_id, Animation::k_humanoid_wade_clip);
  EXPECT_FLOAT_EQ(first.upper_body_overlay.phase, anim.gait.cycle_phase);
  anim.inputs.time = 90.0F;
  const auto later = resolve_humanoid_animation_selection(spec, anim, 1U);
  EXPECT_FLOAT_EQ(later.upper_body_overlay.phase, first.upper_body_overlay.phase);
}

TEST(HumanoidPrepare, WadingCannotReplaceGuardOrScriptedJumpPoses) {
  using namespace Render::Creature::Pipeline;
  UnitVisualSpec spec{};
  spec.kind = CreatureKind::Humanoid;
  spec.archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  for (const bool moving : {false, true}) {
    for (int pose = 0; pose < 3; ++pose) {
      Render::GL::HumanoidAnimationContext anim{};
      if (moving) {
        anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
        anim.gait.state = Render::GL::HumanoidMotionState::Walk;
        anim.gait.locomotion_presence = 1.0F;
      }
      anim.inputs.is_guarding = pose == 0;
      anim.inputs.is_exiting_guard = pose == 1;
      if (pose == 2) {
        anim.ambient_idle_type = Render::GL::AmbientIdleType::Jump;
        anim.ambient_idle_phase = 0.5F;
        anim.ambient_idle_blend = 1.0F;
      }
      const auto dry = resolve_humanoid_animation_selection(spec, anim, 1U);
      anim.inputs.is_wading = true;
      anim.inputs.wade_amount = 1.0F;
      const auto wet = resolve_humanoid_animation_selection(spec, anim, 1U);
      EXPECT_NE(wet.upper_body_overlay.clip_id, Animation::k_humanoid_wade_clip);
      EXPECT_EQ(wet.clip_id, dry.clip_id);
      EXPECT_EQ(wet.upper_body_overlay.clip_id, dry.upper_body_overlay.clip_id);
      EXPECT_EQ(wet.full_body_blend.clip_id, dry.full_body_blend.clip_id);
    }
  }
}

} // namespace
