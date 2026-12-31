#include <QMatrix4x4>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <gtest/gtest.h>
#include <span>
#include <utility>
#include <vector>

#include "animation/clip_manifest.h"
#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/units/spawn_type.h"
#include "render/creature/animation_inputs.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "render/creature/humanoid/humanoid_animation_state.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/runtime/frame_control.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/prepare.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/movement_state.h"
#include "render/creature/pipeline/creature_asset.h"
#include "render/creature/pipeline/humanoid_animation_selection.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/creature/pose_intent.h"
#include "render/creature/render_request.h"
#include "render/entity/registry.h"
#include "render/frame/draw_context.h"
#include "render/frame/world_view.h"
#include "tests/render/creature/humanoid_prepare/prepare_test_support.h"
#include "tests/support/movement_test_access.h"

namespace {

using HumanoidTest::CountingSubmitter;
using HumanoidTest::find_archetype_id;
using HumanoidTest::test_runtime;

auto lower_body_palette_moves_between(std::span<const QMatrix4x4> first,
                                      std::span<const QMatrix4x4> second) -> bool {
  using Render::Humanoid::HumanoidBone;

  constexpr std::array<HumanoidBone, 7> k_lower_body_bones{{
      HumanoidBone::Pelvis,
      HumanoidBone::HipL,
      HumanoidBone::KneeL,
      HumanoidBone::FootL,
      HumanoidBone::HipR,
      HumanoidBone::KneeR,
      HumanoidBone::FootR,
  }};

  for (auto const bone : k_lower_body_bones) {
    auto const index = static_cast<std::size_t>(bone);
    if (index >= first.size() || index >= second.size()) {
      return false;
    }
    if (first[index] != second[index]) {
      return true;
    }
  }
  return false;
}

auto moving_palette_changes_over_time(const char* renderer_id,
                                      Game::Units::SpawnType spawn_type,
                                      Game::Systems::NationID nation_id,
                                      bool use_motion_snapshot = false) -> bool {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  auto const renderer = registry.get(renderer_id);
  EXPECT_TRUE(static_cast<bool>(renderer));
  if (!renderer) {
    return false;
  }

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;
  ctx.force_humanoid_lod = true;
  ctx.forced_humanoid_lod = Render::Creature::CreatureLOD::Full;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = use_motion_snapshot
                     ? entity.add_component<Engine::Core::MotionPresentationComponent>()
                     : nullptr;
  EXPECT_NE(unit, nullptr);
  EXPECT_NE(movement, nullptr);
  EXPECT_NE(transform, nullptr);
  if (unit == nullptr || movement == nullptr || transform == nullptr) {
    return false;
  }
  unit->spawn_type = spawn_type;
  unit->nation_id = nation_id;
  MovementTestAccess::walk_to(entity, 6.0F, 0.0F);
  MovementTestAccess::set_vx(*movement, 1.0F);
  MovementTestAccess::set_vz(*movement, 0.0F);
  transform->position = {0.0F, 0.0F, 0.0F};
  if (motion != nullptr) {
    motion->initialized = true;
    motion->snapshot_valid = true;
    motion->set_state(Engine::Core::MotionPresentationState::Walk);
    motion->has_navigation_intent = true;
    motion->has_movement_target = true;
    motion->movement_target_x = 6.0F;
    motion->movement_target_z = 0.0F;
    motion->direction_x = 1.0F;
    motion->direction_z = 0.0F;
    motion->speed = 1.0F;
  }
  ctx.entity = &entity;

  ctx.animation_time = 0.10F;
  CountingSubmitter first_sink;
  renderer(ctx, first_sink);
  EXPECT_GT(first_sink.rigged_calls, 0);
  if (first_sink.rigged_bone_palettes.empty()) {
    return false;
  }

  Render::GL::begin_humanoid_frame();
  ctx.animation_time = 0.70F;
  CountingSubmitter second_sink;
  renderer(ctx, second_sink);
  EXPECT_GT(second_sink.rigged_calls, 0);
  if (second_sink.rigged_bone_palettes.empty()) {
    return false;
  }
  auto const comparable_count = std::min(first_sink.rigged_bone_palettes.size(),
                                         second_sink.rigged_bone_palettes.size());
  for (std::size_t i = 0; i < comparable_count; ++i) {
    if (lower_body_palette_moves_between(first_sink.rigged_bone_palettes[i],
                                         second_sink.rigged_bone_palettes[i])) {
      return true;
    }
  }
  return false;
}

TEST(HumanoidPrepare,
     MotionSnapshotDrivenInfantryMovementChangesVisibleLowerBodyPoseOverTime) {
  EXPECT_TRUE(moving_palette_changes_over_time("troops/roman/swordsman",
                                               Game::Units::SpawnType::Swordsman,
                                               Game::Systems::NationID::RomanRepublic,
                                               true));
  EXPECT_TRUE(moving_palette_changes_over_time("troops/roman/archer",
                                               Game::Units::SpawnType::Archer,
                                               Game::Systems::NationID::RomanRepublic,
                                               true));
  EXPECT_TRUE(moving_palette_changes_over_time("troops/roman/spearman",
                                               Game::Units::SpawnType::Spearman,
                                               Game::Systems::NationID::RomanRepublic,
                                               true));
}

TEST(HumanoidPrepare, PersistentEntitySwordsmanWalkRequestAdvancesPhaseOverTime) {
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
    Engine::Core::StandaloneEntity warm_entity_scratch(997);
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
  FixedSpecRenderer owner(spec);

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  MovementTestAccess::walk_to(entity, 6.0F, 0.0F);
  MovementTestAccess::set_vx(*movement, 1.0F);
  MovementTestAccess::set_vz(*movement, 0.0F);
  transform->position = {0.0F, 0.0F, 0.0F};
  motion->initialized = true;
  motion->snapshot_valid = true;
  motion->set_state(Engine::Core::MotionPresentationState::Walk);
  motion->has_navigation_intent = true;
  motion->has_movement_target = true;
  motion->movement_target_x = 6.0F;
  motion->movement_target_z = 0.0F;
  motion->direction_x = 1.0F;
  motion->direction_z = 0.0F;
  motion->speed = 1.0F;

  auto request_for_time = [&](float animation_time) {
    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.allow_template_cache = false;
    ctx.force_humanoid_lod = true;
    ctx.forced_humanoid_lod = Render::Creature::CreatureLOD::Full;
    ctx.animation_time = animation_time;
    ctx.entity = &entity;
    auto const anim = Render::GL::sample_anim_state(ctx);
    Render::Humanoid::HumanoidPreparation prep;
    Render::Humanoid::prepare_humanoid_instances(
        owner, ctx, anim, test_runtime(0U), prep);
    EXPECT_FALSE(prep.bodies.requests().empty());
    return prep.bodies.requests().front();
  };

  constexpr float k_step = 1.0F / 60.0F;
  Render::Creature::CreatureRenderRequest first{};
  Render::Creature::CreatureRenderRequest second{};
  for (int frame = 0; frame <= 36; ++frame) {
    float const time = 0.10F + (k_step * static_cast<float>(frame));
    transform->position = {time, 0.0F, 0.0F};
    auto const request = request_for_time(time);
    Render::GL::begin_humanoid_frame();
    if (frame == 6) {
      first = request;
    }
    second = request;
  }

  EXPECT_EQ(first.state, Render::Creature::AnimationStateId::Walk);
  EXPECT_EQ(second.state, Render::Creature::AnimationStateId::Walk);
  EXPECT_NE(first.phase, second.phase);
}

TEST(HumanoidPrepare, StoppingAUnitBlendsTheStrideOutInsteadOfCutting) {
  class FixedSpecRenderer final : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::Pipeline::UnitVisualSpec spec)
        : Render::GL::HumanoidRendererBase(std::move(spec)) {}
  };

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  auto const warm_renderer = registry.get("troops/roman/swordsman");
  ASSERT_TRUE(static_cast<bool>(warm_renderer));
  {
    Render::GL::DrawContext warm_ctx{};
    warm_ctx.allow_template_cache = false;
    Engine::Core::StandaloneEntity warm_entity_scratch(998);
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
  FixedSpecRenderer owner(spec);

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  transform->position = {0.0F, 0.0F, 0.0F};
  motion->initialized = true;
  motion->snapshot_valid = true;
  motion->direction_x = 0.0F;
  motion->direction_z = 1.0F;

  auto walk = [&]() {
    MovementTestAccess::walk_to(entity, 0.0F, 40.0F);
    MovementTestAccess::set_vx(*movement, 0.0F);
    MovementTestAccess::set_vz(*movement, 2.2F);
    motion->set_state(Engine::Core::MotionPresentationState::Walk);
    motion->has_navigation_intent = true;
    motion->has_movement_target = true;
    motion->movement_target_x = 0.0F;
    motion->movement_target_z = 40.0F;
    motion->speed = 2.2F;
  };
  auto stand = [&]() {
    movement->stop();
    MovementTestAccess::set_vx(*movement, 0.0F);
    MovementTestAccess::set_vz(*movement, 0.0F);
    motion->set_state(Engine::Core::MotionPresentationState::Idle);
    motion->has_navigation_intent = false;
    motion->has_movement_target = false;
    motion->speed = 0.0F;
  };

  auto request_for_time = [&](float animation_time) {
    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.allow_template_cache = false;
    ctx.force_humanoid_lod = true;
    ctx.forced_humanoid_lod = Render::Creature::CreatureLOD::Full;
    ctx.animation_time = animation_time;
    ctx.entity = &entity;
    auto const anim = Render::GL::sample_anim_state(ctx);
    Render::Humanoid::HumanoidPreparation prep;
    Render::Humanoid::prepare_humanoid_instances(
        owner, ctx, anim, test_runtime(0U), prep);
    EXPECT_FALSE(prep.bodies.requests().empty());
    Render::GL::begin_humanoid_frame();
    return prep.bodies.requests().front();
  };

  constexpr float k_step = 1.0F / 60.0F;
  float time = 0.0F;
  walk();
  Render::Creature::CreatureRenderRequest settled{};
  for (int frame = 0; frame < 90; ++frame) {
    time += k_step;
    transform->position.z += 2.2F * k_step;
    settled = request_for_time(time);
  }
  ASSERT_EQ(settled.state, Render::Creature::AnimationStateId::Walk);
  EXPECT_FALSE(settled.full_body_blend.active())
      << "a settled walk is one clip, not a blend";

  stand();
  std::vector<float> stand_weights;
  std::vector<float> phases;

  for (int frame = 0; frame < 60; ++frame) {
    time += k_step;
    auto const request = request_for_time(time);
    if (request.full_body_blend.active() &&
        request.full_body_blend.state == Render::Creature::AnimationStateId::Walk) {
      stand_weights.push_back(1.0F - request.full_body_blend.weight);
      phases.push_back(request.full_body_blend.phase);
    } else if (request.full_body_blend.active()) {
      stand_weights.push_back(request.full_body_blend.weight);
      phases.push_back(request.phase);
    }
  }

  ASSERT_GE(stand_weights.size(), 8U) << "the stride vanished instead of blending out";
  EXPECT_LT(stand_weights.front(), 0.35F) << "the stand should not appear all at once";
  EXPECT_GT(stand_weights.back(), stand_weights.front())
      << "the stand should keep taking over";

  ASSERT_GE(phases.size(), 8U);
  EXPECT_NE(phases.front(), phases.back());
}

