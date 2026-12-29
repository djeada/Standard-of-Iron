

#include <QMatrix4x4>
#include <QVector3D>

#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <set>
#include <vector>

#include "animation/bpat/bpat_format.h"
#include "animation/bpat/bpat_registry.h"
#include "animation/elephant_gait_manifest.h"
#include "game/core/component_core.h"
#include "game/core/entity.h"
#include "game/map/biome_settings.h"
#include "game/map/ground_type.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/elephant/dimensions.h"
#include "render/creature/elephant/elephant_motion.h"
#include "render/creature/elephant/elephant_renderer_base.h"
#include "render/creature/elephant/elephant_source_asset.h"
#include "render/creature/elephant/elephant_spec.h"
#include "render/creature/elephant/prepare.h"
#include "render/creature/gpu/rigged_mesh_bake.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/pipeline/creature_render_state.h"
#include "render/creature/pipeline/prepared_submit.h"
#include "render/creature/runtime_bake_guard.h"
#include "render/creature/species/animation_state_components.h"
#include "render/frame/draw_commands.h"
#include "render/frame/submitter.h"
#include "render/frame/world_view.h"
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

auto make_test_elephant_profile() -> Render::GL::ElephantProfile {
  Render::GL::ElephantProfile profile{};
  profile.dims.body_length = 3.2F;
  profile.dims.body_width = 1.4F;
  profile.dims.body_height = 2.4F;
  profile.dims.barrel_center_y = 2.1F;
  profile.dims.neck_length = 1.0F;
  profile.dims.neck_width = 0.45F;
  profile.dims.head_length = 1.1F;
  profile.dims.head_width = 0.8F;
  profile.dims.head_height = 0.9F;
  profile.dims.trunk_length = 1.5F;
  profile.dims.trunk_base_radius = 0.18F;
  profile.dims.trunk_tip_radius = 0.05F;
  profile.dims.foot_radius = 0.24F;
  profile.dims.leg_length = 1.7F;
  profile.dims.howdah_height = 0.6F;
  profile.dims.idle_bob_amplitude = 0.05F;
  profile.dims.move_bob_amplitude = 0.12F;
  profile.gait.cycle_time = 1.4F;
  profile.gait.front_leg_phase = 0.0F;
  profile.gait.rear_leg_phase = 0.5F;
  profile.gait.stride_swing = 0.3F;
  profile.gait.stride_lift = 0.12F;
  return profile;
}

TEST(AnimationCoreElephantGaitManifest, LegPhaseOffsetsAndSwingProgressAreStable) {
  EXPECT_FLOAT_EQ(Animation::elephant_leg_phase_offset(0), 0.0F);
  EXPECT_FLOAT_EQ(Animation::elephant_leg_phase_offset(1), 0.5F);
  EXPECT_FLOAT_EQ(Animation::elephant_leg_phase_offset(2), 0.75F);
  EXPECT_FLOAT_EQ(Animation::elephant_leg_phase_offset(3), 0.25F);

  EXPECT_TRUE(Animation::elephant_leg_is_in_swing(0.01F, 0));
  EXPECT_NEAR(Animation::elephant_leg_swing_progress(0.01F, 0), 0.04F, 0.0001F);
  EXPECT_FALSE(Animation::elephant_leg_is_in_swing(0.30F, 0));
  EXPECT_FLOAT_EQ(Animation::elephant_leg_swing_progress(0.30F, 0), -1.0F);
}

