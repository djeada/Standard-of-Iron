

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <gtest/gtest.h>
#include <unordered_set>
#include <vector>

#include "animation/bpat/bpat_reader.h"
#include "animation/clip_manifest.h"
#include "game/core/component_combat.h"
#include "game/core/entity.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/systems/nation_registry.h"
#include "game/systems/troop_profile_service.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/elephant/elephant_spec.h"
#include "render/creature/gpu/rigged_mesh_cache.h"
#include "render/creature/horse/horse_spec.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "render/creature/humanoid/asset/facial_hair_catalog.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/humanoid_body_state.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/pipeline/humanoid_render_batch.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/pipeline/creature_asset.h"
#include "render/creature/pipeline/creature_asset_init.h"
#include "render/creature/pipeline/creature_prepared_state.h"
#include "render/creature/pipeline/creature_render_graph.h"
#include "render/creature/pipeline/creature_render_state.h"
#include "render/creature/pipeline/lod_decision.h"
#include "render/creature/pipeline/preparation_common.h"
#include "render/creature/pipeline/prepared_submit.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/creature/runtime_bake_guard.h"
#include "render/entity/civilian_actor.h"
#include "render/entity/civilian_actor_prewarm.h"
#include "render/entity/registry.h"
#include "render/frame/submitter.h"
#include "render/frame/visibility_budget.h"
#include "render/frame/world_view.h"
#include "render/scene/scene_renderer.h"
#include "render/scene/template_prewarm_catalog.h"
#include "render/scene/template_prewarm_scratch.h"
#include "scene/camera.h"

namespace {

using namespace Render::Creature::Pipeline;
using namespace Render::Creature;

class PrewarmCountingSubmitter : public Render::GL::ISubmitter {
public:
  int rigged_calls{0};
  int mesh_calls{0};
  int total_calls{0};

  void mesh(Render::GL::Mesh*,
            const QMatrix4x4&,
            const QVector3D&,
            Render::GL::Texture*,
            float,
            int) override {
    ++mesh_calls;
    ++total_calls;
  }
  void rigged(const Render::GL::RiggedCreatureCmd&) override {
    ++rigged_calls;
    ++total_calls;
  }
  void cylinder(
      const QVector3D&, const QVector3D&, float, const QVector3D&, float) override {
    ++total_calls;
  }
  void ground_marker(const Render::GL::GroundMarkerCmd&) override { ++total_calls; }
  void grid(const QMatrix4x4&, const QVector3D&, float, float, float) override {
    ++total_calls;
  }
  void selection_smoke(const QMatrix4x4&, const QVector3D&, float) override {
    ++total_calls;
  }
  void healing_beam(const QVector3D&,
                    const QVector3D&,
                    const QVector3D&,
                    float,
                    float,
                    float,
                    float) override {
    ++total_calls;
  }
  void healer_aura(const QVector3D&, const QVector3D&, float, float, float) override {
    ++total_calls;
  }
  void combat_dust(const QVector3D&, const QVector3D&, float, float, float) override {
    ++total_calls;
  }
  void stone_impact(const QVector3D&, const QVector3D&, float, float, float) override {
    ++total_calls;
  }
  void mode_indicator(const QMatrix4x4&, int, const QVector3D&, float) override {
    ++total_calls;
  }
};

auto make_request(Render::Creature::ArchetypeId archetype,
                  CreatureLOD lod,
                  RenderPassIntent pass,
                  std::uint32_t seed = 0U) -> CreatureRenderRequest {
  CreatureRenderRequest req{};
  req.archetype = archetype;
  req.state = AnimationStateId::Idle;
  req.lod = lod;
  req.pass = pass;
  req.seed = seed;
  req.world_already_grounded = true;
  req.world.translate(0.0F, static_cast<float>(seed) * 0.1F, 0.0F);
  return req;
}

auto submit_requests_for_test(std::span<const CreatureRenderRequest> requests,
                              PrewarmCountingSubmitter& sink) -> SubmitStats {
  CreaturePreparationResult prep;
  prep.bodies.reserve(requests.size());
  for (const auto& request : requests) {
    prep.bodies.add_request(request);
  }
  return submit_preparation(prep, sink);
}

void add_test_unit(Engine::Core::Entity& entity,
                   Game::Units::SpawnType spawn_type,
                   Game::Systems::NationID nation_id,
                   int owner_id,
                   const char* renderer_id) {
  auto* unit = entity.add_component<Engine::Core::UnitComponent>();
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = spawn_type;
  unit->nation_id = nation_id;
  unit->owner_id = owner_id;
  unit->health = 100;
  unit->max_health = 100;

  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);
  transform->position = {0.0F, 0.0F, 0.0F};
  transform->rotation = {0.0F, 0.0F, 0.0F};
  transform->scale = {1.0F, 1.0F, 1.0F};

  auto* renderable = entity.add_component<Engine::Core::RenderableComponent>();
  ASSERT_NE(renderable, nullptr);
  renderable->renderer_id = renderer_id;
  renderable->visible = true;
}

TEST(TemplatePrewarmRegression, ClearingMeshesInvalidatesTheCompletedMuster) {
  Render::GL::Renderer renderer(Render::ShaderQuality::None);
  auto& cache = renderer.rigged_mesh_cache();
  const auto epoch = cache.invalidation_epoch();
  renderer.clear_entity_render_caches();
  EXPECT_GT(cache.invalidation_epoch(), epoch);
  const auto cleared = cache.invalidation_epoch();
  // A cancelled or incomplete preparation must take the cold path too.
  renderer.clear_entity_render_caches(true);
  EXPECT_GT(cache.invalidation_epoch(), cleared);
}

TEST(TemplatePrewarmRegression, PassIntentFromCtxDetectsPrewarm) {
  Render::GL::DrawContext normal_ctx{};
  normal_ctx.template_prewarm = false;
  EXPECT_EQ(pass_intent_from_ctx(normal_ctx), RenderPassIntent::Main);

  Render::GL::DrawContext prewarm_ctx{};
  prewarm_ctx.template_prewarm = true;
  EXPECT_EQ(pass_intent_from_ctx(prewarm_ctx), RenderPassIntent::Shadow);
}

TEST(TemplatePrewarmRegression, RuntimePrewarmCtxSuppressesAnimationStatePersistence) {
  Render::GL::DrawContext const normal_ctx{};
  Render::GL::DrawContext prewarm_ctx{};
  prewarm_ctx.template_prewarm = true;

  EXPECT_TRUE(Render::GL::should_persist_animation_state(normal_ctx));
  EXPECT_FALSE(Render::GL::should_persist_animation_state(prewarm_ctx));

  auto const runtime_ctx = make_runtime_prewarm_ctx(prewarm_ctx);
  EXPECT_FALSE(runtime_ctx.template_prewarm);
  EXPECT_FALSE(runtime_ctx.allow_template_cache);
  EXPECT_TRUE(runtime_ctx.suppress_animation_state_persistence);
  EXPECT_FALSE(Render::GL::should_persist_animation_state(runtime_ctx));
}