auto add_walk_motion(Engine::Core::Entity& entity,
                     float speed,
                     float direction_x = 1.0F,
                     float direction_z = 0.0F)
    -> Engine::Core::MotionPresentationComponent* {
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  if (motion == nullptr) {
    return nullptr;
  }
  motion->set_state(Engine::Core::MotionPresentationState::Walk);
  motion->has_velocity = speed > 0.0F;
  motion->has_navigation_intent = true;
  motion->direction_x = direction_x;
  motion->direction_z = direction_z;
  motion->velocity_x = direction_x * speed;
  motion->velocity_z = direction_z * speed;
  motion->speed = speed;
  return motion;
}

TEST(HumanoidPrepare, MovingCombatRecoveryUsesAttackClipInsteadOfWalkClip) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 10.0F;

  Engine::Core::StandaloneEntity entity_scratch(42);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* combat_state = entity.add_component<Engine::Core::CombatStateComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(combat_state, nullptr);
  ASSERT_NE(add_walk_motion(entity, unit->speed), nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  MovementTestAccess::walk_to(entity, 4.0F, 0.0F);
  combat_state->animation_state = Engine::Core::CombatAnimationState::Recover;
  combat_state->attack_family = Engine::Core::CombatAttackFamily::Sword;
  combat_state->state_time = 0.18F;
  combat_state->state_duration = Engine::Core::CombatStateComponent::k_recover_duration;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_TRUE(anim.is_attacking);
  EXPECT_EQ(Render::Creature::resolve_pose_intent(anim),
            Render::Creature::PoseIntent::AttackMelee);
  EXPECT_EQ(anim.combat_phase, Render::GL::CombatAnimPhase::Recover);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  auto const& requests = prep.bodies.requests();
  ASSERT_FALSE(requests.empty());
  EXPECT_EQ(requests.front().state, Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare, ACommandersGuardIsUpAtOnceAndARanksAtItsOwnPace) {
  auto const raised_after = [](bool commander, float seconds) {
    Engine::Core::StandaloneEntity scratch(commander ? 143U : 144U);
    Engine::Core::Entity& entity = scratch.entity();
    auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1, 12);
    unit->owner_id = 1;
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    bool* guard = nullptr;
    if (commander) {
      entity.add_component<Engine::Core::CommanderComponent>()->fpv_controlled = true;
      guard = &entity.add_component<Engine::Core::CommanderGuardComponent>()->active;
    } else {
      guard = &entity.add_component<Engine::Core::GuardModeComponent>()->active;
    }
    *guard = false;
    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.entity = &entity;
    ctx.animation_time = 10.0F;
    (void)Render::GL::sample_anim_state(ctx);
    *guard = true;
    ctx.animation_time += seconds;
    return Render::GL::sample_anim_state(ctx).guard_pose_progress;
  };
  EXPECT_FLOAT_EQ(raised_after(true, 1.0F / 60.0F), 1.0F);
  EXPECT_LT(raised_after(false, 1.0F / 60.0F), 0.1F);
  EXPECT_FLOAT_EQ(raised_after(false, 2.0F), 1.0F);
}

