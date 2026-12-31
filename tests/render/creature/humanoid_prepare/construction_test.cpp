#include <QMatrix4x4>
#include <QVector3D>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <limits>
#include <numbers>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "animation/bpat/bpat_format.h"
#include "animation/clip_manifest.h"
#include "animation/selection_manifest.h"
#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/formation/unit_layout.h"
#include "game/session/session_context.h"
#include "game/units/spawn_type.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/pipeline/humanoid_playback.h"
#include "render/creature/humanoid/runtime/formation_instance_layout.h"
#include "render/creature/humanoid/runtime/frame_control.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/instance_state.h"
#include "render/creature/humanoid/runtime/prepare.h"
#include "render/creature/humanoid_clip_ids.h"
#include "render/creature/pipeline/humanoid_animation_selection.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/creature/pose_intent.h"
#include "render/creature/render_request.h"
#include "render/entity/registry.h"
#include "render/entity/selection_ring_layout.h"
#include "render/frame/draw_context.h"
#include "render/frame/role_color_palette.h"
#include "render/frame/world_view.h"
#include "render/geom/rigged_mesh.h"
#include "tests/render/creature/humanoid_prepare/prepare_test_support.h"

namespace {

using HumanoidTest::CountingSubmitter;
using HumanoidTest::find_archetype_id;
using HumanoidTest::render_runtime_mesh_count;
using HumanoidTest::ScopedFlatTerrain;
using HumanoidTest::test_runtime;

auto render_builder_submission_count(const char* renderer_id,
                                     Game::Systems::NationID nation_id,
                                     bool constructing) -> int {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get(renderer_id);
  EXPECT_TRUE(static_cast<bool>(renderer));
  if (!renderer) {
    return 0;
  }

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  EXPECT_NE(unit, nullptr);
  if (unit == nullptr) {
    return 0;
  }
  unit->spawn_type = Game::Units::SpawnType::Builder;
  unit->nation_id = nation_id;

  if (constructing) {
    auto* builder = entity.add_component<Engine::Core::BuilderProductionComponent>();
    EXPECT_NE(builder, nullptr);
    if (builder == nullptr) {
      return 0;
    }
    builder->in_progress = true;
    builder->has_construction_site = true;
    builder->at_construction_site = true;
    builder->build_time = 10.0F;
    builder->time_remaining = 5.0F;
    builder->construction_site_x = 2.0F;
    builder->construction_site_z = 0.0F;
  }

  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  return sink.rigged_calls;
}

auto render_builder_unique_tool_mesh_count(
    const char* renderer_id, Game::Systems::NationID nation_id) -> std::size_t {
  Render::GL::reset_humanoid_runtime_context();

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get(renderer_id);
  EXPECT_TRUE(static_cast<bool>(renderer));
  if (!renderer) {
    return 0U;
  }

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  EXPECT_NE(unit, nullptr);
  if (unit == nullptr) {
    return 0U;
  }
  unit->spawn_type = Game::Units::SpawnType::Builder;
  unit->nation_id = nation_id;
  unit->render_individuals_per_unit_override = 12;

  auto* builder = entity.add_component<Engine::Core::BuilderProductionComponent>();
  EXPECT_NE(builder, nullptr);
  if (builder == nullptr) {
    return 0U;
  }
  builder->in_progress = true;
  builder->has_construction_site = true;
  builder->at_construction_site = true;
  builder->build_time = 10.0F;
  builder->time_remaining = 4.0F;
  builder->construction_site_x = 2.0F;
  builder->construction_site_z = 0.0F;

  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  EXPECT_GT(sink.rigged_calls, 0);

  return std::unordered_set(sink.worn_meshes.begin(), sink.worn_meshes.end()).size();
}

auto render_civilian_submission_count(const char* renderer_id,
                                      Game::Systems::NationID nation_id) -> int {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get(renderer_id);
  EXPECT_TRUE(static_cast<bool>(renderer));
  if (!renderer) {
    return 0;
  }

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(2);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  EXPECT_NE(unit, nullptr);
  if (unit == nullptr) {
    return 0;
  }
  unit->spawn_type = Game::Units::SpawnType::Civilian;
  unit->nation_id = nation_id;

  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  return sink.rigged_calls;
}

auto render_builder_bone_palette(const char* renderer_id,
                                 Game::Systems::NationID nation_id,
                                 bool constructing,
                                 float time_remaining) -> const QMatrix4x4* {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get(renderer_id);
  EXPECT_TRUE(static_cast<bool>(renderer));
  if (!renderer) {
    return nullptr;
  }

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  EXPECT_NE(unit, nullptr);
  if (unit == nullptr) {
    return nullptr;
  }
  unit->spawn_type = Game::Units::SpawnType::Builder;
  unit->nation_id = nation_id;

  if (constructing) {
    auto* builder = entity.add_component<Engine::Core::BuilderProductionComponent>();
    EXPECT_NE(builder, nullptr);
    if (builder == nullptr) {
      return nullptr;
    }
    builder->in_progress = true;
    builder->has_construction_site = true;
    builder->at_construction_site = true;
    builder->build_time = 10.0F;
    builder->time_remaining = time_remaining;
    builder->construction_site_x = 2.0F;
    builder->construction_site_z = 0.0F;
  }

  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  EXPECT_GT(sink.rigged_calls, 0);
  return sink.last_bone_palette;
}

auto render_builder_min_world_y(const char* renderer_id,
                                Game::Systems::NationID nation_id,
                                float terrain_height) -> float {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get(renderer_id);
  EXPECT_TRUE(static_cast<bool>(renderer));
  if (!renderer) {
    return std::numeric_limits<float>::infinity();
  }

  ScopedFlatTerrain const terrain(terrain_height);

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  EXPECT_NE(unit, nullptr);
  if (unit == nullptr) {
    return std::numeric_limits<float>::infinity();
  }
  unit->spawn_type = Game::Units::SpawnType::Builder;
  unit->nation_id = nation_id;
  unit->render_individuals_per_unit_override = 1;

  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  EXPECT_NE(transform, nullptr);
  if (transform == nullptr) {
    return std::numeric_limits<float>::infinity();
  }
  transform->position.x = 0.35F;
  transform->position.y = 6.0F;
  transform->position.z = -0.2F;
  transform->scale.x = 0.5F;
  transform->scale.y = 0.5F;
  transform->scale.z = 0.5F;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  EXPECT_GT(sink.rigged_calls, 0);
  if (sink.rigged_mesh_min_world_y.empty()) {
    return std::numeric_limits<float>::infinity();
  }
  return sink.rigged_mesh_min_world_y.front();
}

TEST(HumanoidPrepare, BuiltInBuildersSubmitRiggedGeometry) {
  EXPECT_GT(render_builder_submission_count(
                "troops/roman/builder", Game::Systems::NationID::RomanRepublic, false),
            0);
  EXPECT_GT(render_builder_submission_count(
                "troops/carthage/builder", Game::Systems::NationID::Carthage, false),
            0);
}

TEST(HumanoidPrepare, BuiltInCiviliansSubmitRiggedGeometry) {
  EXPECT_GT(render_civilian_submission_count("troops/roman/civilian",
                                             Game::Systems::NationID::RomanRepublic),
            0);
  EXPECT_GT(render_civilian_submission_count("troops/carthage/civilian",
                                             Game::Systems::NationID::Carthage),
            0);
}

TEST(HumanoidPrepare, UnarmedSupportArchetypesRouteMeleeToDedicatedBpatClips) {
  EXPECT_GT(render_builder_submission_count(
                "troops/roman/builder", Game::Systems::NationID::RomanRepublic, false),
            0);
  EXPECT_GT(render_builder_submission_count(
                "troops/carthage/builder", Game::Systems::NationID::Carthage, false),
            0);
  EXPECT_GT(render_civilian_submission_count("troops/roman/civilian",
                                             Game::Systems::NationID::RomanRepublic),
            0);
  EXPECT_GT(render_civilian_submission_count("troops/carthage/civilian",
                                             Game::Systems::NationID::Carthage),
            0);
  (void)render_runtime_mesh_count("troops/roman/healer",
                                  Game::Units::SpawnType::Healer,
                                  Game::Systems::NationID::RomanRepublic,
                                  false);
  (void)render_runtime_mesh_count("troops/carthage/healer",
                                  Game::Units::SpawnType::Healer,
                                  Game::Systems::NationID::Carthage,
                                  false);

  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  constexpr std::array<std::string_view, 6> k_unarmed_roles{{
      "troops/roman/builder",
      "troops/carthage/builder",
      "troops/roman/civilian",
      "troops/carthage/civilian",
      "troops/roman/healer",
      "troops/carthage/healer",
  }};
  for (auto const role : k_unarmed_roles) {
    auto const archetype = find_archetype_id(role);
    ASSERT_NE(archetype, Render::Creature::k_invalid_archetype) << role;
    EXPECT_EQ(registry.clip_variant_count(
                  archetype, Render::Creature::AnimationStateId::AttackMelee),
              Animation::k_humanoid_unarmed_variant_count)
        << role;
    EXPECT_EQ(registry.resolve_bpat_clip(
                  archetype, Render::Creature::AnimationStateId::AttackMelee, 0U),
              Animation::k_humanoid_unarmed_jab_clip)
        << role;
    EXPECT_EQ(registry.resolve_bpat_clip(
                  archetype, Render::Creature::AnimationStateId::AttackMelee, 1U),
              Animation::k_humanoid_unarmed_cross_clip)
        << role;
    EXPECT_EQ(registry.resolve_bpat_clip(
                  archetype, Render::Creature::AnimationStateId::AttackMelee, 2U),
              Animation::k_humanoid_unarmed_hook_clip)
        << role;
  }

  auto const armed_healer = find_archetype_id("troops/carthage/healer");
  auto const unarmed_healer = find_archetype_id("troops/carthage/healer/unarmed");
  ASSERT_NE(armed_healer, Render::Creature::k_invalid_archetype);
  ASSERT_NE(unarmed_healer, Render::Creature::k_invalid_archetype);
  auto const* armed_desc = registry.get(armed_healer);
  auto const* unarmed_desc = registry.get(unarmed_healer);
  ASSERT_NE(armed_desc, nullptr);
  ASSERT_NE(unarmed_desc, nullptr);
  EXPECT_EQ(armed_desc->bake_attachment_count, unarmed_desc->bake_attachment_count + 1U)
      << "the Carthaginian healer must put the stave away for bare-hand combat";
}

TEST(HumanoidPrepare, BuiltInBuildersSubmitRiggedGeometryWhileConstructing) {
  EXPECT_GT(render_builder_submission_count(
                "troops/roman/builder", Game::Systems::NationID::RomanRepublic, true),
            0);
  EXPECT_GT(render_builder_submission_count(
                "troops/carthage/builder", Game::Systems::NationID::Carthage, true),
            0);
}

TEST(HumanoidPrepare, BuiltInBuildersVisibleIdleGeometryTouchesTerrain) {
  EXPECT_NEAR(render_builder_min_world_y(
                  "troops/roman/builder", Game::Systems::NationID::RomanRepublic, 2.4F),
              2.4F,
              0.25F);
  EXPECT_NEAR(render_builder_min_world_y(
                  "troops/carthage/builder", Game::Systems::NationID::Carthage, 2.4F),
              2.4F,
              0.25F);
}

TEST(HumanoidPrepare, BuilderConstructionFormationFacesInward) {
  auto const layout =
      Game::Formation::UnitLayoutLibrary::instance().resolve("rome", "work_party");
  ASSERT_NE(layout, Game::Formation::k_invalid_layout);

  float const spacing = 2.0F;
  constexpr int total = 8;
  for (int idx = 0; idx < total; ++idx) {
    Game::Formation::UnitLayoutQuery query;
    query.layout = layout;
    query.index = idx;
    query.row = 0;
    query.col = idx;
    query.rows = 1;
    query.cols = total;
    query.spacing = spacing;
    query.seed = 0x12345678U;
    auto const offset = Game::Formation::UnitLayoutSystem::instance().offset(query);
    float const yaw_rad = offset.yaw_offset * (std::numbers::pi_v<float> / 180.0F);
    float const world_x = offset.offset_x;
    float const world_z = offset.offset_z;

    float const face_x = std::sin(yaw_rad);
    float const face_z = std::cos(yaw_rad);

    float const world_r = std::sqrt(world_x * world_x + world_z * world_z);
    ASSERT_GT(world_r, 0.001F);
    float const inward_x = -world_x / world_r;
    float const inward_z = -world_z / world_r;
    EXPECT_NEAR(face_x, inward_x, 0.01F) << "idx=" << idx;
    EXPECT_NEAR(face_z, inward_z, 0.01F) << "idx=" << idx;
  }
}

TEST(HumanoidPrepare,
     RenderedSoldierRootsMatchRingsDuringTurnsCompressionAndIdleCorrections) {
  Render::GL::HumanoidRendererBase const owner;
  for (float const fps : {30.0F, 60.0F, 144.0F}) {
    SCOPED_TRACE(fps);
    Engine::Core::StandaloneEntity scratch(4344);
    auto& entity = scratch.entity();
    auto* unit =
        entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 2.0F);
    unit->spawn_type = Game::Units::SpawnType::Spearman;
    unit->nation_id = Game::Systems::NationID::RomanRepublic;
    unit->render_individuals_per_unit_override = 3;
    auto* transform = entity.add_component<Engine::Core::TransformComponent>();
    transform->scale = {0.55F, 0.55F, 0.55F};
    auto* shared = entity.add_component<Engine::Core::FormationPresentationComponent>();
    shared->rows = 1;
    shared->cols = 3;
    shared->soldiers.resize(3);
    for (std::uint16_t index = 0; index < 3; ++index) {
      shared->soldiers[index].slot_index = index;
      shared->soldiers[index].col = index;
      shared->soldiers[index].alive = true;
    }
    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.entity = &entity;
    ctx.allow_template_cache = false;
    float previous_idle_yaw = 0.0F;
    for (std::uint32_t frame = 0; frame < 90; ++frame) {
      bool const idle = frame >= 30;
      transform->rotation.y = idle ? 30.0F : static_cast<float>(frame);
      transform->position = {
          2.0F, 0.0F, idle ? 1.0F : static_cast<float>(frame) / 30.0F};
      for (std::size_t index = 0; index < shared->soldiers.size(); ++index) {
        shared->soldiers[index].local_x =
            (static_cast<float>(index) - 1.0F) *
            (idle ? 0.82F : 1.0F - 0.18F * static_cast<float>(frame) / 30.0F);
        shared->soldiers[index].local_z =
            idle ? (frame % 2 == 0 ? -0.01F : 0.01F) : 0.0F;
      }
      Render::GL::AnimationInputs anim{};
      anim.time = static_cast<float>(frame) / fps;
      anim.movement_state = idle ? Render::Creature::MovementAnimationState::Idle
                                 : Render::Creature::MovementAnimationState::Walk;
      Render::Humanoid::HumanoidPreparation prep;
      Render::Humanoid::prepare_humanoid_instances(
          owner, ctx, anim, test_runtime(frame), prep);
      auto const bodies = prep.bodies.requests();
      auto const root = Render::Entity::resolve_formation_root(&entity, *transform);
      auto const rings =
          Render::GL::build_selection_ring_layout({.soldiers = shared->soldiers,
                                                   .position = root.position,
                                                   .yaw_degrees = root.yaw});
      ASSERT_EQ(bodies.size(), rings.size());
      ASSERT_EQ(bodies.size(), 3U);
      for (std::size_t index = 0; index < bodies.size(); ++index) {
        auto const origin = bodies[index].world.map(QVector3D());
        EXPECT_NEAR(origin.x(), rings[index].world_x, 1e-5F);
        EXPECT_NEAR(origin.z(), rings[index].world_z, 1e-5F);
      }
      auto const forward = bodies.front().world.mapVector(QVector3D(0.0F, 0.0F, 1.0F));
      float const yaw = std::atan2(forward.x(), forward.z());
      if (frame > 60) {
        EXPECT_NEAR(yaw, previous_idle_yaw, 1e-5F);
      }
      previous_idle_yaw = yaw;
    }
  }
}