TEST(TemplatePrewarmRegression, ShadowPassFiltersPreparedBatch) {
  std::vector<CreatureRenderRequest> requests;
  requests.reserve(5);
  for (int i = 0; i < 5; ++i) {
    requests.push_back(
        make_request(ArchetypeRegistry::k_humanoid_base,
                     CreatureLOD::Full,
                     (i < 3) ? RenderPassIntent::Main : RenderPassIntent::Shadow,
                     static_cast<std::uint32_t>(i)));
  }

  PrewarmCountingSubmitter sink;
  const auto stats = submit_requests_for_test(requests, sink);

  EXPECT_EQ(stats.entities_submitted, 3U);
}

TEST(TemplatePrewarmRegression, AllShadowPassRowsProduceZeroDraws) {
  std::vector<CreatureRenderRequest> requests;
  requests.reserve(10);
  for (int i = 0; i < 10; ++i) {
    requests.push_back(make_request(ArchetypeRegistry::k_humanoid_base,
                                    CreatureLOD::Full,
                                    RenderPassIntent::Shadow,
                                    static_cast<std::uint32_t>(i)));
  }

  PrewarmCountingSubmitter sink;
  const auto stats = submit_requests_for_test(requests, sink);

  EXPECT_EQ(stats.entities_submitted, 0U);
  EXPECT_EQ(sink.rigged_calls, 0);
  EXPECT_EQ(sink.mesh_calls, 0);
}

TEST(TemplatePrewarmRegression, GraphOutputReflectsPrewarmContext) {
  Render::GL::DrawContext prewarm_ctx{};
  prewarm_ctx.template_prewarm = true;
  prewarm_ctx.model.translate(5.0F, 0.0F, 10.0F);

  CreatureGraphInputs inputs;
  inputs.ctx = &prewarm_ctx;
  inputs.camera_distance = 5.0F;
  inputs.has_camera = true;

  auto config = humanoid_lod_config();
  auto decision = evaluate_creature_lod(inputs, config);
  auto output = build_base_graph_output(inputs, decision);

  EXPECT_EQ(output.lod, CreatureLOD::Full);
  EXPECT_EQ(output.pass_intent, RenderPassIntent::Shadow);
}

TEST(TemplatePrewarmRegression, BatchFromPrewarmContextSubmitsNothing) {
  Render::GL::DrawContext prewarm_ctx{};
  prewarm_ctx.template_prewarm = true;

  CreatureGraphInputs inputs;
  inputs.ctx = &prewarm_ctx;
  inputs.camera_distance = 5.0F;
  inputs.has_camera = true;

  auto config = humanoid_lod_config();
  auto decision = evaluate_creature_lod(inputs, config);
  auto output = build_base_graph_output(inputs, decision);
  output.spec.kind = CreatureKind::Humanoid;

  CreatureRenderBatch batch;
  Render::GL::HumanoidPose const pose{};
  Render::GL::HumanoidVariant const variant{};
  Render::GL::HumanoidAnimationContext const anim{};

  add_humanoid(batch, output, pose, variant, anim);

  CreaturePreparationResult prep;
  for (const auto& request : batch.requests()) {
    prep.bodies.add_request(request);
  }

  PrewarmCountingSubmitter sink;
  const auto stats = submit_preparation(prep, sink);

  EXPECT_EQ(stats.entities_submitted, 0U);
}

TEST(TemplatePrewarmRegression, AnimCatalogIncludesDistinctMeleeSpearAndRangedAttacks) {
  auto const catalog =
      Render::GL::build_template_prewarm_anim_catalog(ArchetypeRegistry::instance());

  auto has_state = [](const std::vector<Render::GL::AnimKey>& keys, PoseIntent state) {
    for (auto const& key : keys) {
      if (key.state == state) {
        return true;
      }
    }
    return false;
  };

  EXPECT_TRUE(has_state(catalog.core_keys, PoseIntent::AttackMelee));
  EXPECT_TRUE(has_state(catalog.core_keys, PoseIntent::AttackSpear));
  EXPECT_TRUE(has_state(catalog.core_keys, PoseIntent::AttackRanged));
  EXPECT_TRUE(has_state(catalog.core_keys, PoseIntent::Cast));
  EXPECT_TRUE(has_state(catalog.core_keys, PoseIntent::Dead));
  EXPECT_TRUE(has_state(catalog.extra_keys, PoseIntent::Walk));
}

TEST(TemplatePrewarmRegression, WorkItemsSkipUnsupportedAttackFamiliesPerSpawn) {
  std::vector<Render::GL::PrewarmProfile> profiles(2);
  profiles[0].renderer_id = "archer";
  profiles[0].spawn_type = Game::Units::SpawnType::Archer;
  profiles[1].renderer_id = "spearman";
  profiles[1].spawn_type = Game::Units::SpawnType::Spearman;

  std::vector<Render::GL::AnimKey> anim_keys(3);
  anim_keys[0].state = PoseIntent::AttackMelee;
  anim_keys[1].state = PoseIntent::AttackSpear;
  anim_keys[2].state = PoseIntent::AttackRanged;

  auto const items =
      Render::GL::build_template_prewarm_work_items(profiles, {1}, {0}, anim_keys);

  int archer_items = 0;
  int spearman_items = 0;
  int spear_attack_items = 0;
  int ranged_attack_items = 0;
  for (auto const& item : items) {
    if (item.profile_index == 0U) {
      ++archer_items;
      EXPECT_NE(item.anim_key.attack_family, Engine::Core::CombatAttackFamily::Spear);
    } else if (item.profile_index == 1U) {
      ++spearman_items;
    }

    if (item.anim_key.state == PoseIntent::AttackSpear) {
      ++spear_attack_items;
      EXPECT_EQ(item.anim_key.attack_family, Engine::Core::CombatAttackFamily::Spear);
    }
    if (item.anim_key.state == PoseIntent::AttackRanged) {
      ++ranged_attack_items;
      EXPECT_EQ(item.profile_index, 0U);
      EXPECT_EQ(item.anim_key.attack_family, Engine::Core::CombatAttackFamily::Bow);
    }
  }

  EXPECT_EQ(archer_items, 4);
  EXPECT_EQ(spearman_items, 2);
  EXPECT_EQ(spear_attack_items, 2);
  EXPECT_EQ(ranged_attack_items, 2);
}

TEST(TemplatePrewarmRegression, NeutralOwnerKeepsScratchEntityIdsSmall) {
  constexpr int k_neutral_owner_id = -1;

  const auto neutral_id =
      Render::GL::prewarm_entity_id_for_variant(0U, k_neutral_owner_id, 0U, 0U);
  EXPECT_GT(neutral_id, 0U);
  EXPECT_LT(neutral_id, 1024U);

  const auto deep_profile_id =
      Render::GL::prewarm_entity_id_for_variant(63U, k_neutral_owner_id, 2U, 7U);
  EXPECT_LT(deep_profile_id, 65536U);
}

TEST(TemplatePrewarmRegression, ScratchReusesStorageWithoutCarryingOverComponents) {
  Render::GL::template_prewarm_runner_detail::PrewarmScratch scratch;
  const auto id = Render::GL::prewarm_entity_id_for_variant(63U, -1, 2U, 7U);
  auto& first = scratch.prepare(id);
  const auto registry_id = first.registry()->instance_id();
  first.add_component<Engine::Core::UnitComponent>()->rank = 1;
  first.add_component<Engine::Core::TransformComponent>();

  auto& next = scratch.prepare(id);
  EXPECT_EQ(next.get_id(), id);
  EXPECT_EQ(next.registry()->instance_id(), registry_id);
  EXPECT_EQ(next.registry()->entity_count(), 1U);
  EXPECT_FALSE(next.has_component<Engine::Core::UnitComponent>());
  EXPECT_FALSE(next.has_component<Engine::Core::TransformComponent>());
  next.add_component<Engine::Core::UnitComponent>();

  auto& other = scratch.prepare(1U);
  EXPECT_EQ(other.get_id(), 1U);
  EXPECT_EQ(other.registry()->entity_count(), 1U);
  EXPECT_FALSE(other.has_component<Engine::Core::UnitComponent>());
}

