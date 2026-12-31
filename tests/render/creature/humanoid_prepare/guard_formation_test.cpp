#include <QVector3D>

#include <array>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <string_view>
#include <unordered_set>
#include <utility>

#include "animation/bpat/bpat_format.h"
#include "animation/clip_manifest.h"
#include "animation/guard_manifest.h"
#include "animation/hold_pose_manifest.h"
#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/formation/unit_layout.h"
#include "game/formation/unit_layout_state_system.h"
#include "game/session/session_context.h"
#include "game/units/spawn_type.h"
#include "render/cache/static_attachment_spec.h"
#include "render/creature/animation_inputs.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "render/creature/humanoid/humanoid_animation_state.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/pipeline/humanoid_playback.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/prepare.h"
#include "render/creature/humanoid_clip_ids.h"
#include "render/creature/pipeline/creature_asset.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/creature/render_request.h"
#include "render/entity/registry.h"
#include "render/equipment/weapons/roman_scutum.h"
#include "render/equipment/weapons/shield_carthage.h"
#include "render/frame/draw_context.h"
#include "render/frame/world_view.h"
#include "tests/render/creature/humanoid_prepare/prepare_test_support.h"

namespace {

using HumanoidTest::CountingSubmitter;
using HumanoidTest::find_archetype_id;
using HumanoidTest::test_runtime;

TEST(HumanoidPrepare, FormationGuardDoesNotInheritTheStrikeCarriersAuthoredClip) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;
  Engine::Core::StandaloneEntity scratch(4343);
  auto& entity = scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 2.0F);
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  unit->render_individuals_per_unit_override = 2;
  entity.add_component<Engine::Core::TransformComponent>();
  auto* shared = entity.add_component<Engine::Core::FormationPresentationComponent>();
  shared->rows = 1;
  shared->cols = 2;
  shared->melee_ordered = true;
  shared->target_alive = true;
  shared->target_id = 99;
  for (std::uint16_t index = 0; index < 2; ++index) {
    Engine::Core::FormationSoldierPresentation soldier;
    soldier.slot_index = index;
    soldier.col = index;
    soldier.local_x = static_cast<float>(index);
    soldier.alive = true;
    soldier.opponent_id = 99;
    soldier.damage_carrier = index == 1;
    soldier.target_held_seconds = 0.3F;
    soldier.combat_role = index == 0
                              ? Engine::Core::FormationSoldierCombatRole::Guard
                              : Engine::Core::FormationSoldierCombatRole::LeadStrike;
    soldier.action = index == 0 ? Engine::Core::FormationSoldierAction::MeleeGuard
                                : Engine::Core::FormationSoldierAction::MeleeEngaged;
    shared->soldiers.push_back(soldier);
  }
  ctx.entity = &entity;
  Render::GL::AnimationInputs anim{};
  anim.time = 2.0F;
  anim.is_melee = true;
  anim.is_attacking = true;
  anim.is_in_melee_lock = true;
  anim.attack_family = Engine::Core::CombatAttackFamily::Spear;
  anim.has_authored_action_phase = true;
  anim.authored_action_phase = 0.82F;
  anim.has_authored_action_clip = true;
  anim.authored_action_clip = Animation::k_humanoid_attack_spear_a_clip;
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  auto const requests = prep.bodies.requests();
  ASSERT_EQ(requests.size(), 2U);
  EXPECT_NE(requests[0].clip_id, anim.authored_action_clip);
  EXPECT_EQ(requests[1].clip_id, anim.authored_action_clip);
  EXPECT_NEAR(requests[1].phase, anim.authored_action_phase, 1.0e-4F);
  EXPECT_EQ(requests[1].upper_body_overlay.clip_id, Animation::k_unmapped_clip);

  // The snapshot keeps the previous gesture during recovery and until the
  // next beat. A soldier taking over the slot should wait in guard.
  shared = entity.get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(shared, nullptr);
  auto& next = shared->soldiers[0];
  auto& prior = shared->soldiers[1];
  std::swap(next.damage_carrier, prior.damage_carrier);
  std::swap(next.action, prior.action);
  std::swap(next.combat_role, prior.combat_role);
  anim.has_authored_action_clip = false;
  anim.has_authored_action_phase = false;
  auto expect_guard = [&](Render::GL::CombatAnimPhase phase, float progress) {
    anim.time += 0.05F;
    anim.combat_phase = phase;
    anim.combat_phase_progress = progress;
    Render::Humanoid::HumanoidPreparation waiting;
    Render::Humanoid::prepare_humanoid_instances(
        owner, ctx, anim, test_runtime(0U), waiting);
    auto const after = waiting.bodies.requests();
    ASSERT_EQ(after.size(), 2U);
    EXPECT_EQ(after[0].clip_id, Animation::k_humanoid_hold_clip);
  };
  expect_guard(Render::GL::CombatAnimPhase::Recover, 0.88F);
  expect_guard(Render::GL::CombatAnimPhase::Reposition, 0.25F);
  anim.is_attacking = false;
  expect_guard(Render::GL::CombatAnimPhase::Reposition, 1.0F);
}