TEST(HumanoidPrepare, ActiveBuilderWorkOverridesSharedTravellingRowsWithCircle) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(4242);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 2.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Builder;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  unit->render_individuals_per_unit_override = 4;
  entity.add_component<Engine::Core::TransformComponent>();
  auto* shared = entity.add_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(shared, nullptr);
  shared->rows = 2;
  shared->cols = 2;
  for (std::uint16_t index = 0; index < 4U; ++index) {
    shared->soldiers.push_back({.slot_index = index,
                                .row = static_cast<std::uint16_t>(index / 2U),
                                .col = static_cast<std::uint16_t>(index % 2U),
                                .local_x = 20.0F + static_cast<float>(index),
                                .local_z = 30.0F,
                                .alive = true});
  }
  ctx.entity = &entity;

  Render::GL::AnimationInputs anim{};
  anim.is_constructing = true;
  anim.construction_progress = 0.5F;
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  auto const* cache =
      entity.get_component<Render::Humanoid::HumanoidInstanceStateComponent>();
  ASSERT_NE(cache, nullptr);
  ASSERT_EQ(cache->layout.instances.size(), 4U);
  EXPECT_EQ(
      cache->layout.unit_layout,
      Game::Formation::UnitLayoutLibrary::instance().resolve("rome", "work_party"));
  for (auto const& soldier : cache->layout.instances) {
    EXPECT_LT(std::abs(soldier.offset_x), 10.0F);
    EXPECT_LT(std::abs(soldier.offset_z), 10.0F);
    EXPECT_GT(std::hypot(soldier.offset_x, soldier.offset_z), 1.0F);
  }
}