TEST(HumanoidPrepare, CombatAdvancePreservesWalkClipWhileClosingDistance) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 10.0F;

  Engine::Core::StandaloneEntity entity_scratch(142);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* combat_state = entity.add_component<Engine::Core::CombatStateComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(combat_state, nullptr);
  ASSERT_NE(add_walk_motion(entity, unit->speed), nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  MovementTestAccess::walk_to(entity, 4.0F, 0.0F);
  combat_state->animation_state = Engine::Core::CombatAnimationState::Advance;
  combat_state->attack_family = Engine::Core::CombatAttackFamily::Sword;
  combat_state->state_time = 0.05F;
  combat_state->state_duration = Engine::Core::CombatStateComponent::k_advance_duration;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_TRUE(anim.is_attacking);
  EXPECT_EQ(Render::Creature::resolve_pose_intent(anim),
            Render::Creature::PoseIntent::Walk);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  auto const& requests = prep.bodies.requests();
  ASSERT_FALSE(requests.empty());
  EXPECT_EQ(requests.front().state, Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare, FireballSpecialAttackResolvesExplicitCastIntent) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.animation_time = 8.0F;

  Engine::Core::StandaloneEntity entity_scratch(900);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* attack = entity.add_component<Engine::Core::AttackComponent>();
  auto* combat_state = entity.add_component<Engine::Core::CombatStateComponent>();
  auto* special_attack = entity.add_component<Engine::Core::SpecialAttackComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(attack, nullptr);
  ASSERT_NE(combat_state, nullptr);
  ASSERT_NE(special_attack, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::GravePriest;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Ranged;
  combat_state->animation_state = Engine::Core::CombatAnimationState::Strike;
  combat_state->attack_family = Engine::Core::CombatAttackFamily::Bow;
  combat_state->state_time = 0.15F;
  combat_state->state_duration = Engine::Core::CombatStateComponent::k_strike_duration;
  special_attack->projectile_kind = Game::Systems::ProjectileKind::Fireball;
  special_attack->use_projectile_system = true;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(anim.is_attacking);
  EXPECT_TRUE(anim.is_casting);
  EXPECT_EQ(anim.cast_kind, Render::GL::CastVisualKind::Fireball);
  EXPECT_EQ(Render::Creature::resolve_animation_intent(anim).action,
            Render::Creature::ActionIntent::Cast);
  EXPECT_EQ(Render::Creature::resolve_pose_intent(anim),
            Render::Creature::PoseIntent::Cast);
  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;
  Render::GL::HumanoidAnimationContext anim_ctx{};
  anim_ctx.inputs = anim;
  auto const selection = resolve_humanoid_animation_selection(spec, anim_ctx, 17U);
  EXPECT_EQ(selection.state, AnimationStateId::Cast);
  ASSERT_TRUE(selection.clip_id.has_value());
  EXPECT_EQ(*selection.clip_id,
            ArchetypeRegistry::instance().bpat_clip(spec.archetype_id,
                                                    AnimationStateId::Cast));
}

TEST(HumanoidPrepare, CursedArrowSpecialAttackStaysGenericRangedIntent) {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.animation_time = 8.0F;

  Engine::Core::StandaloneEntity entity_scratch(901);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* attack = entity.add_component<Engine::Core::AttackComponent>();
  auto* combat_state = entity.add_component<Engine::Core::CombatStateComponent>();
  auto* special_attack = entity.add_component<Engine::Core::SpecialAttackComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(attack, nullptr);
  ASSERT_NE(combat_state, nullptr);
  ASSERT_NE(special_attack, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::SkeletonArcher;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Ranged;
  combat_state->animation_state = Engine::Core::CombatAnimationState::Strike;
  combat_state->attack_family = Engine::Core::CombatAttackFamily::Bow;
  combat_state->state_time = 0.15F;
  combat_state->state_duration = Engine::Core::CombatStateComponent::k_strike_duration;
  special_attack->projectile_kind = Game::Systems::ProjectileKind::CursedArrow;
  special_attack->use_projectile_system = true;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(anim.is_attacking);
  EXPECT_FALSE(anim.is_casting);
  EXPECT_EQ(Render::Creature::resolve_animation_intent(anim).action,
            Render::Creature::ActionIntent::AttackRanged);
  EXPECT_EQ(Render::Creature::resolve_pose_intent(anim),
            Render::Creature::PoseIntent::AttackRanged);
  EXPECT_EQ(Render::Creature::resolve_pose(anim).animation_state,
            Render::Creature::AnimationStateId::AttackBow);
}

TEST(HumanoidPrepare, MeleeLockKeepsStaleForcedDisplacementOffTheRootLayer) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 6.2F;

  Engine::Core::StandaloneEntity entity_scratch(143);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.0F, 12.0F);
  auto* attack = entity.add_component<Engine::Core::AttackComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(attack, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->in_melee_lock = true;
  attack->melee_lock_target_id = 99;
  motion->initialized = true;
  motion->snapshot_valid = true;
  motion->set_state(Engine::Core::MotionPresentationState::Walk);
  motion->has_velocity = true;
  motion->source = Engine::Core::MotionPresentationSource::ForcedDisplacement;
  motion->direction_x = 1.0F;
  motion->direction_z = 0.0F;
  motion->velocity_x = 0.9F;
  motion->velocity_z = 0.0F;
  motion->speed = 0.9F;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_TRUE(anim.is_attacking);
  EXPECT_TRUE(anim.is_in_melee_lock);
  EXPECT_EQ(Render::Creature::resolve_pose_intent(anim),
            Render::Creature::PoseIntent::AttackSpear);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  auto const& requests = prep.bodies.requests();
  ASSERT_FALSE(requests.empty());
  EXPECT_EQ(requests.front().state, Render::Creature::AnimationStateId::Idle);

  EXPECT_EQ(requests.front().clip_id, Animation::k_humanoid_combat_ready_clip);
  EXPECT_FALSE(requests.front().upper_body_overlay.active());
}

TEST(HumanoidPrepare, CommandedMovementWithoutVelocityStillBuildsStride) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 3.0F;

  Engine::Core::StandaloneEntity entity_scratch(43);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.3F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  MovementTestAccess::walk_to(entity, 6.0F, 0.0F);
  MovementTestAccess::set_vx(*movement, 0.0F);
  MovementTestAccess::set_vz(*movement, 0.0F);
  transform->position = {0.0F, 0.0F, 0.0F};
  transform->rotation = {0.0F, 0.0F, 0.0F};
  transform->scale = {1.0F, 1.0F, 1.0F};
  motion->set_state(Engine::Core::MotionPresentationState::Walk);
  motion->has_navigation_intent = true;
  motion->has_movement_target = true;
  motion->movement_target_x = movement->get_target_x();
  motion->movement_target_z = movement->get_target_y();
  motion->speed = unit->speed;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_FALSE(anim.is_attacking);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  auto* humanoid_state =
      entity.get_component<Render::Creature::HumanoidAnimationStateComponent>();
  ASSERT_NE(humanoid_state, nullptr);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk);
  EXPECT_EQ(humanoid_state->locomotion.state, Render::GL::HumanoidMotionState::Walk);
  EXPECT_GT(humanoid_state->locomotion.filtered_speed, 0.0F);
  EXPECT_GT(humanoid_state->locomotion.locomotion_blend, 0.0F);
}

