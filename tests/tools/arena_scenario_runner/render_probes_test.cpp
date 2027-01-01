#include <QStringList>

#include <algorithm>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

#include "animation/clip_manifest.h"
#include "game/core/component.h"
#include "game/core/component_gameplay.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/combat_actions/weapon_trace.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/units/spawn_type.h"
#include "render/creature/combat_animation_diagnostics.h"
#include "render/creature/humanoid/runtime/instance_state.h"
#include "tests/tools/arena_scenario_runner/runner_support.h"
#include "tools/arena/arena_scenarios.h"

namespace TestSupport::ArenaRunner {

TEST(ArenaScenarioRunnerTest, ABodyMayOnlyLieOverWhenItRollsOrClimbs) {
  using Animation::TraversalMove;
  for (auto const move : {TraversalMove::None,
                          TraversalMove::Leap,
                          TraversalMove::Tumble,
                          TraversalMove::Mantle}) {
    SCOPED_TRACE(static_cast<int>(move));
    Engine::Core::World world;
    auto scenario = minimal_definition();
    scenario.groups.resize(1);
    scenario.steps.clear();
    scenario.expectations = {
        {Arena::ArenaExpectationKind::NoUnexpectedFallPose, QStringLiteral("blue")}};
    Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
    ASSERT_TRUE(runner.start());

    auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
    auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
    diagnostics.set_enabled(true);
    diagnostics.begin_frame(1);
    Render::Profiling::SoldierAnimationDebugSample sample;
    sample.soldier_index = 0;
    sample.root_position = QVector3D(-2.0F, 0.0F, 0.0F);
    sample.root_up_y = 1.0F;
    sample.visual_state = Render::Profiling::SoldierVisualState::Idle;
    sample.animation_clip = Animation::humanoid_traversal_clip(move);
    diagnostics.record_soldier_sample(entity_id, sample);
    diagnostics.record_submitted_body_pose(entity_id, 0U, 0.1F, 0.55F);
    runner.observe_rendered_frame(4.0);

    auto const& issues = runner.report().issues;
    bool const has_fallen =
        std::any_of(issues.begin(), issues.end(), [](auto const& issue) {
          return issue.code == QStringLiteral("unexpected_fall_pose");
        });
    EXPECT_EQ(has_fallen, move == TraversalMove::None || move == TraversalMove::Leap);
    diagnostics.set_enabled(false);
  }
}

TEST(ArenaScenarioRunnerTest, IdleReviewRequiresAnInvertedHandstandSupportedAtTheSeat) {
  enum class Take {
    Correct,
    Upright,
    Detached,
    NoReturn
  };
  for (auto take : {Take::Correct, Take::Upright, Take::Detached, Take::NoReturn}) {
    SCOPED_TRACE(static_cast<int>(take));
    Engine::Core::World world;
    auto scenario = minimal_definition();
    scenario.groups.resize(1);
    auto& rider = scenario.groups.front();
    rider.count = 1;
    rider.troop_type = Game::Units::TroopType::HorseArcher;
    scenario.steps = {
        {.command = Arena::ScenarioCommandKind::ReviewAmbientIdle,
         .group = rider.name,
         .ambient_idle = Animation::HumanoidAmbientIdle::RidingHandstand}};
    scenario.expectations = {
        {Arena::ArenaExpectationKind::NoUnexpectedFallPose, rider.name}};
    Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
    ASSERT_TRUE(runner.start());
    auto const id = runner.group_entities(rider.name).front();
    world.ensure_render_snapshot();
    auto snapshot = world.acquire_render_snapshot();
    ASSERT_NE(snapshot, nullptr);
    auto* actor =
        snapshot->emplace<Render::Creature::HumanoidAnimationStateComponent>(id);
    ASSERT_NE(actor, nullptr);
    auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
    diagnostics.set_enabled(true);
    auto draw = [&](int frame, std::uint16_t clip, float up) {
      diagnostics.begin_frame(frame);
      Render::Profiling::SoldierAnimationDebugSample sample;
      sample.animation_clip = clip;
      sample.joint_sample_valid = true;
      sample.submitted_body_pose_valid = true;
      sample.submitted_body_up_y = up;
      sample.pelvis_world = {2.0F, 1.6F, 3.0F};
      sample.hand_l_world = {2.0F, 1.6F, take == Take::Detached ? 4.0F : 3.2F};
      diagnostics.record_soldier_sample(id, sample);
      runner.observe_rendered_frame(4.0);
    };
    draw(1, Animation::k_humanoid_riding_idle_bow_clip, 1.0F);
    EXPECT_EQ(actor->ambient_idle.stage, Animation::HumanoidAmbientStage::BlendIn);
    EXPECT_FLOAT_EQ(actor->ambient_idle.blend, 0.0F);
    EXPECT_FALSE(world.has<Render::Creature::HumanoidAnimationStateComponent>(id));
    draw(2,
         Animation::k_humanoid_riding_handstand_bow_clip,
         take == Take::Upright ? 1.0F : -1.0F);
    if (take != Take::NoReturn) {
      draw(3, Animation::k_humanoid_riding_idle_bow_clip, 1.0F);
    }
    diagnostics.set_enabled(false);
    runner.update(1.0F);
    EXPECT_EQ(runner.report().passed(), take == Take::Correct)
        << runner.report().summary().toStdString();
    if (take != Take::Correct) {
      ASSERT_FALSE(runner.report().issues.empty());
      EXPECT_EQ(runner.report().issues.front().code,
                take == Take::Detached ? QStringLiteral("handstand_missed_saddle")
                                       : QStringLiteral("idle_review_incomplete"));
    }
  }
}

TEST(ArenaScenarioRunnerTest, IdleReviewPrimesOnlyTheFirstSoldierInACompany) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  auto& group = scenario.groups.front();
  group.count = 1;
  group.individuals_per_unit = 3;
  scenario.steps = {{.command = Arena::ScenarioCommandKind::ReviewAmbientIdle,
                     .group = group.name,
                     .ambient_idle = Animation::HumanoidAmbientIdle::SitDown}};
  scenario.expectations.clear();
  EXPECT_TRUE(Arena::scenario_needs_animation_diagnostics(scenario));
  scenario.expectations = {
      {Arena::ArenaExpectationKind::NoUnexpectedFallPose, group.name}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());
  auto const id = runner.group_entities(group.name).front();
  world.ensure_render_snapshot();
  auto snapshot = world.acquire_render_snapshot();
  ASSERT_NE(snapshot, nullptr);
  auto* company =
      snapshot->emplace<Render::Humanoid::HumanoidInstanceStateComponent>(id);
  ASSERT_NE(company, nullptr);
  company->animation_states.resize(3);
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(1);
  for (int i : {1, 0, 2}) {
    Render::Profiling::SoldierAnimationDebugSample sample;
    sample.soldier_index = i;
    sample.animation_clip = Animation::k_humanoid_idle_clip;
    sample.joint_sample_valid = true;
    diagnostics.record_soldier_sample(id, sample);
  }
  runner.observe_rendered_frame(4.0);
  diagnostics.set_enabled(false);
  for (int i : {0, 1, 2}) {
    auto const& idle = company->animation_states[i].ambient_idle;
    EXPECT_EQ(idle.type,
              i == 0 ? Animation::HumanoidAmbientIdle::SitDown
                     : Animation::HumanoidAmbientIdle::None);
  }
}