TEST(HumanoidPrepare, ConstructingBuilderRingsFollowTheWorkCircleBodies) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(4245);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 2.0F);
  unit->spawn_type = Game::Units::SpawnType::Builder;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  unit->render_individuals_per_unit_override = 4;
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  transform->position = {5.0F, 0.0F, -3.0F};
  transform->rotation.y = 40.0F;
  auto* shared = entity.add_component<Engine::Core::FormationPresentationComponent>();
  shared->rows = 2;
  shared->cols = 2;
  for (std::uint16_t index = 0; index < 4U; ++index) {
    shared->soldiers.push_back({.slot_index = index,
                                .row = static_cast<std::uint16_t>(index / 2U),
                                .col = static_cast<std::uint16_t>(index % 2U),
                                .local_x = 20.0F + static_cast<float>(index),
                                .local_z = 30.0F,
                                .alive = true});
  }
  ctx.entity = &entity;

  Render::GL::AnimationInputs anim{};
  anim.is_constructing = true;
  anim.construction_progress = 0.5F;
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  auto const* cache =
      entity.get_component<Render::Humanoid::HumanoidInstanceStateComponent>();
  ASSERT_NE(cache, nullptr);
  auto const root = Render::Entity::resolve_formation_root(&entity, *transform);
  auto const shared_rings =
      Render::GL::build_selection_ring_layout({.soldiers = shared->soldiers,
                                               .position = root.position,
                                               .yaw_degrees = root.yaw});
  auto const rings = Render::GL::build_selection_ring_layout(
      {.soldiers = shared->soldiers,
       .position = root.position,
       .yaw_degrees = root.yaw,
       .body_slots = Render::GL::selection_ring_body_slots(
           true, &cache->layout, shared->soldiers.size())});
  auto const bodies = prep.bodies.requests();
  ASSERT_EQ(bodies.size(), 4U);
  ASSERT_EQ(rings.size(), bodies.size());
  ASSERT_EQ(shared_rings.size(), bodies.size());
  for (std::size_t index = 0; index < bodies.size(); ++index) {
    auto const origin = bodies[index].world.map(QVector3D());
    EXPECT_NEAR(origin.x(), rings[index].world_x, 1e-4F) << "idx=" << index;
    EXPECT_NEAR(origin.z(), rings[index].world_z, 1e-4F) << "idx=" << index;
    EXPECT_GT(std::hypot(origin.x() - shared_rings[index].world_x,
                         origin.z() - shared_rings[index].world_z),
              10.0F)
        << "idx=" << index;
  }

  EXPECT_TRUE(Render::GL::selection_ring_body_slots(
                  false, &cache->layout, shared->soldiers.size())
                  .empty());
}

