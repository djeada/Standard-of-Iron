#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <unordered_set>
#include <utility>
#include <vector>

#include "animation/ambient_pose_manifest.h"
#include "animation/bpat/bpat_format.h"
#include "animation/clip_manifest.h"
#include "animation/locomotion_manifest.h"
#include "animation/rig/humanoid_proportions.h"
#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/formation/unit_layout.h"
#include "game/session/session_context.h"
#include "game/units/spawn_type.h"
#include "render/creature/animation_inputs.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/humanoid_animation_state.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/pipeline/humanoid_playback.h"
#include "render/creature/humanoid/runtime/formation_instance_layout.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/prepare.h"
#include "render/creature/humanoid/runtime/unit_layout_spacing.h"
#include "render/creature/humanoid_clip_ids.h"
#include "render/creature/pipeline/creature_asset.h"
#include "render/creature/pipeline/preparation_common.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/creature/render_request.h"
#include "render/entity/registry.h"
#include "render/frame/draw_context.h"
#include "render/frame/world_view.h"
#include "tests/render/creature/humanoid_prepare/prepare_test_support.h"

namespace {

using HumanoidTest::CountingSubmitter;
using HumanoidTest::find_archetype_id;
using HumanoidTest::ScopedFlatTerrain;
using HumanoidTest::test_runtime;

TEST(HumanoidPrepare, MultiSoldierCombatFallbackOffsetsAttackPhasePerSoldier) {
  class FixedSpecRenderer final : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::Pipeline::UnitVisualSpec spec)
        : Render::GL::HumanoidRendererBase(std::move(spec)) {}
  };

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  auto const warm_renderer = registry.get("troops/roman/swordsman");
  ASSERT_TRUE(static_cast<bool>(warm_renderer));
  if (warm_renderer) {
    Render::GL::DrawContext warm_ctx{};
    warm_ctx.allow_template_cache = false;
    Engine::Core::StandaloneEntity warm_entity_scratch(996);
    Engine::Core::Entity& warm_entity = warm_entity_scratch.entity();
    auto* warm_unit =
        warm_entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
    ASSERT_NE(warm_unit, nullptr);
    warm_unit->spawn_type = Game::Units::SpawnType::Swordsman;
    warm_unit->nation_id = Game::Systems::NationID::RomanRepublic;
    warm_ctx.entity = &warm_entity;
    CountingSubmitter warm_sink;
    warm_renderer(warm_ctx, warm_sink);
  }

  auto const archetype_id = find_archetype_id("troops/roman/swordsman");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);

  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "troops/roman/swordsman";
  spec.archetype_id = archetype_id;
  spec.creature_asset_id = Render::Creature::Pipeline::k_humanoid_sword_asset;
  FixedSpecRenderer const owner(spec);

  Engine::Core::StandaloneEntity entity_scratch(2);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  unit->render_individuals_per_unit_override = 15;

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;
  ctx.force_humanoid_lod = true;
  ctx.forced_humanoid_lod = Render::Creature::CreatureLOD::Full;
  ctx.animation_time = 0.35F;
  ctx.entity = &entity;

  Render::GL::AnimationInputs anim{};
  anim.time = ctx.animation_time;
  anim.is_attacking = true;
  anim.is_melee = true;
  anim.attack_family = Engine::Core::CombatAttackFamily::Sword;
  anim.attack_variant = 1U;
  anim.attack_offset = 0.20F;
  anim.has_attack_offset = true;

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  ASSERT_GE(prep.bodies.requests().size(), 15U);

  std::vector<float> phases;
  std::unordered_set<Render::Creature::AnimationStateId> states;
  phases.reserve(prep.bodies.requests().size());
  for (const auto& req : prep.bodies.requests()) {
    states.insert(req.state);
    if (req.state == Render::Creature::AnimationStateId::AttackSword) {
      phases.push_back(req.phase);
    }
  }

  EXPECT_EQ(states.size(), 1U);
  EXPECT_EQ(states.count(Render::Creature::AnimationStateId::AttackSword), 1U);

  ASSERT_GE(phases.size(), 2U);
  std::size_t distinct_phase_count = 0U;
  std::vector<float> unique_phases;
  for (float const phase : phases) {
    bool duplicate = false;
    for (float const unique_phase : unique_phases) {
      if (std::abs(phase - unique_phase) <= 1.0e-5F) {
        duplicate = true;
        break;
      }
    }
    if (!duplicate) {
      unique_phases.push_back(phase);
      ++distinct_phase_count;
    }
  }

  EXPECT_GT(distinct_phase_count, 1U);
  EXPECT_TRUE(std::any_of(phases.begin(), phases.end(), [](float phase) {
    return std::abs(phase) > 1.0e-5F;
  }));
  auto const [min_phase, max_phase] = std::minmax_element(phases.begin(), phases.end());
  ASSERT_NE(min_phase, phases.end());
  ASSERT_NE(max_phase, phases.end());
  float const spread = *max_phase - *min_phase;

  EXPECT_GT(spread, 0.20F);
  EXPECT_LT(spread, 0.36F);
}