TEST(HumanoidPrepare, StationaryCommanderGuardUsesHoldClipButMovingGuardKeepsWalkClip) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::Pipeline::humanoid_bpat_playback_for_anim;

  Render::GL::EntityRendererRegistry renderer_registry;
  Render::GL::register_built_in_entity_renderers(renderer_registry);
  auto const renderer = renderer_registry.get("troops/roman/swordsman");
  ASSERT_TRUE(static_cast<bool>(renderer));
  if (renderer) {
    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.force_single_soldier = true;
    ctx.allow_template_cache = false;

    Engine::Core::StandaloneEntity entity_scratch(1);
    Engine::Core::Entity& entity = entity_scratch.entity();
    auto* unit =
        entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
    ASSERT_NE(unit, nullptr);
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    unit->nation_id = Game::Systems::NationID::RomanRepublic;
    ctx.entity = &entity;

    CountingSubmitter sink;
    renderer(ctx, sink);
    ASSERT_GT(sink.rigged_calls, 0);
  }

  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const roman_id = find_archetype_id("troops/roman/swordsman");
  ASSERT_NE(roman_id, Render::Creature::k_invalid_archetype);

  Render::GL::HumanoidAnimationContext guard_idle{};
  guard_idle.inputs.is_guarding = true;
  guard_idle.inputs.is_commander = true;
  guard_idle.inputs.guard_pose_progress = 1.0F;
  guard_idle.gait.state = Render::GL::HumanoidMotionState::Idle;
  auto const idle_playback = humanoid_bpat_playback_for_anim(
      roman_id, Render::Creature::Bpat::k_species_humanoid, guard_idle);
  ASSERT_TRUE(idle_playback.has_value());
  EXPECT_EQ(idle_playback->clip_id, Animation::k_humanoid_hold_clip);

  Render::GL::HumanoidAnimationContext guard_walk{};
  guard_walk.inputs.is_guarding = true;
  guard_walk.inputs.guard_pose_progress = 1.0F;
  guard_walk.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  guard_walk.gait.state = Render::GL::HumanoidMotionState::Walk;
  guard_walk.gait.cycle_phase = 0.35F;
  auto const walk_playback = humanoid_bpat_playback_for_anim(
      roman_id, Render::Creature::Bpat::k_species_humanoid, guard_walk);
  ASSERT_TRUE(walk_playback.has_value());
  EXPECT_EQ(walk_playback->clip_id,
            registry.bpat_clip(roman_id, AnimationStateId::Walk));
}

TEST(HumanoidPrepare, GuardStanceForSwordAssetKeepsSwordCreatureAsset) {
  class FixedSpecRenderer : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::Pipeline::UnitVisualSpec spec)
        : Render::GL::HumanoidRendererBase(std::move(spec)) {}
  };

  auto const archetype_id = find_archetype_id("troops/roman/swordsman");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);

  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/guard_sword_asset_switch";
  spec.archetype_id = archetype_id;
  spec.creature_asset_id = Render::Creature::Pipeline::k_humanoid_sword_asset;
  FixedSpecRenderer const owner(spec);

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Render::GL::AnimationInputs anim{};
  anim.is_guarding = true;
  anim.guard_pose_progress = 1.0F;
  anim.shield_formation_pose = Render::GL::ShieldFormationPose::RomanFront;

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_EQ(prep.bodies.requests().size(), 1U);
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Hold);
  EXPECT_EQ(prep.bodies.requests().front().creature_asset_id,
            Render::Creature::Pipeline::k_humanoid_sword_asset);
}

TEST(HumanoidPrepare, GuardKeepsTheSameShieldWhileMovingAndStopping) {
  constexpr std::uint8_t k_base_role = 6;
  std::array<Render::Creature::StaticAttachmentSpec, 1> attachments{
      Render::GL::roman_scutum_make_static_attachment(k_base_role),
  };
  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const base_archetype = registry.register_unit_archetype(
      "tests/guard_shield_base",
      Render::Creature::Pipeline::CreatureKind::Humanoid,
      attachments);
  ASSERT_NE(base_archetype, Render::Creature::k_invalid_archetype);

  class FixedSpecRenderer : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::ArchetypeId archetype)
        : Render::GL::HumanoidRendererBase(make_spec(archetype)) {}

    static auto make_spec(Render::Creature::ArchetypeId archetype)
        -> Render::Creature::Pipeline::UnitVisualSpec {
      Render::Creature::Pipeline::UnitVisualSpec spec{};
      spec.debug_name = "tests/guard_shield_renderer";
      spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
      spec.archetype_id = archetype;
      spec.skip_default_facial_hair_archetype = true;
      return spec;
    }
  };

  FixedSpecRenderer const owner(base_archetype);
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Render::GL::AnimationInputs const base_anim{};
  Render::Humanoid::HumanoidPreparation base_prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, base_anim, test_runtime(0U), base_prep);
  ASSERT_EQ(base_prep.bodies.requests().size(), 1U);
  EXPECT_EQ(base_prep.bodies.requests().front().archetype, base_archetype);

  Render::GL::AnimationInputs guard_anim{};
  guard_anim.is_guarding = true;
  guard_anim.guard_pose_progress = 1.0F;
  Render::Humanoid::HumanoidPreparation guard_prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, guard_anim, test_runtime(0U), guard_prep);
  ASSERT_EQ(guard_prep.bodies.requests().size(), 1U);
  auto const guard_archetype = guard_prep.bodies.requests().front().archetype;
  EXPECT_EQ(guard_archetype, base_archetype);

  auto const* base_desc = registry.get(base_archetype);
  auto const* guard_desc = registry.get(guard_archetype);
  ASSERT_NE(base_desc, nullptr);
  ASSERT_NE(guard_desc, nullptr);
  ASSERT_EQ(base_desc->bake_attachment_count, 1U);
  ASSERT_EQ(guard_desc->bake_attachment_count, 1U);
  EXPECT_TRUE(Render::Creature::static_attachment_equal(
      base_desc->bake_attachments.front(), guard_desc->bake_attachments.front()));

  Render::GL::AnimationInputs moving_guard_anim = guard_anim;
  moving_guard_anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  Render::Humanoid::HumanoidPreparation moving_guard_prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, moving_guard_anim, test_runtime(0U), moving_guard_prep);
  ASSERT_EQ(moving_guard_prep.bodies.requests().size(), 1U);
  EXPECT_EQ(moving_guard_prep.bodies.requests().front().archetype, base_archetype);
}