TEST(HumanoidPrepare, BuilderConstructionPlaybackUsesWorkClip) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::Pipeline::humanoid_bpat_playback_for_anim;
  using Render::Creature::Pipeline::humanoid_clip_variant_for_anim;

  EXPECT_GT(render_builder_submission_count(
                "troops/roman/builder", Game::Systems::NationID::RomanRepublic, true),
            0);

  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const builder_id = find_archetype_id("troops/roman/builder");
  ASSERT_NE(builder_id, Render::Creature::k_invalid_archetype);

  Render::GL::HumanoidAnimationContext construct_anim{};
  construct_anim.inputs.is_constructing = true;
  construct_anim.inputs.construction_progress = 0.35F;
  construct_anim.jitter_seed = 0.11F;

  auto const playback = humanoid_bpat_playback_for_anim(
      builder_id, Render::Creature::Bpat::k_species_humanoid, construct_anim);
  ASSERT_TRUE(playback.has_value());
  EXPECT_EQ(playback->clip_id,
            registry.resolve_bpat_clip(
                builder_id,
                AnimationStateId::AttackSword,
                humanoid_clip_variant_for_anim(builder_id, construct_anim)));
  EXPECT_NE(playback->clip_id, registry.bpat_clip(builder_id, AnimationStateId::Idle));
}