TEST(HumanoidPrepare, RenderIndividualsOverrideLimitsPreparedSoldiers) {
  ScopedFlatTerrain const terrain(0.0F);

  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Archer;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  unit->render_individuals_per_unit_override = 3;

  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);
  transform->position.x = 0.0F;
  transform->position.y = 0.0F;
  transform->position.z = 0.0F;
  transform->scale.x = 1.0F;
  transform->scale.y = 1.0F;
  transform->scale.z = 1.0F;

  ctx.entity = &entity;

  Render::GL::AnimationInputs const anim{};
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  EXPECT_EQ(prep.bodies.requests().size(), 3U);
}

TEST(HumanoidPrepare, DeriveUnitSeedHonorsOverride) {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.has_seed_override = true;
  ctx.seed_override = 0xDEADBEEFU;
  EXPECT_EQ(Render::Creature::Pipeline::derive_unit_seed(ctx, nullptr), 0xDEADBEEFU);
}

TEST(HumanoidPrepare, DeriveUnitSeedDeterministicWithoutOverride) {
  Render::GL::DrawContext const ctx{};

  EXPECT_EQ(Render::Creature::Pipeline::derive_unit_seed(ctx, nullptr), 0U);
}

TEST(HumanoidPrepare, BuildSoldierLayoutIsDeterministic) {
  Render::Entity::FormationInstanceRequest inputs{};
  inputs.unit_layout = Game::Formation::UnitLayoutLibrary::instance().resolve(
      "rome", "close_order_infantry");
  inputs.idx = 3;
  inputs.row = 1;
  inputs.col = 1;
  inputs.rows = 2;
  inputs.cols = 2;
  inputs.formation_spacing = 1.25F;
  inputs.seed = 0x12345678U;
  inputs.force_single_soldier = false;
  inputs.melee_attack = true;
  inputs.animation_time = 2.5F;

  inputs.soldier_offsets = &Game::Formation::UnitLayoutSystem::instance();

  auto const first = Render::Entity::build_formation_instance(inputs);
  auto const second = Render::Entity::build_formation_instance(inputs);

  EXPECT_FLOAT_EQ(first.offset_x, second.offset_x);
  EXPECT_FLOAT_EQ(first.offset_z, second.offset_z);
  EXPECT_FLOAT_EQ(first.vertical_jitter, second.vertical_jitter);
  EXPECT_FLOAT_EQ(first.yaw_offset, second.yaw_offset);
  EXPECT_FLOAT_EQ(first.individuality.gait_phase_offset,
                  second.individuality.gait_phase_offset);
  EXPECT_EQ(first.inst_seed, second.inst_seed);
}

