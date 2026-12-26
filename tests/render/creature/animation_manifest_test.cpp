#include <cstdint>
#include <gtest/gtest.h>

#include "animation/clip_manifest.h"
#include "animation/combat_manifest.h"
#include "animation/showcase_pose_manifest.h"

namespace {

using Animation::CombatPhase;
using Animation::CombatTransactionPhase;
using Animation::HumanoidConstructionRole;
using Animation::HumanoidShowcaseMove;
using Animation::StateId;

TEST(AnimationManifest, TheLastFrameBelongsToTheOutgoingSwing) {
  Animation::CombatPersistentState state{};
  state.active = true;
  state.strike_committed = true;
  state.locked_lane = Animation::SoldierCombatLane::LeadStrike;
  state.phase = CombatTransactionPhase::ExitBlend;
  state.exit_policy = Animation::CombatExitPolicy::Retarget;
  state.transaction_id = 12U;
  state.source_target_id = 41U;
  state.attack_phase = 0.995F;

  Animation::CombatRawInputs request{};
  request.sample_time = 0.2F;
  request.attack_requested = true;
  request.attack_target_alive = true;
  request.attack_target_id = 42U;
  auto const result = Animation::resolve_combat_transaction_state(
      state, request, Animation::lane_profile_for_lane(state.locked_lane));
  EXPECT_EQ(result.resolved.transaction_id, 12U);
  EXPECT_EQ(result.resolved.source_target_id, 41U);
  EXPECT_EQ(result.resolved.phase, CombatTransactionPhase::ExitBlend);
  EXPECT_FLOAT_EQ(result.resolved.exit_blend_progress, 1.0F);
  EXPECT_EQ(result.persistent.transaction_id, 13U);
  EXPECT_EQ(result.persistent.source_target_id, 42U);
  EXPECT_TRUE(result.persistent.presentation_driven_followup);
  EXPECT_FALSE(result.persistent.queued_next.pending);
}

TEST(AnimationManifest, PhaseWindowsShareAnInclusiveEndWithTheScrubber) {
  for (bool amplified : {false, true}) {
    for (bool finisher : {false, true}) {
      float previous_end = 0.0F;
      for (auto phase : {CombatPhase::Advance,
                         CombatPhase::WindUp,
                         CombatPhase::Strike,
                         CombatPhase::Impact,
                         CombatPhase::Recover,
                         CombatPhase::Reposition}) {
        auto const window =
            Animation::attack_phase_window(phase, amplified, finisher);
        EXPECT_FLOAT_EQ(window.start, previous_end);
        ASSERT_GT(window.end, window.start);
        auto const scrubbed = Animation::scrubbed_combat_phase_from_attack_phase(
            window.end, amplified, finisher);
        EXPECT_EQ(scrubbed.phase, phase);
        EXPECT_FLOAT_EQ(scrubbed.progress, 1.0F);
        previous_end = window.end;
      }
      EXPECT_FLOAT_EQ(previous_end, 0.995F);
    }
  }
}

TEST(AnimationManifest, EveryConversationLoopClosesOnItsStartingPose) {
  for (std::uint8_t id = 1; id < Animation::k_humanoid_showcase_move_count; ++id) {
    auto const move = static_cast<HumanoidShowcaseMove>(id);
    if (!Animation::humanoid_showcase_move_is_gesture(move) &&
        !Animation::humanoid_showcase_move_is_taunt(move)) {
      continue;
    }
    SCOPED_TRACE(Animation::humanoid_showcase_move_name(move));
    auto const first = Animation::resolve_humanoid_showcase_pose({.move = move});
    auto const last =
        Animation::resolve_humanoid_showcase_pose({.move = move, .phase = 1.0F});
    EXPECT_FLOAT_EQ(first.head.y, last.head.y);
    EXPECT_FLOAT_EQ(first.hand_r.x, last.hand_r.x);
    EXPECT_FLOAT_EQ(first.hand_l.z, last.hand_l.z);
    EXPECT_FLOAT_EQ(first.foot_l.z, last.foot_l.z);
  }
}

TEST(AnimationManifest, WeaponShowcaseTriggersAtContact) {
  for (auto move : {HumanoidShowcaseMove::SpearThrow,
                    HumanoidShowcaseMove::SwordFlourish}) {
    auto const clip =
        Animation::humanoid_showcase_clip(static_cast<std::uint8_t>(move));
    auto const markers = Animation::authored_humanoid_clip_markers(clip);
    EXPECT_GT(markers.contact, 0.0F);
    EXPECT_FLOAT_EQ(Animation::humanoid_showcase_release_phase(move), markers.contact);
  }
  EXPECT_FLOAT_EQ(Animation::humanoid_showcase_release_phase(
                      HumanoidShowcaseMove::SwordFlourish),
                  0.44F);
}

TEST(AnimationManifest, UnknownMovesDoNotPlay) {
  for (auto move : {HumanoidShowcaseMove::None,
                    HumanoidShowcaseMove::Count,
                    static_cast<HumanoidShowcaseMove>(255U)}) {
    EXPECT_FALSE(Animation::resolve_humanoid_showcase_pose({.move = move}).active);
    EXPECT_EQ(Animation::humanoid_showcase_move_name(move), "showcase_none");
    EXPECT_FLOAT_EQ(Animation::humanoid_showcase_move_duration(move), 1.0F);
    EXPECT_FLOAT_EQ(Animation::humanoid_showcase_release_phase(move), -1.0F);
  }
}

TEST(AnimationManifest, AReaperHasADistinctToolButSharesTheChiselSwing) {
  Animation::HumanoidClipVariantInputs inputs{};
  inputs.state = StateId::AttackSword;
  inputs.is_constructing = true;
  inputs.construction_role = HumanoidConstructionRole::Reap;
  inputs.available_variant_count = 3U;
  EXPECT_EQ(Animation::humanoid_construction_variant_for_role(inputs.construction_role),
            4U);
  EXPECT_EQ(Animation::resolve_humanoid_clip_variant(inputs), 2U);
  EXPECT_EQ(Animation::humanoid_construction_role_for_variant_index(4U),
            HumanoidConstructionRole::Hammer);
}

TEST(AnimationManifest, EmptyMeleeVariantTableFallsBackToZero) {
  Animation::HumanoidClipVariantInputs inputs{};
  inputs.state = StateId::AttackMelee;
  inputs.attack_variant = 4U;
  inputs.available_variant_count = 0U;
  EXPECT_EQ(Animation::requested_humanoid_clip_variant(inputs), 0U);
  EXPECT_EQ(Animation::resolve_humanoid_clip_variant(inputs), 0U);
}

} // namespace