TEST(HumanoidPrepare, ConstructionVariantTableMapsFourRolesToExpectedRequests) {
  class FixedSpecRenderer final : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::Pipeline::UnitVisualSpec spec)
        : Render::GL::HumanoidRendererBase(std::move(spec)) {}
  };

  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeVariantTable;

  EXPECT_GT(render_builder_submission_count(
                "troops/roman/builder", Game::Systems::NationID::RomanRepublic, true),
            0);

  auto const archetype_id = find_archetype_id("troops/roman/builder");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);

  static const ArchetypeVariantTable k_variant_table = [archetype_id]() {
    ArchetypeVariantTable t{};
    t.variant_trigger_pose = Render::Creature::PoseIntent::Construct;
    t.variant_stride = 4;
    t.variant_is_seed_based = true;
    t.archetype_for_variant[0] = archetype_id;
    t.state_for_variant[0] = AnimationStateId::AttackSword;
    t.archetype_for_variant[1] = archetype_id;
    t.state_for_variant[1] = AnimationStateId::AttackSword;
    t.archetype_for_variant[2] = archetype_id;
    t.state_for_variant[2] = AnimationStateId::AttackSword;
    t.archetype_for_variant[3] = archetype_id;
    t.state_for_variant[3] = AnimationStateId::Hold;
    return t;
  }();

  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/construction_variant_role_renderer";
  spec.archetype_id = archetype_id;
  spec.animation_manifest.variant_table = &k_variant_table;
  FixedSpecRenderer const owner(spec);

  Engine::Core::StandaloneEntity entity_scratch(17);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  auto* builder = entity.add_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(builder, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Builder;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  unit->render_individuals_per_unit_override = 16;
  builder->in_progress = true;
  builder->has_construction_site = true;
  builder->at_construction_site = true;
  builder->build_time = 10.0F;
  builder->time_remaining = 6.0F;
  builder->construction_site_x = 2.0F;
  builder->construction_site_z = 0.0F;

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;
  ctx.force_humanoid_lod = true;
  ctx.forced_humanoid_lod = Render::Creature::CreatureLOD::Full;
  ctx.animation_time = 0.25F;
  ctx.entity = &entity;

  Render::GL::AnimationInputs anim{};
  anim.time = ctx.animation_time;
  anim.is_constructing = true;
  anim.construction_progress = 0.40F;

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  ASSERT_EQ(prep.bodies.requests().size(), 16U);

  for (auto const& req : prep.bodies.requests()) {
    auto const role = Animation::resolve_humanoid_construction_role({
        .seed = req.seed,
        .variant_table_can_select_roles = true,
        .variant_stride = k_variant_table.variant_stride,
        .variant_is_seed_based = k_variant_table.variant_is_seed_based,
    });
    ASSERT_NE(role, Animation::HumanoidConstructionRole::None);

    EXPECT_EQ(req.clip_id, Animation::humanoid_construction_clip_for_role(role))
        << "a constructing soldier plays the dedicated work clip for its role, never a "
           "sword swing";
    EXPECT_EQ(req.clip_variant, 0U);
    EXPECT_GE(req.phase, 0.0F);
    EXPECT_LT(req.phase, 1.0F) << "the work clip loops on the jittered work cycle";
    if (role == Animation::HumanoidConstructionRole::KneelingChisel) {
      EXPECT_EQ(req.state, AnimationStateId::Hold);
    } else {
      EXPECT_EQ(req.state, AnimationStateId::AttackSword);
    }
  }
}