TEST(HumanoidPrepare, BuildSoldierLayoutLeavesSingleSoldierUnjittered) {
  Render::Entity::FormationInstanceRequest inputs{};
  inputs.unit_layout = Game::Formation::UnitLayoutLibrary::instance().resolve(
      "rome", "close_order_infantry");
  inputs.idx = 0;
  inputs.row = 0;
  inputs.col = 0;
  inputs.rows = 1;
  inputs.cols = 1;
  inputs.formation_spacing = 1.0F;
  inputs.seed = 0xCAFEBABEU;
  inputs.force_single_soldier = true;
  inputs.melee_attack = false;
  inputs.animation_time = 0.0F;

  auto const layout = Render::Entity::build_formation_instance(inputs);

  EXPECT_FLOAT_EQ(layout.offset_x, 0.0F);
  EXPECT_FLOAT_EQ(layout.offset_z, 0.0F);
  EXPECT_FLOAT_EQ(layout.vertical_jitter, 0.0F);
  EXPECT_FLOAT_EQ(layout.yaw_offset, 0.0F);
  EXPECT_FLOAT_EQ(layout.individuality.gait_phase_offset, 0.0F);
  EXPECT_EQ(layout.inst_seed, inputs.seed);
}

TEST(HumanoidPrepare, CavalryWedgeNarrowsTowardTheFrontRank) {
  auto const layout =
      Game::Formation::UnitLayoutLibrary::instance().resolve("rome", "cavalry_wedge");
  ASSERT_NE(layout, Game::Formation::k_invalid_layout);

  float const spacing = Render::GL::cavalry_formation_spacing(0.95F);
  auto const riders = Game::Formation::UnitLayoutSystem::instance().compute(
      layout, 9, 3, spacing, 0x12345678U);
  ASSERT_EQ(riders.size(), 9U);

  auto rank_extent = [&riders](std::size_t first, std::size_t last) {
    float widest = 0.0F;
    for (std::size_t i = first; i <= last; ++i) {
      widest = std::max(widest, std::abs(riders[i].offset_x));
    }
    return widest;
  };
  auto rank_depth = [&riders](std::size_t first, std::size_t last) {
    float sum = 0.0F;
    for (std::size_t i = first; i <= last; ++i) {
      sum += riders[i].offset_z;
    }
    return sum / static_cast<float>(last - first + 1U);
  };

  EXPECT_GT(rank_depth(0, 0) - rank_depth(1, 3), spacing * 0.5F);
  EXPECT_GT(rank_depth(1, 3) - rank_depth(4, 8), spacing * 0.5F);
  EXPECT_LT(rank_extent(0, 0), rank_extent(1, 3));
  EXPECT_LT(rank_extent(1, 3), rank_extent(4, 8));
}

TEST(HumanoidPrepare, BuildLocomotionStateIsDeterministicForRun) {
  Render::Humanoid::HumanoidLocomotionInputs inputs{};
  inputs.anim.time = 1.5F;
  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Run;
  inputs.variation.walk_speed_mult = 1.10F;
  inputs.move_speed = 4.8F;
  inputs.locomotion_direction = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.movement_target = QVector3D(3.0F, 0.0F, 8.0F);
  inputs.has_movement_target = true;
  inputs.animation_time = 1.5F;
  inputs.individuality.gait_phase_offset = 0.125F;

  auto const first = Render::Humanoid::build_humanoid_locomotion_state(inputs);
  auto const second = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  EXPECT_EQ(first.gait.state, Render::GL::HumanoidMotionState::Run);
  EXPECT_EQ(first.gait.state, second.gait.state);
  EXPECT_FLOAT_EQ(first.gait.cycle_time, second.gait.cycle_time);
  EXPECT_FLOAT_EQ(first.gait.cycle_phase, second.gait.cycle_phase);
  EXPECT_FLOAT_EQ(first.gait.normalized_speed, second.gait.normalized_speed);
  EXPECT_FLOAT_EQ(first.gait.stride_distance, second.gait.stride_distance);
  EXPECT_EQ(first.has_movement_target, second.has_movement_target);
  EXPECT_GT(first.gait.cycle_time, 0.0F);
  EXPECT_GT(first.gait.stride_distance, 0.0F);
}