TEST(TemplatePrewarmRegression, ScratchEntityIdsStayDistinctPerDomain) {
  std::unordered_set<std::uint32_t> ids;
  for (std::size_t profile_index = 0; profile_index < 8U; ++profile_index) {
    for (int owner_id : {-1, 0, 1, 2}) {
      for (std::uint8_t lod = 0; lod < 3U; ++lod) {
        for (std::uint8_t variant = 0; variant < Render::GL::k_template_variant_count;
             ++variant) {
          const auto id = Render::GL::prewarm_entity_id_for_variant(
              profile_index, owner_id, lod, variant);
          EXPECT_GT(id, 0U);
          EXPECT_LT(id, 65536U);
          EXPECT_TRUE(ids.insert(id).second);
        }
      }
    }
  }
}

TEST(TemplatePrewarmRegression, FullLodWorkItemsNeverQueueLowerDetail) {
  std::vector<Render::GL::PrewarmProfile> profiles(1);
  profiles[0].renderer_id = "swordsman";
  profiles[0].spawn_type = Game::Units::SpawnType::Spearman;

  std::vector<Render::GL::AnimKey> anim_keys(1);
  anim_keys[0].state = PoseIntent::Idle;
  auto const items = Render::GL::build_template_prewarm_work_items(
      profiles, {1, 2}, {0, 1}, anim_keys, true);

  ASSERT_EQ(items.size(), 4U);
  for (const auto& item : items) {
    EXPECT_EQ(item.lod, Render::GL::HumanoidLOD::Full);
  }
}

TEST(TemplatePrewarmRegression, WorkItemsReserveCastForFireballUsersOnly) {
  std::vector<Render::GL::PrewarmProfile> profiles(2);
  profiles[0].renderer_id = "priest";
  profiles[0].spawn_type = Game::Units::SpawnType::GravePriest;
  profiles[1].renderer_id = "skeleton_archer";
  profiles[1].spawn_type = Game::Units::SpawnType::SkeletonArcher;

  std::vector<Render::GL::AnimKey> anim_keys(1);
  anim_keys[0].state = PoseIntent::Cast;

  auto const items =
      Render::GL::build_template_prewarm_work_items(profiles, {1}, {0}, anim_keys);

  ASSERT_EQ(items.size(), 2U);
  for (auto const& item : items) {
    EXPECT_EQ(item.profile_index, 0U);
    EXPECT_EQ(item.anim_key.state, PoseIntent::Cast);
    EXPECT_EQ(item.anim_key.attack_family, Engine::Core::CombatAttackFamily::Bow);
  }
}

TEST(TemplatePrewarmRegression, PreparedBodyStateCarriesPassIntent) {
  Render::GL::DrawContext prewarm_ctx{};
  prewarm_ctx.template_prewarm = true;

  CreatureGraphInputs inputs;
  inputs.ctx = &prewarm_ctx;
  inputs.camera_distance = 5.0F;
  inputs.has_camera = true;

  auto output = build_base_graph_output(
      inputs, evaluate_creature_lod(inputs, humanoid_lod_config()));
  output.spec.kind = CreatureKind::Humanoid;

  PreparedHumanoidBodyState state;
  state.graph = output;

  CreatureRenderBatch batch;
  add_humanoid(batch, state);
  ASSERT_EQ(batch.requests().size(), 1U);

  EXPECT_EQ(batch.requests().front().pass, RenderPassIntent::Shadow);
  EXPECT_TRUE(pass_intent_for(state.graph).emits_body);
}

TEST(TemplatePrewarmRegression, PreparedAnimationStateHonorsOverride) {
  Render::GL::AnimationInputs override_anim{};
  override_anim.time = 3.0F;
  override_anim.is_attacking = true;

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.animation_override = &override_anim;

  auto const state = resolve_humanoid_animation_state(ctx);

  EXPECT_TRUE(state.used_override);
  EXPECT_FLOAT_EQ(state.inputs.time, 3.0F);
  EXPECT_TRUE(state.inputs.is_attacking);
}

TEST(TemplatePrewarmRegression, ElephantPreparedAnimationPromotesMeleeLock) {
  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* attack = entity.add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->in_melee_lock = true;

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.entity = &entity;

  auto const state = resolve_elephant_animation_state(ctx);

  EXPECT_FALSE(state.used_override);
  EXPECT_TRUE(state.inputs.is_attacking);
  EXPECT_TRUE(state.inputs.is_melee);
}

TEST(TemplatePrewarmRegression, HumanoidAnimationPromotesIdleMeleeLock) {
  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>();
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Spearman;

  auto* attack = entity.add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->in_melee_lock = true;

  auto* combat_state = entity.add_component<Engine::Core::CombatStateComponent>();
  ASSERT_NE(combat_state, nullptr);
  combat_state->animation_state = Engine::Core::CombatAnimationState::Idle;

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.entity = &entity;

  auto const state = resolve_humanoid_animation_state(ctx);

  EXPECT_FALSE(state.used_override);
  EXPECT_TRUE(state.inputs.is_attacking);
  EXPECT_TRUE(state.inputs.is_melee);
  EXPECT_EQ(state.inputs.attack_family, Engine::Core::CombatAttackFamily::Spear);
}

TEST(TemplatePrewarmRegression, PreparedHumanoidLodCarriesDistanceCull) {
  Render::GL::Camera camera;
  camera.set_position(QVector3D(0.0F, 0.0F, 0.0F));

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.camera = &camera;

  HumanoidLodStateInputs inputs{};
  inputs.ctx = &ctx;
  inputs.soldier_world_pos = QVector3D(0.0F, 0.0F, 250.0F);
  inputs.config = humanoid_lod_config();

  auto const state = resolve_humanoid_lod_state(inputs);

  EXPECT_EQ(state.decision.lod, Render::Creature::CreatureLOD::Culled);
  EXPECT_TRUE(state.decision.culled);
  EXPECT_EQ(state.decision.reason, CullReason::Distance);
}

TEST(TemplatePrewarmRegression, SelectedHumanoidLodStaysFullAtDistance) {
  Render::GL::Camera camera;
  camera.set_position(QVector3D(0.0F, 0.0F, 0.0F));

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.camera = &camera;
  ctx.selected = true;

  HumanoidLodStateInputs inputs{};
  inputs.ctx = &ctx;
  inputs.soldier_world_pos = QVector3D(0.0F, 0.0F, 28.0F);
  inputs.config = humanoid_lod_config();

  auto const state = resolve_humanoid_lod_state(inputs);

  EXPECT_EQ(state.decision.lod, Render::Creature::CreatureLOD::Full);
  EXPECT_FALSE(state.decision.culled);
}