TEST(HumanoidPrepare, GuardShieldFormationFacesRomanAndCarthageShieldsOutward) {
  class FixedSpecRenderer : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::ArchetypeId archetype)
        : Render::GL::HumanoidRendererBase(make_spec(archetype)) {}

    static auto make_spec(Render::Creature::ArchetypeId archetype)
        -> Render::Creature::Pipeline::UnitVisualSpec {
      Render::Creature::Pipeline::UnitVisualSpec spec{};
      spec.debug_name = "tests/guard_shield_facing_renderer";
      spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
      spec.archetype_id = archetype;
      spec.skip_default_facial_hair_archetype = true;
      return spec;
    }
  };

  auto& registry = Render::Creature::ArchetypeRegistry::instance();

  auto const guard_forward_for_pose =
      [&](std::string_view debug_name,
          const Render::Creature::StaticAttachmentSpec& attachment,
          Render::GL::ShieldFormationPose pose) {
        std::array<Render::Creature::StaticAttachmentSpec, 1> attachments{attachment};
        auto const base_archetype = registry.register_unit_archetype(
            debug_name,
            Render::Creature::Pipeline::CreatureKind::Humanoid,
            attachments);
        EXPECT_NE(base_archetype, Render::Creature::k_invalid_archetype);
        if (base_archetype == Render::Creature::k_invalid_archetype) {
          return QVector3D{};
        }

        FixedSpecRenderer const owner(base_archetype);
        Render::GL::DrawContext ctx{};
        ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
        ctx.force_single_soldier = true;
        ctx.allow_template_cache = false;

        Render::GL::AnimationInputs anim{};
        anim.is_guarding = true;
        anim.guard_pose_progress = 1.0F;
        anim.shield_formation_pose = pose;

        Render::Humanoid::HumanoidPreparation prep;
        Render::Humanoid::prepare_humanoid_instances(
            owner, ctx, anim, test_runtime(0U), prep);
        EXPECT_EQ(prep.bodies.requests().size(), 1U);
        if (prep.bodies.requests().size() != 1U) {
          return QVector3D{};
        }

        auto const guard_archetype = prep.bodies.requests().front().archetype;
        auto const* guard_desc = registry.get(guard_archetype);
        EXPECT_NE(guard_desc, nullptr);
        if (guard_desc == nullptr) {
          return QVector3D{};
        }
        EXPECT_EQ(guard_desc->bake_attachment_count, 1U);
        if (guard_desc->bake_attachment_count != 1U) {
          return QVector3D{};
        }
        return guard_desc->bake_attachments.front()
            .local_offset.column(2)
            .toVector3D()
            .normalized();
      };

  QVector3D const roman_forward =
      guard_forward_for_pose("tests/guard_shield_facing_roman",
                             Render::GL::roman_scutum_make_static_attachment(0U),
                             Render::GL::ShieldFormationPose::RomanFront);
  EXPECT_GT(QVector3D::dotProduct(roman_forward, QVector3D(0.0F, 0.0F, 1.0F)), 0.6F);

  QVector3D const carthage_forward =
      guard_forward_for_pose("tests/guard_shield_facing_carthage",
                             Render::GL::carthage_shield_make_static_attachment(
                                 Render::GL::CarthageShieldConfig{}, 0U),
                             Render::GL::ShieldFormationPose::CarthageFront);
  EXPECT_GT(QVector3D::dotProduct(carthage_forward, QVector3D(0.0F, 0.0F, 1.0F)), 0.4F);
}

TEST(HumanoidPrepare, CommanderGuardReusesNationShieldFormationArchetype) {
  class FixedSpecRenderer : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::ArchetypeId archetype)
        : Render::GL::HumanoidRendererBase(make_spec(archetype)) {}

    static auto make_spec(Render::Creature::ArchetypeId archetype)
        -> Render::Creature::Pipeline::UnitVisualSpec {
      Render::Creature::Pipeline::UnitVisualSpec spec{};
      spec.debug_name = "tests/commander_guard_shared_pose_renderer";
      spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
      spec.archetype_id = archetype;
      spec.skip_default_facial_hair_archetype = true;
      return spec;
    }
  };

  auto& registry = Render::Creature::ArchetypeRegistry::instance();

  auto const expect_commander_pose =
      [&](std::string_view debug_name,
          Game::Systems::NationID nation_id,
          const Render::Creature::StaticAttachmentSpec& attachment,
          Render::GL::ShieldFormationPose expected_pose) {
        std::array<Render::Creature::StaticAttachmentSpec, 1> attachments{attachment};
        auto const base_archetype = registry.register_unit_archetype(
            debug_name,
            Render::Creature::Pipeline::CreatureKind::Humanoid,
            attachments);
        ASSERT_NE(base_archetype, Render::Creature::k_invalid_archetype);

        FixedSpecRenderer const owner(base_archetype);

        Render::GL::DrawContext commander_ctx{};
        commander_ctx.force_single_soldier = true;
        commander_ctx.allow_template_cache = false;

        Engine::Core::StandaloneEntity commander_entity_scratch(1);
        Engine::Core::Entity& commander_entity = commander_entity_scratch.entity();
        auto* unit = commander_entity.add_component<Engine::Core::UnitComponent>(
            100, 100, 1.0F, 12.0F);
        ASSERT_NE(unit, nullptr);
        unit->spawn_type = Game::Units::SpawnType::RomanFieldCommander;
        unit->nation_id = nation_id;
        ASSERT_NE(commander_entity.add_component<Engine::Core::CommanderComponent>(),
                  nullptr);
        commander_ctx.entity = &commander_entity;

        Render::GL::AnimationInputs commander_anim{};
        commander_anim.is_guarding = true;
        commander_anim.guard_pose_progress = 1.0F;

        Render::Humanoid::HumanoidPreparation commander_prep;
        Render::Humanoid::prepare_humanoid_instances(
            owner, commander_ctx, commander_anim, test_runtime(0U), commander_prep);
        ASSERT_EQ(commander_prep.bodies.requests().size(), 1U);

        Render::GL::DrawContext explicit_ctx{};
        explicit_ctx.force_single_soldier = true;
        explicit_ctx.allow_template_cache = false;

        Render::GL::AnimationInputs explicit_anim = commander_anim;
        explicit_anim.shield_formation_pose = expected_pose;

        Render::Humanoid::HumanoidPreparation explicit_prep;
        Render::Humanoid::prepare_humanoid_instances(
            owner, explicit_ctx, explicit_anim, test_runtime(0U), explicit_prep);
        ASSERT_EQ(explicit_prep.bodies.requests().size(), 1U);

        EXPECT_EQ(commander_prep.bodies.requests().front().archetype,
                  explicit_prep.bodies.requests().front().archetype);
      };

  expect_commander_pose("tests/commander_guard_shared_pose_roman",
                        Game::Systems::NationID::RomanRepublic,
                        Render::GL::roman_scutum_make_static_attachment(0U),
                        Render::GL::ShieldFormationPose::RomanFront);
  expect_commander_pose("tests/commander_guard_shared_pose_carthage",
                        Game::Systems::NationID::Carthage,
                        Render::GL::carthage_shield_make_static_attachment(
                            Render::GL::CarthageShieldConfig{}, 0U),
                        Render::GL::ShieldFormationPose::CarthageFront);
}