TEST(ArenaScenarioRunnerTest, RenderProbeAllowsAuthoredEvadeRollToTurnBodyOver) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::NoUnexpectedFallPose, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(1);
  Render::Profiling::SoldierAnimationDebugSample sample;
  sample.soldier_index = 0;
  sample.root_position = QVector3D(-2.0F, 0.0F, 0.0F);
  sample.root_up_y = -0.5F;
  sample.visual_state = Render::Profiling::SoldierVisualState::HitReaction;
  sample.is_hit_reacting = true;
  sample.hit_reaction_kind = Engine::Core::HitReactionKind::Evade;
  diagnostics.record_soldier_sample(entity_id, sample);
  diagnostics.record_submitted_body_pose(entity_id, 0U, -0.5F, 0.55F);
  runner.observe_rendered_frame(4.0);

  EXPECT_TRUE(runner.report().passed());
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsOverextendedAliveSoldierArm) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::NoLimbOverextension, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(1);
  Render::Profiling::SoldierAnimationDebugSample sample;
  sample.soldier_index = 0;
  sample.root_position = QVector3D(-2.0F, 0.0F, 0.0F);
  sample.visual_state = Render::Profiling::SoldierVisualState::Attack;
  diagnostics.record_soldier_sample(entity_id, sample);
  diagnostics.record_submitted_body_pose(entity_id, 0U, 1.0F, 1.10F);
  runner.observe_rendered_frame(4.0);

  ASSERT_FALSE(runner.report().passed());
  EXPECT_EQ(runner.report().issues.front().code, QStringLiteral("limb_overextension"));
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, HoldProbeDistinguishesKneelingAndStandingAttacks) {
  for (auto const clip :
       {std::optional<std::uint16_t>{},
        std::optional<std::uint16_t>{Animation::k_humanoid_attack_bow_clip},
        std::optional<std::uint16_t>{Animation::k_humanoid_hold_bow_attack_clip},
        std::optional<std::uint16_t>{Animation::k_humanoid_hold_spear_attack_clip}}) {
    SCOPED_TRACE(clip.value_or(0));
    Engine::Core::World world;
    auto scenario = minimal_definition();
    scenario.groups.resize(1);
    scenario.steps.clear();
    scenario.expectations = {
        {Arena::ArenaExpectationKind::HoldPoseMaintained, QStringLiteral("blue")}};
    Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
    ASSERT_TRUE(runner.start());
    auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
    auto* hold =
        world.get_entity(entity_id)->add_component<Engine::Core::HoldModeComponent>();
    hold->active = true;
    hold->kneel_entry_progress = 1.0F;

    auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
    diagnostics.set_enabled(true);
    diagnostics.begin_frame(1);
    Render::Profiling::SoldierAnimationDebugSample sample;
    sample.animation_state = Render::Creature::AnimationStateId::AttackRanged;
    sample.animation_clip = clip;
    sample.is_attacking = true;
    diagnostics.record_soldier_sample(entity_id, sample);
    runner.observe_rendered_frame(4.0);
    EXPECT_EQ(runner.report().passed(),
              clip.has_value() && Animation::is_humanoid_hold_attack_clip(*clip));
    diagnostics.set_enabled(false);
  }
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsAttackClipReplacingActiveHoldPose) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::HoldPoseMaintained, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto* entity = world.get_entity(entity_id);
  ASSERT_NE(entity, nullptr);
  auto* hold = entity->add_component<Engine::Core::HoldModeComponent>();
  ASSERT_NE(hold, nullptr);
  hold->active = true;
  hold->kneel_entry_progress = 1.0F;

  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(1);
  Render::Profiling::SoldierAnimationDebugSample sample;
  sample.soldier_index = 0;
  sample.animation_state = Render::Creature::AnimationStateId::AttackSpear;
  sample.is_attacking = true;
  diagnostics.record_soldier_sample(entity_id, sample);
  runner.observe_rendered_frame(4.0);

  ASSERT_FALSE(runner.report().passed());
  EXPECT_EQ(runner.report().issues.front().code, QStringLiteral("hold_pose_replaced"));
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsMissingIndicatorDuringMeleeLock) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {{Arena::ArenaExpectationKind::CombatIndicatorIsContinuous,
                            QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto* attack =
      world.get_entity(entity_id)->get_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->in_melee_lock = true;
  attack->melee_lock_target_id = 99U;

  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(1);
  runner.observe_rendered_frame(0.5);

  ASSERT_FALSE(runner.report().passed());
  EXPECT_EQ(runner.report().issues.front().code,
            QStringLiteral("missing_combat_indicator"));
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, HiddenIndicatorStillRequiresTheFightActivity) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {{Arena::ArenaExpectationKind::CombatIndicatorIsContinuous,
                            QStringLiteral("blue")}};
  auto host = make_entity_host(world);
  host.order_markers_visible_for_owner = [](int) {
    return false;
  };
  Arena::ArenaScenarioRunner runner(world, std::move(host), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto* entity = world.get_entity(entity_id);
  auto* attack = entity->get_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->in_melee_lock = true;
  attack->melee_lock_target_id = 99U;
  auto* creature = entity->add_component<Engine::Core::CreaturePresentationComponent>();
  creature->snapshot_valid = true;
  creature->activity.kind = Game::Systems::ActivityKind::Attack;

  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(1);
  runner.observe_rendered_frame(0.5);
  EXPECT_TRUE(runner.report().passed());

  creature->activity.kind = Game::Systems::ActivityKind::Idle;
  diagnostics.begin_frame(2);
  runner.observe_rendered_frame(0.5);
  ASSERT_FALSE(runner.report().passed());
  EXPECT_EQ(runner.report().issues.front().code,
            QStringLiteral("missing_combat_indicator"));
  diagnostics.set_enabled(false);
}

namespace {

auto formation_fight_issues(Engine::Core::FormationSoldierAction waiting_action,
                            bool combat_ready_stance,
                            std::uint32_t hit_frames = 0U,
                            Render::Profiling::SoldierAnimationDebugSample waiting = {})
    -> QStringList {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.duration_seconds = 5.0F;
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::AllLivingSoldiersFight, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  EXPECT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto* formation = world.get_entity(entity_id)
                        ->add_component<Engine::Core::FormationPresentationComponent>();
  formation->melee_ordered = true;
  formation->target_alive = true;
  for (std::uint16_t slot = 0; slot < 2U; ++slot) {
    Engine::Core::FormationSoldierPresentation soldier;
    soldier.slot_index = slot;
    soldier.alive = true;
    soldier.action = slot == 0U ? Engine::Core::FormationSoldierAction::MeleeEngaged
                                : waiting_action;
    formation->soldiers.push_back(soldier);
  }

  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  for (std::uint32_t frame = 1U; frame <= 8U; ++frame) {
    diagnostics.begin_frame(frame);
    Render::Profiling::SoldierAnimationDebugSample striker;
    striker.soldier_index = 0;
    striker.is_attacking = true;
    striker.animation_state = Render::Creature::AnimationStateId::AttackSword;
    diagnostics.record_soldier_sample(entity_id, striker);
    waiting.soldier_index = 1;
    waiting.is_hit_reacting = frame <= hit_frames;
    waiting.combat_ready_stance = combat_ready_stance && !waiting.is_hit_reacting;
    diagnostics.record_soldier_sample(entity_id, waiting);
    runner.observe_rendered_frame(1.0);
    runner.update(0.1F);
  }
  diagnostics.set_enabled(false);
  QStringList codes;
  for (auto const& issue : runner.report().issues) {
    codes << issue.code;
  }
  return codes;
}

} // namespace

TEST(ArenaScenarioRunnerTest, SoldiersWaitingOutOfReachMayStandInTheCombatReadyStance) {
  EXPECT_FALSE(
      formation_fight_issues(Engine::Core::FormationSoldierAction::MeleeReady, true)
          .contains(QStringLiteral("living_soldier_idle_in_fight")));
  EXPECT_FALSE(formation_fight_issues(
                   Engine::Core::FormationSoldierAction::MeleeReposition, true)
                   .contains(QStringLiteral("living_soldier_idle_in_fight")));
}

TEST(ArenaScenarioRunnerTest, AStrikerMayRecoverInTheReadyStanceAfterAHit) {
  EXPECT_FALSE(formation_fight_issues(
                   Engine::Core::FormationSoldierAction::MeleeEngaged, true, 2U)
                   .contains(QStringLiteral("living_soldier_idle_in_fight")));
  EXPECT_TRUE(formation_fight_issues(
                  Engine::Core::FormationSoldierAction::MeleeEngaged, false, 2U)
                  .contains(QStringLiteral("living_soldier_idle_in_fight")));
}

TEST(ArenaScenarioRunnerTest, MovingRanksMustActuallyShowTheStanceOnTheirArms) {
  using Action = Engine::Core::FormationSoldierAction;
  Render::Profiling::SoldierAnimationDebugSample step;
  step.locomotion_state = Render::Creature::MovementAnimationState::Walk;
  step.animation_state = Render::Creature::AnimationStateId::Walk;
  step.animation_clip = Animation::k_humanoid_walk_clip;
  auto const missed = [&](Action action) {
    return formation_fight_issues(action, false, 0U, step)
        .contains(QStringLiteral("living_soldier_idle_in_fight"));
  };
  EXPECT_TRUE(missed(Action::MeleeReady));
  step.upper_body_clip = Animation::k_humanoid_combat_ready_clip;
  step.upper_body_weight = 0.25F;
  EXPECT_TRUE(missed(Action::MeleeReady));
  step.upper_body_weight = 0.9F;
  EXPECT_FALSE(missed(Action::MeleeReady));
  EXPECT_TRUE(missed(Action::MeleeEngaged));
  EXPECT_TRUE(missed(Action::MeleeGuard));
  step.upper_body_clip = Animation::k_humanoid_hold_clip;
  EXPECT_FALSE(missed(Action::MeleeGuard));
}

TEST(ArenaScenarioRunnerTest, AnOrdinaryIdleOrAStrikerAtEaseStillFailsTheFight) {
  EXPECT_TRUE(
      formation_fight_issues(Engine::Core::FormationSoldierAction::MeleeReady, false)
          .contains(QStringLiteral("living_soldier_idle_in_fight")));
  EXPECT_TRUE(
      formation_fight_issues(Engine::Core::FormationSoldierAction::MeleeEngaged, true)
          .contains(QStringLiteral("living_soldier_idle_in_fight")));
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsVisibleSoldierBecomingCulled) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::NoRenderVisibilityChurn, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);

  Render::Profiling::SoldierAnimationDebugSample sample;
  sample.soldier_index = 0;
  sample.sample_time = 0.0F;
  diagnostics.begin_frame(1);
  diagnostics.record_soldier_sample(entity_id, sample);
  runner.observe_rendered_frame(1.0);
  ASSERT_TRUE(runner.report().passed());

  sample.sample_time = 1.0F / 60.0F;
  sample.cull_reason = Render::Profiling::SoldierCullReason::Distance;
  diagnostics.begin_frame(2);
  diagnostics.record_soldier_sample(entity_id, sample);
  runner.observe_rendered_frame(1.0);

  ASSERT_FALSE(runner.report().passed());
  ASSERT_FALSE(runner.report().issues.empty());
  EXPECT_EQ(runner.report().issues.front().code,
            QStringLiteral("soldier_submission_disappeared"));
  EXPECT_TRUE(runner.report().issues.front().message.contains(
      QStringLiteral("distance"), Qt::CaseInsensitive));
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeAllowsDeadSoldierLeavingFrustum) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::NoRenderVisibilityChurn, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);

  Render::Profiling::SoldierAnimationDebugSample sample;
  sample.soldier_index = 0;
  sample.animation_state = Render::Creature::AnimationStateId::Dead;
  diagnostics.begin_frame(1);
  diagnostics.record_soldier_sample(entity_id, sample);
  runner.observe_rendered_frame(1.0);

  sample.sample_time = 1.0F / 60.0F;
  sample.cull_reason = Render::Profiling::SoldierCullReason::Frustum;
  diagnostics.begin_frame(2);
  diagnostics.record_soldier_sample(entity_id, sample);
  runner.observe_rendered_frame(1.0);

  EXPECT_TRUE(runner.report().passed()) << runner.report().summary().toStdString();
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsReducedCreatureLodOnUltra) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::FullCreatureDetailOnly, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(1);
  Render::Profiling::SoldierAnimationDebugSample sample;
  sample.soldier_index = 0;
  sample.lod = static_cast<std::uint8_t>(Render::Creature::CreatureLOD::Minimal);
  diagnostics.record_soldier_sample(entity_id, sample);
  runner.observe_rendered_frame(1.0);

  ASSERT_FALSE(runner.report().passed());
  ASSERT_FALSE(runner.report().issues.empty());
  EXPECT_EQ(runner.report().issues.front().code,
            QStringLiteral("ultra_creature_lod_used"));
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, ExternalFrameProbeFailureIsReported) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  runner.report_external_issue(QStringLiteral("fullscreen_flash"),
                               QStringLiteral("synthetic flash"));

  ASSERT_FALSE(runner.report().passed());
  ASSERT_FALSE(runner.report().issues.empty());
  EXPECT_EQ(runner.report().issues.front().code, QStringLiteral("fullscreen_flash"));
}

} // namespace TestSupport::ArenaRunner