TEST(HumanoidPrepare, BuildLocomotionStateUsesAuthoritativeMovementState) {
  Render::Humanoid::HumanoidLocomotionInputs inputs{};
  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  inputs.variation.walk_speed_mult = 1.0F;
  inputs.entity_forward = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.locomotion_direction = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.animation_time = 1.0F;
  inputs.individuality.gait_phase_offset = 0.0F;

  inputs.move_speed = 2.30F;
  auto const walking = Render::Humanoid::build_humanoid_locomotion_state(inputs);
  EXPECT_EQ(walking.gait.state, Render::GL::HumanoidMotionState::Walk);

  inputs.move_speed = 3.30F;
  auto const speed_only = Render::Humanoid::build_humanoid_locomotion_state(inputs);
  EXPECT_EQ(speed_only.gait.state, Render::GL::HumanoidMotionState::Walk);

  inputs.move_speed = 1.20F;
  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Run;
  auto const state_promoted = Render::Humanoid::build_humanoid_locomotion_state(inputs);
  EXPECT_EQ(state_promoted.gait.state, Render::GL::HumanoidMotionState::Run);
}

TEST(HumanoidPrepare, BuildLocomotionStateWalkCadenceTightensAsSpeedRises) {
  Render::Humanoid::HumanoidLocomotionInputs inputs{};
  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  inputs.variation.walk_speed_mult = 1.0F;
  inputs.entity_forward = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.locomotion_direction = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.animation_time = 1.0F;
  inputs.individuality.gait_phase_offset = 0.0F;

  inputs.move_speed = 1.25F;
  auto const slow_walk = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  inputs.move_speed = 2.35F;
  auto const brisk_walk = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  EXPECT_GT(slow_walk.gait.cycle_time, brisk_walk.gait.cycle_time);
  EXPECT_LT(slow_walk.gait.stride_distance, brisk_walk.gait.stride_distance);
}

TEST(HumanoidPrepare, BuildLocomotionStateAnimatesIdlePhaseOverTime) {
  Render::Humanoid::HumanoidLocomotionInputs inputs{};
  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Idle;
  inputs.variation.walk_speed_mult = 1.0F;
  inputs.animation_time = 0.10F;
  inputs.individuality.gait_phase_offset = 0.125F;

  auto const first = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  inputs.animation_time = 0.90F;
  auto const second = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  EXPECT_FLOAT_EQ(first.gait.cycle_time, 1.6F);
  EXPECT_LT(first.gait.cycle_phase, second.gait.cycle_phase);
  EXPECT_NEAR(first.gait.cycle_phase, 0.140625F, 1.0e-6F);
  EXPECT_NEAR(second.gait.cycle_phase, 0.640625F, 1.0e-6F);
  EXPECT_FLOAT_EQ(first.gait.stride_distance, 0.0F);
  EXPECT_FLOAT_EQ(second.gait.stride_distance, 0.0F);
}

TEST(HumanoidPrepare, BuildLocomotionStateKeepsAdvancingPhaseDuringCadenceChanges) {
  auto wrapped_forward_delta = [](float start, float end) {
    float delta = end - start;
    if (delta < 0.0F) {
      delta += 1.0F;
    }
    return delta;
  };

  Render::Creature::HumanoidAnimationStateComponent persistent{};
  Render::Humanoid::HumanoidLocomotionInputs inputs{};
  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  inputs.variation.walk_speed_mult = 1.0F;
  inputs.entity_forward = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.locomotion_direction = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.individuality.gait_phase_offset = 0.125F;
  inputs.persistent_state = &persistent;
  inputs.allow_persistent_update = true;
  inputs.animation_time = 1.00F;
  inputs.move_speed = 1.25F;

  auto const first = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  inputs.animation_time += 1.0F / 60.0F;
  inputs.move_speed = 2.35F;
  auto const second = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  EXPECT_GT(wrapped_forward_delta(first.gait.cycle_phase, second.gait.cycle_phase),
            0.01F);
  EXPECT_LT(second.gait.cycle_time, first.gait.cycle_time);
}