TEST(HumanoidPrepare, ShieldBearingGuardFallsBackToNationFrontFormationPose) {
  class FixedSpecRenderer : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::ArchetypeId archetype)
        : Render::GL::HumanoidRendererBase(make_spec(archetype)) {}

    static auto make_spec(Render::Creature::ArchetypeId archetype)
        -> Render::Creature::Pipeline::UnitVisualSpec {
      Render::Creature::Pipeline::UnitVisualSpec spec{};
      spec.debug_name = "tests/shield_guard_fallback_renderer";
      spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
      spec.archetype_id = archetype;
      spec.skip_default_facial_hair_archetype = true;
      return spec;
    }
  };

  auto& registry = Render::Creature::ArchetypeRegistry::instance();

  auto const expect_guard_fallback =
      [&](std::string_view debug_name,
          Game::Systems::NationID nation_id,
          const Render::Creature::StaticAttachmentSpec& attachment,
          Render::GL::ShieldFormationPose expected_pose) {
        std::array<Render::Creature::StaticAttachmentSpec, 1> attachments{attachment};
        auto const base_archetype = registry.register_unit_archetype(
            debug_name,
            Render::Creature::Pipeline::CreatureKind::Humanoid,
            attachments);
        ASSERT_NE(base_archetype, Render::Creature::k_invalid_archetype);

        FixedSpecRenderer const owner(base_archetype);

        Render::GL::DrawContext guard_ctx{};
        guard_ctx.force_single_soldier = true;
        guard_ctx.allow_template_cache = false;

        Engine::Core::StandaloneEntity entity_scratch(1);
        Engine::Core::Entity& entity = entity_scratch.entity();
        auto* unit =
            entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
        ASSERT_NE(unit, nullptr);
        unit->spawn_type = Game::Units::SpawnType::Swordsman;
        unit->nation_id = nation_id;
        guard_ctx.entity = &entity;

        Render::GL::AnimationInputs guard_anim{};
        guard_anim.is_guarding = true;
        guard_anim.guard_pose_progress = 1.0F;

        Render::Humanoid::HumanoidPreparation guard_prep;
        Render::Humanoid::prepare_humanoid_instances(
            owner, guard_ctx, guard_anim, test_runtime(0U), guard_prep);
        ASSERT_EQ(guard_prep.bodies.requests().size(), 1U);

        Render::GL::DrawContext explicit_ctx{};
        explicit_ctx.force_single_soldier = true;
        explicit_ctx.allow_template_cache = false;

        Render::GL::AnimationInputs explicit_anim = guard_anim;
        explicit_anim.shield_formation_pose = expected_pose;

        Render::Humanoid::HumanoidPreparation explicit_prep;
        Render::Humanoid::prepare_humanoid_instances(
            owner, explicit_ctx, explicit_anim, test_runtime(0U), explicit_prep);
        ASSERT_EQ(explicit_prep.bodies.requests().size(), 1U);

        EXPECT_EQ(guard_prep.bodies.requests().front().archetype,
                  explicit_prep.bodies.requests().front().archetype);
      };

  expect_guard_fallback("tests/shield_guard_fallback_roman",
                        Game::Systems::NationID::RomanRepublic,
                        Render::GL::roman_scutum_make_static_attachment(0U),
                        Render::GL::ShieldFormationPose::RomanFront);
  expect_guard_fallback("tests/shield_guard_fallback_carthage",
                        Game::Systems::NationID::Carthage,
                        Render::GL::carthage_shield_make_static_attachment(
                            Render::GL::CarthageShieldConfig{}, 0U),
                        Render::GL::ShieldFormationPose::CarthageFront);
}

TEST(HumanoidPrepare, FormationSamplingBlendsRomanInfantryShieldGuardInAndOut) {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(81);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  auto* persistent =
      entity.add_component<Render::Creature::HumanoidAnimationStateComponent>();
  ASSERT_NE(persistent, nullptr);
  auto* formation_mode = entity.add_component<Engine::Core::FormationModeComponent>();
  ASSERT_NE(formation_mode, nullptr);
  formation_mode->active = true;
  ctx.entity = &entity;

  ctx.animation_time = 1.0F;
  auto const enter_start = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(enter_start.is_guarding);
  EXPECT_FALSE(enter_start.is_exiting_guard);
  EXPECT_FLOAT_EQ(enter_start.guard_pose_progress, 0.0F);

  ctx.animation_time = 1.75F;
  auto const enter_mid = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(enter_mid.is_guarding);
  EXPECT_FALSE(enter_mid.is_exiting_guard);
  EXPECT_NEAR(enter_mid.guard_pose_progress,
              0.75F / Engine::Core::Defaults::k_guard_enter_duration,
              1.0e-3F);

  ctx.animation_time = 3.25F;
  auto const fully_braced = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(fully_braced.is_guarding);
  EXPECT_FALSE(fully_braced.is_exiting_guard);
  EXPECT_FLOAT_EQ(fully_braced.guard_pose_progress, 1.0F);

  formation_mode->active = false;
  ctx.animation_time = 4.25F;
  auto const exit_mid = Render::GL::sample_anim_state(ctx);
  EXPECT_FALSE(exit_mid.is_guarding);
  EXPECT_TRUE(exit_mid.is_exiting_guard);
  EXPECT_NEAR(exit_mid.guard_pose_progress,
              1.0F - (1.0F / Engine::Core::Defaults::k_guard_exit_duration),
              1.0e-3F);
}