TEST(HumanoidPrepare, TheWorkJobPicksTheToolAndTheClip) {
  EXPECT_EQ(
      Animation::humanoid_construction_role_for_job(Animation::HumanoidWorkJob::Reap),
      Animation::HumanoidConstructionRole::Reap);
  EXPECT_EQ(
      Animation::humanoid_construction_role_for_job(Animation::HumanoidWorkJob::Chop),
      Animation::HumanoidConstructionRole::Hammer);
  EXPECT_EQ(
      Animation::humanoid_construction_role_for_job(Animation::HumanoidWorkJob::Quarry),
      Animation::HumanoidConstructionRole::KneelingChisel);
  EXPECT_EQ(Animation::humanoid_construction_role_for_job(
                Animation::HumanoidWorkJob::Butcher),
            Animation::HumanoidConstructionRole::Hammer)
      << "a sheep is bonked with the mallet, never knifed";
  EXPECT_EQ(
      Animation::humanoid_construction_role_for_job(Animation::HumanoidWorkJob::Build),
      Animation::HumanoidConstructionRole::None)
      << "building keeps the seeded mix of hammer, saw and chisel crews";

  EXPECT_EQ(Animation::resolve_humanoid_construction_role({
                .seed = 7U,
                .variant_table_can_select_roles = true,
                .variant_stride = 5U,
                .variant_is_seed_based = true,
                .job = Animation::HumanoidWorkJob::Reap,
            }),
            Animation::HumanoidConstructionRole::Reap);
  EXPECT_EQ(Animation::humanoid_construction_variant_for_role(
                Animation::HumanoidConstructionRole::Reap),
            4U);
  EXPECT_EQ(Animation::humanoid_construction_clip_for_role(
                Animation::HumanoidConstructionRole::Reap),
            Animation::k_humanoid_construct_reap_clip);
  EXPECT_LT(Animation::k_humanoid_construct_reap_clip,
            Animation::k_humanoid_clip_count);
}

TEST(HumanoidPrepare, BuiltInBuildersUseDifferentPoseWhileConstructing) {
  auto const* roman_idle = render_builder_bone_palette(
      "troops/roman/builder", Game::Systems::NationID::RomanRepublic, false, 10.0F);
  auto const* roman_constructing = render_builder_bone_palette(
      "troops/roman/builder", Game::Systems::NationID::RomanRepublic, true, 9.0F);
  auto const* carthage_idle = render_builder_bone_palette(
      "troops/carthage/builder", Game::Systems::NationID::Carthage, false, 10.0F);
  auto const* carthage_constructing = render_builder_bone_palette(
      "troops/carthage/builder", Game::Systems::NationID::Carthage, true, 9.0F);

  EXPECT_NE(roman_idle, roman_constructing);
  EXPECT_NE(carthage_idle, carthage_constructing);
}

auto render_builder_rigged_meshes(
    const char* renderer_id,
    Game::Systems::NationID nation_id,
    bool attacking,
    Game::Units::SpawnType spawn_type = Game::Units::SpawnType::Builder)
    -> std::vector<const Render::GL::RiggedMesh*> {
  Render::GL::reset_humanoid_runtime_context();
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get(renderer_id);
  EXPECT_TRUE(static_cast<bool>(renderer));
  if (!renderer) {
    return {};
  }

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;
  ctx.animation_time = 0.5F;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  EXPECT_NE(unit, nullptr);
  if (unit == nullptr) {
    return {};
  }
  unit->spawn_type = spawn_type;
  unit->nation_id = nation_id;
  Render::GL::AnimationInputs anim{};
  anim.time = ctx.animation_time;
  if (attacking) {
    anim.is_attacking = true;
    anim.is_melee = true;
    anim.combat_phase = Render::GL::CombatAnimPhase::Strike;
    anim.combat_phase_progress = 0.5F;
    anim.attack_family = Engine::Core::CombatAttackFamily::None;
  }
  ctx.animation_override = &anim;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  return sink.rigged_meshes;
}