TEST(HumanoidPrepare, BuildLocomotionStatePreservesPhaseAcrossWalkRunTransition) {
  auto wrapped_phase_delta = [](float a, float b) {
    float const direct = std::abs(a - b);
    return std::min(direct, 1.0F - direct);
  };

  Render::Creature::HumanoidAnimationStateComponent persistent{};
  Render::Humanoid::HumanoidLocomotionInputs inputs{};
  inputs.variation.walk_speed_mult = 1.0F;
  inputs.entity_forward = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.locomotion_direction = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.individuality.gait_phase_offset = 0.125F;
  inputs.persistent_state = &persistent;
  inputs.allow_persistent_update = true;

  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  inputs.animation_time = 1.50F;
  inputs.move_speed = 2.30F;
  auto const walking = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Run;
  inputs.animation_time += 1.0F / 60.0F;
  inputs.move_speed = 5.10F;
  auto const running = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  EXPECT_EQ(walking.gait.state, Render::GL::HumanoidMotionState::Walk);
  EXPECT_EQ(running.gait.state, Render::GL::HumanoidMotionState::Run);
  EXPECT_LT(wrapped_phase_delta(walking.gait.cycle_phase, running.gait.cycle_phase),
            0.08F);
  EXPECT_GT(running.gait.run_blend, 0.0F);
}

TEST(HumanoidPrepare, BuildLocomotionStateSkipsPersistentWritesWhenUpdatesDisabled) {
  Render::Creature::HumanoidAnimationStateComponent persistent{};
  Render::Humanoid::HumanoidLocomotionInputs inputs{};
  inputs.variation.walk_speed_mult = 1.0F;
  inputs.entity_forward = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.locomotion_direction = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.individuality.gait_phase_offset = 0.125F;
  inputs.persistent_state = &persistent;
  inputs.allow_persistent_update = true;
  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  inputs.animation_time = 0.75F;
  inputs.move_speed = 2.30F;
  auto const seeded = Render::Humanoid::build_humanoid_locomotion_state(inputs);
  ASSERT_EQ(seeded.gait.state, Render::GL::HumanoidMotionState::Walk);

  auto const snapshot = persistent;

  inputs.allow_persistent_update = false;
  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Run;
  inputs.animation_time += 1.0F / 60.0F;
  inputs.move_speed = 5.10F;
  auto const preview = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  EXPECT_FLOAT_EQ(persistent.locomotion.phase, snapshot.locomotion.phase);
  EXPECT_FLOAT_EQ(persistent.locomotion.filtered_speed,
                  snapshot.locomotion.filtered_speed);
  EXPECT_FLOAT_EQ(persistent.locomotion.run_blend, snapshot.locomotion.run_blend);
  EXPECT_EQ(persistent.locomotion.state, snapshot.locomotion.state);
  EXPECT_GT(preview.gait.run_blend, snapshot.locomotion.run_blend);
}

TEST(HumanoidPrepare, LocomotionBlendSoftensEarlyStrideAmplitude) {
  Render::GL::VariationParams const variation =
      Render::GL::VariationParams::from_seed(12345U);

  Render::GL::HumanoidGaitDescriptor eased{};
  eased.state = Render::GL::HumanoidMotionState::Walk;
  eased.normalized_speed = 1.0F;
  eased.cycle_time = 0.92F / std::max(0.1F, variation.walk_speed_mult);
  eased.cycle_phase = 0.25F;
  eased.locomotion_blend = 0.20F;

  auto full = eased;
  full.locomotion_blend = 1.0F;

  Render::GL::HumanoidPose eased_pose{};
  Render::GL::HumanoidPose full_pose{};
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      12345U, 0.25F, eased, variation, eased_pose);
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      12345U, 0.25F, full, variation, full_pose);

  float const eased_stride = std::abs(eased_pose.foot_l.z() - eased_pose.foot_r.z());
  float const full_stride = std::abs(full_pose.foot_l.z() - full_pose.foot_r.z());
  EXPECT_GT(full_stride, eased_stride + 0.015F);
}