TEST(HumanoidPrepare, HoldSamplingBlendsKneelInAndOutFromVisualState) {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(82);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* persistent =
      entity.add_component<Render::Creature::HumanoidAnimationStateComponent>();
  ASSERT_NE(persistent, nullptr);
  auto* hold_mode = entity.add_component<Engine::Core::HoldModeComponent>();
  ASSERT_NE(hold_mode, nullptr);
  hold_mode->active = true;
  hold_mode->kneel_entry_progress = 1.0F;
  hold_mode->kneel_duration = 1.5F;
  hold_mode->stand_up_duration = 2.0F;
  ctx.entity = &entity;

  ctx.animation_time = 1.0F;
  auto const enter_start = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(enter_start.is_in_hold_mode);
  EXPECT_FALSE(enter_start.is_exiting_hold);
  EXPECT_FLOAT_EQ(enter_start.hold_entry_progress, 0.0F);

  ctx.animation_time = 1.75F;
  auto const enter_mid = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(enter_mid.is_in_hold_mode);
  EXPECT_FALSE(enter_mid.is_exiting_hold);
  EXPECT_NEAR(enter_mid.hold_entry_progress, 0.5F, 1.0e-3F);

  ctx.animation_time = 2.50F;
  auto const fully_knelt = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(fully_knelt.is_in_hold_mode);
  EXPECT_FALSE(fully_knelt.is_exiting_hold);
  EXPECT_FLOAT_EQ(fully_knelt.hold_entry_progress, 1.0F);

  hold_mode->begin_exit();
  ctx.animation_time = 3.50F;
  auto const exit_mid = Render::GL::sample_anim_state(ctx);
  EXPECT_FALSE(exit_mid.is_in_hold_mode);
  EXPECT_TRUE(exit_mid.is_exiting_hold);
  EXPECT_NEAR(exit_mid.hold_exit_progress, 0.5F, 1.0e-3F);
  EXPECT_NEAR(Render::GL::hold_transition_amount(exit_mid), 0.5F, 1.0e-3F);
}

TEST(HumanoidPrepare, HeldSpearAndBowAttacksKeepPersistentKneelingState) {
  std::array const families{Engine::Core::CombatAttackFamily::Spear,
                            Engine::Core::CombatAttackFamily::Bow};
  std::array const spawn_types{Game::Units::SpawnType::Spearman,
                               Game::Units::SpawnType::Archer};
  for (std::size_t index = 0; index < families.size(); ++index) {
    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.allow_template_cache = false;

    Engine::Core::StandaloneEntity entity_scratch(820 + index);
    Engine::Core::Entity& entity = entity_scratch.entity();
    auto* unit = entity.add_component<Engine::Core::UnitComponent>();
    ASSERT_NE(unit, nullptr);
    unit->spawn_type = spawn_types[index];
    ASSERT_NE(entity.add_component<Render::Creature::HumanoidAnimationStateComponent>(),
              nullptr);
    auto* hold_mode = entity.add_component<Engine::Core::HoldModeComponent>();
    ASSERT_NE(hold_mode, nullptr);
    hold_mode->active = true;
    hold_mode->kneel_entry_progress = 1.0F;
    hold_mode->kneel_duration = 1.0F;
    auto* combat_state = entity.add_component<Engine::Core::CombatStateComponent>();
    ASSERT_NE(combat_state, nullptr);
    ctx.entity = &entity;

    ctx.animation_time = 1.0F;
    (void)Render::GL::sample_anim_state(ctx);
    ctx.animation_time = 2.0F;
    auto const fully_knelt = Render::GL::sample_anim_state(ctx);
    ASSERT_TRUE(fully_knelt.is_in_hold_mode);
    ASSERT_FLOAT_EQ(fully_knelt.hold_entry_progress, 1.0F);

    combat_state->animation_state = Engine::Core::CombatAnimationState::Strike;
    combat_state->attack_family = families[index];
    combat_state->state_time = 0.05F;
    combat_state->state_duration =
        Engine::Core::CombatStateComponent::k_strike_duration;
    ctx.animation_time = 2.25F;
    auto const attacking = Render::GL::sample_anim_state(ctx);

    EXPECT_TRUE(attacking.is_attacking);
    EXPECT_EQ(attacking.attack_family, families[index]);
    EXPECT_TRUE(attacking.is_in_hold_mode);
    EXPECT_FALSE(attacking.is_exiting_hold);
    EXPECT_FLOAT_EQ(attacking.hold_entry_progress, 1.0F);
  }
}

TEST(HumanoidPrepare, FormationGuardDoesNotBuildHiddenKneelWhileAttacking) {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(83);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->nation_id = Game::Systems::NationID::Carthage;
  ASSERT_NE(entity.add_component<Render::Creature::HumanoidAnimationStateComponent>(),
            nullptr);
  auto* formation_mode = entity.add_component<Engine::Core::FormationModeComponent>();
  ASSERT_NE(formation_mode, nullptr);
  formation_mode->active = true;
  auto* combat_state = entity.add_component<Engine::Core::CombatStateComponent>();
  ASSERT_NE(combat_state, nullptr);
  combat_state->animation_state = Engine::Core::CombatAnimationState::Strike;
  combat_state->attack_family = Engine::Core::CombatAttackFamily::Sword;
  combat_state->state_time = 0.05F;
  combat_state->state_duration = Engine::Core::CombatStateComponent::k_strike_duration;
  ctx.entity = &entity;

  ctx.animation_time = 1.0F;
  auto const attack_start = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(attack_start.is_attacking);
  EXPECT_FALSE(attack_start.is_guarding);
  EXPECT_FLOAT_EQ(attack_start.guard_pose_progress, 0.0F);

  ctx.animation_time = 2.5F;
  auto const attack_later = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(attack_later.is_attacking);
  EXPECT_FALSE(attack_later.is_guarding);
  EXPECT_FLOAT_EQ(attack_later.guard_pose_progress, 0.0F);

  combat_state->animation_state = Engine::Core::CombatAnimationState::Idle;
  ctx.animation_time = 2.75F;
  auto const guard_enter = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(guard_enter.is_guarding);
  EXPECT_FALSE(guard_enter.is_exiting_guard);
  EXPECT_GT(guard_enter.guard_pose_progress, 0.0F);
  EXPECT_LT(guard_enter.guard_pose_progress, 1.0F);
}