TEST(HumanoidPrepare, ActiveTargetMovementStillTriggersWalkAnimation) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 4.0F;

  Engine::Core::StandaloneEntity entity_scratch(44);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.2F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  MovementTestAccess::walk_to(entity, 8.0F, 0.0F);
  transform->position = {0.0F, 0.0F, 0.0F};
  motion->set_state(Engine::Core::MotionPresentationState::Walk);
  motion->has_navigation_intent = true;
  motion->has_movement_target = true;
  motion->movement_target_x = movement->get_goal_x();
  motion->movement_target_z = movement->get_goal_y();
  motion->speed = unit->speed;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare, WaypointMovementStillTriggersWalkAnimation) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 4.5F;

  Engine::Core::StandaloneEntity entity_scratch(45);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.0F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  MovementTestAccess::walk_to(entity, 5.0F, 0.0F);
  transform->position = {0.0F, 0.0F, 0.0F};
  motion->set_state(Engine::Core::MotionPresentationState::Walk);
  motion->has_navigation_intent = true;
  motion->has_movement_target = true;
  motion->movement_target_x = movement->get_goal_x();
  motion->movement_target_z = movement->get_goal_y();
  motion->speed = unit->speed;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare, VelocityOnlyMovementStillTriggersWalkAnimation) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 5.0F;

  Engine::Core::StandaloneEntity entity_scratch(46);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.0F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  MovementTestAccess::set_vx(*movement, 1.4F);
  MovementTestAccess::set_vz(*movement, 0.2F);
  transform->position = {0.0F, 0.0F, 0.0F};
  motion->set_state(Engine::Core::MotionPresentationState::Walk);
  motion->has_velocity = true;
  motion->velocity_x = movement->get_vx();
  motion->velocity_z = movement->get_vz();
  motion->speed = std::sqrt(movement->get_vx() * movement->get_vx() +
                            movement->get_vz() * movement->get_vz());
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare, ChaseIntentOutOfRangeTriggersWalkAnimation) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 5.5F;

  Engine::Core::World world;
  Engine::Core::StandaloneEntity attacker_scratch(47);
  Engine::Core::Entity& attacker = attacker_scratch.entity();
  auto* unit =
      attacker.add_component<Engine::Core::UnitComponent>(100, 100, 2.4F, 12.0F);
  auto* attack = attacker.add_component<Engine::Core::AttackComponent>();
  auto* attack_target = attacker.add_component<Engine::Core::AttackTargetComponent>();
  auto* transform = attacker.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(attack, nullptr);
  ASSERT_NE(attack_target, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(add_walk_motion(attacker, unit->speed), nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->range = 1.5F;
  attack_target->should_chase = true;
  transform->position = {0.0F, 0.0F, 0.0F};

  auto* enemy = world.create_entity();
  ASSERT_NE(enemy, nullptr);
  auto* enemy_unit =
      enemy->add_component<Engine::Core::UnitComponent>(100, 100, 1.8F, 12.0F);
  auto* enemy_transform = enemy->add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(enemy_unit, nullptr);
  ASSERT_NE(enemy_transform, nullptr);
  enemy_unit->owner_id = 2;
  enemy_transform->position = {8.0F, 0.0F, 0.0F};
  attack_target->target_id = enemy->get_id();

  ctx.entity = &attacker;
  ctx.world = &world;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_FALSE(anim.is_attacking);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare, ChaseIntentInRangePreservesAttackInsteadOfWalk) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 6.0F;

  Engine::Core::World world;
  Engine::Core::StandaloneEntity attacker_scratch(48);
  Engine::Core::Entity& attacker = attacker_scratch.entity();
  auto* unit =
      attacker.add_component<Engine::Core::UnitComponent>(100, 100, 2.4F, 12.0F);
  auto* attack = attacker.add_component<Engine::Core::AttackComponent>();
  auto* attack_target = attacker.add_component<Engine::Core::AttackTargetComponent>();
  auto* transform = attacker.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(attack, nullptr);
  ASSERT_NE(attack_target, nullptr);
  ASSERT_NE(transform, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->range = 1.5F;
  attack->time_since_last = 0.05F;
  attack_target->should_chase = true;
  transform->position = {0.0F, 0.0F, 0.0F};

  auto* enemy = world.create_entity();
  ASSERT_NE(enemy, nullptr);
  auto* enemy_unit =
      enemy->add_component<Engine::Core::UnitComponent>(100, 100, 1.8F, 12.0F);
  auto* enemy_transform = enemy->add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(enemy_unit, nullptr);
  ASSERT_NE(enemy_transform, nullptr);
  enemy_unit->owner_id = 2;
  enemy_transform->position = {1.0F, 0.0F, 0.0F};
  attack_target->target_id = enemy->get_id();

  ctx.entity = &attacker;
  ctx.world = &world;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_FALSE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_FALSE(anim.is_attacking);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Idle);
}