TEST(HumanoidPrepare, WalkPoseTransfersMoreWeightThanRun) {
  Render::GL::VariationParams const variation =
      Render::GL::VariationParams::from_seed(4242U);

  Render::GL::HumanoidGaitDescriptor walk{};
  walk.state = Render::GL::HumanoidMotionState::Walk;
  walk.normalized_speed = 1.0F;
  walk.cycle_time = 0.90F / std::max(0.1F, variation.walk_speed_mult);
  walk.cycle_phase = 0.12F;
  walk.locomotion_blend = 1.0F;
  walk.stride_distance = 2.35F * walk.cycle_time;

  auto run = walk;
  run.state = Render::GL::HumanoidMotionState::Run;
  run.run_blend = 1.0F;
  run.cycle_time = 0.52F / std::max(0.1F, variation.walk_speed_mult);
  run.stride_distance = 5.10F * run.cycle_time;

  Render::GL::HumanoidPose walk_pose{};
  Render::GL::HumanoidPose run_pose{};
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      4242U, 0.12F, walk, variation, walk_pose);
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      4242U, 0.12F, run, variation, run_pose);

  EXPECT_GT(std::abs(walk_pose.pelvis_pos.x()),
            std::abs(run_pose.pelvis_pos.x()) + 0.004F);
}

TEST(HumanoidPrepare, TurnSignalIntroducesUpperBodyTwistDuringLocomotion) {
  Render::GL::VariationParams const variation =
      Render::GL::VariationParams::from_seed(777U);

  Render::GL::HumanoidGaitDescriptor neutral{};
  neutral.state = Render::GL::HumanoidMotionState::Walk;
  neutral.normalized_speed = 1.0F;
  neutral.cycle_time = 0.92F / std::max(0.1F, variation.walk_speed_mult);
  neutral.cycle_phase = 0.25F;
  neutral.locomotion_blend = 1.0F;

  auto turning = neutral;
  turning.turn_amount = 0.8F;

  Render::GL::HumanoidPose neutral_pose{};
  Render::GL::HumanoidPose turning_pose{};
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      777U, 0.25F, neutral, variation, neutral_pose);
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      777U, 0.25F, turning, variation, turning_pose);

  float const neutral_twist = neutral_pose.shoulder_l.z() - neutral_pose.shoulder_r.z();
  float const turning_twist = turning_pose.shoulder_l.z() - turning_pose.shoulder_r.z();
  EXPECT_GT(turning_twist, neutral_twist + 0.01F);
  EXPECT_GT(turning_pose.pelvis_pos.x(), neutral_pose.pelvis_pos.x());
}

TEST(HumanoidPrepare, AccelerationShapesLeanStrideAndBrakingSink) {
  Render::GL::VariationParams const variation =
      Render::GL::VariationParams::from_seed(991U);

  Render::GL::HumanoidGaitDescriptor accelerating{};
  accelerating.state = Render::GL::HumanoidMotionState::Walk;
  accelerating.normalized_speed = 1.0F;
  accelerating.cycle_time = 0.92F / std::max(0.1F, variation.walk_speed_mult);
  accelerating.cycle_phase = 0.30F;
  accelerating.locomotion_blend = 1.0F;
  accelerating.acceleration = 1.5F;

  auto braking = accelerating;
  braking.acceleration = -1.5F;

  Render::GL::HumanoidPose accelerating_pose{};
  Render::GL::HumanoidPose braking_pose{};
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      991U, 0.30F, accelerating, variation, accelerating_pose);
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      991U, 0.30F, braking, variation, braking_pose);

  float const accelerating_stride =
      std::abs(accelerating_pose.foot_l.z() - accelerating_pose.foot_r.z());
  float const braking_stride =
      std::abs(braking_pose.foot_l.z() - braking_pose.foot_r.z());
  EXPECT_GT(accelerating_pose.shoulder_l.z(), braking_pose.shoulder_l.z() + 0.01F);
  EXPECT_GT(accelerating_pose.pelvis_pos.y(), braking_pose.pelvis_pos.y() + 0.005F);
  EXPECT_GT(accelerating_stride, braking_stride + 0.01F);
}