TEST(AnimationCoreElephantGaitManifest, GaitStateInitializesAndAdvancesMovingCycle) {
  Animation::QuadrupedDimensions dims{};
  dims.body_width = 1.4F;
  dims.body_height = 2.4F;
  dims.body_length = 3.2F;
  dims.barrel_center_y = 2.1F;
  dims.idle_bob_amplitude = 0.05F;
  dims.move_bob_amplitude = 0.12F;

  Animation::QuadrupedGait gait{};
  gait.cycle_time = 1.4F;
  gait.stride_swing = 0.3F;
  gait.stride_lift = 0.12F;

  Animation::ElephantGaitState const idle = Animation::resolve_elephant_gait_state({
      .previous = {},
      .dimensions = dims,
      .gait = gait,
      .sample_time = 0.0F,
      .body_world_x = 0.0F,
      .body_world_z = 0.0F,
      .body_forward_z = 1.0F,
      .is_moving = false,
      .is_running = false,
  });

  EXPECT_TRUE(idle.initialized);
  EXPECT_FLOAT_EQ(idle.cycle_phase, 0.0F);
  for (const auto& leg : idle.legs) {
    EXPECT_FALSE(leg.in_swing);
    EXPECT_FLOAT_EQ(leg.swing_progress, 0.0F);
  }

  Animation::ElephantGaitState const moving = Animation::resolve_elephant_gait_state({
      .previous = idle,
      .dimensions = dims,
      .gait = gait,
      .sample_time = 0.01F,
      .body_world_x = 0.0F,
      .body_world_z = 0.0F,
      .body_forward_z = 1.0F,
      .is_moving = true,
      .is_running = false,
  });

  ASSERT_TRUE(moving.initialized);
  EXPECT_GT(moving.cycle_phase, 0.0F);
  EXPECT_TRUE(moving.legs[0].in_swing);
  EXPECT_GT(moving.legs[0].swing_target.z, moving.legs[0].swing_start.z);
  EXPECT_NE(moving.weight_shift_z, 0.0F);
}

TEST(ElephantPrepare, MakePreparedElephantRowStampsKindAndPass) {
  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Elephant;

  QMatrix4x4 const world;
  const auto row = Render::Creature::Pipeline::make_prepared_creature_row(
      spec,
      Render::Creature::Pipeline::CreatureKind::Elephant,
      world,
      23,
      Render::Creature::CreatureLOD::Minimal,
      0,
      Render::Creature::Pipeline::RenderPassIntent::Shadow);

  EXPECT_EQ(row.spec.kind, Render::Creature::Pipeline::CreatureKind::Elephant);
  EXPECT_EQ(row.lod, Render::Creature::CreatureLOD::Minimal);
  EXPECT_EQ(row.pass, Render::Creature::Pipeline::RenderPassIntent::Shadow);
  EXPECT_EQ(row.seed, 23U);
}

TEST(ElephantPrepare, ShadowElephantRowProducesNoDraw) {
  NullSubmitter sink;
  Render::Creature::Pipeline::CreaturePreparationResult prep;
  Render::Creature::CreatureRenderRequest req{};
  req.archetype = Render::Creature::ArchetypeRegistry::k_elephant_base;
  req.state = Render::Creature::AnimationStateId::Idle;
  req.lod = Render::Creature::CreatureLOD::Full;
  req.pass = Render::Creature::Pipeline::RenderPassIntent::Shadow;
  req.world_already_grounded = true;
  prep.bodies.add_request(req);
  (void)Render::Creature::Pipeline::submit_preparation(prep, sink);

  EXPECT_EQ(sink.rigged_calls, 0);
}