TEST(TemplatePrewarmRegression, PreparedHumanoidShadowRequiresResources) {
  Render::GL::DrawContext const ctx{};
  CreatureGraphOutput const graph{};

  HumanoidShadowStateInputs inputs{};
  inputs.ctx = &ctx;
  inputs.graph = &graph;
  inputs.lod = Render::Creature::CreatureLOD::Full;

  auto const shadow = prepare_humanoid_shadow_state(inputs);

  EXPECT_FALSE(shadow.enabled);
}

TEST(TemplatePrewarmRegression, ContactShadowBudgetAdmitsEveryCreatureUpToTheCap) {
  auto& graphics = Render::GraphicsSettings::instance();
  const auto previous_quality = graphics.quality();
  graphics.set_quality(Render::GraphicsQuality::Low);
  Render::VisibilityBudgetTracker budget;

  const int cap = graphics.contact_shadow_budget().max_casters;
  for (int soldier = 0; soldier < cap; ++soldier) {
    EXPECT_TRUE(budget.request_contact_shadow());
  }
  EXPECT_FALSE(budget.request_contact_shadow());
  EXPECT_EQ(budget.contact_shadow_count(), cap);

  graphics.set_quality(previous_quality);
}

TEST(TemplatePrewarmRegression, MixedNormalAndPrewarmBatchFiltersCorrectly) {

  Render::GL::DrawContext normal_ctx{};
  normal_ctx.template_prewarm = false;

  Render::GL::DrawContext prewarm_ctx{};
  prewarm_ctx.template_prewarm = true;

  std::vector<CreatureRenderRequest> requests;
  requests.reserve(10);
  for (int i = 0; i < 10; ++i) {
    requests.push_back(make_request(ArchetypeRegistry::k_humanoid_base,
                                    CreatureLOD::Full,
                                    (i % 2 == 0) ? pass_intent_from_ctx(normal_ctx)
                                                 : pass_intent_from_ctx(prewarm_ctx),
                                    static_cast<std::uint32_t>(i)));
  }

  PrewarmCountingSubmitter sink;
  const auto stats = submit_requests_for_test(requests, sink);

  EXPECT_EQ(stats.entities_submitted, 5U);
}

TEST(TemplatePrewarmRegression, HorsePrewarmProducesZeroDraws) {
  Render::GL::DrawContext prewarm_ctx{};
  prewarm_ctx.template_prewarm = true;

  PrewarmCountingSubmitter sink;
  auto const request = make_request(ArchetypeRegistry::k_horse_base,
                                    CreatureLOD::Full,
                                    pass_intent_from_ctx(prewarm_ctx),
                                    123U);
  const auto stats = submit_requests_for_test(
      std::span<const CreatureRenderRequest>(&request, 1U), sink);

  EXPECT_EQ(stats.entities_submitted, 0U);
}

TEST(TemplatePrewarmRegression, ElephantPrewarmProducesZeroDraws) {
  Render::GL::DrawContext prewarm_ctx{};
  prewarm_ctx.template_prewarm = true;

  PrewarmCountingSubmitter sink;
  auto const request = make_request(ArchetypeRegistry::k_elephant_base,
                                    CreatureLOD::Full,
                                    pass_intent_from_ctx(prewarm_ctx),
                                    456U);
  const auto stats = submit_requests_for_test(
      std::span<const CreatureRenderRequest>(&request, 1U), sink);

  EXPECT_EQ(stats.entities_submitted, 0U);
}

TEST(TemplatePrewarmRegression, AllLodLevelsRespectPrewarmFiltering) {
  Render::GL::DrawContext prewarm_ctx{};
  prewarm_ctx.template_prewarm = true;

  std::vector<CreatureRenderRequest> requests;
  for (auto lod : {CreatureLOD::Full, CreatureLOD::Minimal}) {
    requests.push_back(make_request(ArchetypeRegistry::k_humanoid_base,
                                    lod,
                                    pass_intent_from_ctx(prewarm_ctx),
                                    static_cast<std::uint32_t>(lod)));
  }

  PrewarmCountingSubmitter sink;
  const auto stats = submit_requests_for_test(requests, sink);

  EXPECT_EQ(stats.entities_submitted, 0U);
  EXPECT_EQ(stats.lod_full, 0U);
  EXPECT_EQ(stats.lod_minimal, 0U);
}

TEST(TemplatePrewarmRegression, SeedDerivationIsDeterministic) {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.has_seed_override = false;

  auto seed1 = derive_unit_seed(ctx, nullptr);
  auto seed2 = derive_unit_seed(ctx, nullptr);
  auto seed3 = derive_unit_seed(ctx, nullptr);

  EXPECT_EQ(seed1, seed2);
  EXPECT_EQ(seed2, seed3);
}

TEST(TemplatePrewarmRegression, SeedOverrideRespected) {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.has_seed_override = true;
  ctx.seed_override = 0xCAFEBABEU;

  auto seed = derive_unit_seed(ctx, nullptr);
  EXPECT_EQ(seed, 0xCAFEBABEU);
}

TEST(TemplatePrewarmRegression, LodStatsNotIncrementedForShadowRows) {
  std::vector<CreatureRenderRequest> requests;
  requests.push_back(make_request(
      ArchetypeRegistry::k_humanoid_base, CreatureLOD::Full, RenderPassIntent::Shadow));
  requests.push_back(make_request(
      ArchetypeRegistry::k_horse_base, CreatureLOD::Minimal, RenderPassIntent::Shadow));

  PrewarmCountingSubmitter sink;
  const auto stats = submit_requests_for_test(requests, sink);

  EXPECT_EQ(stats.entities_submitted, 0U);
  EXPECT_EQ(stats.lod_full, 0U);
  EXPECT_EQ(stats.lod_minimal, 0U);
}

TEST(TemplatePrewarmRegression, MainRowsIncrementLodStats) {
  std::vector<CreatureRenderRequest> requests;
  requests.push_back(make_request(
      ArchetypeRegistry::k_humanoid_base, CreatureLOD::Full, RenderPassIntent::Main));
  requests.push_back(make_request(
      ArchetypeRegistry::k_horse_base, CreatureLOD::Minimal, RenderPassIntent::Main));

  PrewarmCountingSubmitter sink;
  const auto stats = submit_requests_for_test(requests, sink);

  EXPECT_EQ(stats.entities_submitted, 2U);
  EXPECT_EQ(stats.lod_full, 1U);
  EXPECT_EQ(stats.lod_minimal, 1U);
}

TEST(TemplatePrewarmRegression, QuadrupedHorseShadowRequiresResources) {
  Render::GL::DrawContext const ctx{};
  CreatureGraphOutput const graph{};
  QuadrupedShadowStateInputs inputs{};
  inputs.ctx = &ctx;
  inputs.graph = &graph;
  inputs.lod = Render::Creature::CreatureLOD::Full;
  inputs.kind = CreatureKind::Horse;

  auto const shadow = prepare_quadruped_shadow_state(inputs);

  EXPECT_FALSE(shadow.enabled);
}

TEST(TemplatePrewarmRegression, QuadrupedElephantShadowRequiresResources) {
  Render::GL::DrawContext const ctx{};
  CreatureGraphOutput const graph{};
  QuadrupedShadowStateInputs inputs{};
  inputs.ctx = &ctx;
  inputs.graph = &graph;
  inputs.lod = Render::Creature::CreatureLOD::Full;
  inputs.kind = CreatureKind::Elephant;

  auto const shadow = prepare_quadruped_shadow_state(inputs);

  EXPECT_FALSE(shadow.enabled);
}