TEST(HumanoidPrepare, BuiltInBuildersBrawlBareHanded) {
  for (auto const& [renderer_id, nation] :
       {std::pair{"troops/roman/builder", Game::Systems::NationID::RomanRepublic},
        std::pair{"troops/carthage/builder", Game::Systems::NationID::Carthage}}) {
    auto const idle = render_builder_rigged_meshes(renderer_id, nation, false);
    auto const fighting = render_builder_rigged_meshes(renderer_id, nation, true);
    ASSERT_FALSE(idle.empty()) << renderer_id;
    ASSERT_FALSE(fighting.empty()) << renderer_id;
    ASSERT_NE(idle.front(), nullptr) << renderer_id;
    ASSERT_NE(fighting.front(), nullptr) << renderer_id;
    EXPECT_EQ(idle.front()->vertex_count(), fighting.front()->vertex_count())
        << renderer_id
        << ": a builder in a brawl fights with bare fists, not a tool archetype";
    EXPECT_EQ(idle.front()->index_count(), fighting.front()->index_count())
        << renderer_id
        << ": a builder in a brawl fights with bare fists, not a tool archetype";
  }
}

TEST(HumanoidPrepare, BuiltInCiviliansFightWithTheCudgelInHand) {
  for (auto const& [renderer_id, nation] :
       {std::pair{"troops/roman/civilian", Game::Systems::NationID::RomanRepublic},
        std::pair{"troops/carthage/civilian", Game::Systems::NationID::Carthage}}) {
    auto const idle = render_builder_rigged_meshes(
        renderer_id, nation, false, Game::Units::SpawnType::Civilian);
    auto const fighting = render_builder_rigged_meshes(
        renderer_id, nation, true, Game::Units::SpawnType::Civilian);
    ASSERT_FALSE(idle.empty()) << renderer_id;
    ASSERT_FALSE(fighting.empty()) << renderer_id;
    EXPECT_NE(idle.front(), fighting.front())
        << renderer_id
        << ": a cornered civilian swings the cudgel archetype, not bare fists";
  }
}

TEST(HumanoidPrepare, BuiltInBuildersUseMixedConstructionToolSets) {
  EXPECT_GT(render_builder_unique_tool_mesh_count(
                "troops/roman/builder", Game::Systems::NationID::RomanRepublic),
            1U);
  EXPECT_GT(render_builder_unique_tool_mesh_count("troops/carthage/builder",
                                                  Game::Systems::NationID::Carthage),
            1U);
}

TEST(HumanoidPrepare, BuilderToolMatchesRetainedWorkRoleThroughTransitions) {
  using namespace Render::Creature;
  using namespace Render::Creature::Pipeline;
  using Role = Animation::HumanoidConstructionRole;
  EXPECT_GT(render_builder_submission_count(
                "troops/roman/builder", Game::Systems::NationID::RomanRepublic, true),
            0);
  EXPECT_GT(render_builder_submission_count(
                "troops/carthage/builder", Game::Systems::NationID::Carthage, true),
            0);

  for (std::string const nation : {"roman", "carthage"}) {
    std::string const prefix = "troops/" + nation + "/builder";
    ArchetypeVariantTable table;
    table.variant_trigger_pose = PoseIntent::Construct;
    table.variant_stride = 5;
    table.seed_variant_limit = 4;
    table.variant_is_seed_based = true;
    std::array<std::string, 5> const suffixes{"/construction_hammer",
                                              "/construction_saw",
                                              "/construction_chisel",
                                              "/construction_chisel",
                                              "/construction_sickle"};
    for (std::size_t i = 0; i < suffixes.size(); ++i) {
      table.archetype_for_variant[i] = find_archetype_id(prefix + suffixes[i]);
      ASSERT_NE(table.archetype_for_variant[i], k_invalid_archetype);
      table.state_for_variant[i] = AnimationStateId::AttackSword;
    }
    UnitVisualSpec spec;
    spec.archetype_id = find_archetype_id(prefix);
    spec.animation_manifest.variant_table = &table;
    auto const* base = ArchetypeRegistry::instance().get(spec.archetype_id);
    ASSERT_NE(base, nullptr);
    for (Role role :
         {Role::Hammer, Role::Saw, Role::Chisel, Role::KneelingChisel, Role::Reap}) {
      auto const expected =
          table.archetype_for_variant[Animation::humanoid_construction_variant_for_role(
              role)];
      auto const* tool = ArchetypeRegistry::instance().get(expected);
      ASSERT_NE(tool, nullptr);
      EXPECT_GT(tool->bake_attachment_count, base->bake_attachment_count);
      for (std::uint32_t seed = 0; seed < 16; ++seed) {
        Render::GL::HumanoidAnimationContext anim;
        anim.inputs.is_constructing = true;
        anim.construction_role = role;
        anim.construction_blend = 1.0F;
        auto selection = resolve_humanoid_animation_selection(spec, anim, seed);
        EXPECT_EQ(selection.resolved_archetype, expected);
        EXPECT_EQ(selection.clip_id,
                  Animation::humanoid_construction_clip_for_role(role));

        anim.inputs.is_constructing = false;
        anim.construction_blend = 0.5F;
        selection = resolve_humanoid_animation_selection(spec, anim, seed);
        EXPECT_EQ(selection.resolved_archetype, expected);
        EXPECT_GT(selection.full_body_blend.weight, 0.0F);
      }
    }
    Render::GL::HumanoidAnimationContext walking;
    walking.inputs.movement_state = Animation::MovementState::Walk;
    for (std::uint32_t seed = 0; seed < 16; ++seed) {
      auto const selection = resolve_humanoid_animation_selection(spec, walking, seed);
      EXPECT_EQ(
          selection.resolved_archetype,
          table.archetype_for_variant[Animation::seeded_visual_variant_index(seed, 4)]);
      EXPECT_NE(selection.state, AnimationStateId::AttackSword);
    }
  }
}