TEST(ElephantPrepare, MainElephantRowProducesEntitySubmission) {
  NullSubmitter sink;
  Render::Creature::Pipeline::CreaturePreparationResult prep;
  Render::Creature::CreatureRenderRequest req{};
  req.archetype = Render::Creature::ArchetypeRegistry::k_elephant_base;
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

TEST(ElephantPrepare, AFarElephantShowsAllItsPosesWithOneModel) {
  auto const root = TestAssets::find_creature_assets_dir("elephant.bpat");
  if (root.empty()) {
    GTEST_SKIP() << "baked .bpat assets not found";
  }
  auto& bpat = Render::Creature::Bpat::BpatRegistry::instance();
  ASSERT_TRUE(bpat.load_species(Render::Creature::Bpat::k_species_elephant,
                                root + "/elephant.bpat"));

  Render::GL::ElephantRendererBase const renderer;
  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::Elephant;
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

  Render::GL::ElephantProfile profile = make_test_elephant_profile();
  ModelRecorder recorder;
  Render::Creature::RuntimeBakeAllowScope const loading;
  auto const draw_at = [&](float time) {
    Render::GL::AnimationInputs anim{};
    anim.time = time;
    ctx.animation_time = time;
    renderer.render(ctx,
                    anim,
                    profile,
                    nullptr,
                    nullptr,
                    recorder,
                    Render::Creature::CreatureLOD::Minimal);
  };

  draw_at(0.0F);
  ASSERT_FALSE(recorder.models.empty());
  std::size_t const models = recorder.rigged_mesh_cache().size();
  for (int step = 1; step <= 60; ++step) {
    draw_at(static_cast<float>(step) * 0.05F);
  }

  EXPECT_EQ(std::set(recorder.models.begin(), recorder.models.end()).size(), 1U);
  EXPECT_GT(std::set(recorder.poses.begin(), recorder.poses.end()).size(), 10U);
  EXPECT_EQ(recorder.rigged_mesh_cache().size(), models);
}

TEST(ElephantPrepare, OnlyVeteransWearFittedTusksAndBrowArmourAtBothLods) {
  using namespace Render::Creature;
  using Render::Elephant::ElephantBone;
  Render::GL::ElephantRendererBase const renderer;
  auto profile = make_test_elephant_profile();
  Engine::Core::StandaloneEntity scratch(77);
  auto& entity = scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::Elephant;
  entity.add_component<Engine::Core::TransformComponent>();
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.entity = &entity;
  for (auto lod : {CreatureLOD::Full, CreatureLOD::Minimal}) {
    for (int rank : {0, 1}) {
      unit->rank = static_cast<std::uint8_t>(rank);
      Render::Elephant::ElephantPreparation prep;
      Render::Elephant::prepare_elephant_render(
          renderer, ctx, {}, profile, nullptr, nullptr, lod, prep);
      ASSERT_EQ(prep.bodies.requests().size(), 1U);
      const auto& request = prep.bodies.requests().front();
      if (rank == 0) {
        EXPECT_EQ(request.archetype, ArchetypeRegistry::k_elephant_base);
        continue;
      }

      const auto* desc = ArchetypeRegistry::instance().get(request.archetype);
      ASSERT_NE(desc, nullptr);
      BakeInput input{};
      input.attachments = desc->attachments_view();
      input.lod = lod;
      auto const gear = bake_rigged_mesh_cpu(input);
      bool left = false;
      bool right = false;
      bool brow = false;
      for (auto const& vertex : gear.vertices) {
        auto const& p = vertex.position_bone_local;
        left |= p[0] < -0.2F && p[2] > 1.25F;
        right |= p[0] > 0.2F && p[2] > 1.25F;
        brow |= p[1] > 1.40F && p[2] > 0.60F;
        EXPECT_EQ(vertex.bone_indices[0],
                  static_cast<std::uint8_t>(ElephantBone::Head));
        EXPECT_EQ(vertex.bone_indices[1],
                  static_cast<std::uint8_t>(ElephantBone::SourceBone012));
        EXPECT_GT(vertex.bone_weights[1], 0.0F);
        EXPECT_NEAR(vertex.bone_weights[0] + vertex.bone_weights[1], 1.0F, 1e-5F);
        EXPECT_EQ(vertex.color_role & k_role_polished_metal_flag,
                  k_role_polished_metal_flag);
        const auto role =
            static_cast<std::uint8_t>(vertex.color_role & ~k_role_polished_metal_flag);
        EXPECT_GT(role, Render::Elephant::k_elephant_role_count);
        EXPECT_LE(role, request.role_color_count);
      }
      EXPECT_TRUE(left && right && brow);
    }
  }
}

TEST(ElephantPrepare, MotionSampleCarriesResolvedRenderState) {
  Render::GL::ElephantProfile const profile = make_test_elephant_profile();
  Render::GL::AnimationInputs const anim{
      .time = 1.25F,
      .movement_state = Render::Creature::MovementAnimationState::Walk,
      .is_attacking = true,
      .is_melee = false,
      .is_in_hold_mode = false,
      .is_exiting_hold = false,
      .hold_exit_progress = 0.0F,
      .combat_phase = Render::GL::CombatAnimPhase::WindUp,
      .combat_phase_progress = 0.0F,
      .attack_variant = 0,
      .authored_action_phase = 0.3F,
      .is_hit_reacting = false,
      .hit_reaction_intensity = 0.0F,
      .is_healing = false,
      .healing_target_dx = 0.0F,
      .healing_target_dz = 0.0F,
      .is_constructing = false,
      .construction_progress = 0.0F,
  };

  float const baseline_cycle = profile.gait.cycle_time;
  Render::GL::HowdahAttachmentFrame const base_howdah =
      Render::GL::compute_howdah_frame(profile);

  Render::GL::ElephantMotionSample const motion =
      Render::GL::evaluate_elephant_motion(profile, anim);
  auto expected_howdah = base_howdah;
  ASSERT_TRUE(Render::Elephant::elephant_source_pose_howdah(
      "Angry", motion.phase, expected_howdah));

  EXPECT_FLOAT_EQ(motion.gait.cycle_time, baseline_cycle);
  EXPECT_FLOAT_EQ(profile.gait.cycle_time, baseline_cycle);
  EXPECT_NEAR(
      motion.howdah.howdah_center.y(), expected_howdah.howdah_center.y(), 0.0001F);
  EXPECT_NEAR(
      motion.howdah.seat_position.y(), expected_howdah.seat_position.y(), 0.0001F);
  EXPECT_NEAR(
      motion.barrel_center.y(), profile.dims.barrel_center_y + motion.bob, 0.0001F);
  EXPECT_NEAR(motion.barrel_center.x(), motion.body_sway, 0.0001F);
  EXPECT_GT(motion.chest_center.z(), motion.barrel_center.z());
  EXPECT_LT(motion.rump_center.z(), motion.barrel_center.z());
  EXPECT_GT(motion.head_center.z(), motion.neck_top.z());
  EXPECT_TRUE(motion.is_fighting);
}

TEST(ElephantPrepare, HerdOffsetsStaggerWalkingAndRestButPreserveActionTiming) {
  auto const profile = make_test_elephant_profile();
  Render::GL::AnimationInputs anim{};
  Animation::SoldierIndividuality const offset{.idle_phase_offset = 0.25F};
  auto sample = [&](Animation::SoldierIndividuality const& style) {
    return Render::GL::evaluate_elephant_motion(profile, anim, nullptr, 1.0F, style);
  };

  auto const idle = sample({});
  auto const other = sample(offset);
  EXPECT_NEAR(other.phase - idle.phase, 0.25F, 1.0e-5F);
  EXPECT_NE(idle.trunk_swing, other.trunk_swing);
  EXPECT_NE(idle.ear_flap, other.ear_flap);

  anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  EXPECT_NEAR(sample(offset).phase - sample({}).phase, 0.25F, 1.0e-5F);

  anim.is_attacking = true;
  anim.authored_action_phase = 0.36F;
  EXPECT_FLOAT_EQ(sample(offset).phase, anim.authored_action_phase);
  EXPECT_FLOAT_EQ(sample({}).phase, anim.authored_action_phase);
}

TEST(ElephantPrepare, LocomotionClockSurvivesARenderClockRebaseWithoutLegJump) {
  Render::GL::ElephantProfile const profile = make_test_elephant_profile();
  Render::Creature::ElephantAnimationStateComponent state{};

  Render::GL::AnimationInputs anim{};
  anim.time = 40.0F;
  anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  auto const before = Render::GL::evaluate_elephant_motion(profile, anim, &state);

  anim.time = 0.0F;
  auto const after = Render::GL::evaluate_elephant_motion(profile, anim, &state);

  EXPECT_NEAR(after.phase, before.phase, 0.0001F);
}

TEST(ElephantPrepare, AnIdlePausePreservesThePlantedStridePhase) {
  auto const profile = make_test_elephant_profile();
  Render::Creature::ElephantAnimationStateComponent state{};
  Render::GL::AnimationInputs anim{};
  anim.time = 0.37F;
  anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  auto const walking = Render::GL::evaluate_elephant_motion(profile, anim, &state);
  anim.movement_state = Render::Creature::MovementAnimationState::Idle;
  anim.time = 4.0F;
  (void)Render::GL::evaluate_elephant_motion(profile, anim, &state);
  anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  auto const resumed = Render::GL::evaluate_elephant_motion(profile, anim, &state);
  EXPECT_NEAR(resumed.phase, walking.phase, 1.0e-5F);
}

TEST(ElephantPrepare, BothStridesKeepSteppingThroughAReversalAndLoopSeam) {
  using Animation::StateId;
  Render::Creature::ElephantAnimationStateComponent state{};
  auto sample = [&](StateId clip, float phase, float time) {
    return Render::GL::resolve_elephant_clip_blend(&state, clip, phase, time);
  };
  EXPECT_FLOAT_EQ(sample(StateId::Walk, 0.94F, 0.0F).outgoing_weight, 0.0F);
  auto const start = sample(StateId::Run, 0.98F, 0.02F);
  EXPECT_EQ(start.outgoing_state, StateId::Walk);
  EXPECT_FLOAT_EQ(start.outgoing_weight, 1.0F);
  EXPECT_FLOAT_EQ(start.outgoing_phase, 0.98F);

  auto const early = sample(StateId::Run, 0.07F, 0.09F);
  EXPECT_FLOAT_EQ(early.outgoing_phase, 0.07F);
  EXPECT_NEAR(early.outgoing_weight, 0.84375F, 1.0e-5F);
  auto const back = sample(StateId::Walk, 0.07F, 0.09F);
  EXPECT_EQ(back.outgoing_state, StateId::Run);
  EXPECT_FLOAT_EQ(back.outgoing_phase, 0.07F);
  EXPECT_NEAR(early.outgoing_weight + back.outgoing_weight, 1.0F, 1.0e-5F);
  EXPECT_FLOAT_EQ(sample(StateId::Walk, 0.07F, 0.09F).outgoing_weight,
                  back.outgoing_weight);
  EXPECT_FLOAT_EQ(sample(StateId::Walk, 0.16F, 0.17F).outgoing_weight, 0.0F);
}

TEST(ElephantPrepare, ReturningFromAMovingStompKeepsTheSameFootAndWeight) {
  using Animation::StateId;
  Render::Creature::ElephantAnimationStateComponent state{};
  auto const profile = make_test_elephant_profile();
  Render::GL::AnimationInputs anim{};
  anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  auto const sample = [&](float time, float attack) {
    anim.time = time;
    anim.is_attacking = attack > 0.0F;
    anim.authored_action_phase = attack;
    auto const motion = Render::GL::evaluate_elephant_motion(profile, anim, &state);
    auto const clip = motion.is_fighting ? StateId::AttackMelee : StateId::Walk;
    return Render::GL::resolve_elephant_clip_blend(&state, clip, motion.phase, time);
  };
  (void)sample(0.0F, 0.0F);
  (void)sample(0.04F, 0.1F);
  auto const entering = sample(0.11F, 0.41F);
  auto const returning = sample(0.11F, 0.0F);
  EXPECT_EQ(entering.outgoing_state, StateId::Walk);
  EXPECT_NEAR(entering.outgoing_phase, state.clip_phase, 1.0e-5F);
  EXPECT_EQ(returning.outgoing_state, StateId::AttackMelee);
  EXPECT_FLOAT_EQ(returning.outgoing_phase, 0.41F);
  EXPECT_NEAR(entering.outgoing_weight + returning.outgoing_weight, 1.0F, 1.0e-5F);
}

TEST(ElephantPrepare, HowdahSamplingMatchesTheFullSkeletonAcrossEachLoop) {
  using namespace Render::Elephant;
  auto const profile = make_test_elephant_profile();
  auto const rest = Render::GL::compute_howdah_frame(profile);
  auto const bind = elephant_source_bind_palette();
  constexpr auto index = static_cast<std::size_t>(ElephantBone::MountBack);
  ASSERT_LT(index, bind.size());
  for (auto const* clip : {"Idle", "Walk", "Run"}) {
    for (int step = 0; step < 120; ++step) {
      float const phase = static_cast<float>(step) / 120.0F;
      BonePalette pose{};
      ASSERT_TRUE(elephant_source_sample_clip(clip, phase, pose));
      auto const delta = pose[index] * bind[index].inverted();
      auto frame = rest;
      ASSERT_TRUE(elephant_source_pose_howdah(clip, phase, frame));
      EXPECT_LT((frame.howdah_center - delta.map(rest.howdah_center)).length(),
                1.0e-5F);
      EXPECT_LT((frame.seat_position - delta.map(rest.seat_position)).length(),
                1.0e-5F);
      EXPECT_LT((frame.seat_up - delta.mapVector(rest.seat_up).normalized()).length(),
                1.0e-5F);
      EXPECT_LT((frame.seat_forward - delta.mapVector(rest.seat_forward).normalized())
                    .length(),
                1.0e-5F);
    }
  }
}

TEST(ElephantPrepare, IdleKeepsBreathingWhileAStompUsesItsOwnClock) {
  using Animation::StateId;
  Render::Creature::ElephantAnimationStateComponent state{};
  auto sample = [&](StateId clip, float phase, float time) {
    return Render::GL::resolve_elephant_clip_blend(&state, clip, phase, time);
  };
  (void)sample(StateId::Idle, 0.98F, 1.0F);
  auto const start = sample(StateId::AttackMelee, 0.1F, 1.05F);
  EXPECT_NEAR(start.outgoing_phase, 0.995F, 1.0e-5F);
  auto const middle = sample(StateId::AttackMelee, 0.6F, 1.15F);
  EXPECT_NEAR(middle.outgoing_phase, 0.025F, 1.0e-5F);
  EXPECT_NEAR(middle.outgoing_weight, 0.5F, 1.0e-5F);
  EXPECT_FLOAT_EQ(sample(StateId::Walk, 0.3F, 0.0F).outgoing_weight, 0.0F);
  EXPECT_FLOAT_EQ(sample(StateId::Run, 0.6F, 2.0F).outgoing_weight, 0.0F);
  EXPECT_FLOAT_EQ(sample(StateId::Die, 0.9F, 2.03F).outgoing_weight, 1.0F);
  EXPECT_FLOAT_EQ(sample(StateId::Dead, 1.0F, 2.04F).outgoing_weight, 0.0F);
}

TEST(ElephantPrepare,
     HowdahTracksTheBackThroughAStompWithoutTiltingItsFloorOutOfSquare) {
  auto const profile = make_test_elephant_profile();
  auto idle = Render::GL::compute_howdah_frame(profile);
  auto stomp = idle;
  ASSERT_TRUE(Render::Elephant::elephant_source_pose_howdah("Idle", 0.22F, idle));
  ASSERT_TRUE(Render::Elephant::elephant_source_pose_howdah("Angry", 0.35F, stomp));
  ASSERT_GT((stomp.howdah_center - idle.howdah_center).length(), 0.01F);
  for (int step = 0; step <= 20; ++step) {
    float const weight = static_cast<float>(step) / 20.0F;
    auto frame = idle;
    Render::GL::blend_elephant_howdah(
        profile,
        {.outgoing_state = Animation::StateId::AttackMelee,
         .outgoing_phase = 0.35F,
         .outgoing_weight = weight},
        frame);
    auto const center =
        idle.howdah_center * (1.0F - weight) + stomp.howdah_center * weight;
    auto const seat =
        idle.seat_position * (1.0F - weight) + stomp.seat_position * weight;
    EXPECT_LT((frame.howdah_center - center).length(), 1.0e-5F);
    EXPECT_LT((frame.seat_position - seat).length(), 1.0e-5F);
    EXPECT_NEAR(frame.seat_forward.length(), 1.0F, 1.0e-5F);
    EXPECT_NEAR(frame.seat_up.length(), 1.0F, 1.0e-5F);
    EXPECT_NEAR(frame.seat_right.length(), 1.0F, 1.0e-5F);
    EXPECT_LT(
        (QVector3D::crossProduct(frame.seat_up, frame.seat_forward) - frame.seat_right)
            .length(),
        1.0e-5F);
  }
}

TEST(ElephantPrepare, SharedWalkRunClassifierControlsPreparedPlaybackState) {
  Render::GL::ElephantRendererBase const renderer;
  Render::GL::ElephantProfile profile = make_test_elephant_profile();
  Render::Elephant::ElephantPreparation prep;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_quadruped_lod = true;
  ctx.forced_quadruped_lod = Render::Creature::CreatureLOD::Full;

  Engine::Core::StandaloneEntity entity_scratch(77);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(transform, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Elephant;
  ctx.entity = &entity;

  QMatrix4x4 walking_floor;
  Render::GL::AnimationInputs walk_anim{};
  walk_anim.time = 0.25F;
  walk_anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  Render::Elephant::prepare_elephant_render(renderer,
                                            ctx,
                                            walk_anim,
                                            profile,
                                            nullptr,
                                            nullptr,
                                            Render::Creature::CreatureLOD::Full,
                                            prep,
                                            &walking_floor);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk);

  prep = Render::Elephant::ElephantPreparation{};
  QMatrix4x4 running_floor;
  Render::GL::AnimationInputs run_anim = walk_anim;
  run_anim.movement_state = Render::Creature::MovementAnimationState::Run;
  Render::Elephant::prepare_elephant_render(renderer,
                                            ctx,
                                            run_anim,
                                            profile,
                                            nullptr,
                                            nullptr,
                                            Render::Creature::CreatureLOD::Minimal,
                                            prep,
                                            &running_floor);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Run);
  auto const& request = prep.bodies.requests().front();
  EXPECT_TRUE(request.has_animated_attachment);
  EXPECT_EQ(request.full_body_blend.state, Render::Creature::AnimationStateId::Walk);
  EXPECT_FLOAT_EQ(request.full_body_blend.weight, 1.0F);
  EXPECT_LT((walking_floor.column(3) - running_floor.column(3)).length(), 1.0e-5F);
}