TEST(TemplatePrewarmRegression, QuadrupedShadowNullCtxReturnDisabled) {
  QuadrupedShadowStateInputs inputs{};
  inputs.ctx = nullptr;
  inputs.graph = nullptr;

  auto const shadow = prepare_quadruped_shadow_state(inputs);

  EXPECT_FALSE(shadow.enabled);
}

TEST(TemplatePrewarmRegression, WorldPrewarmSupplementsMissingBuilderProfiles) {
  using Game::Systems::NationID;
  using Game::Units::SpawnType;
  using Render::Creature::CreatureLOD;

  auto& nation_registry = Game::Systems::NationRegistry::instance();
  nation_registry.clear();
  Game::Systems::Nation roman{};
  roman.id = NationID::RomanRepublic;
  roman.display_name = "Roman Republic";
  roman.doctrine = "rome";
  nation_registry.register_nation(std::move(roman));

  Game::Systems::TroopProfileService::instance().clear();
  Game::Systems::TroopProfileService::instance().prime();

  Render::GL::Renderer renderer(Render::ShaderQuality::None);
  ASSERT_TRUE(renderer.initialize());

  Engine::Core::World world;
  Engine::Core::Entity* archer = world.create_entity();
  ASSERT_NE(archer, nullptr);
  add_test_unit(
      *archer, SpawnType::Archer, NationID::RomanRepublic, 1, "troops/roman/archer");

  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.prewarm_unit_templates(&world);
  Render::Creature::set_runtime_bake_forbidden(true);

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto builder_renderer = registry.get("troops/roman/builder");
  ASSERT_TRUE(static_cast<bool>(builder_renderer));

  Engine::Core::StandaloneEntity builder_scratch(9001);
  Engine::Core::Entity& builder = builder_scratch.entity();
  add_test_unit(
      builder, SpawnType::Builder, NationID::RomanRepublic, 1, "troops/roman/builder");

  renderer.rigged_mesh_cache().reset_frame_stats();

  Render::GL::DrawContext ctx{
      renderer.resources(), &builder, nullptr, renderer.world_view(), QMatrix4x4()};
  ctx.renderer_id = "troops/roman/builder";
  ctx.environment_lighting =
      renderer.has_gpu_backend() ? &renderer.environment_lighting() : nullptr;
  ctx.allow_template_cache = true;
  ctx.force_humanoid_lod = true;
  ctx.forced_humanoid_lod = CreatureLOD::Full;
  ctx.has_variant_override = true;
  ctx.variant_override = 0;

  builder_renderer(ctx, renderer);

  const auto& stats = renderer.rigged_mesh_cache().frame_stats();
  EXPECT_EQ(stats.misses, 0U);
  EXPECT_GT(stats.hits, 0U);

  renderer.shutdown();
  Render::Creature::set_runtime_bake_forbidden(false);
  Game::Systems::TroopProfileService::instance().clear();
  nation_registry.clear();
}

TEST(TemplatePrewarmRegression, WorldPrewarmsRomanCivilianTemplates) {
  using Game::Systems::NationID;
  using Game::Units::SpawnType;
  using Render::Creature::CreatureLOD;

  auto& nation_registry = Game::Systems::NationRegistry::instance();
  nation_registry.clear();
  Game::Systems::Nation roman{};
  roman.id = NationID::RomanRepublic;
  roman.display_name = "Roman Republic";
  roman.doctrine = "rome";
  nation_registry.register_nation(std::move(roman));
  Game::Systems::TroopProfileService::instance().clear();

  Render::GL::Renderer renderer(Render::ShaderQuality::None);
  ASSERT_TRUE(renderer.initialize());

  Engine::Core::World world;
  Engine::Core::Entity* civilian = world.create_entity();
  ASSERT_NE(civilian, nullptr);
  add_test_unit(*civilian,
                SpawnType::Civilian,
                NationID::RomanRepublic,
                1,
                "troops/roman/civilian");

  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.prewarm_unit_templates(&world);
  Render::Creature::set_runtime_bake_forbidden(true);

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto civilian_renderer = registry.get("troops/roman/civilian");
  ASSERT_TRUE(static_cast<bool>(civilian_renderer));

  Engine::Core::StandaloneEntity civilian_entity_scratch(9002);
  Engine::Core::Entity& civilian_entity = civilian_entity_scratch.entity();
  add_test_unit(civilian_entity,
                SpawnType::Civilian,
                NationID::RomanRepublic,
                1,
                "troops/roman/civilian");

  renderer.rigged_mesh_cache().reset_frame_stats();

  Render::GL::DrawContext ctx{renderer.resources(),
                              &civilian_entity,
                              nullptr,
                              renderer.world_view(),
                              QMatrix4x4()};
  ctx.renderer_id = "troops/roman/civilian";
  ctx.environment_lighting =
      renderer.has_gpu_backend() ? &renderer.environment_lighting() : nullptr;
  ctx.allow_template_cache = true;
  ctx.force_humanoid_lod = true;
  ctx.forced_humanoid_lod = CreatureLOD::Full;
  ctx.has_variant_override = true;
  ctx.variant_override = 0;

  civilian_renderer(ctx, renderer);

  const auto& stats = renderer.rigged_mesh_cache().frame_stats();
  EXPECT_EQ(stats.misses, 0U);
  EXPECT_GT(stats.hits, 0U);

  renderer.shutdown();
  Render::Creature::set_runtime_bake_forbidden(false);
  Game::Systems::TroopProfileService::instance().clear();
  nation_registry.clear();
}

TEST(TemplatePrewarmRegression, WorldPrewarmsCarthageCivilianTemplates) {
  using Game::Systems::NationID;
  using Game::Units::SpawnType;
  using Render::Creature::CreatureLOD;

  auto& nation_registry = Game::Systems::NationRegistry::instance();
  nation_registry.clear();
  Game::Systems::Nation carthage{};
  carthage.id = NationID::Carthage;
  carthage.display_name = "Carthage";
  carthage.doctrine = "carthage";
  nation_registry.register_nation(std::move(carthage));
  Game::Systems::TroopProfileService::instance().clear();

  Render::GL::Renderer renderer(Render::ShaderQuality::None);
  ASSERT_TRUE(renderer.initialize());

  Engine::Core::World world;
  Engine::Core::Entity* civilian = world.create_entity();
  ASSERT_NE(civilian, nullptr);
  add_test_unit(*civilian,
                SpawnType::Civilian,
                NationID::Carthage,
                1,
                "troops/carthage/civilian");

  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.prewarm_unit_templates(&world);
  Render::Creature::set_runtime_bake_forbidden(true);

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto civilian_renderer = registry.get("troops/carthage/civilian");
  ASSERT_TRUE(static_cast<bool>(civilian_renderer));

  Engine::Core::StandaloneEntity civilian_entity_scratch(9003);
  Engine::Core::Entity& civilian_entity = civilian_entity_scratch.entity();
  add_test_unit(civilian_entity,
                SpawnType::Civilian,
                NationID::Carthage,
                1,
                "troops/carthage/civilian");

  renderer.rigged_mesh_cache().reset_frame_stats();

  Render::GL::DrawContext ctx{renderer.resources(),
                              &civilian_entity,
                              nullptr,
                              renderer.world_view(),
                              QMatrix4x4()};
  ctx.renderer_id = "troops/carthage/civilian";
  ctx.environment_lighting =
      renderer.has_gpu_backend() ? &renderer.environment_lighting() : nullptr;
  ctx.allow_template_cache = true;
  ctx.force_humanoid_lod = true;
  ctx.forced_humanoid_lod = CreatureLOD::Full;
  ctx.has_variant_override = true;
  ctx.variant_override = 0;

  civilian_renderer(ctx, renderer);

  const auto& stats = renderer.rigged_mesh_cache().frame_stats();
  EXPECT_EQ(stats.misses, 0U);
  EXPECT_GT(stats.hits, 0U);

  renderer.shutdown();
  Render::Creature::set_runtime_bake_forbidden(false);
  Game::Systems::TroopProfileService::instance().clear();
  nation_registry.clear();
}