TEST(HumanoidPrepare, FellingAndQuarryingPutTheMatchingToolInTheHand) {
  using namespace Render::Creature;
  using namespace Render::Creature::Pipeline;
  using Job = Animation::HumanoidWorkJob;
  using Role = Animation::HumanoidConstructionRole;

  EXPECT_EQ(
      Animation::humanoid_construction_tool_variant_for_job(Job::Chop, Role::Hammer),
      Animation::k_humanoid_felling_axe_variant);
  EXPECT_EQ(Animation::humanoid_construction_tool_variant_for_job(Job::Quarry,
                                                                  Role::KneelingChisel),
            Animation::k_humanoid_quarry_pick_variant);
  EXPECT_EQ(
      Animation::humanoid_construction_tool_variant_for_job(Job::Butcher, Role::Hammer),
      Animation::humanoid_construction_variant_for_role(Role::Hammer))
      << "the sheep still gets the mallet";
  EXPECT_EQ(
      Animation::humanoid_construction_tool_variant_for_job(Job::Build, Role::Saw),
      Animation::humanoid_construction_variant_for_role(Role::Saw));

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  for (std::string const nation : {"roman", "carthage"}) {
    SCOPED_TRACE(nation);
    std::string const key = "troops/" + nation + "/builder";
    const auto* builder = dynamic_cast<const Render::GL::HumanoidRendererBase*>(
        registry.get_preparer(registry.get_handle(key)));
    ASSERT_NE(builder, nullptr);
    const auto& spec = builder->visual_spec();
    const auto* table = spec.animation_manifest.variant_table;
    ASSERT_NE(table, nullptr);
    ASSERT_GT(table->variant_stride, Animation::k_humanoid_quarry_pick_variant);

    auto const axe = find_archetype_id(key + "/felling_axe");
    auto const pick = find_archetype_id(key + "/quarry_pick");
    ASSERT_NE(axe, k_invalid_archetype);
    ASSERT_NE(pick, k_invalid_archetype);
    EXPECT_EQ(table->archetype_for_variant[Animation::k_humanoid_felling_axe_variant],
              axe);
    EXPECT_EQ(table->archetype_for_variant[Animation::k_humanoid_quarry_pick_variant],
              pick);

    const auto* idle = ArchetypeRegistry::instance().get(spec.archetype_id);
    ASSERT_NE(idle, nullptr);
    for (auto const tool : {axe, pick}) {
      const auto* desc = ArchetypeRegistry::instance().get(tool);
      ASSERT_NE(desc, nullptr);
      EXPECT_EQ(desc->bake_attachment_count, idle->bake_attachment_count + 1);
      EXPECT_LE(desc->role_count, Render::RoleColorPalette::k_capacity + 1U)
          << "every role of the kit plus the tool must fit the palette";
    }

    for (std::uint32_t seed = 0; seed < 16; ++seed) {
      Render::GL::HumanoidAnimationContext anim;
      anim.inputs.is_constructing = true;
      anim.construction_blend = 1.0F;

      anim.inputs.construction_job = static_cast<std::uint8_t>(Job::Chop);
      anim.construction_role = Animation::humanoid_construction_role_for_job(Job::Chop);
      auto selection = resolve_humanoid_animation_selection(spec, anim, seed);
      EXPECT_EQ(selection.resolved_archetype, axe);
      EXPECT_EQ(selection.clip_id,
                Animation::humanoid_construction_clip_for_role(Role::Hammer))
          << "felling keeps the overhead swing";

      anim.inputs.construction_job = static_cast<std::uint8_t>(Job::Quarry);
      anim.construction_role =
          Animation::humanoid_construction_role_for_job(Job::Quarry);
      selection = resolve_humanoid_animation_selection(spec, anim, seed);
      EXPECT_EQ(selection.resolved_archetype, pick);
      EXPECT_EQ(selection.clip_id,
                Animation::humanoid_construction_clip_for_role(Role::KneelingChisel));

      anim.inputs.construction_job = static_cast<std::uint8_t>(Job::Butcher);
      anim.construction_role =
          Animation::humanoid_construction_role_for_job(Job::Butcher);
      selection = resolve_humanoid_animation_selection(spec, anim, seed);
      EXPECT_EQ(selection.resolved_archetype,
                table->archetype_for_variant
                    [Animation::humanoid_construction_variant_for_role(Role::Hammer)]);
    }
  }
}

} // namespace