TEST(HumanoidPrepare, ActiveMoveSegmentInRangeStillTriggersWalkAnimation) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 6.1F;

  Engine::Core::World world;
  Engine::Core::StandaloneEntity attacker_scratch(148);
  Engine::Core::Entity& attacker = attacker_scratch.entity();
  auto* unit =
      attacker.add_component<Engine::Core::UnitComponent>(100, 100, 2.4F, 12.0F);
  auto* movement = attacker.add_component<Engine::Core::MovementComponent>();
  auto* attack = attacker.add_component<Engine::Core::AttackComponent>();
  auto* attack_target = attacker.add_component<Engine::Core::AttackTargetComponent>();
  auto* transform = attacker.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(attack, nullptr);
  ASSERT_NE(attack_target, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(add_walk_motion(attacker, 0.05F), nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->range = 1.5F;
  attack_target->should_chase = true;
  MovementTestAccess::walk_to(attacker, 0.6F, 0.0F);
  MovementTestAccess::set_vx(*movement, 0.05F);
  MovementTestAccess::set_vz(*movement, 0.0F);
  transform->position = {0.0F, 0.0F, 0.0F};

  auto* enemy = world.create_entity();
  ASSERT_NE(enemy, nullptr);
  auto* enemy_unit =
      enemy->add_component<Engine::Core::UnitComponent>(100, 100, 1.8F, 12.0F);
  auto* enemy_transform = enemy->add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(enemy_unit, nullptr);
  ASSERT_NE(enemy_transform, nullptr);
  enemy_unit->owner_id = 2;
  enemy_transform->position = {1.0F, 0.0F, 0.0F};
  attack_target->target_id = enemy->get_id();

  ctx.entity = &attacker;
  ctx.world = &world;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_FALSE(anim.is_attacking);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare, MotionSnapshotDrivesWalkWithoutMovementComponentIntent) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 6.2F;

  Engine::Core::StandaloneEntity entity_scratch(149);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.4F, 12.0F);
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  transform->position = {0.0F, 0.0F, 0.0F};
  motion->initialized = true;
  motion->snapshot_valid = true;
  motion->set_state(Engine::Core::MotionPresentationState::Walk);
  motion->has_velocity = true;
  motion->source = Engine::Core::MotionPresentationSource::ForcedDisplacement;
  motion->direction_x = 1.0F;
  motion->direction_z = 0.0F;
  motion->velocity_x = 1.2F;
  motion->velocity_z = 0.0F;
  motion->speed = 1.2F;

  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_TRUE(anim.visual_movement.is_authoritative);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare, SampledMovementSnapshotDrivesPreparationAfterIntentClears) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 6.5F;

  Engine::Core::StandaloneEntity entity_scratch(49);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.3F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = add_walk_motion(entity, unit->speed);
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  MovementTestAccess::walk_to(entity, 7.0F, 0.0F);
  transform->position = {0.0F, 0.0F, 0.0F};
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  ASSERT_TRUE(anim.visual_movement.is_authoritative);
  ASSERT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));

  movement->stop();

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  auto* humanoid_state =
      entity.get_component<Render::Creature::HumanoidAnimationStateComponent>();
  ASSERT_NE(humanoid_state, nullptr);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk);
  EXPECT_EQ(humanoid_state->locomotion.state, Render::GL::HumanoidMotionState::Walk);
  EXPECT_GT(humanoid_state->locomotion.filtered_speed, 0.0F);
}