TEST(TemplatePrewarmRegression, WorldPrewarmsCommanderTemplates) {
  using Game::Systems::NationID;
  using Game::Units::SpawnType;
  using Render::Creature::CreatureLOD;

  auto& nation_registry = Game::Systems::NationRegistry::instance();
  nation_registry.clear();
  Game::Systems::Nation carthage{};
  carthage.id = NationID::Carthage;
  carthage.display_name = "Carthage";
  carthage.doctrine = "carthage";
  nation_registry.register_nation(std::move(carthage));
  Game::Systems::TroopProfileService::instance().clear();

  Render::GL::Renderer renderer(Render::ShaderQuality::None);
  ASSERT_TRUE(renderer.initialize());

  Engine::Core::World world;
  Engine::Core::Entity* commander = world.create_entity();
  ASSERT_NE(commander, nullptr);
  add_test_unit(*commander,
                SpawnType::CarthageSwordCommander,
                NationID::Carthage,
                1,
                "troops/carthage/commanders/hannibal_barca");

  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.prewarm_unit_templates(&world);
  Render::Creature::set_runtime_bake_forbidden(true);

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto commander_renderer =
      registry.get("troops/carthage/commanders/hannibal_barca");
  ASSERT_TRUE(static_cast<bool>(commander_renderer));

  Engine::Core::StandaloneEntity runtime_entity_scratch(9004);
  Engine::Core::Entity& runtime_entity = runtime_entity_scratch.entity();
  add_test_unit(runtime_entity,
                SpawnType::CarthageSwordCommander,
                NationID::Carthage,
                1,
                "troops/carthage/commanders/hannibal_barca");

  renderer.rigged_mesh_cache().reset_frame_stats();

  Render::GL::DrawContext ctx{renderer.resources(),
                              &runtime_entity,
                              nullptr,
                              renderer.world_view(),
                              QMatrix4x4()};
  ctx.renderer_id = "troops/carthage/commanders/hannibal_barca";
  ctx.environment_lighting =
      renderer.has_gpu_backend() ? &renderer.environment_lighting() : nullptr;
  ctx.allow_template_cache = true;
  ctx.force_humanoid_lod = true;
  ctx.forced_humanoid_lod = CreatureLOD::Full;
  ctx.has_variant_override = true;
  ctx.variant_override = 0;

  commander_renderer(ctx, renderer);

  const auto& stats = renderer.rigged_mesh_cache().frame_stats();
  EXPECT_EQ(stats.misses, 0U);
  EXPECT_GT(stats.hits, 0U);

  renderer.shutdown();
  Render::Creature::set_runtime_bake_forbidden(false);
  Game::Systems::TroopProfileService::instance().clear();
  nation_registry.clear();
}

TEST(TemplatePrewarmRegression, WorldPrewarmsRomanSwordsmanGuardTemplates) {
  using Game::Systems::NationID;
  using Game::Units::SpawnType;
  using Render::Creature::CreatureLOD;

  auto& nation_registry = Game::Systems::NationRegistry::instance();
  nation_registry.clear();
  Game::Systems::Nation roman{};
  roman.id = NationID::RomanRepublic;
  roman.display_name = "Roman Republic";
  roman.doctrine = "rome";
  nation_registry.register_nation(std::move(roman));
  Game::Systems::TroopProfileService::instance().clear();

  Render::GL::Renderer renderer(Render::ShaderQuality::None);
  ASSERT_TRUE(renderer.initialize());

  Engine::Core::World world;
  Engine::Core::Entity* swordsman = world.create_entity();
  ASSERT_NE(swordsman, nullptr);
  add_test_unit(*swordsman,
                SpawnType::Swordsman,
                NationID::RomanRepublic,
                1,
                "troops/roman/swordsman");

  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.prewarm_unit_templates(&world);
  Render::Creature::set_runtime_bake_forbidden(true);

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto swordsman_renderer = registry.get("troops/roman/swordsman");
  ASSERT_TRUE(static_cast<bool>(swordsman_renderer));

  Engine::Core::StandaloneEntity runtime_entity_scratch(9005);
  Engine::Core::Entity& runtime_entity = runtime_entity_scratch.entity();
  add_test_unit(runtime_entity,
                SpawnType::Swordsman,
                NationID::RomanRepublic,
                1,
                "troops/roman/swordsman");

  Render::GL::AnimationInputs guard_anim{};
  guard_anim.is_guarding = true;
  guard_anim.guard_pose_progress = 1.0F;
  guard_anim.shield_formation_pose = Render::GL::ShieldFormationPose::RomanFront;

  renderer.rigged_mesh_cache().reset_frame_stats();

  Render::GL::DrawContext ctx{renderer.resources(),
                              &runtime_entity,
                              nullptr,
                              renderer.world_view(),
                              QMatrix4x4()};
  ctx.renderer_id = "troops/roman/swordsman";
  ctx.environment_lighting =
      renderer.has_gpu_backend() ? &renderer.environment_lighting() : nullptr;
  ctx.allow_template_cache = true;
  ctx.force_humanoid_lod = true;
  ctx.forced_humanoid_lod = CreatureLOD::Full;
  ctx.force_single_soldier = true;
  ctx.has_variant_override = true;
  ctx.variant_override = 0;
  ctx.animation_override = &guard_anim;

  swordsman_renderer(ctx, renderer);

  const auto& stats = renderer.rigged_mesh_cache().frame_stats();
  EXPECT_EQ(stats.misses, 0U);
  EXPECT_GT(stats.hits, 0U);

  renderer.shutdown();
  Render::Creature::set_runtime_bake_forbidden(false);
  Game::Systems::TroopProfileService::instance().clear();
  nation_registry.clear();
}