TEST(HumanoidPrepare, TurnSignalCreatesInnerOuterStrideAsymmetry) {
  Render::GL::VariationParams const variation =
      Render::GL::VariationParams::from_seed(555U);

  Render::GL::HumanoidGaitDescriptor neutral{};
  neutral.state = Render::GL::HumanoidMotionState::Walk;
  neutral.normalized_speed = 1.0F;
  neutral.cycle_time = 0.92F / std::max(0.1F, variation.walk_speed_mult);
  neutral.cycle_phase = 0.25F;
  neutral.locomotion_blend = 1.0F;

  Render::GL::HumanoidGaitDescriptor turning{};
  turning = neutral;
  turning.turn_amount = 0.8F;

  Render::GL::HumanoidPose neutral_pose{};
  Render::GL::HumanoidPose turning_pose{};
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      555U, 0.25F, neutral, variation, neutral_pose);
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      555U, 0.25F, turning, variation, turning_pose);

  auto const reach_ratio = [](const Render::GL::HumanoidPose& pose) {
    return std::abs(pose.foot_l.z()) / std::max(1.0e-4F, std::abs(pose.foot_r.z()));
  };
  EXPECT_GT(reach_ratio(turning_pose), reach_ratio(neutral_pose) * 1.05F);
  EXPECT_LT(turning_pose.foot_l.x(), turning_pose.foot_r.x());
}

TEST(HumanoidPrepare, RunPoseCanEnterFlightPhaseWhileWalkKeepsSupport) {
  Render::GL::VariationParams const variation =
      Render::GL::VariationParams::from_seed(6600U);

  Render::GL::HumanoidGaitDescriptor walk{};
  walk.state = Render::GL::HumanoidMotionState::Walk;
  walk.normalized_speed = 1.0F;
  walk.cycle_time = 0.90F / std::max(0.1F, variation.walk_speed_mult);
  walk.cycle_phase = 0.48F;
  walk.locomotion_blend = 1.0F;
  walk.stride_distance = 2.35F * walk.cycle_time;

  auto run = walk;
  run.state = Render::GL::HumanoidMotionState::Run;
  run.run_blend = 1.0F;
  run.cycle_time = 0.52F / std::max(0.1F, variation.walk_speed_mult);
  run.stride_distance = 5.10F * run.cycle_time;

  Render::GL::HumanoidPose walk_pose{};
  Render::GL::HumanoidPose run_pose{};
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      6600U, 0.48F, walk, variation, walk_pose);
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      6600U, 0.48F, run, variation, run_pose);

  float const walk_ground =
      Render::GL::HumanProportions::GROUND_Y + walk_pose.foot_y_offset;
  float const run_ground =
      Render::GL::HumanProportions::GROUND_Y + run_pose.foot_y_offset;

  auto const sole_y = [](float ankle_y, float pitch) {
    return ankle_y - Animation::humanoid_foot_contact_lift(pitch);
  };

  EXPECT_TRUE(
      sole_y(walk_pose.foot_l.y(), walk_pose.foot_pitch_l) <= walk_ground + 0.002F ||
      sole_y(walk_pose.foot_r.y(), walk_pose.foot_pitch_r) <= walk_ground + 0.002F);
  EXPECT_GT(sole_y(run_pose.foot_l.y(), run_pose.foot_pitch_l), run_ground + 0.004F);
  EXPECT_GT(sole_y(run_pose.foot_r.y(), run_pose.foot_pitch_r), run_ground + 0.004F);
}

TEST(HumanoidPrepare, WalkRunTransitionKeepsPlaybackGroundingCoherent) {
  auto const archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;

  Render::Creature::HumanoidAnimationStateComponent persistent{};
  Render::Humanoid::HumanoidLocomotionInputs inputs{};
  inputs.variation = Render::GL::VariationParams::from_seed(2222U);
  inputs.entity_forward = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.locomotion_direction = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.individuality.gait_phase_offset = 0.125F;
  inputs.persistent_state = &persistent;
  inputs.allow_persistent_update = true;
  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  inputs.animation_time = 1.40F;
  inputs.move_speed = 2.35F;

  auto const walking = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Run;
  inputs.animation_time += 1.0F / 60.0F;
  inputs.move_speed = 5.10F;
  auto const running = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  Render::GL::HumanoidAnimationContext walk_ctx{};
  walk_ctx.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  walk_ctx.gait.state = walking.gait.state;
  walk_ctx.gait = walking.gait;

  Render::GL::HumanoidAnimationContext run_ctx{};
  run_ctx.inputs.movement_state = Render::Creature::MovementAnimationState::Run;
  run_ctx.gait.state = running.gait.state;
  run_ctx.gait = running.gait;

  Render::GL::HumanoidPose walk_pose{};
  Render::GL::HumanoidPose run_pose{};
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      2222U, inputs.animation_time, walking.gait, inputs.variation, walk_pose);
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      2222U, inputs.animation_time, running.gait, inputs.variation, run_pose);

  auto const walk_contact = Render::Creature::Pipeline::grounded_humanoid_contact_y(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, walk_pose, walk_ctx);
  auto const run_contact = Render::Creature::Pipeline::grounded_humanoid_contact_y(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, run_pose, run_ctx);

  EXPECT_LT(std::abs(Render::Creature::Pipeline::humanoid_phase_for_anim(walk_ctx) -
                     Render::Creature::Pipeline::humanoid_phase_for_anim(run_ctx)),
            0.08F);
  // At this point of the stride a runner has both feet off the ground.
  EXPECT_LT(std::abs(walk_contact - run_contact), 0.15F);
}

