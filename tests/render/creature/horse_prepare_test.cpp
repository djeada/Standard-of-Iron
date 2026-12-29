

#include <QMatrix4x4>
#include <QVector3D>

#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <optional>
#include <set>
#include <vector>

#include "animation/bpat/bpat_format.h"
#include "animation/bpat/bpat_registry.h"
#include "animation/horse_gait_manifest.h"
#include "game/core/component_core.h"
#include "game/core/entity.h"
#include "game/map/biome_settings.h"
#include "game/map/ground_type.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/horse/dimensions.h"
#include "render/creature/horse/horse_clip_contact.h"
#include "render/creature/horse/horse_motion.h"
#include "render/creature/horse/horse_renderer_base.h"
#include "render/creature/horse/horse_source_asset.h"
#include "render/creature/horse/horse_spec.h"
#include "render/creature/horse/prepare.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/pipeline/creature_render_state.h"
#include "render/creature/pipeline/preparation_common.h"
#include "render/creature/pipeline/prepared_submit.h"
#include "render/creature/runtime_bake_guard.h"
#include "render/creature/species/animation_state_components.h"
#include "render/frame/draw_commands.h"
#include "render/frame/submitter.h"
#include "render/frame/world_view.h"
#include "render/profiling/asset_counters.h"
#include "render/scene/template_recorder.h"
#include "tests/render/test_asset_paths.h"

namespace {

class NullSubmitter : public Render::GL::ISubmitter {
public:
  int rigged_calls{0};
  void mesh(Render::GL::Mesh*,
            const QMatrix4x4&,
            const QVector3D&,
            Render::GL::Texture*,
            float,
            int) override {}
  void rigged(const Render::GL::RiggedCreatureCmd&) override { ++rigged_calls; }
  void cylinder(
      const QVector3D&, const QVector3D&, float, const QVector3D&, float) override {}
  void ground_marker(const Render::GL::GroundMarkerCmd&) override {}
  void grid(const QMatrix4x4&, const QVector3D&, float, float, float) override {}
  void selection_smoke(const QMatrix4x4&, const QVector3D&, float) override {}
  void healing_beam(const QVector3D&,
                    const QVector3D&,
                    const QVector3D&,
                    float,
                    float,
                    float,
                    float) override {}
  void healer_aura(const QVector3D&, const QVector3D&, float, float, float) override {}
  void combat_dust(const QVector3D&, const QVector3D&, float, float, float) override {}
  void stone_impact(const QVector3D&, const QVector3D&, float, float, float) override {}
  void mode_indicator(const QMatrix4x4&, int, const QVector3D&, float) override {}
};

struct ScopedFlatTerrain {
  explicit ScopedFlatTerrain(float height) {
    auto& terrain = Game::Map::TerrainService::instance();
    std::vector<float> const heights(9, height);
    std::vector<Game::Map::TerrainType> const terrain_types(
        9, Game::Map::TerrainType::Flat);
    terrain.restore_from_serialized(
        3, 3, 1.0F, heights, terrain_types, {}, {}, {}, Game::Map::BiomeSettings{});
  }

  ~ScopedFlatTerrain() { Game::Map::TerrainService::instance().clear(); }
};

auto wrap_phase(float phase) -> float {
  phase = std::fmod(phase, 1.0F);
  if (phase < 0.0F) {
    phase += 1.0F;
  }
  return phase;
}

auto phase_distance(float a, float b) -> float {
  float const delta = std::abs(wrap_phase(a) - wrap_phase(b));
  return std::min(delta, 1.0F - delta);
}

TEST(HorsePrepare, MakePreparedHorseRowStampsKindAndPass) {
  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Horse;

  QMatrix4x4 const world;
  const auto row = Render::Creature::Pipeline::make_prepared_creature_row(
      spec,
      Render::Creature::Pipeline::CreatureKind::Horse,
      world,
      11,
      Render::Creature::CreatureLOD::Minimal,
      0,
      Render::Creature::Pipeline::RenderPassIntent::Shadow);

  EXPECT_EQ(row.spec.kind, Render::Creature::Pipeline::CreatureKind::Horse);
  EXPECT_EQ(row.lod, Render::Creature::CreatureLOD::Minimal);
  EXPECT_EQ(row.pass, Render::Creature::Pipeline::RenderPassIntent::Shadow);
  EXPECT_EQ(row.seed, 11U);
}

TEST(HorsePrepare, ShadowHorseRowProducesNoDraw) {
  NullSubmitter sink;
  Render::Creature::Pipeline::CreaturePreparationResult prep;
  Render::Creature::CreatureRenderRequest req{};
  req.archetype = Render::Creature::ArchetypeRegistry::k_horse_base;
  req.state = Render::Creature::AnimationStateId::Idle;
  req.lod = Render::Creature::CreatureLOD::Full;
  req.pass = Render::Creature::Pipeline::RenderPassIntent::Shadow;
  req.world_already_grounded = true;
  prep.bodies.add_request(req);
  (void)Render::Creature::Pipeline::submit_preparation(prep, sink);

  EXPECT_EQ(sink.rigged_calls, 0);
}

TEST(HorsePrepare, MainHorseRowProducesEntitySubmission) {
  NullSubmitter sink;
  Render::Creature::Pipeline::CreaturePreparationResult prep;
  Render::Creature::CreatureRenderRequest req{};
  req.archetype = Render::Creature::ArchetypeRegistry::k_horse_base;
  req.state = Render::Creature::AnimationStateId::Idle;
  req.lod = Render::Creature::CreatureLOD::Full;
  req.pass = Render::Creature::Pipeline::RenderPassIntent::Main;
  req.world_already_grounded = true;
  prep.bodies.add_request(req);
  const auto stats = Render::Creature::Pipeline::submit_preparation(prep, sink);

  EXPECT_EQ(stats.entities_submitted, 1U);
}

class ModelRecorder final : public Render::GL::TemplateRecorder {
public:
  void rigged(const Render::GL::RiggedCreatureCmd& cmd) override {
    models.push_back(cmd.mesh);
    poses.push_back(cmd.bone_palette);
  }