TEST(ElephantPrepare, PoseMotionBuildsFromPreparedSample) {
  Render::GL::ElephantProfile const profile = make_test_elephant_profile();
  Render::GL::AnimationInputs const anim{
      .time = 0.75F,
      .movement_state = Render::Creature::MovementAnimationState::Walk,
      .is_attacking = false,
      .is_melee = false,
      .is_in_hold_mode = false,
      .is_exiting_hold = false,
      .hold_exit_progress = 0.0F,
      .combat_phase = Render::GL::CombatAnimPhase::Recover,
      .combat_phase_progress = 0.0F,
      .attack_variant = 0,
      .is_hit_reacting = false,
      .hit_reaction_intensity = 0.0F,
      .is_healing = false,
      .healing_target_dx = 0.0F,
      .healing_target_dz = 0.0F,
      .is_constructing = false,
      .construction_progress = 0.0F,
  };

  Render::GL::ElephantMotionSample const motion =
      Render::GL::evaluate_elephant_motion(profile, anim);
  auto const pose_motion = Render::GL::build_elephant_pose_motion(motion, anim);

  EXPECT_FLOAT_EQ(pose_motion.phase, motion.phase);
  EXPECT_FLOAT_EQ(pose_motion.bob, motion.bob);
  EXPECT_EQ(pose_motion.is_moving, motion.is_moving);
  EXPECT_EQ(pose_motion.is_fighting, motion.is_fighting);
  EXPECT_FLOAT_EQ(pose_motion.anim_time, anim.time);
  EXPECT_EQ(pose_motion.combat_phase, anim.combat_phase);
}