TEST(HumanoidPrepare, IdleAnimationOverrideSuppressesLiveMovementIntent) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 7.0F;

  Engine::Core::StandaloneEntity entity_scratch(50);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.0F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  MovementTestAccess::walk_to(entity, 9.0F, 0.0F);
  transform->position = {0.0F, 0.0F, 0.0F};
  ctx.entity = &entity;

  Render::GL::AnimationInputs override_anim{};
  override_anim.time = ctx.animation_time;
  override_anim.movement_state = Render::Creature::MovementAnimationState::Idle;
  ctx.animation_override = &override_anim;

  auto const anim = Render::GL::sample_anim_state(ctx);
  ASSERT_TRUE(anim.visual_movement.is_authoritative);
  EXPECT_FALSE(Render::Creature::is_moving_animation(anim.movement_state));

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Idle);
}

TEST(HumanoidPrepare, MovingAnimationOverrideBuildsStrideWithoutLiveIntent) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 7.5F;

  Engine::Core::StandaloneEntity entity_scratch(51);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.0F, 12.0F);
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(transform, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  transform->position = {0.0F, 0.0F, 0.0F};
  transform->rotation = {0.0F, 0.0F, 0.0F};
  ctx.entity = &entity;

  Render::GL::AnimationInputs override_anim{};
  override_anim.time = ctx.animation_time;
  override_anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  ctx.animation_override = &override_anim;

  auto const anim = Render::GL::sample_anim_state(ctx);
  ASSERT_TRUE(anim.visual_movement.is_authoritative);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_GT(anim.visual_movement.speed_hint, 0.0F);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare, MovingAnimationOverrideWithoutEntityBuildsAuthoritativeStride) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 8.0F;

  Render::GL::AnimationInputs override_anim{};
  override_anim.time = ctx.animation_time;
  override_anim.movement_state = Render::Creature::MovementAnimationState::Run;
  ctx.animation_override = &override_anim;

  auto const anim = Render::GL::sample_anim_state(ctx);
  ASSERT_TRUE(anim.visual_movement.is_authoritative);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_TRUE(Render::Creature::is_running_animation(anim.movement_state));
  EXPECT_GT(anim.visual_movement.speed_hint, 0.0F);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Run);
}

