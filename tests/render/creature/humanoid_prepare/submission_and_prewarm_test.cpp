#include <QVector3D>

#include <cstdint>
#include <gtest/gtest.h>

#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/map/visibility_service.h"
#include "game/session/session_context.h"
#include "game/units/spawn_type.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "render/creature/humanoid/humanoid_animation_state.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/runtime/humanoid_pose_policies.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/prepare.h"
#include "render/creature/humanoid/runtime/runtime_stats.h"
#include "render/creature/pipeline/creature_pipeline.h"
#include "render/creature/pipeline/creature_render_graph.h"
#include "render/creature/pipeline/preparation_common.h"
#include "render/creature/pipeline/prepared_submit.h"
#include "render/creature/pipeline/render_pass_intent.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/creature/render_request.h"
#include "render/creature/runtime_bake_guard.h"
#include "render/frame/draw_context.h"
#include "render/frame/submission_visibility.h"
#include "render/frame/world_view.h"
#include "render/scene/template_recorder.h"
#include "tests/render/creature/humanoid_prepare/prepare_test_support.h"

namespace {

using HumanoidTest::CountingSubmitter;
using HumanoidTest::test_runtime;

class ModelPrewarmRenderer : public Render::GL::HumanoidRendererBase {
public:
  ModelPrewarmRenderer()
      : Render::GL::HumanoidRendererBase(make_visual_spec()) {}

  static auto make_visual_spec() -> Render::Creature::Pipeline::UnitVisualSpec {
    Render::Creature::Pipeline::UnitVisualSpec s{};
    s.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
    s.debug_name = "tests/model_prewarm_renderer";
    s.archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;
    return s;
  }
};

TEST(HumanoidPrepare, PassIntentFromCtxIsShadowOnPrewarm) {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  EXPECT_EQ(Render::Creature::Pipeline::pass_intent_from_ctx(ctx),
            Render::Creature::Pipeline::RenderPassIntent::Main);
  ctx.template_prewarm = true;
  EXPECT_EQ(Render::Creature::Pipeline::pass_intent_from_ctx(ctx),
            Render::Creature::Pipeline::RenderPassIntent::Shadow);
}

TEST(HumanoidPrepare, ShadowRowSubmitsZeroDrawCalls) {
  using namespace Render::Creature::Pipeline;

  CountingSubmitter sink;
  CreaturePreparationResult prep;
  Render::Creature::CreatureRenderRequest req{};
  req.archetype = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  req.state = Render::Creature::AnimationStateId::Idle;
  req.lod = Render::Creature::CreatureLOD::Full;
  req.pass = RenderPassIntent::Shadow;
  req.seed = 42U;
  req.world_already_grounded = true;
  prep.bodies.add_request(req);
  const auto stats = submit_preparation(prep, sink);

  EXPECT_EQ(stats.entities_submitted, 0U);
  EXPECT_EQ(sink.rigged_calls, 0);
  EXPECT_EQ(sink.meshes, 0);
}

TEST(HumanoidPrepare, MainRowStillSubmitsOneRiggedCall) {
  using namespace Render::Creature::Pipeline;

  CountingSubmitter sink;
  CreaturePreparationResult prep;
  Render::Creature::CreatureRenderRequest req{};
  req.archetype = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  req.state = Render::Creature::AnimationStateId::Idle;
  req.lod = Render::Creature::CreatureLOD::Full;
  req.pass = RenderPassIntent::Main;
  req.seed = 7U;
  req.world_already_grounded = true;
  prep.bodies.add_request(req);
  const auto stats = submit_preparation(prep, sink);

  EXPECT_EQ(stats.entities_submitted, 1U);
  EXPECT_GT(sink.rigged_calls + sink.meshes, 0);
}

TEST(HumanoidPrepare, TemplatePrewarmRenderWarmsTheModelCache) {
  ModelPrewarmRenderer const renderer;
  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->owner_id = 1;
  unit->max_health = 100;
  unit->health = 100;
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  transform->position = {0.0F, 0.0F, 0.0F};
  transform->rotation = {0.0F, 0.0F, 0.0F};
  transform->scale = {1.0F, 1.0F, 1.0F};
  auto* renderable = entity.add_component<Engine::Core::RenderableComponent>();
  renderable->renderer_id = "tests/model_prewarm_renderer";
  renderable->visible = true;

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.entity = &entity;
  ctx.template_prewarm = true;
  ctx.force_single_soldier = true;
  ctx.force_humanoid_lod = true;
  ctx.forced_humanoid_lod = Render::Creature::CreatureLOD::Minimal;

  Render::GL::TemplateRecorder recorder;
  recorder.rigged_mesh_cache().clear();
  Render::Creature::RuntimeBakeAllowScope const allow_prewarm_bakes;
  renderer.render(ctx, recorder);

  EXPECT_GT(recorder.rigged_mesh_cache().size(), 0U);
  EXPECT_TRUE(recorder.commands().empty());
}

TEST(HumanoidPrepare, PoseLayerNeverRunsDuringRuntimePreparation) {
  class PoseLayerRenderer final : public Render::GL::HumanoidRendererBase {
  public:
    PoseLayerRenderer()
        : Render::GL::HumanoidRendererBase(make_visual_spec()) {}

    static auto make_visual_spec() -> Render::Creature::Pipeline::UnitVisualSpec {
      Render::Creature::Pipeline::UnitVisualSpec s{};
      s.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
      s.debug_name = "tests/pose_layer_renderer";
      s.archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;

      s.animation_manifest.pose_policy =
          Render::Humanoid::HumanoidPosePolicy::SkeletonProportions;
      return s;
    }
  };

  PoseLayerRenderer const renderer;
  Render::GL::AnimationInputs const anim{};
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Render::GL::HumanoidPose pose{};
  pose.neck_base = QVector3D(0.0F, 1.4F, 0.0F);
  pose.head_pos = QVector3D(0.0F, 1.6F, 0.0F);
  const Render::GL::HumanoidPose untouched = pose;

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      renderer, ctx, anim, test_runtime(0U), prep);