TEST(ElephantPrepare, MotionScalesSwayWithGaitIntensity) {
  Render::GL::ElephantProfile low = make_test_elephant_profile();
  Render::GL::ElephantProfile high = low;
  low.gait.stride_swing = 0.10F;
  high.gait.stride_swing = 0.80F;
  low.gait.stride_lift = 0.08F;
  high.gait.stride_lift = 0.24F;

  Render::GL::AnimationInputs const anim{
      .time = high.gait.cycle_time * 0.25F,
      .movement_state = Render::Creature::MovementAnimationState::Run,
  };

  Render::GL::ElephantMotionSample const low_motion =
      Render::GL::evaluate_elephant_motion(low, anim);
  Render::GL::ElephantMotionSample const high_motion =
      Render::GL::evaluate_elephant_motion(high, anim);

  EXPECT_GT(std::abs(high_motion.body_sway), std::abs(low_motion.body_sway));
  EXPECT_NE(low_motion.bob, 0.0F);
  EXPECT_NE(high_motion.bob, 0.0F);
}

TEST(ElephantPrepare, MovingMotionAddsForeAftWeightTransfer) {
  Render::GL::ElephantProfile const profile = make_test_elephant_profile();
  Render::GL::AnimationInputs const anim{
      .time = profile.gait.cycle_time * 0.25F,
      .movement_state = Render::Creature::MovementAnimationState::Walk,
  };

  Render::GL::ElephantMotionSample const motion =
      Render::GL::evaluate_elephant_motion(profile, anim);

  EXPECT_GT(motion.chest_center.z(), motion.barrel_center.z());
  EXPECT_LT(motion.rump_center.z(), motion.barrel_center.z());
  EXPECT_NEAR(motion.chest_center.y(), motion.rump_center.y(), 0.3F);
  EXPECT_GT(std::abs(motion.chest_center.y() - motion.rump_center.y()), 0.0001F);
}