  std::vector<const Render::GL::RiggedMesh*> models;
  std::vector<const QMatrix4x4*> poses;
};

TEST(HorsePrepare, TemplatePrewarmRenderWarmsTheModelCache) {
  auto const root = TestAssets::find_creature_assets_dir("horse.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }
  auto& bpat = Render::Creature::Bpat::BpatRegistry::instance();
  ASSERT_TRUE(
      bpat.load_species(Render::Creature::Bpat::k_species_horse, root + "/horse.bpat"));

  Render::GL::HorseRendererBase const renderer;
  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::MountedSwordsman;
  unit->owner_id = 1;
  unit->max_health = 100;
  unit->health = 100;
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  transform->position = {0.0F, 0.0F, 0.0F};
  transform->rotation = {0.0F, 0.0F, 0.0F};
  transform->scale = {1.0F, 1.0F, 1.0F};
  auto* renderable = entity.add_component<Engine::Core::RenderableComponent>();
  renderable->visible = true;

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.entity = &entity;
  ctx.template_prewarm = true;

  Render::GL::AnimationInputs const anim{};
  Render::GL::HumanoidAnimationContext const rider_ctx{};
  Render::GL::HorseProfile profile = Render::GL::make_horse_profile(
      17U, QVector3D(0.4F, 0.3F, 0.2F), QVector3D(0.6F, 0.1F, 0.1F));
  Render::GL::TemplateRecorder recorder;
  Render::Creature::RuntimeBakeAllowScope const runtime_bake_scope;
  recorder.rigged_mesh_cache().clear();

  renderer.render(ctx, anim, rider_ctx, profile, nullptr, recorder);

  EXPECT_GT(recorder.rigged_mesh_cache().size(), 0U);
  EXPECT_TRUE(recorder.commands().empty());
}

// Every new pose used to bring a model of its own, which the graphics driver had to
// make room for in the middle of a cavalry charge.
TEST(HorsePrepare, AFarHorseShowsAllItsPosesWithOneModel) {
  auto const root = TestAssets::find_creature_assets_dir("horse.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }
  auto& bpat = Render::Creature::Bpat::BpatRegistry::instance();
  ASSERT_TRUE(
      bpat.load_species(Render::Creature::Bpat::k_species_horse, root + "/horse.bpat"));

  Render::GL::HorseRendererBase const renderer;
  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::MountedSwordsman;
  unit->owner_id = 1;
  unit->max_health = 100;
  unit->health = 100;
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  transform->position = {0.0F, 0.0F, 0.0F};
  transform->rotation = {0.0F, 0.0F, 0.0F};
  transform->scale = {1.0F, 1.0F, 1.0F};
  auto* renderable = entity.add_component<Engine::Core::RenderableComponent>();
  renderable->visible = true;

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.entity = &entity;

  Render::GL::HorseProfile profile = Render::GL::make_horse_profile(
      17U, QVector3D(0.4F, 0.3F, 0.2F), QVector3D(0.6F, 0.1F, 0.1F));
  ModelRecorder recorder;
  Render::Creature::RuntimeBakeAllowScope const loading;
  auto const draw_at = [&](float time) {
    Render::GL::AnimationInputs anim{};
    anim.time = time;
    ctx.animation_time = time;
    Render::GL::HumanoidAnimationContext rider_ctx{};
    rider_ctx.inputs = anim;
    renderer.render(ctx,
                    anim,
                    rider_ctx,
                    profile,
                    nullptr,
                    recorder,
                    Render::Creature::CreatureLOD::Minimal);
  };

  draw_at(0.0F);
  ASSERT_FALSE(recorder.models.empty());
  std::size_t const models = recorder.rigged_mesh_cache().size();
  auto const built = Render::Profiling::asset_counters().total(
      Render::Profiling::AssetCounter::RiggedMeshConstructed);
  for (int step = 1; step <= 60; ++step) {
    draw_at(static_cast<float>(step) * 0.05F);
  }

  EXPECT_EQ(std::set(recorder.models.begin(), recorder.models.end()).size(), 1U);
  EXPECT_GT(std::set(recorder.poses.begin(), recorder.poses.end()).size(), 10U);
  EXPECT_EQ(recorder.rigged_mesh_cache().size(), models);
  EXPECT_EQ(Render::Profiling::asset_counters().total(
                Render::Profiling::AssetCounter::RiggedMeshConstructed),
            built);
}

TEST(HorsePrepare, MinimalPreparationSnapsHorseHoofContactToTerrainHeight) {
  ScopedFlatTerrain const terrain(1.9F);

  Render::GL::HorseRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.model.translate(-0.3F, 6.0F, 0.45F);

  Render::GL::HorseProfile profile = Render::GL::make_horse_profile(
      17U, QVector3D(0.4F, 0.3F, 0.2F), QVector3D(0.6F, 0.1F, 0.1F));

  Render::GL::AnimationInputs const anim{};
  Render::GL::HumanoidAnimationContext const rider_ctx{};
  Render::Horse::HorsePreparation prep;
  Render::Horse::prepare_horse_render(owner.visual_spec(),
                                      ctx,
                                      anim,
                                      rider_ctx,
                                      profile,
                                      nullptr,
                                      Render::Creature::CreatureLOD::Minimal,
                                      prep);

  auto const requests = prep.bodies.requests();
  ASSERT_EQ(requests.size(), 1U);

  float const hoof_contact_y =
      Render::Creature::Pipeline::horse_clip_contact_y(0U, 0.0F).value_or(0.0F);

  EXPECT_NEAR(requests[0].world.map(QVector3D(0.0F, 0.0F, 0.0F)).y(),
              1.9F - hoof_contact_y,
              0.01F);
  EXPECT_NEAR(
      requests[0].world.map(QVector3D(0.0F, hoof_contact_y, 0.0F)).y(), 1.9F, 0.01F);
}

TEST(HorsePrepare, RaisedSupportIsInWorldMetresAndDoesNotPitchWithTheHillBelow) {
  ScopedFlatTerrain const terrain(0.0F);
  auto& map = Game::Map::TerrainService::instance();
  std::vector<float> const heights{0, 0, 0, 0.5F, 0.5F, 0.5F, 1, 1, 1};
  std::vector<Game::Map::TerrainType> const types(9, Game::Map::TerrainType::Hill);
  map.restore_from_serialized(
      3, 3, 1.0F, heights, types, {}, {}, {}, Game::Map::BiomeSettings{});

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.model.scale(0.8F);
  Render::GL::HorseMotionSample const motion{};
  Render::GL::AnimationInputs const anim{};
  auto const grounded = Render::Horse::grounded_horse_world(ctx, anim, motion);
  auto const raised = Render::Horse::grounded_horse_world(ctx, anim, motion, 1.2F);
  ASSERT_GT(std::abs(grounded(1, 2)), 0.05F);
  EXPECT_NEAR(raised(1, 2), 0.0F, 1.0e-5F);
  EXPECT_NEAR(raised(1, 3) - grounded(1, 3), 1.2F, 1.0e-5F);
}

TEST(HorsePrepare, DistantHorseKeepsTheSameBlendAsItsSaddle) {
  using Render::Creature::AnimationStateId;
  Render::GL::HorseRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  auto profile = Render::GL::make_horse_profile(17U, {}, {});
  Render::GL::HorseMotionSample motion{};
  motion.playback_gait_type = Render::GL::GaitType::GALLOP;
  motion.phase = 0.6F;
  motion.outgoing = {.gait = Render::GL::GaitType::WALK, .phase = 0.45F};
  motion.outgoing_weight = 0.4F;
  Render::Horse::HorsePreparation prep;
  Render::Horse::prepare_horse_render(owner.visual_spec(),
                                      ctx,
                                      {},
                                      {},
                                      profile,
                                      &motion,
                                      Render::Creature::CreatureLOD::Minimal,
                                      prep,
                                      std::nullopt,
                                      &ctx.model);
  ASSERT_EQ(prep.bodies.requests().size(), 1U);
  auto const& request = prep.bodies.requests().front();
  EXPECT_TRUE(request.has_animated_attachment);
  EXPECT_EQ(request.state, AnimationStateId::Run);
  EXPECT_FLOAT_EQ(request.phase, motion.phase);
  EXPECT_EQ(request.full_body_blend.state, AnimationStateId::Walk);
  EXPECT_FLOAT_EQ(request.full_body_blend.phase, motion.outgoing.phase);
  EXPECT_FLOAT_EQ(request.full_body_blend.weight, motion.outgoing_weight);
}

TEST(AnimationCoreHorseGaitManifest, SelectionUsesHysteresisAroundGaitBands) {
  using Animation::HorseGaitType;

  EXPECT_EQ(Animation::resolve_horse_desired_gait({
                .has_locomotion_input = false,
                .anim_has_motion = false,
                .speed = 4.0F,
                .anchor = HorseGaitType::Trot,
            }),
            HorseGaitType::Idle);

  EXPECT_EQ(Animation::resolve_horse_desired_gait({
                .has_locomotion_input = true,
                .anim_has_motion = true,
                .speed = 1.4F,
                .anchor = HorseGaitType::Idle,
            }),
            HorseGaitType::Walk);

  EXPECT_EQ(Animation::resolve_horse_desired_gait({
                .has_locomotion_input = true,
                .anim_has_motion = true,
                .speed = 6.2F,
                .anchor = HorseGaitType::Idle,
            }),
            HorseGaitType::Canter);

  EXPECT_EQ(Animation::resolve_horse_desired_gait({
                .has_locomotion_input = true,
                .anim_has_motion = false,
                .speed = 2.5F,
                .anchor = HorseGaitType::Trot,
            }),
            HorseGaitType::Walk);
}

TEST(AnimationCoreHorseGaitManifest, TransitionPreservesPlaybackExitIntent) {
  using Animation::HorseGaitType;

  auto const entering = Animation::resolve_horse_gait_transition({
      .current = HorseGaitType::Idle,
      .target = HorseGaitType::Idle,
      .transition_progress = 1.0F,
      .transition_start_time = 0.0F,
      .sample_time = 2.0F,
      .desired = HorseGaitType::Walk,
      .idle_bob_intensity = 1.0F,
      .transition_duration = 0.30F,
  });
  EXPECT_EQ(entering.current, HorseGaitType::Idle);
  EXPECT_EQ(entering.target, HorseGaitType::Walk);
  EXPECT_FLOAT_EQ(entering.transition_progress, 0.0F);
  EXPECT_FLOAT_EQ(entering.transition_start_time, 2.0F);
  EXPECT_EQ(Animation::horse_playback_gait_for_transition(
                entering.current, entering.target, true),
            HorseGaitType::Walk);

  auto const exiting = Animation::resolve_horse_gait_transition({
      .current = HorseGaitType::Walk,
      .target = HorseGaitType::Walk,
      .transition_progress = 1.0F,
      .transition_start_time = 2.0F,
      .sample_time = 2.1F,
      .desired = HorseGaitType::Idle,
      .idle_bob_intensity = 2.0F,
      .transition_duration = 0.30F,
  });
  EXPECT_EQ(exiting.current, HorseGaitType::Walk);
  EXPECT_EQ(exiting.target, HorseGaitType::Idle);
  EXPECT_FLOAT_EQ(exiting.transition_progress, 0.0F);
  EXPECT_FLOAT_EQ(exiting.idle_bob_intensity, 1.5F);
  EXPECT_EQ(Animation::horse_playback_gait_for_transition(
                exiting.current, exiting.target, true),
            HorseGaitType::Walk);
}

TEST(HorsePrepare, MoveToIdleTransitionKeepsLocomotionPoseActiveUntilBlendEnds) {
  Render::GL::HorseProfile const profile = Render::GL::make_horse_profile(
      17U, QVector3D(0.4F, 0.3F, 0.2F), QVector3D(0.6F, 0.1F, 0.1F));

  Render::Creature::HorseAnimationStateComponent state{};
  Render::GL::HumanoidAnimationContext rider_ctx{};
  rider_ctx.gait.state = Render::GL::HumanoidMotionState::Walk;
  rider_ctx.gait.speed = 1.8F;
  rider_ctx.gait.normalized_speed = 0.45F;
  rider_ctx.gait.cycle_time = 1.0F;
  rider_ctx.gait.cycle_phase = 0.35F;

  Render::GL::AnimationInputs moving_anim{};
  moving_anim.time = 0.0F;
  moving_anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  (void)Render::GL::evaluate_horse_motion(profile, moving_anim, rider_ctx, &state);
  moving_anim.time = 0.4F;
  auto const moving_sample =
      Render::GL::evaluate_horse_motion(profile, moving_anim, rider_ctx, &state);
  EXPECT_EQ(moving_sample.gait_type, Render::GL::GaitType::WALK);
  EXPECT_EQ(moving_sample.playback_gait_type, Render::GL::GaitType::WALK);

  rider_ctx.gait.state = Render::GL::HumanoidMotionState::Idle;
  rider_ctx.gait.speed = 0.0F;
  rider_ctx.gait.normalized_speed = 0.0F;
  rider_ctx.gait.cycle_time = 0.0F;
  Render::GL::AnimationInputs idle_anim{};
  idle_anim.time = 0.45F;
  idle_anim.movement_state = Render::Creature::MovementAnimationState::Idle;

  auto const stop_sample =
      Render::GL::evaluate_horse_motion(profile, idle_anim, rider_ctx, &state);

  EXPECT_EQ(stop_sample.gait_type, Render::GL::GaitType::WALK);
  EXPECT_EQ(stop_sample.playback_gait_type, Render::GL::GaitType::WALK);
  EXPECT_TRUE(stop_sample.is_moving);
}

TEST(HorsePrepare, AHorseGetsIntoItsGallopAndIntoALeapWithoutASnap) {
  constexpr float k_dt = 1.0F / 60.0F;
  auto const profile = Render::GL::make_horse_profile(0U, {}, {});
  Render::Creature::HorseAnimationStateComponent state{};
  Render::GL::HumanoidAnimationContext going{};
  going.gait.state = Render::GL::HumanoidMotionState::Walk;
  Render::GL::AnimationInputs inputs{};
  inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  inputs.time = 1.0F;
  auto const seat = [&] {
    auto const motion =
        Render::GL::evaluate_horse_motion(profile, inputs, going, &state, 0.66F);
    auto frame = Render::GL::compute_mount_frame(profile);
    EXPECT_TRUE(Render::GL::apply_authored_horse_mount_pose(motion, frame));
    return frame.seat_position;
  };
  auto last = seat();
  int changes = 0;
  for (int i = 0; i < 360; ++i) {
    inputs.time += k_dt;
    // From a walk into a gallop, over something, and on.
    going.gait.speed = i < 60 ? 2.0F : 8.8F;
    going.gait.is_airborne = i >= 200 && i < 260;
    going.gait.cycle_phase = static_cast<float>(i - 200) / 60.0F;
    auto const now = seat();
    EXPECT_LT((now - last).length(), 0.09F) << "the saddle snaps at frame " << i;
    changes += state.clip_changed_at == inputs.time ? 1 : 0;
    last = now;
  }
  EXPECT_GE(changes, 3) << "it never changed its clip, so this shows nothing";
}

TEST(HorsePrepare, RiderStrikesAndRecoveryKeepTheLegsAndSaddleInStride) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::MovementAnimationState;
  using Render::GL::CombatAnimPhase;
  auto const profile = Render::GL::make_horse_profile(17U, {}, {});
  for (bool const gallop : {false, true}) {
    Render::Creature::HorseAnimationStateComponent state{};
    Render::GL::HumanoidAnimationContext rider{};
    rider.gait.speed = gallop ? 9.0F : 2.0F;
    Render::GL::AnimationInputs anim{};
    anim.movement_state =
        gallop ? MovementAnimationState::Run : MovementAnimationState::Walk;
    float phase = Render::GL::evaluate_horse_motion(profile, anim, rider, &state).phase;
    for (int i = 1; i <= 60; ++i) {
      anim.time = static_cast<float>(i) / 60.0F;
      anim.is_attacking = i <= 20;
      anim.combat_phase = i <= 20   ? CombatAnimPhase::Strike
                          : i <= 40 ? CombatAnimPhase::Recover
                                    : CombatAnimPhase::Idle;
      auto const motion =
          Render::GL::evaluate_horse_motion(profile, anim, rider, &state);
      ASSERT_EQ(Render::GL::horse_state_of(motion.clip()),
                gallop ? AnimationStateId::Run : AnimationStateId::Walk);
      EXPECT_FLOAT_EQ(motion.outgoing_weight, 0.0F);
      EXPECT_GT(phase_distance(phase, motion.phase), 0.001F);
      phase = motion.phase;
      auto seat = Render::GL::compute_mount_frame(profile);
      auto expected = seat;
      ASSERT_TRUE(Render::GL::apply_authored_horse_mount_pose(motion, seat));
      ASSERT_TRUE(Render::Horse::horse_source_pose_mount_frame(
          gallop ? "Gallop" : "Walk", phase, expected));
      EXPECT_LT((seat.seat_position - expected.seat_position).length(), 1.0e-5F);
    }
  }
}

TEST(HorsePrepare, FirstStrideKeepsItsLeadFootAtDifferentSpeeds) {
  auto const first_two_steps = [](float speed) {
    Render::Creature::HorseAnimationStateComponent state{};
    Render::GL::HumanoidAnimationContext rider{};
    rider.gait.speed = speed;
    Render::GL::AnimationInputs anim{};
    anim.movement_state = speed > 3.0F ? Render::Creature::MovementAnimationState::Run
                                       : Render::Creature::MovementAnimationState::Walk;
    anim.time = 2.0F;
    auto const first = Render::GL::evaluate_horse_motion({}, anim, rider, &state);
    auto const repeated = Render::GL::evaluate_horse_motion({}, anim, rider, &state);
    EXPECT_FLOAT_EQ(first.phase, repeated.phase);
    anim.time += 0.05F;
    auto const next = Render::GL::evaluate_horse_motion({}, anim, rider, &state);
    return std::array{first.phase, phase_distance(first.phase, next.phase)};
  };
  auto const walk = first_two_steps(1.4F);
  auto const gallop = first_two_steps(8.4F);
  EXPECT_NEAR(walk[0], gallop[0], 1.0e-5F);
  EXPECT_NEAR(walk[1], 0.05F / Animation::horse_cycle_seconds_for_speed(1.4F), 1.0e-5F);
  EXPECT_NEAR(
      gallop[1], 0.05F / Animation::horse_cycle_seconds_for_speed(8.4F), 1.0e-5F);
}

TEST(HorsePrepare, FirstGallopUsesTheSameStrideClockAsCruising) {
  constexpr float k_speed = 9.0F;
  float const step = 1.0F / (60.0F * Animation::horse_cycle_seconds_for_speed(k_speed));
  for (bool const reverse : {false, true}) {
    Render::Creature::HorseAnimationStateComponent state{};
    Render::GL::HumanoidAnimationContext rider{};
    Render::GL::AnimationInputs anim{};
    (void)Render::GL::evaluate_horse_motion({}, anim, rider, &state);
    rider.gait.speed = k_speed;
    rider.gait.reverse_gait = reverse;
    anim.movement_state = Render::Creature::MovementAnimationState::Run;
    float phase = Render::GL::evaluate_horse_motion({}, anim, rider, &state).phase;
    for (int i = 1; i <= 30; ++i) {
      anim.time = static_cast<float>(i) / 60.0F;
      auto const motion = Render::GL::evaluate_horse_motion({}, anim, rider, &state);
      float const expected = phase + (reverse ? -step : step);
      ASSERT_LT(phase_distance(motion.phase, expected), 1.0e-5F) << "frame " << i;
      phase = motion.phase;
    }
  }
}

TEST(HorsePrepare, CancelingAnAttackReversesOnlyTheElapsedPartOfTheFade) {
  Render::Creature::HorseAnimationStateComponent state{};
  Render::GL::AnimationInputs anim{};
  auto const sample = [&](float time, bool attacking) {
    anim.time = time;
    anim.is_attacking = attacking;
    return Render::GL::evaluate_horse_motion({}, anim, {}, &state);
  };
  (void)sample(0.0F, false);
  (void)sample(0.01F, true);
  auto const attacking = sample(0.065F, true);
  ASSERT_GT(attacking.outgoing_weight, 0.5F);
  ASSERT_LT(attacking.outgoing_weight, 1.0F);

  auto const canceled = sample(0.065F, false);
  EXPECT_TRUE(canceled.outgoing.fighting);
  EXPECT_NEAR(canceled.outgoing_weight, 1.0F - attacking.outgoing_weight, 1.0e-5F);
  EXPECT_NEAR(canceled.phase, attacking.outgoing.phase, 1.0e-5F);
  EXPECT_NEAR(canceled.outgoing.phase, attacking.phase, 1.0e-5F);
  auto const settling = sample(0.090F, false);
  EXPECT_GT(settling.outgoing_weight, 0.0F);
  EXPECT_LT(settling.outgoing_weight, canceled.outgoing_weight);
  EXPECT_FLOAT_EQ(sample(0.121F, false).outgoing_weight, 0.0F);
}

TEST(HorsePrepare, RestartingPicksUpTheVisibleStepButALeapKeepsItsOwnClock) {
  Render::Creature::HorseAnimationStateComponent state{};
  state.current_gait = state.target_gait = Render::GL::GaitType::WALK;
  Render::GL::HumanoidAnimationContext rider{};
  Render::GL::AnimationInputs anim{};
  auto const sample = [&](float time) {
    anim.time = time;
    return Render::GL::evaluate_horse_motion({}, anim, rider, &state);
  };
  (void)sample(0.0F);
  (void)sample(0.31F);
  auto const stopped = sample(0.40F);
  ASSERT_FALSE(stopped.is_moving);
  ASSERT_GT(stopped.outgoing_weight, 0.0F);

  anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  auto const resumed = sample(0.40F);
  EXPECT_TRUE(resumed.is_moving);
  EXPECT_NEAR(resumed.phase, stopped.outgoing.phase, 1.0e-5F);
  EXPECT_NEAR(resumed.outgoing.phase, stopped.phase, 1.0e-5F);
  EXPECT_NEAR(resumed.outgoing_weight, 1.0F - stopped.outgoing_weight, 1.0e-5F);

  rider.gait.is_airborne = true;
  rider.gait.cycle_phase = 0.5F;
  anim.is_attacking = true;
  auto const leap = sample(0.41F);
  EXPECT_EQ(Render::GL::horse_state_of(leap.clip()),
            Render::Creature::AnimationStateId::Run);
  EXPECT_NEAR(leap.phase, 0.725F, 1.0e-5F);
  rider.gait.is_airborne = false;
  auto const landing = sample(0.42F);
  EXPECT_TRUE(landing.outgoing.leaping);
  EXPECT_FLOAT_EQ(landing.outgoing_weight, 1.0F);
  EXPECT_FLOAT_EQ(landing.outgoing.phase, leap.phase);
}

TEST(HorsePrepare, OneRiderOnTheMoveLeavesTheRestOfTheCompanyStanding) {
  Render::GL::HorseProfile const profile = Render::GL::make_horse_profile(
      17U, QVector3D(0.4F, 0.3F, 0.2F), QVector3D(0.6F, 0.1F, 0.1F));

  // A company is one entity. Its riders are prepared one after another each
  // frame, and one of them is still trotting to his place.
  constexpr std::size_t k_riders = 6U;
  constexpr std::size_t k_straggler = 2U;
  Render::Creature::HorseCompanyAnimationStateComponent company{};

  Render::GL::HumanoidAnimationContext trotting{};
  trotting.gait.state = Render::GL::HumanoidMotionState::Walk;
  trotting.gait.speed = 1.8F;
  trotting.gait.normalized_speed = 0.45F;
  trotting.gait.cycle_time = 1.0F;
  Render::GL::HumanoidAnimationContext standing{};

  for (int frame = 0; frame < 90; ++frame) {
    for (std::size_t rider = 0; rider < k_riders; ++rider) {
      bool const moving = rider == k_straggler;
      Render::GL::AnimationInputs anim{};
      anim.time = static_cast<float>(frame) / 30.0F;
      anim.movement_state = moving ? Render::Creature::MovementAnimationState::Walk
                                   : Render::Creature::MovementAnimationState::Idle;
      auto const sample = Render::GL::evaluate_horse_motion(
          profile, anim, moving ? trotting : standing, &company.horse(rider));
      if (moving) {
        if (frame > 30) {
          EXPECT_EQ(sample.gait_type, Render::GL::GaitType::WALK) << "frame " << frame;
        }
        continue;
      }
      EXPECT_FALSE(sample.is_moving)
          << "horse " << rider << " moved its legs at frame " << frame
          << " because another rider of the company was on the move";
      EXPECT_EQ(sample.gait_type, Render::GL::GaitType::IDLE);
    }
  }
  EXPECT_EQ(company.horses.size(), k_riders);
}

TEST(HorsePrepare, MoveToIdleTransitionKeepsBpatPhaseContinuous) {
  Render::GL::HorseProfile const profile = Render::GL::make_horse_profile(
      17U, QVector3D(0.4F, 0.3F, 0.2F), QVector3D(0.6F, 0.1F, 0.1F));

  Render::Creature::HorseAnimationStateComponent state{};
  Render::GL::HumanoidAnimationContext rider_ctx{};
  rider_ctx.gait.state = Render::GL::HumanoidMotionState::Walk;
  rider_ctx.gait.speed = 1.8F;
  rider_ctx.gait.normalized_speed = 0.45F;
  rider_ctx.gait.cycle_time = 1.0F;
  rider_ctx.gait.cycle_phase = 0.35F;

  Render::GL::AnimationInputs moving_anim{};
  moving_anim.time = 0.0F;
  moving_anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  (void)Render::GL::evaluate_horse_motion(profile, moving_anim, rider_ctx, &state);
  moving_anim.time = 0.4F;
  auto const moving_sample =
      Render::GL::evaluate_horse_motion(profile, moving_anim, rider_ctx, &state);

  rider_ctx.gait.state = Render::GL::HumanoidMotionState::Idle;
  rider_ctx.gait.speed = 0.0F;
  rider_ctx.gait.normalized_speed = 0.0F;
  rider_ctx.gait.cycle_time = 0.0F;

  Render::GL::AnimationInputs idle_anim{};
  idle_anim.time = 0.45F;
  idle_anim.movement_state = Render::Creature::MovementAnimationState::Idle;
  auto const stop_sample =
      Render::GL::evaluate_horse_motion(profile, idle_anim, rider_ctx, &state);

  float const expected_continuation =
      wrap_phase(moving_sample.phase + (idle_anim.time - moving_anim.time) / 1.1F);

  EXPECT_NEAR(stop_sample.phase, expected_continuation, 0.0001F);
}

TEST(HorsePrepare, MountOwnsItsLocomotionClockInsteadOfFollowingRiderLegPhase) {
  Render::GL::HorseProfile const profile = Render::GL::make_horse_profile(
      17U, QVector3D(0.4F, 0.3F, 0.2F), QVector3D(0.6F, 0.1F, 0.1F));

  Render::Creature::HorseAnimationStateComponent state{};
  state.current_gait = Render::GL::GaitType::WALK;
  state.target_gait = Render::GL::GaitType::WALK;
  state.gait_transition_progress = 1.0F;

  Render::GL::HumanoidAnimationContext rider_ctx{};
  rider_ctx.gait.state = Render::GL::HumanoidMotionState::Walk;
  rider_ctx.gait.speed = 1.8F;
  rider_ctx.gait.normalized_speed = 0.45F;
  rider_ctx.gait.cycle_time = 0.45F;
  rider_ctx.gait.cycle_phase = 0.05F;

  Render::GL::AnimationInputs anim{};
  anim.time = 3.0F;
  anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  auto const first =
      Render::GL::evaluate_horse_motion(profile, anim, rider_ctx, &state);

  anim.time += 1.0F / 60.0F;
  rider_ctx.gait.cycle_phase = 0.92F;
  auto const second =
      Render::GL::evaluate_horse_motion(profile, anim, rider_ctx, &state);

  float const advance = phase_distance(first.phase, second.phase);
  EXPECT_GT(advance, 0.0F);
  EXPECT_LT(advance, 0.03F);
}

TEST(HorsePrepare, AnInterruptedStartBlendsBackFromTheVisibleGait) {
  auto const profile = Render::GL::make_horse_profile(
      17U, QVector3D(0.4F, 0.3F, 0.2F), QVector3D(0.6F, 0.1F, 0.1F));
  Render::Creature::HorseAnimationStateComponent state{};
  Render::GL::HumanoidAnimationContext rider{};
  rider.gait.state = Render::GL::HumanoidMotionState::Walk;
  rider.gait.speed = 1.8F;
  Render::GL::AnimationInputs anim{};
  anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  (void)Render::GL::evaluate_horse_motion(profile, anim, rider, &state);
  anim.time = 0.15F;
  (void)Render::GL::evaluate_horse_motion(profile, anim, rider, &state);
  float const expected_lift =
      Render::GL::blend_gaits(
          Render::GL::gait_for_type(Render::GL::GaitType::IDLE, profile.gait),
          Render::GL::gait_for_type(Render::GL::GaitType::WALK, profile.gait),
          0.5F)
          .stride_lift;
  rider.gait.state = Render::GL::HumanoidMotionState::Idle;
  rider.gait.speed = 0.0F;
  anim.movement_state = Render::Creature::MovementAnimationState::Idle;
  auto const stopping = Render::GL::evaluate_horse_motion(profile, anim, rider, &state);
  EXPECT_TRUE(stopping.is_moving);
  EXPECT_EQ(stopping.playback_gait_type, Render::GL::GaitType::WALK);
  EXPECT_NEAR(state.transition_source.stride_lift, expected_lift, 1.0e-5F);
  EXPECT_GT(stopping.gait.stride_lift, 0.02F);
  anim.time = 0.5F;
  EXPECT_FALSE(
      Render::GL::evaluate_horse_motion(profile, anim, rider, &state).is_moving);
}

TEST(HorsePrepare, HorseGaitsMapToSharedWalkRunAnimationStates) {
  using Render::Creature::MovementAnimationState;

  EXPECT_EQ(Render::GL::movement_animation_for_horse_gait(Render::GL::GaitType::IDLE),
            MovementAnimationState::Idle);
  EXPECT_EQ(Render::GL::movement_animation_for_horse_gait(Render::GL::GaitType::WALK),
            MovementAnimationState::Walk);
  EXPECT_EQ(Render::GL::movement_animation_for_horse_gait(Render::GL::GaitType::TROT),
            MovementAnimationState::Run);
  EXPECT_EQ(Render::GL::movement_animation_for_horse_gait(Render::GL::GaitType::CANTER),
            MovementAnimationState::Run);
  EXPECT_EQ(Render::GL::movement_animation_for_horse_gait(Render::GL::GaitType::GALLOP),
            MovementAnimationState::Run);
}

TEST(HorsePrepare, MoveFromIdleTriggersPlaybackWalkImmediately) {
  Render::GL::HorseProfile const profile = Render::GL::make_horse_profile(
      17U, QVector3D(0.4F, 0.3F, 0.2F), QVector3D(0.6F, 0.1F, 0.1F));

  Render::Creature::HorseAnimationStateComponent state{};
  Render::GL::HumanoidAnimationContext rider_ctx{};
  rider_ctx.gait.state = Render::GL::HumanoidMotionState::Walk;
  rider_ctx.gait.speed = 1.8F;
  rider_ctx.gait.normalized_speed = 0.45F;
  rider_ctx.gait.cycle_time = 1.0F;
  rider_ctx.gait.cycle_phase = 0.10F;

  Render::GL::AnimationInputs moving_anim{};
  moving_anim.time = 0.0F;
  moving_anim.movement_state = Render::Creature::MovementAnimationState::Walk;

  auto const moving_sample =
      Render::GL::evaluate_horse_motion(profile, moving_anim, rider_ctx, &state);

  EXPECT_EQ(moving_sample.gait_type, Render::GL::GaitType::IDLE);
  EXPECT_EQ(moving_sample.playback_gait_type, Render::GL::GaitType::WALK);
  EXPECT_TRUE(moving_sample.is_moving);
}

TEST(HorsePrepare, FastMoveFromIdleTriggersPlaybackRunImmediately) {
  Render::GL::HorseProfile const profile = Render::GL::make_horse_profile(
      17U, QVector3D(0.4F, 0.3F, 0.2F), QVector3D(0.6F, 0.1F, 0.1F));

  Render::Creature::HorseAnimationStateComponent state{};
  Render::GL::HumanoidAnimationContext rider_ctx{};
  rider_ctx.gait.state = Render::GL::HumanoidMotionState::Run;
  rider_ctx.gait.speed = 6.2F;
  rider_ctx.gait.normalized_speed = 1.0F;
  rider_ctx.gait.cycle_time = 0.8F;
  rider_ctx.gait.cycle_phase = 0.15F;

  Render::GL::AnimationInputs moving_anim{};
  moving_anim.time = 0.0F;
  moving_anim.movement_state = Render::Creature::MovementAnimationState::Run;

  auto const moving_sample =
      Render::GL::evaluate_horse_motion(profile, moving_anim, rider_ctx, &state);

  EXPECT_EQ(moving_sample.gait_type, Render::GL::GaitType::IDLE);
  EXPECT_NE(moving_sample.playback_gait_type, Render::GL::GaitType::IDLE);
  EXPECT_EQ(
      Render::GL::movement_animation_for_horse_gait(moving_sample.playback_gait_type),
      Render::Creature::MovementAnimationState::Run);
}

TEST(HorsePrepare, ShadowBatchEmptyWithoutResources) {

  ScopedFlatTerrain const terrain(0.0F);

  Render::GL::HorseRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = true;
  Render::GL::AnimationInputs const anim{};
  Render::GL::HumanoidAnimationContext const rider_ctx{};
  Render::GL::HorseProfile profile = Render::GL::make_horse_profile(
      42U, QVector3D(0.5F, 0.3F, 0.2F), QVector3D(0.6F, 0.1F, 0.1F));

  Render::Horse::HorsePreparation prep;
  Render::Horse::prepare_horse_render(owner.visual_spec(),
                                      ctx,
                                      anim,
                                      rider_ctx,
                                      profile,
                                      nullptr,
                                      Render::Creature::CreatureLOD::Full,
                                      prep);

  EXPECT_TRUE(prep.shadow_batch.empty());
}

} // namespace

TEST(HorsePrepare, MeasuredCavalrySpeedSelectsTheGaitItActuallyTravelsAt) {
  Render::GL::HorseProfile const profile = Render::GL::make_horse_profile(
      23U, QVector3D(0.4F, 0.3F, 0.2F), QVector3D(0.6F, 0.1F, 0.1F));

  Render::Creature::HorseAnimationStateComponent state{};
  state.current_gait = Render::GL::GaitType::TROT;
  state.target_gait = Render::GL::GaitType::TROT;
  state.gait_transition_progress = 1.0F;

  Render::GL::HumanoidAnimationContext rider_ctx{};
  rider_ctx.gait.state = Render::GL::HumanoidMotionState::Run;
  rider_ctx.gait.speed = 4.0F;
  rider_ctx.gait.normalized_speed = 1.0F;

  Render::GL::AnimationInputs anim{};
  anim.time = 2.0F;
  anim.movement_state = Render::Creature::MovementAnimationState::Run;

  auto const sample =
      Render::GL::evaluate_horse_motion(profile, anim, rider_ctx, &state);

  EXPECT_EQ(sample.gait_type, Render::GL::GaitType::TROT);
}

TEST(HorsePrepare, MountCadenceFollowsTheGroundSpeedItIsGiven) {
  Render::GL::HorseProfile const profile = Render::GL::make_horse_profile(
      29U, QVector3D(0.4F, 0.3F, 0.2F), QVector3D(0.6F, 0.1F, 0.1F));

  auto sample_at = [&profile](float speed) {
    Render::Creature::HorseAnimationStateComponent state{};
    state.current_gait = Render::GL::GaitType::WALK;
    state.target_gait = Render::GL::GaitType::WALK;
    state.gait_transition_progress = 1.0F;

    Render::GL::HumanoidAnimationContext rider_ctx{};
    rider_ctx.gait.state = Render::GL::HumanoidMotionState::Walk;
    rider_ctx.gait.speed = speed;
    rider_ctx.gait.normalized_speed = 0.5F;

    Render::GL::AnimationInputs anim{};
    anim.time = 1.0F;
    anim.movement_state = Render::Creature::MovementAnimationState::Walk;
    return Render::GL::evaluate_horse_motion(profile, anim, rider_ctx, &state);
  };

  auto const at_band_top = sample_at(3.0F);
  auto const two_thirds = sample_at(2.0F);

  EXPECT_GT(two_thirds.gait.cycle_time, at_band_top.gait.cycle_time * 1.4F);
}