TEST(HumanoidPrepare, FormationAmbientIdlesStaggerAndRotatePerSoldier) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;
  ctx.force_humanoid_lod = true;
  ctx.forced_humanoid_lod = Render::Creature::CreatureLOD::Full;

  Engine::Core::StandaloneEntity entity_scratch(4242);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 2.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->render_individuals_per_unit_override = 12;
  entity.add_component<Engine::Core::TransformComponent>();
  ctx.entity = &entity;

  std::array<std::unordered_set<std::uint16_t>, 12> variants_by_soldier;
  std::unordered_set<std::uint16_t> concurrently_active_variants;
  bool saw_staggered_activation = false;
  bool saw_distinct_concurrent_variants = false;

  constexpr float k_step = Animation::k_ambient_max_step;
  for (std::uint32_t frame = 0U; frame < 1600U; ++frame) {
    Render::GL::AnimationInputs anim{};
    anim.time = static_cast<float>(frame) * k_step;
    anim.idle_duration = anim.time;
    ctx.animation_time = anim.time;

    Render::Humanoid::HumanoidPreparation prep;
    Render::Humanoid::prepare_humanoid_instances(
        owner, ctx, anim, test_runtime(frame), prep);

    std::size_t active_count = 0U;
    concurrently_active_variants.clear();
    for (auto const& request : prep.bodies.requests()) {
      auto const variant = request.full_body_blend.active()
                               ? request.full_body_blend.clip_id
                               : request.clip_id;
      if (variant == Animation::k_humanoid_idle_clip ||
          variant == Animation::k_unmapped_clip) {
        continue;
      }
      ++active_count;
      ASSERT_LT(request.instance_index, variants_by_soldier.size());
      variants_by_soldier[request.instance_index].insert(variant);
      concurrently_active_variants.insert(variant);
    }
    saw_staggered_activation =
        saw_staggered_activation ||
        (active_count > 0U && active_count < variants_by_soldier.size());
    saw_distinct_concurrent_variants =
        saw_distinct_concurrent_variants || concurrently_active_variants.size() >= 2U;
  }

  EXPECT_TRUE(saw_staggered_activation);
  EXPECT_TRUE(saw_distinct_concurrent_variants);
  for (std::size_t soldier = 0; soldier < variants_by_soldier.size(); ++soldier) {
    EXPECT_EQ(variants_by_soldier[soldier].size(), 7U)
        << "soldier " << soldier << " did not rotate through every ambient idle";
  }
}

TEST(HumanoidPrepare, PopulationLodKeepsRepresentativesAcrossFormationFootprint) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;
  ctx.max_rendered_individuals = 4;

  Engine::Core::StandaloneEntity entity_scratch(43);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->render_individuals_per_unit_override = 16;
  entity.add_component<Engine::Core::TransformComponent>();
  ctx.entity = &entity;

  Render::GL::AnimationInputs const anim{};
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  ASSERT_EQ(prep.bodies.requests().size(), 4U);
  EXPECT_EQ(prep.bodies.requests().front().instance_index, 0U);
  EXPECT_EQ(prep.bodies.requests().back().instance_index, 15U);
}

} // namespace
