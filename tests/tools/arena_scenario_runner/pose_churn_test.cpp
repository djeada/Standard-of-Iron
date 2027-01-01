#include <gtest/gtest.h>
#include <vector>

#include "animation/clip_manifest.h"
#include "render/creature/combat_animation_diagnostics.h"
#include "render/creature/humanoid/runtime/instance_state.h"
#include "tests/tools/arena_scenario_runner/runner_support.h"

namespace TestSupport::ArenaRunner {

TEST(CombatAnimationDiagnosticsTest, NormalAttackCadenceIsNotPoseChurn) {
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(1);
  constexpr std::uint32_t entity_id = 900001U;

  auto record = [&](float time,
                    bool attacking,
                    Render::Creature::MovementAnimationState locomotion) {
    Render::Profiling::SoldierAnimationDebugSample sample;
    sample.soldier_index = 0;
    sample.sample_time = time;
    sample.is_attacking = attacking;
    sample.locomotion_state = locomotion;
    diagnostics.record_soldier_sample(entity_id, sample);
  };
  record(0.0F, false, Render::Creature::MovementAnimationState::Idle);
  record(0.10F, false, Render::Creature::MovementAnimationState::Walk);
  record(0.30F, true, Render::Creature::MovementAnimationState::Idle);
  record(0.55F, false, Render::Creature::MovementAnimationState::Idle);
  record(0.80F, true, Render::Creature::MovementAnimationState::Idle);
  record(1.10F, false, Render::Creature::MovementAnimationState::Idle);

  auto const* unit = diagnostics.find_unit(entity_id);
  ASSERT_NE(unit, nullptr);
  ASSERT_FALSE(unit->soldiers.empty());
  EXPECT_GE(unit->soldiers.back().transitions_last_second, 5U);
  EXPECT_FALSE(unit->soldiers.back().churn_flagged);
  diagnostics.set_enabled(false);
}

TEST(CombatAnimationDiagnosticsTest, RenderedGuardIsDistinguishedFromOrdinaryIdle) {
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(1);
  constexpr std::uint32_t entity_id = 900005U;
  Render::Profiling::SoldierAnimationDebugSample sample;
  sample.animation_state = Render::Creature::AnimationStateId::Hold;
  diagnostics.record_soldier_sample(entity_id, sample);
  auto const* unit = diagnostics.find_unit(entity_id);
  ASSERT_NE(unit, nullptr);
  ASSERT_FALSE(unit->soldiers.empty());
  EXPECT_EQ(unit->soldiers.back().visual_state,
            Render::Profiling::SoldierVisualState::Hold);

  sample.sample_time = 0.1F;
  sample.animation_state = Render::Creature::AnimationStateId::Idle;
  diagnostics.record_soldier_sample(entity_id, sample);
  EXPECT_EQ(diagnostics.find_unit(entity_id)->soldiers.back().visual_state,
            Render::Profiling::SoldierVisualState::Idle);
  diagnostics.set_enabled(false);
}

TEST(CombatAnimationDiagnosticsTest, RapidStateReversalsArePoseChurn) {
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(2);
  constexpr std::uint32_t entity_id = 900002U;

  for (int index = 0; index < 6; ++index) {
    Render::Profiling::SoldierAnimationDebugSample sample;
    sample.soldier_index = 0;
    sample.sample_time = static_cast<float>(index) * 0.05F;
    sample.is_attacking = (index % 2) != 0;
    diagnostics.record_soldier_sample(entity_id, sample);
  }

  auto const* unit = diagnostics.find_unit(entity_id);
  ASSERT_NE(unit, nullptr);
  ASSERT_FALSE(unit->soldiers.empty());
  EXPECT_TRUE(unit->soldiers.back().churn_flagged);

  Render::Profiling::SoldierAnimationDebugSample dying;
  dying.soldier_index = 0;
  dying.sample_time = 0.30F;
  dying.animation_state = Render::Creature::AnimationStateId::Die;
  diagnostics.record_soldier_sample(entity_id, dying);
  unit = diagnostics.find_unit(entity_id);
  ASSERT_NE(unit, nullptr);
  EXPECT_FALSE(unit->soldiers.back().churn_flagged);
  diagnostics.set_enabled(false);
}

TEST(CombatAnimationDiagnosticsTest,
     SameTimestampRenderPassesDoNotManufacturePoseChurn) {
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(3);
  constexpr std::uint32_t entity_id = 900004U;

  auto record = [&](float time, bool attacking) {
    Render::Profiling::SoldierAnimationDebugSample sample;
    sample.soldier_index = 0;
    sample.sample_time = time;
    sample.is_attacking = attacking;
    sample.locomotion_state = Render::Creature::MovementAnimationState::Walk;
    diagnostics.record_soldier_sample(entity_id, sample);
  };

  record(0.0F, false);
  record(0.20F, false);
  for (int pass = 0; pass < 8; ++pass) {
    record(0.20F, (pass % 2) == 0);
  }
  record(0.21F, false);

  auto const* unit = diagnostics.find_unit(entity_id);
  ASSERT_NE(unit, nullptr);
  ASSERT_FALSE(unit->soldiers.empty());
  EXPECT_EQ(unit->soldiers.back().transitions_last_second, 0U);
  EXPECT_FALSE(unit->soldiers.back().churn_flagged);
  diagnostics.set_enabled(false);
}

TEST(CombatAnimationDiagnosticsTest, AuthoredHitInterruptsAreTracedButNotPoseChurn) {
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(3);
  constexpr std::uint32_t entity_id = 900003U;

  for (int index = 0; index < 8; ++index) {
    Render::Profiling::SoldierAnimationDebugSample sample;
    sample.soldier_index = 0;
    sample.sample_time = static_cast<float>(index) * 0.08F;
    sample.is_attacking = (index % 2) == 0;
    sample.is_hit_reacting = (index % 2) != 0;
    diagnostics.record_soldier_sample(entity_id, sample);
  }

  auto const* unit = diagnostics.find_unit(entity_id);
  ASSERT_NE(unit, nullptr);
  ASSERT_FALSE(unit->soldiers.empty());
  EXPECT_EQ(unit->soldiers.back().visual_state,
            Render::Profiling::SoldierVisualState::HitReaction);
  EXPECT_FALSE(unit->soldiers.back().churn_flagged);
  diagnostics.set_enabled(false);
}

} // namespace TestSupport::ArenaRunner