TEST(HumanoidPrepare, ExplicitSpearBraceFeedsGuardAnimationState) {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(830);
  Engine::Core::Entity& entity = entity_scratch.entity();
  ASSERT_NE(entity.add_component<Render::Creature::HumanoidAnimationStateComponent>(),
            nullptr);
  auto* brace = entity.add_component<Engine::Core::SpearBraceComponent>();
  ASSERT_NE(brace, nullptr);
  brace->requested = true;
  brace->pose_progress = 0.5F;
  ctx.entity = &entity;

  ctx.animation_time = 1.0F;
  auto const enter_start = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(enter_start.is_guarding);
  EXPECT_FALSE(enter_start.is_exiting_guard);

  ctx.animation_time = 1.75F;
  auto const enter_mid = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(enter_mid.is_guarding);
  EXPECT_GT(enter_mid.guard_pose_progress, 0.0F);

  brace->requested = false;
  brace->active = false;
  ctx.animation_time = 2.0F;
  auto const exit = Render::GL::sample_anim_state(ctx);
  EXPECT_FALSE(exit.is_guarding);
  EXPECT_TRUE(exit.is_exiting_guard);
}

TEST(HumanoidPrepare, MeleeAttackSmoothlyExitsExistingHoldKneel) {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(84);
  Engine::Core::Entity& entity = entity_scratch.entity();
  ASSERT_NE(entity.add_component<Render::Creature::HumanoidAnimationStateComponent>(),
            nullptr);
  auto* hold_mode = entity.add_component<Engine::Core::HoldModeComponent>();
  ASSERT_NE(hold_mode, nullptr);
  hold_mode->active = true;
  hold_mode->kneel_entry_progress = 1.0F;
  hold_mode->kneel_duration = 1.0F;
  hold_mode->stand_up_duration = 2.0F;
  auto* combat_state = entity.add_component<Engine::Core::CombatStateComponent>();
  ASSERT_NE(combat_state, nullptr);
  ctx.entity = &entity;

  ctx.animation_time = 1.0F;
  (void)Render::GL::sample_anim_state(ctx);
  ctx.animation_time = 2.0F;
  auto const fully_knelt = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(fully_knelt.is_in_hold_mode);
  EXPECT_FLOAT_EQ(Render::GL::hold_transition_amount(fully_knelt), 1.0F);

  combat_state->animation_state = Engine::Core::CombatAnimationState::Strike;
  combat_state->attack_family = Engine::Core::CombatAttackFamily::Sword;
  combat_state->state_time = 0.05F;
  combat_state->state_duration = Engine::Core::CombatStateComponent::k_strike_duration;
  ctx.animation_time = 2.5F;
  auto const melee_exit = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(melee_exit.is_attacking);
  EXPECT_FALSE(melee_exit.is_in_hold_mode);
  EXPECT_TRUE(melee_exit.is_exiting_hold);

  EXPECT_NEAR(Render::GL::hold_transition_amount(melee_exit), 0.84375F, 1.0e-3F);
}

TEST(HumanoidPrepare, FormationUsesTheIssuedShieldThroughEveryRankChange) {
  constexpr std::uint8_t k_base_role = 6;
  std::array<Render::Creature::StaticAttachmentSpec, 1> attachments{
      Render::GL::roman_scutum_make_static_attachment(k_base_role),
  };
  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const base_archetype = registry.register_unit_archetype(
      "tests/formation_guard_shield_base",
      Render::Creature::Pipeline::CreatureKind::Humanoid,
      attachments);
  ASSERT_NE(base_archetype, Render::Creature::k_invalid_archetype);

  class FixedSpecRenderer : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::ArchetypeId archetype)
        : Render::GL::HumanoidRendererBase(make_spec(archetype)) {}

    static auto make_spec(Render::Creature::ArchetypeId archetype)
        -> Render::Creature::Pipeline::UnitVisualSpec {
      Render::Creature::Pipeline::UnitVisualSpec spec{};
      spec.debug_name = "tests/formation_guard_shield_renderer";
      spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
      spec.archetype_id = archetype;
      spec.skip_default_facial_hair_archetype = true;
      return spec;
    }
  };

  auto collect_archetypes = [&](Game::Systems::NationID nation_id) {
    FixedSpecRenderer const owner(base_archetype);
    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.force_single_soldier = false;
    ctx.allow_template_cache = false;

    Engine::Core::StandaloneEntity entity_scratch(
        nation_id == Game::Systems::NationID::RomanRepublic ? 101 : 102);
    Engine::Core::Entity& entity = entity_scratch.entity();
    auto* unit =
        entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
    EXPECT_NE(unit, nullptr);
    if (unit == nullptr) {
      return std::unordered_set<Render::Creature::ArchetypeId>{};
    }
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    unit->nation_id = nation_id;
    unit->render_individuals_per_unit_override = 15;
    auto* formation_mode = entity.add_component<Engine::Core::FormationModeComponent>();
    EXPECT_NE(formation_mode, nullptr);
    if (formation_mode == nullptr) {
      return std::unordered_set<Render::Creature::ArchetypeId>{};
    }
    formation_mode->active = true;

    auto* layout = entity.add_component<Engine::Core::UnitLayoutStateComponent>();
    EXPECT_NE(layout, nullptr);
    if (layout == nullptr) {
      return std::unordered_set<Render::Creature::ArchetypeId>{};
    }
    layout->state =
        static_cast<std::uint8_t>(Game::Formation::UnitLayoutState::Defensive);
    layout->phase = static_cast<std::uint8_t>(Game::Formation::LayoutPhase::Formed);
    layout->transition_progress = 1.0F;
    ctx.entity = &entity;

    Render::GL::AnimationInputs guard_anim{};
    guard_anim.is_guarding = true;
    guard_anim.guard_pose_progress = 1.0F;
    guard_anim.defensive_layout_amount = 1.0F;
    Render::Humanoid::HumanoidPreparation prep;
    Render::Humanoid::prepare_humanoid_instances(
        owner, ctx, guard_anim, test_runtime(0U), prep);

    std::unordered_set<Render::Creature::ArchetypeId> archetypes;
    for (const auto& req : prep.bodies.requests()) {
      archetypes.insert(req.archetype);
    }
    return archetypes;
  };

  auto const roman_archetypes =
      collect_archetypes(Game::Systems::NationID::RomanRepublic);
  auto const carthage_archetypes =
      collect_archetypes(Game::Systems::NationID::Carthage);

  EXPECT_EQ(roman_archetypes.size(), 1U);
  EXPECT_EQ(carthage_archetypes.size(), 1U)
      << "the flank turns in the animation, keeping the same grip as the centre";
  EXPECT_EQ(roman_archetypes.count(base_archetype), 1U);
  EXPECT_EQ(carthage_archetypes.count(base_archetype), 1U);
}