TEST(ElephantPrepare, MinimalPreparationSnapsElephantBodyToTerrainHeight) {
  ScopedFlatTerrain const terrain(3.1F);

  Render::GL::ElephantRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.model.translate(0.2F, 11.0F, -0.35F);

  Render::GL::ElephantProfile profile = Render::GL::make_elephant_profile(
      29U, QVector3D(0.5F, 0.2F, 0.1F), QVector3D(0.7F, 0.7F, 0.2F));

  Render::GL::AnimationInputs const anim{};
  Render::Elephant::ElephantPreparation prep;
  Render::Elephant::prepare_elephant_render(owner,
                                            ctx,
                                            anim,
                                            profile,
                                            nullptr,
                                            nullptr,
                                            Render::Creature::CreatureLOD::Minimal,
                                            prep);

  auto const requests = prep.bodies.requests();
  ASSERT_EQ(requests.size(), 1U);
  EXPECT_NEAR(requests[0].world.map(QVector3D(0.0F, 0.0F, 0.0F)).y(), 3.1F, 0.0001F);
}

TEST(ElephantPrepare, FullPreparationEmitsWalkingShadowRequest) {
  ScopedFlatTerrain const terrain(0.0F);

  Render::GL::ElephantRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.template_prewarm = true;
  Render::GL::AnimationInputs const anim{
      .time = 0.4F,
      .movement_state = Render::Creature::MovementAnimationState::Walk,
  };
  Render::GL::ElephantProfile profile = make_test_elephant_profile();

  Render::Elephant::ElephantPreparation prep;
  Render::Elephant::prepare_elephant_render(owner,
                                            ctx,
                                            anim,
                                            profile,
                                            nullptr,
                                            nullptr,
                                            Render::Creature::CreatureLOD::Full,
                                            prep);

  auto const rows = prep.bodies.rows();
  ASSERT_EQ(rows.size(), 1U);
  EXPECT_EQ(rows[0].spec.kind, Render::Creature::Pipeline::CreatureKind::Elephant);
  auto const requests = prep.bodies.requests();
  ASSERT_EQ(requests.size(), 1U);
  EXPECT_EQ(requests[0].state, Render::Creature::AnimationStateId::Walk);
  EXPECT_GT(requests[0].phase, 0.0F);
}