  ctx.template_prewarm = true;
  prep.clear();
  Render::Humanoid::prepare_humanoid_instances(
      renderer, ctx, anim, test_runtime(0U), prep);

  EXPECT_FLOAT_EQ(pose.head_pos.y(), untouched.head_pos.y());
  Render::Entity::apply_humanoid_pose_policy(
      Render::Humanoid::HumanoidPosePolicy::SkeletonProportions, {}, pose);
  EXPECT_LT(pose.head_pos.y(), untouched.head_pos.y());
}

TEST(HumanoidPrepare, MixedBatchOnlySubmitsMainRows) {
  using namespace Render::Creature::Pipeline;

  CountingSubmitter sink;
  CreaturePreparationResult prep;
  for (int i = 0; i < 5; ++i) {
    Render::Creature::CreatureRenderRequest req{};
    req.archetype = Render::Creature::ArchetypeRegistry::k_humanoid_base;
    req.state = Render::Creature::AnimationStateId::Idle;
    req.lod = Render::Creature::CreatureLOD::Full;
    req.pass = (i % 2 == 0) ? RenderPassIntent::Main : RenderPassIntent::Shadow;
    req.seed = static_cast<std::uint32_t>(i + 1);
    req.world_already_grounded = true;
    prep.bodies.add_request(req);
  }
  const auto stats = submit_preparation(prep, sink);

  EXPECT_EQ(stats.entities_submitted, 3U);
}

TEST(HumanoidPrepare, TemplatePrewarmSamplingLeavesPersistentAnimationStateUntouched) {
  Engine::Core::StandaloneEntity entity_scratch(7);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* humanoid_state =
      entity.add_component<Render::Creature::HumanoidAnimationStateComponent>();
  ASSERT_NE(humanoid_state, nullptr);
  humanoid_state->initialized = true;
  humanoid_state->idle_duration = 2.0F;
  humanoid_state->last_sample_time = 4.0F;
  humanoid_state->locomotion.initialized = true;
  humanoid_state->locomotion.phase = 0.35F;

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.entity = &entity;
  ctx.animation_time = 6.0F;
  ctx.template_prewarm = true;

  auto const anim = Render::GL::sample_anim_state(ctx);

  EXPECT_FLOAT_EQ(anim.idle_duration, 4.0F);
  EXPECT_FLOAT_EQ(humanoid_state->idle_duration, 2.0F);
  EXPECT_FLOAT_EQ(humanoid_state->last_sample_time, 4.0F);
  EXPECT_FLOAT_EQ(humanoid_state->locomotion.phase, 0.35F);
}