TEST(HumanoidPrepare,
     InfantryMovementStateDrivesRequestEvenWhenLegacyBooleansAreStale) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(77);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  ctx.entity = &entity;

  Render::GL::AnimationInputs anim{};
  anim.time = 0.25F;
  anim.movement_state = Render::Creature::MovementAnimationState::Idle;
  anim.movement_state = Render::Creature::MovementAnimationState::Walk;

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(1U), prep);

  auto const requests = prep.bodies.requests();
  ASSERT_FALSE(requests.empty());
  EXPECT_EQ(requests.front().state, Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare,
     RaceWindowInitializedSnapshotDrivesWalkEvenWhenSnapshotValidFalse) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 11.0F;

  Engine::Core::StandaloneEntity entity_scratch(901);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.2F, 12.0F);
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  transform->position = {0.0F, 0.0F, 0.0F};

  motion->initialized = true;
  motion->snapshot_valid = false;
  motion->set_state(Engine::Core::MotionPresentationState::Walk);
  motion->has_navigation_intent = true;
  motion->direction_x = 0.0F;
  motion->direction_z = 1.0F;
  motion->speed = 2.2F;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state))
      << "initialized snapshot must drive walk even when snapshot_valid=false";
  EXPECT_TRUE(anim.visual_movement.is_authoritative);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk)
      << "infantry must play Walk clip during race window, not slide in Idle";
}

TEST(HumanoidPrepare, RaceWindowSnapshotRunFlagDrivesRunningEvenWithoutLiveStamina) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 12.0F;

  Engine::Core::StandaloneEntity entity_scratch(902);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 4.0F, 12.0F);
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  transform->position = {0.0F, 0.0F, 0.0F};
  motion->initialized = true;
  motion->snapshot_valid = false;
  motion->set_state(Engine::Core::MotionPresentationState::Run);
  motion->direction_x = 0.0F;
  motion->direction_z = 1.0F;
  motion->speed = 4.0F;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_TRUE(Render::Creature::is_running_animation(anim.movement_state))
      << "is_running must be sourced from initialized snapshot, not live stamina";

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Run);
}

} // namespace