TEST(ElephantPrepare, FullStationaryPreparationEmitsIdleShadowRequest) {
  ScopedFlatTerrain const terrain(0.0F);

  Render::GL::ElephantRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.template_prewarm = true;
  Render::GL::AnimationInputs const anim{
      .time = 0.2F,
      .movement_state = Render::Creature::MovementAnimationState::Idle,
  };
  Render::GL::ElephantProfile profile = make_test_elephant_profile();

  Render::Elephant::ElephantPreparation prep;
  Render::Elephant::prepare_elephant_render(owner,
                                            ctx,
                                            anim,
                                            profile,
                                            nullptr,
                                            nullptr,
                                            Render::Creature::CreatureLOD::Full,
                                            prep);

  auto const rows = prep.bodies.rows();
  ASSERT_EQ(rows.size(), 1U);
  EXPECT_EQ(rows[0].spec.kind, Render::Creature::Pipeline::CreatureKind::Elephant);
  auto const requests = prep.bodies.requests();
  ASSERT_EQ(requests.size(), 1U);
  EXPECT_EQ(requests[0].state, Render::Creature::AnimationStateId::Idle);
  EXPECT_GE(requests[0].phase, 0.0F);
}

TEST(ElephantPrepare, FullTemplatePrewarmWarmsTheModelCache) {
  Render::GL::ElephantRendererBase const renderer;
  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::Elephant;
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
  ctx.force_quadruped_lod = true;
  ctx.forced_quadruped_lod = Render::Creature::CreatureLOD::Full;

  Render::GL::AnimationInputs const anim{};
  auto profile = make_test_elephant_profile();
  Render::GL::TemplateRecorder recorder;
  recorder.rigged_mesh_cache().clear();

  Render::Creature::RuntimeBakeAllowScope const allow_prewarm_bakes;
  renderer.render(ctx, anim, profile, nullptr, nullptr, recorder);

  EXPECT_GT(recorder.rigged_mesh_cache().size(), 0U);
  EXPECT_TRUE(recorder.commands().empty());
}

TEST(ElephantPrepare, ShadowBatchEmptyWithoutResources) {

  ScopedFlatTerrain const terrain(0.0F);

  Render::GL::ElephantRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = true;

  Render::GL::AnimationInputs const anim{};
  Render::GL::ElephantProfile profile = make_test_elephant_profile();

  Render::Elephant::ElephantPreparation prep;
  Render::Elephant::prepare_elephant_render(owner,
                                            ctx,
                                            anim,
                                            profile,
                                            nullptr,
                                            nullptr,
                                            Render::Creature::CreatureLOD::Full,
                                            prep);

  EXPECT_TRUE(prep.shadow_batch.empty());
}

} // namespace