TEST(HumanoidPrepare, TemplatePrewarmRenderLeavesHumanoidAnimationStateUntouched) {
  ModelPrewarmRenderer const renderer;
  Engine::Core::StandaloneEntity entity_scratch(9);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>();
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->owner_id = 1;
  unit->max_health = 100;
  unit->health = 100;

  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);
  transform->position = {0.0F, 0.0F, 0.0F};
  transform->rotation = {0.0F, 0.0F, 0.0F};
  transform->scale = {1.0F, 1.0F, 1.0F};

  auto* humanoid_state =
      entity.add_component<Render::Creature::HumanoidAnimationStateComponent>();
  ASSERT_NE(humanoid_state, nullptr);
  humanoid_state->initialized = true;
  humanoid_state->idle_duration = 1.5F;
  humanoid_state->last_sample_time = 5.0F;
  humanoid_state->locomotion.initialized = true;
  humanoid_state->locomotion.phase = 0.42F;
  humanoid_state->locomotion.phase_bias = 0.11F;
  humanoid_state->locomotion.filtered_speed = 0.65F;
  humanoid_state->locomotion.filtered_acceleration = -0.25F;
  humanoid_state->locomotion.filtered_turn = 0.30F;

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.entity = &entity;
  ctx.template_prewarm = true;
  ctx.force_single_soldier = true;
  ctx.animation_time = 8.0F;

  Render::GL::TemplateRecorder recorder;
  renderer.render(ctx, recorder);

  EXPECT_FLOAT_EQ(humanoid_state->idle_duration, 1.5F);
  EXPECT_FLOAT_EQ(humanoid_state->last_sample_time, 5.0F);
  EXPECT_FLOAT_EQ(humanoid_state->locomotion.phase, 0.42F);
  EXPECT_FLOAT_EQ(humanoid_state->locomotion.phase_bias, 0.11F);
  EXPECT_FLOAT_EQ(humanoid_state->locomotion.filtered_speed, 0.65F);
  EXPECT_FLOAT_EQ(humanoid_state->locomotion.filtered_acceleration, -0.25F);
  EXPECT_FLOAT_EQ(humanoid_state->locomotion.filtered_turn, 0.30F);
}

TEST(HumanoidPrepare, FogHiddenMemberIsRejectedBeforeBodyPreparation) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(422);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(transform, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  transform->position = {0.0F, 0.0F, 0.0F};
  ctx.entity = &entity;

  Game::Map::VisibilityService::Snapshot snapshot;
  snapshot.initialized = true;
  snapshot.width = 3;
  snapshot.height = 3;
  snapshot.tile_size = 1.0F;
  snapshot.half_width = 1.0F;
  snapshot.half_height = 1.0F;
  snapshot.cells.assign(
      9U, static_cast<std::uint8_t>(Game::Map::VisibilityState::Explored));
  Render::GL::SubmissionVisibilityPolicy visibility_policy;
  visibility_policy.reset(nullptr, &snapshot);
  ctx.submission_visibility = &visibility_policy;
  ctx.submission_fog_mode = Render::GL::SubmissionFogMode::VisibleOnly;

  auto& runtime = test_runtime(0U);
  runtime.reset_stats();
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, Render::GL::AnimationInputs{}, runtime, prep);

  EXPECT_TRUE(prep.bodies.requests().empty());
  EXPECT_EQ(runtime.stats.soldiers_skipped_fog, 1U);
}

TEST(HumanoidPrepare, SoldierUsesCentralFrustumGuardBandAtScreenEdge) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(423);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(transform, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  transform->position = {3.8F, 0.0F, 0.0F};
  ctx.entity = &entity;

  Render::GL::Camera camera;
  camera.set_perspective(60.0F, 1.0F, 0.1F, 100.0F);
  camera.look_at(
      QVector3D(0.0F, 0.0F, 5.0F), QVector3D(0.0F, 0.0F, 0.0F), QVector3D(0, 1, 0));
  ASSERT_FALSE(camera.is_in_frustum(
      QVector3D(transform->position.x, transform->position.y, transform->position.z),
      0.6F));

  Render::GL::SubmissionVisibilityPolicy visibility_policy;
  visibility_policy.reset(&camera, nullptr);
  ctx.camera = &camera;
  ctx.submission_visibility = &visibility_policy;
  ctx.submission_fog_mode = Render::GL::SubmissionFogMode::Ignore;

  Render::GL::reset_humanoid_render_stats();
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, Render::GL::AnimationInputs{}, test_runtime(0U), prep);

  EXPECT_EQ(prep.bodies.requests().size(), 1U);
  EXPECT_EQ(Render::GL::get_humanoid_render_stats().soldiers_skipped_frustum, 0U);
}

} // namespace