TEST(AnimationCoreGuardManifest, TheTestudoOwnsAContiguousBakedClipBlock) {

  EXPECT_EQ(Animation::k_humanoid_testudo_front_clip,
            Animation::k_humanoid_testudo_first_clip);
  EXPECT_EQ(Animation::k_humanoid_testudo_top_clip,
            Animation::k_humanoid_testudo_first_clip + 1U);
  EXPECT_EQ(Animation::k_humanoid_testudo_left_clip,
            Animation::k_humanoid_testudo_first_clip + 2U);
  EXPECT_EQ(Animation::k_humanoid_testudo_right_clip,
            Animation::k_humanoid_testudo_first_clip + 3U);
  EXPECT_EQ(Animation::k_humanoid_testudo_rear_clip,
            Animation::k_humanoid_testudo_first_clip + 4U);
  EXPECT_EQ(Animation::k_humanoid_testudo_clip_count, 5U);
  EXPECT_LT(Animation::k_humanoid_testudo_rear_clip, Animation::k_humanoid_clip_count)
      << "the testudo block must fit inside the baked clip table";
}

TEST(AnimationCoreGuardManifest, CarthageShieldWallOwnsDistinctBakedPoses) {
  EXPECT_EQ(Animation::k_humanoid_carthage_shield_wall_front_clip,
            Animation::k_humanoid_carthage_shield_wall_first_clip);
  EXPECT_EQ(Animation::k_humanoid_carthage_shield_wall_left_clip,
            Animation::k_humanoid_carthage_shield_wall_first_clip + 1U);
  EXPECT_EQ(Animation::k_humanoid_carthage_shield_wall_right_clip,
            Animation::k_humanoid_carthage_shield_wall_first_clip + 2U);
  EXPECT_EQ(Animation::k_humanoid_carthage_shield_wall_clip_count, 3U);
  EXPECT_LT(Animation::k_humanoid_carthage_shield_wall_right_clip,
            Animation::k_humanoid_clip_count);
}

TEST(AnimationCoreGuardManifest, EveryTestudoSlotGetsTheShieldFacingItsPositionNeeds) {
  using Animation::FormationShieldFacing;
  using Animation::resolve_formation_shield_facing;

  EXPECT_EQ(resolve_formation_shield_facing(3, 2, 4, 5), FormationShieldFacing::Front);
  EXPECT_EQ(resolve_formation_shield_facing(0, 2, 4, 5), FormationShieldFacing::Rear);
  EXPECT_EQ(resolve_formation_shield_facing(1, 0, 4, 5), FormationShieldFacing::Left);
  EXPECT_EQ(resolve_formation_shield_facing(2, 4, 4, 5), FormationShieldFacing::Right);
  EXPECT_EQ(resolve_formation_shield_facing(1, 2, 4, 5), FormationShieldFacing::Top);

  EXPECT_EQ(resolve_formation_shield_facing(0, 0, 1, 1), FormationShieldFacing::Front)
      << "a lone man presents to the front rather than roofing over himself";
}

TEST(AnimationCoreGuardManifest, TheShellFacesShieldsOutwardOnEverySide) {
  auto const pose_at = [](int row, int col, Animation::GuardShieldFamily family) {
    return Animation::resolve_humanoid_guard_shield_pose({
        .has_left_hand_shield = true,
        .infantry_formation_unit = true,
        .formation_active = true,
        .defensive_layout_raised = true,
        .shield_family = family,
        .row = row,
        .col = col,
        .rows = 4,
        .cols = 5,
    });
  };

  using Pose = Animation::ShieldFormationPose;
  auto const roman = Animation::GuardShieldFamily::Roman;
  EXPECT_EQ(pose_at(3, 2, roman), Pose::RomanFront);
  EXPECT_EQ(pose_at(1, 2, roman), Pose::RomanTop);
  EXPECT_EQ(pose_at(1, 0, roman), Pose::RomanLeft);
  EXPECT_EQ(pose_at(1, 4, roman), Pose::RomanRight);
  EXPECT_EQ(pose_at(0, 2, roman), Pose::RomanRear);

  auto const carthage = Animation::GuardShieldFamily::Carthage;
  EXPECT_EQ(pose_at(3, 2, carthage), Pose::CarthageFront);
  EXPECT_EQ(pose_at(1, 0, carthage), Pose::CarthageLeft);
  EXPECT_EQ(pose_at(1, 4, carthage), Pose::CarthageRight);
  EXPECT_EQ(pose_at(1, 2, carthage), Pose::CarthageFront)
      << "a shield wall has no roof; interior men keep facing forward";
  EXPECT_EQ(pose_at(0, 2, carthage), Pose::CarthageFront)
      << "a shield wall does not cover its own back";
}

TEST(AnimationCoreGuardManifest, TheShieldWallTurnsBothWristsOutward) {
  using Pose = Animation::ShieldFormationPose;
  auto const guard = [](Pose pose) {
    return Animation::resolve_humanoid_guard_stance_pose(
        {.pose = pose, .amount = 1.0F, .shoulder_y = 1.4F});
  };
  auto const left = guard(Pose::CarthageLeft);
  auto const right = guard(Pose::CarthageRight);
  ASSERT_TRUE(left.turns_shield);
  ASSERT_TRUE(right.turns_shield);
  EXPECT_GT(left.shield_right.z, 0.7F);
  EXPECT_LT(right.shield_right.z, -0.7F);
  EXPECT_FLOAT_EQ(left.shield_right.x, right.shield_right.x);
  EXPECT_FLOAT_EQ(left.shield_up.y, 1.0F);
  EXPECT_FLOAT_EQ(right.shield_up.y, 1.0F);
}