TEST(TemplatePrewarmRegression, WorldPrewarmsCarthageSpearmanFacialHairVariants) {
  using Game::Systems::NationID;
  using Game::Units::SpawnType;
  using Render::Creature::CreatureLOD;

  auto& nation_registry = Game::Systems::NationRegistry::instance();
  nation_registry.clear();
  Game::Systems::Nation carthage{};
  carthage.id = NationID::Carthage;
  carthage.display_name = "Carthage";
  carthage.doctrine = "carthage";
  nation_registry.register_nation(std::move(carthage));
  Game::Systems::TroopProfileService::instance().clear();

  Render::GL::Renderer renderer(Render::ShaderQuality::None);
  ASSERT_TRUE(renderer.initialize());

  Engine::Core::World world;
  Engine::Core::Entity* spearman = world.create_entity();
  ASSERT_NE(spearman, nullptr);
  add_test_unit(*spearman,
                SpawnType::Spearman,
                NationID::Carthage,
                1,
                "troops/carthage/spearman");

  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.prewarm_unit_templates(&world);
  Render::Creature::set_runtime_bake_forbidden(true);

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto spearman_renderer = registry.get("troops/carthage/spearman");
  ASSERT_TRUE(static_cast<bool>(spearman_renderer));

  Engine::Core::StandaloneEntity runtime_entity_scratch(9003);
  Engine::Core::Entity& runtime_entity = runtime_entity_scratch.entity();
  add_test_unit(runtime_entity,
                SpawnType::Spearman,
                NationID::Carthage,
                1,
                "troops/carthage/spearman");

  Render::GL::DrawContext ctx{renderer.resources(),
                              &runtime_entity,
                              nullptr,
                              renderer.world_view(),
                              QMatrix4x4()};
  ctx.renderer_id = "troops/carthage/spearman";
  ctx.environment_lighting =
      renderer.has_gpu_backend() ? &renderer.environment_lighting() : nullptr;
  ctx.allow_template_cache = true;
  ctx.force_humanoid_lod = true;
  ctx.forced_humanoid_lod = CreatureLOD::Full;
  ctx.has_seed_override = true;

  for (std::uint32_t const seed : {0U, 4U, 11U, 12U}) {
    renderer.rigged_mesh_cache().reset_frame_stats();
    ctx.seed_override = seed;
    spearman_renderer(ctx, renderer);

    const auto& stats = renderer.rigged_mesh_cache().frame_stats();
    EXPECT_EQ(stats.misses, 0U) << "seed=" << seed;
    EXPECT_GT(stats.hits, 0U) << "seed=" << seed;
  }

  renderer.shutdown();
  Render::Creature::set_runtime_bake_forbidden(false);
  Game::Systems::TroopProfileService::instance().clear();
  nation_registry.clear();
}

TEST(TemplatePrewarmRegression,
     MixedCarthageSpearmanBeardVariantsRemainVisibleInQueuedFrame) {
  using Game::Systems::NationID;
  using Game::Units::SpawnType;
  using Render::Creature::CreatureLOD;

  auto& nation_registry = Game::Systems::NationRegistry::instance();
  nation_registry.clear();
  Game::Systems::Nation carthage{};
  carthage.id = NationID::Carthage;
  carthage.display_name = "Carthage";
  carthage.doctrine = "carthage";
  nation_registry.register_nation(std::move(carthage));
  Game::Systems::TroopProfileService::instance().clear();

  Render::GL::Renderer renderer(Render::ShaderQuality::None);
  ASSERT_TRUE(renderer.initialize());

  Render::GL::Camera camera;
  camera.set_perspective(60.0F, 4.0F / 3.0F, 0.1F, 100.0F);
  camera.look_at(QVector3D(0.0F, 3.0F, 8.0F),
                 QVector3D(0.0F, 1.0F, 0.0F),
                 QVector3D(0.0F, 1.0F, 0.0F));
  renderer.set_camera(&camera);

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto spearman_renderer = registry.get("troops/carthage/spearman");
  ASSERT_TRUE(static_cast<bool>(spearman_renderer));

  Engine::Core::StandaloneEntity clean_entity_scratch(9101);
  Engine::Core::Entity& clean_entity = clean_entity_scratch.entity();
  add_test_unit(clean_entity,
                SpawnType::Spearman,
                NationID::Carthage,
                1,
                "troops/carthage/spearman");
  Engine::Core::StandaloneEntity bearded_entity_scratch(9102);
  Engine::Core::Entity& bearded_entity = bearded_entity_scratch.entity();
  add_test_unit(bearded_entity,
                SpawnType::Spearman,
                NationID::Carthage,
                1,
                "troops/carthage/spearman");

  auto render_variant = [&](Engine::Core::Entity& entity, float x, std::uint32_t seed) {
    QMatrix4x4 model;
    model.translate(x, 0.0F, 0.0F);
    Render::GL::DrawContext ctx{
        renderer.resources(), &entity, nullptr, renderer.world_view(), model};
    ctx.renderer_id = "troops/carthage/spearman";
    ctx.environment_lighting =
        renderer.has_gpu_backend() ? &renderer.environment_lighting() : nullptr;
    ctx.camera = &camera;
    ctx.allow_template_cache = true;
    ctx.force_humanoid_lod = true;
    ctx.forced_humanoid_lod = CreatureLOD::Full;
    ctx.force_single_soldier = true;
    ctx.has_seed_override = true;
    ctx.seed_override = seed;
    spearman_renderer(ctx, renderer);
  };

  renderer.begin_frame();
  render_variant(clean_entity, -1.6F, 0U);
  render_variant(bearded_entity, 1.6F, 11U);
  renderer.end_frame();

  const QImage image = renderer.render_software_preview(160, 120);
  ASSERT_FALSE(image.isNull());
  const QColor clear = image.pixelColor(0, 0);

  auto count_non_clear = [&](int start_x, int end_x) {
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
      for (int x = start_x; x < end_x; ++x) {
        if (image.pixelColor(x, y) != clear) {
          ++count;
        }
      }
    }
    return count;
  };

  EXPECT_GT(count_non_clear(0, image.width() / 2), 20);
  EXPECT_GT(count_non_clear(image.width() / 2, image.width()), 20);

  renderer.shutdown();
  Game::Systems::TroopProfileService::instance().clear();
  nation_registry.clear();
}

} // namespace

TEST(TemplatePrewarmRegression, RuntimeBakePolicyIsRendererScoped) {
  Render::Creature::set_runtime_bake_forbidden(true);

  {
    Render::GL::Renderer portrait(Render::ShaderQuality::None);
    ASSERT_TRUE(portrait.initialize());
    EXPECT_TRUE(Render::Creature::runtime_bake_forbidden())
        << "a second renderer starting up must not lift the gameplay barrier";
    portrait.shutdown();
    EXPECT_TRUE(Render::Creature::runtime_bake_forbidden())
        << "a second renderer shutting down must not lift the gameplay barrier";
  }
  EXPECT_TRUE(Render::Creature::runtime_bake_forbidden());

  Render::Creature::set_runtime_bake_forbidden(false);
}

namespace {

auto rigged_asset_is_baked(Render::GL::Renderer& renderer,
                           const Render::GL::HumanoidPrewarmTarget& target,
                           CreatureLOD lod) -> bool {
  auto& handles = CreatureRenderAssetHandleRegistry::instance();
  const auto* handle =
      handles.get(handles.get_or_create(target.asset, target.archetype));
  if (handle == nullptr) {
    return false;
  }
  for (const auto& playback : handle->playback) {
    if (playback.blob != nullptr && playback.frame_count != 0U) {
      return renderer.rigged_mesh_cache().find_rigged_asset(rigged_asset_key(
                 *handle, lod, playback.blob->species_id())) != nullptr;
    }
  }
  return false;
}

} // namespace