TEST(HumanoidPrepare, RomanFormationFrontShieldMatchesDefaultRomanGuardFallback) {
  constexpr std::uint8_t k_base_role = 6;
  std::array<Render::Creature::StaticAttachmentSpec, 1> attachments{
      Render::GL::roman_scutum_make_static_attachment(k_base_role),
  };
  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const base_archetype = registry.register_unit_archetype(
      "tests/roman_formation_guard_face",
      Render::Creature::Pipeline::CreatureKind::Humanoid,
      attachments);
  ASSERT_NE(base_archetype, Render::Creature::k_invalid_archetype);

  class FixedSpecRenderer : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::ArchetypeId archetype)
        : Render::GL::HumanoidRendererBase(make_spec(archetype)) {}

    static auto make_spec(Render::Creature::ArchetypeId archetype)
        -> Render::Creature::Pipeline::UnitVisualSpec {
      Render::Creature::Pipeline::UnitVisualSpec spec{};
      spec.debug_name = "tests/roman_formation_guard_face_renderer";
      spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
      spec.archetype_id = archetype;
      spec.skip_default_facial_hair_archetype = true;
      return spec;
    }
  };

  auto build_guard_attachment =
      [&](bool formation_active) -> const Render::Creature::StaticAttachmentSpec* {
    FixedSpecRenderer const owner(base_archetype);
    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.force_single_soldier = true;
    ctx.allow_template_cache = false;

    Engine::Core::StandaloneEntity entity_scratch(111 + (formation_active ? 1 : 0));
    Engine::Core::Entity& entity = entity_scratch.entity();
    auto* unit =
        entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
    EXPECT_NE(unit, nullptr);
    if (unit == nullptr) {
      return nullptr;
    }
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    unit->nation_id = Game::Systems::NationID::RomanRepublic;
    if (formation_active) {
      auto* formation_mode =
          entity.add_component<Engine::Core::FormationModeComponent>();
      EXPECT_NE(formation_mode, nullptr);
      if (formation_mode == nullptr) {
        return nullptr;
      }
      formation_mode->active = true;
    }
    ctx.entity = &entity;

    Render::GL::AnimationInputs anim{};
    anim.is_guarding = true;
    anim.guard_pose_progress = 1.0F;

    Render::Humanoid::HumanoidPreparation prep;
    Render::Humanoid::prepare_humanoid_instances(
        owner, ctx, anim, test_runtime(0U), prep);
    if (prep.bodies.requests().empty()) {
      return nullptr;
    }

    auto const* desc = registry.get(prep.bodies.requests().front().archetype);
    if (desc == nullptr || desc->bake_attachment_count != 1U) {
      return nullptr;
    }
    return &desc->bake_attachments.front();
  };

  auto const* default_attachment = build_guard_attachment(false);
  auto const* formation_attachment = build_guard_attachment(true);
  ASSERT_NE(default_attachment, nullptr);
  ASSERT_NE(formation_attachment, nullptr);

  QVector3D const default_forward =
      default_attachment->local_offset.mapVector(QVector3D(0.0F, 0.0F, 1.0F))
          .normalized();
  QVector3D const formation_forward =
      formation_attachment->local_offset.mapVector(QVector3D(0.0F, 0.0F, 1.0F))
          .normalized();
  EXPECT_GT(QVector3D::dotProduct(default_forward, formation_forward), 0.95F);
}

TEST(HumanoidPrepare, CarthageFormationFrontShieldTiltsOverBody) {
  constexpr std::uint8_t k_base_role = 6;
  std::array<Render::Creature::StaticAttachmentSpec, 1> attachments{
      Render::GL::carthage_shield_make_static_attachment({}, k_base_role),
  };
  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const base_archetype = registry.register_unit_archetype(
      "tests/carthage_formation_guard_tilt",
      Render::Creature::Pipeline::CreatureKind::Humanoid,
      attachments);
  ASSERT_NE(base_archetype, Render::Creature::k_invalid_archetype);

  class FixedSpecRenderer : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::ArchetypeId archetype)
        : Render::GL::HumanoidRendererBase(make_spec(archetype)) {}

    static auto make_spec(Render::Creature::ArchetypeId archetype)
        -> Render::Creature::Pipeline::UnitVisualSpec {
      Render::Creature::Pipeline::UnitVisualSpec spec{};
      spec.debug_name = "tests/carthage_formation_guard_tilt_renderer";
      spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
      spec.archetype_id = archetype;
      spec.skip_default_facial_hair_archetype = true;
      return spec;
    }
  };

  auto build_front_attachment =
      [&](bool formation_active) -> const Render::Creature::StaticAttachmentSpec* {
    FixedSpecRenderer const owner(base_archetype);
    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.force_single_soldier = true;
    ctx.allow_template_cache = false;

    Engine::Core::StandaloneEntity entity_scratch(121 + (formation_active ? 1 : 0));
    Engine::Core::Entity& entity = entity_scratch.entity();
    auto* unit =
        entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
    EXPECT_NE(unit, nullptr);
    if (unit == nullptr) {
      return nullptr;
    }
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    unit->nation_id = Game::Systems::NationID::Carthage;
    if (formation_active) {
      auto* formation_mode =
          entity.add_component<Engine::Core::FormationModeComponent>();
      EXPECT_NE(formation_mode, nullptr);
      if (formation_mode == nullptr) {
        return nullptr;
      }
      formation_mode->active = true;
    }
    ctx.entity = &entity;

    Render::GL::AnimationInputs anim{};
    anim.is_guarding = true;
    anim.guard_pose_progress = 1.0F;

    Render::Humanoid::HumanoidPreparation prep;
    Render::Humanoid::prepare_humanoid_instances(
        owner, ctx, anim, test_runtime(0U), prep);
    if (prep.bodies.requests().empty()) {
      return nullptr;
    }

    auto const* desc = registry.get(prep.bodies.requests().front().archetype);
    if (desc == nullptr || desc->bake_attachment_count != 1U) {
      return nullptr;
    }
    return &desc->bake_attachments.front();
  };

  auto const* default_attachment = build_front_attachment(false);
  auto const* formation_attachment = build_front_attachment(true);
  ASSERT_NE(default_attachment, nullptr);
  ASSERT_NE(formation_attachment, nullptr);

  QVector3D const default_up =
      default_attachment->local_offset.mapVector(QVector3D(0.0F, 1.0F, 0.0F))
          .normalized();
  QVector3D const formation_up =
      formation_attachment->local_offset.mapVector(QVector3D(0.0F, 1.0F, 0.0F))
          .normalized();
  EXPECT_LT(default_up.z(), -0.15F);
  EXPECT_LT(formation_up.z(), -0.15F);
}

} // namespace