TEST(TemplatePrewarmRegression, WorldPrewarmBakesBuilderToolsAndActorBodies) {
  using Game::Systems::NationID;
  using Game::Units::SpawnType;

  auto& nation_registry = Game::Systems::NationRegistry::instance();
  nation_registry.clear();
  nation_registry.register_default_nations();

  Render::GL::Renderer renderer(Render::ShaderQuality::None);
  ASSERT_TRUE(renderer.initialize());

  Engine::Core::World world;
  Engine::Core::Entity* roman = world.create_entity();
  ASSERT_NE(roman, nullptr);
  add_test_unit(
      *roman, SpawnType::Archer, NationID::RomanRepublic, 1, "troops/roman/archer");
  Engine::Core::Entity* punic = world.create_entity();
  ASSERT_NE(punic, nullptr);
  add_test_unit(
      *punic, SpawnType::Archer, NationID::Carthage, 2, "troops/carthage/archer");

  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.prewarm_unit_templates(&world);

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const bool actors_use_minimal = Render::GL::civilian_actor_minimal_lod_allowed();

  for (const char* renderer_id : {"troops/roman/builder", "troops/carthage/builder"}) {
    SCOPED_TRACE(renderer_id);
    const auto* builder = dynamic_cast<const Render::GL::HumanoidRendererBase*>(
        registry.get_preparer(registry.get_handle(renderer_id)));
    ASSERT_NE(builder, nullptr);
    const auto& spec = builder->visual_spec();
    ASSERT_NE(spec.animation_manifest.variant_table, nullptr);

    auto const targets = Render::GL::variant_table_prewarm_targets(spec);

    for (auto const job : {Animation::HumanoidWorkJob::Build,
                           Animation::HumanoidWorkJob::Chop,
                           Animation::HumanoidWorkJob::Quarry,
                           Animation::HumanoidWorkJob::Reap,
                           Animation::HumanoidWorkJob::Butcher}) {
      auto const role = Animation::humanoid_construction_role_for_job(job);
      auto const index = Animation::humanoid_construction_variant_for_role(role);
      auto const archetype =
          spec.animation_manifest.variant_table->archetype_for_variant[index];
      ASSERT_NE(archetype, Render::Creature::k_invalid_archetype);
      EXPECT_TRUE(std::any_of(
          targets.begin(),
          targets.end(),
          [&](const auto& target) { return target.archetype == archetype; }))
          << "job " << static_cast<int>(job);
    }
    for (std::uint8_t index = 0;
         index < spec.animation_manifest.variant_table->variant_stride;
         ++index) {
      auto const archetype =
          spec.animation_manifest.variant_table->archetype_for_variant[index];
      EXPECT_TRUE(std::any_of(
          targets.begin(),
          targets.end(),
          [&](const auto& target) { return target.archetype == archetype; }))
          << "variant " << static_cast<int>(index);

      auto const bearded = Render::Humanoid::facial_hair_body_archetype(
          archetype, Render::GL::FacialHairStyle::FullBeard);
      EXPECT_TRUE(
          std::any_of(targets.begin(),
                      targets.end(),
                      [&](const auto& target) { return target.archetype == bearded; }))
          << "bearded variant " << static_cast<int>(index);
    }
    for (const auto& target : targets) {
      EXPECT_TRUE(rigged_asset_is_baked(renderer, target, CreatureLOD::Full))
          << "archetype " << target.archetype;
    }
  }

  auto const actors = Render::GL::civilian_actor_prewarm_targets();

  EXPECT_GE(actors.size(), 12U);
  for (bool const carthage : {false, true}) {
    auto const& crew = Render::GL::nation_crew_rig(carthage);
    ASSERT_TRUE(crew.valid());
    EXPECT_TRUE(std::any_of(actors.begin(), actors.end(), [&](const auto& target) {
      return target.archetype == crew.idle;
    }));
  }
  for (const auto& target : actors) {
    EXPECT_TRUE(rigged_asset_is_baked(renderer, target, CreatureLOD::Full))
        << "archetype " << target.archetype;
    if (actors_use_minimal) {
      EXPECT_TRUE(rigged_asset_is_baked(renderer, target, CreatureLOD::Minimal))
          << "archetype " << target.archetype;
    }
  }

  renderer.shutdown();
  Render::Creature::set_runtime_bake_forbidden(false);
  Game::Systems::TroopProfileService::instance().clear();
  nation_registry.clear();
}

TEST(TemplatePrewarmRegression, WorldPrewarmBakesRosterTroopsNotYetOnTheMap) {
  using Game::Systems::NationID;
  using Game::Units::SpawnType;

  auto& nation_registry = Game::Systems::NationRegistry::instance();
  nation_registry.clear();
  nation_registry.register_default_nations();

  Render::GL::Renderer renderer(Render::ShaderQuality::None);
  ASSERT_TRUE(renderer.initialize());

  Engine::Core::World world;
  Engine::Core::Entity* roman = world.create_entity();
  ASSERT_NE(roman, nullptr);
  add_test_unit(
      *roman, SpawnType::Archer, NationID::RomanRepublic, 1, "troops/roman/archer");
  Engine::Core::Entity* punic = world.create_entity();
  ASSERT_NE(punic, nullptr);
  add_test_unit(
      *punic, SpawnType::Archer, NationID::Carthage, 2, "troops/carthage/archer");

  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.prewarm_unit_templates(&world);
  Render::Creature::set_runtime_bake_forbidden(true);

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);

  struct Trained {
    SpawnType spawn_type;
    NationID nation;
    const char* renderer_id;
  };
  std::uint32_t scratch_id = 9100;
  for (const Trained& trained :
       {Trained{
            SpawnType::HorseArcher, NationID::Carthage, "troops/carthage/horse_archer"},
        Trained{SpawnType::HorseSpearman,
                NationID::Carthage,
                "troops/carthage/horse_spearman"},
        Trained{SpawnType::Spearman, NationID::RomanRepublic, "troops/roman/spearman"},
        Trained{SpawnType::Healer, NationID::RomanRepublic, "troops/roman/healer"}}) {
    SCOPED_TRACE(trained.renderer_id);
    const auto fn = registry.get(trained.renderer_id);
    ASSERT_TRUE(static_cast<bool>(fn));

    Engine::Core::StandaloneEntity scratch(scratch_id++);
    Engine::Core::Entity& unit = scratch.entity();
    add_test_unit(unit, trained.spawn_type, trained.nation, 1, trained.renderer_id);

    renderer.rigged_mesh_cache().reset_frame_stats();
    Render::GL::DrawContext ctx{
        renderer.resources(), &unit, nullptr, renderer.world_view(), QMatrix4x4()};
    ctx.renderer_id = trained.renderer_id;
    ctx.environment_lighting =
        renderer.has_gpu_backend() ? &renderer.environment_lighting() : nullptr;
    ctx.allow_template_cache = true;
    ctx.force_humanoid_lod = true;
    ctx.forced_humanoid_lod = CreatureLOD::Full;
    ctx.force_quadruped_lod = true;
    ctx.forced_quadruped_lod = CreatureLOD::Full;
    ctx.has_variant_override = true;
    ctx.variant_override = 0;
    fn(ctx, renderer);

    const auto& stats = renderer.rigged_mesh_cache().frame_stats();
    EXPECT_EQ(stats.misses, 0U);
    EXPECT_GT(stats.hits, 0U);
  }

  renderer.shutdown();
  Render::Creature::set_runtime_bake_forbidden(false);
  Game::Systems::TroopProfileService::instance().clear();
  nation_registry.clear();
}
