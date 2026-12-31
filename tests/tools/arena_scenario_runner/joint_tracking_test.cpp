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

namespace {

auto joint_pose(const QVector3D& foot_l,
                const QVector3D& foot_r,
                const QVector3D& hand_l,
                const QVector3D& hand_r,
                float pelvis_yaw) -> Render::Profiling::SubmittedBodyPose {
  Render::Profiling::SubmittedBodyPose pose;
  pose.body_up_y = 1.0F;
  pose.max_arm_reach = 0.4F;
  pose.foot_l_world = foot_l;
  pose.foot_r_world = foot_r;
  pose.hand_l_world = hand_l;
  pose.hand_r_world = hand_r;
  pose.pelvis_yaw_degrees = pelvis_yaw;
  pose.joints_valid = true;
  return pose;
}

void submit_joint_frame(Arena::ArenaScenarioRunner& runner,
                        Engine::Core::EntityID entity_id,
                        std::uint64_t frame,
                        double at_seconds,
                        const Render::Profiling::SubmittedBodyPose& pose,
                        Render::Profiling::SoldierVisualState state) {
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.begin_frame(frame);
  Render::Profiling::SoldierAnimationDebugSample sample;
  sample.soldier_index = 0;
  sample.root_position = QVector3D(-2.0F, 0.0F, 0.0F);
  sample.visual_state = state;
  diagnostics.record_soldier_sample(entity_id, sample);
  diagnostics.record_submitted_body_pose(entity_id, 0U, pose);
  runner.observe_rendered_frame(at_seconds);
}

} // namespace

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsAPlantedFootThatSlides) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::NoPlantedFootSliding, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);

  submit_joint_frame(runner,
                     entity_id,
                     1,
                     4.0,
                     joint_pose(QVector3D(-2.1F, 0.02F, 0.0F),
                                QVector3D(-1.9F, 0.02F, 0.0F),
                                QVector3D(-2.0F, 1.0F, 0.2F),
                                QVector3D(-2.0F, 1.0F, -0.2F),
                                0.0F),
                     Render::Profiling::SoldierVisualState::Idle);
  submit_joint_frame(runner,
                     entity_id,
                     2,
                     4.02,
                     joint_pose(QVector3D(-1.7F, 0.02F, 0.0F),
                                QVector3D(-1.5F, 0.02F, 0.0F),
                                QVector3D(-2.0F, 1.0F, 0.2F),
                                QVector3D(-2.0F, 1.0F, -0.2F),
                                0.0F),
                     Render::Profiling::SoldierVisualState::Idle);

  ASSERT_FALSE(runner.report().passed());
  EXPECT_EQ(runner.report().issues.front().code, QStringLiteral("planted_foot_slide"));
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeAcceptsAFootLiftedOffTheGround) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::NoPlantedFootSliding, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);

  submit_joint_frame(runner,
                     entity_id,
                     1,
                     4.0,
                     joint_pose(QVector3D(-2.1F, 0.55F, 0.0F),
                                QVector3D(-1.9F, 0.55F, 0.0F),
                                QVector3D(-2.0F, 1.0F, 0.2F),
                                QVector3D(-2.0F, 1.0F, -0.2F),
                                0.0F),
                     Render::Profiling::SoldierVisualState::Idle);
  submit_joint_frame(runner,
                     entity_id,
                     2,
                     4.02,
                     joint_pose(QVector3D(-1.5F, 0.55F, 0.0F),
                                QVector3D(-1.3F, 0.55F, 0.0F),
                                QVector3D(-2.0F, 1.0F, 0.2F),
                                QVector3D(-2.0F, 1.0F, -0.2F),
                                0.0F),
                     Render::Profiling::SoldierVisualState::Idle);

  EXPECT_TRUE(runner.report().passed());
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsAWeaponHandThatTeleports) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::NoWeaponTeleport, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);

  submit_joint_frame(runner,
                     entity_id,
                     1,
                     4.0,
                     joint_pose(QVector3D(-2.1F, 0.02F, 0.0F),
                                QVector3D(-1.9F, 0.02F, 0.0F),
                                QVector3D(-2.0F, 1.0F, 0.2F),
                                QVector3D(-2.0F, 1.0F, -0.2F),
                                0.0F),
                     Render::Profiling::SoldierVisualState::Attack);
  submit_joint_frame(runner,
                     entity_id,
                     2,
                     4.02,
                     joint_pose(QVector3D(-2.1F, 0.02F, 0.0F),
                                QVector3D(-1.9F, 0.02F, 0.0F),
                                QVector3D(-2.0F, 1.0F, 2.6F),
                                QVector3D(-2.0F, 1.0F, -0.2F),
                                0.0F),
                     Render::Profiling::SoldierVisualState::Attack);

  ASSERT_FALSE(runner.report().passed());
  EXPECT_EQ(runner.report().issues.front().code,
            QStringLiteral("weapon_hand_teleport"));
  diagnostics.set_enabled(false);
}

// A body in the middle of a blow, and where the hand that throws it has to be
// drawn for the picture to agree with the blow.
struct BlowInFlight {
  Engine::Core::EntityID fighter{0};
  QVector3D drawn_hand;
};

auto throw_a_blow(Engine::Core::World& world,
                  Engine::Core::EntityID fighter_id) -> BlowInFlight {
  namespace Actions = Game::Systems::CombatActions;
  auto* fighter = world.get_entity(fighter_id);
  auto* action = fighter->get_component<Engine::Core::RpgCommanderActionComponent>();
  if (action == nullptr) {
    action = fighter->add_component<Engine::Core::RpgCommanderActionComponent>();
  }
  auto const& slash = *Actions::find_combat_action_definition(
      Actions::CombatActionId::RpgSwordSlashLeft);
  float const live =
      0.5F * (Actions::action_event_normalized_time(
                  slash, Actions::CombatActionEventType::WeaponTraceStart, 0.35F) +
              Actions::action_event_normalized_time(
                  slash, Actions::CombatActionEventType::WeaponTraceEnd, 0.60F));
  action->combat_action_id = static_cast<std::uint8_t>(slash.id);
  action->action_running = true;
  action->previous_normalized_action_time = live;
  action->normalized_action_time = live;

  auto const* transform = fighter->get_component<Engine::Core::TransformComponent>();
  QVector3D const body(
      transform->position.x, transform->position.y, transform->position.z);
  // submit_joint_frame draws the body's root here.
  QVector3D const drawn_root(-2.0F, 0.0F, 0.0F);
  return {.fighter = fighter_id,
          .drawn_hand =
              drawn_root + (Actions::weapon_being_swung(*fighter).current_grip - body)};
}

void draw_the_blow(Arena::ArenaScenarioRunner& runner,
                   const BlowInFlight& blow,
                   const QVector3D& hand_off_by) {
  for (std::uint64_t frame = 1; frame <= 8; ++frame) {
    submit_joint_frame(runner,
                       blow.fighter,
                       frame,
                       4.0 + 0.02 * static_cast<double>(frame),
                       joint_pose(QVector3D(-2.1F, 0.02F, 0.0F),
                                  QVector3D(-1.9F, 0.02F, 0.0F),
                                  QVector3D(-2.0F, 1.0F, 0.2F),
                                  blow.drawn_hand + hand_off_by,
                                  0.0F),
                       Render::Profiling::SoldierVisualState::Attack);
  }
}

TEST(ArenaScenarioRunnerTest, RenderProbeAcceptsABlowStruckWhereItIsDrawn) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::WeaponIsWhereItIsDrawn, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);

  auto const blow =
      throw_a_blow(world, runner.group_entities(QStringLiteral("blue")).front());
  draw_the_blow(runner, blow, QVector3D(0.05F, 0.0F, 0.0F));

  EXPECT_TRUE(runner.report().passed());
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsABlowStruckAwayFromTheDrawnHand) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::WeaponIsWhereItIsDrawn, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);

  auto const blow =
      throw_a_blow(world, runner.group_entities(QStringLiteral("blue")).front());
  draw_the_blow(runner, blow, QVector3D(0.0F, 0.0F, 0.5F));

  ASSERT_FALSE(runner.report().passed());
  EXPECT_EQ(runner.report().issues.front().code,
            QStringLiteral("weapon_not_where_it_is_drawn"));
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsAPelvisThatSnapsRound) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::NoPelvisSnap, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);

  submit_joint_frame(runner,
                     entity_id,
                     1,
                     4.0,
                     joint_pose(QVector3D(-2.1F, 0.02F, 0.0F),
                                QVector3D(-1.9F, 0.02F, 0.0F),
                                QVector3D(-2.0F, 1.0F, 0.2F),
                                QVector3D(-2.0F, 1.0F, -0.2F),
                                0.0F),
                     Render::Profiling::SoldierVisualState::Idle);
  submit_joint_frame(runner,
                     entity_id,
                     2,
                     4.02,
                     joint_pose(QVector3D(-2.1F, 0.02F, 0.0F),
                                QVector3D(-1.9F, 0.02F, 0.0F),
                                QVector3D(-2.0F, 1.0F, 0.2F),
                                QVector3D(-2.0F, 1.0F, -0.2F),
                                140.0F),
                     Render::Profiling::SoldierVisualState::Idle);

  ASSERT_FALSE(runner.report().passed());
  EXPECT_EQ(runner.report().issues.front().code, QStringLiteral("pelvis_snap"));
  diagnostics.set_enabled(false);
}

namespace {

struct ContinuityFrame {
  double at_seconds{0.0};
  float cycle_phase{0.0F};
  float locomotion_presence{0.0F};
  bool attacking{false};
  float attack_phase{0.0F};
  QVector3D hand_r{-2.0F, 1.0F, -0.2F};
};

void submit_continuity_frames(Arena::ArenaScenarioRunner& runner,
                              Engine::Core::EntityID entity_id,
                              const std::vector<ContinuityFrame>& frames) {
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  std::uint64_t frame_index = 1U;
  for (auto const& frame : frames) {
    diagnostics.begin_frame(frame_index++);
    Render::Profiling::SoldierAnimationDebugSample sample;
    sample.soldier_index = 0;
    sample.sample_time = static_cast<float>(frame.at_seconds);
    sample.root_position = QVector3D(-2.0F, 0.0F, 0.0F);
    sample.cycle_phase = frame.cycle_phase;
    sample.locomotion_presence = frame.locomotion_presence;
    sample.is_attacking = frame.attacking;
    sample.attack_phase = frame.attack_phase;
    diagnostics.record_soldier_sample(entity_id, sample);
    diagnostics.record_submitted_body_pose(entity_id,
                                           0U,
                                           joint_pose(QVector3D(-2.1F, 0.02F, 0.0F),
                                                      QVector3D(-1.9F, 0.02F, 0.0F),
                                                      QVector3D(-2.0F, 1.0F, 0.2F),
                                                      frame.hand_r,
                                                      0.0F));
    runner.observe_rendered_frame(frame.at_seconds);
  }
}

auto continuity_runner(Engine::Core::World& world, Arena::ArenaExpectationKind kind)
    -> std::unique_ptr<Arena::ArenaScenarioRunner> {
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {{kind, QStringLiteral("blue")}};
  auto runner = std::make_unique<Arena::ArenaScenarioRunner>(
      world, make_entity_host(world), scenario);
  return runner;
}

auto first_issue_code(const Arena::ArenaScenarioRunner& runner) -> QString {
  return runner.report().issues.empty() ? QString{}
                                        : runner.report().issues.front().code;
}

} // namespace

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsAStrideThatRestartsWhileWalking) {
  Engine::Core::World world;
  auto runner =
      continuity_runner(world, Arena::ArenaExpectationKind::NoLocomotionRestart);
  ASSERT_TRUE(runner->start());
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  submit_continuity_frames(
      *runner,
      runner->group_entities(QStringLiteral("blue")).front(),
      {{.at_seconds = 4.0, .cycle_phase = 0.40F, .locomotion_presence = 1.0F},
       {.at_seconds = 4.0167, .cycle_phase = 0.43F, .locomotion_presence = 1.0F},
       {.at_seconds = 4.0333, .cycle_phase = 0.02F, .locomotion_presence = 1.0F}});
  ASSERT_FALSE(runner->report().passed());
  EXPECT_EQ(first_issue_code(*runner), QStringLiteral("locomotion_phase_restart"));
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeAcceptsAStrideThatWrapsAndPlaysBackwards) {
  Engine::Core::World world;
  auto runner =
      continuity_runner(world, Arena::ArenaExpectationKind::NoLocomotionRestart);
  ASSERT_TRUE(runner->start());
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  submit_continuity_frames(
      *runner,
      runner->group_entities(QStringLiteral("blue")).front(),
      {{.at_seconds = 4.0, .cycle_phase = 0.98F, .locomotion_presence = 1.0F},
       {.at_seconds = 4.0167, .cycle_phase = 0.01F, .locomotion_presence = 1.0F},
       {.at_seconds = 4.0333, .cycle_phase = 0.98F, .locomotion_presence = 1.0F}});
  EXPECT_TRUE(runner->report().passed()) << first_issue_code(*runner).toStdString();
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsASwingRestartedBeforeItLands) {
  Engine::Core::World world;
  auto runner = continuity_runner(world, Arena::ArenaExpectationKind::NoAttackRestart);
  ASSERT_TRUE(runner->start());
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  submit_continuity_frames(
      *runner,
      runner->group_entities(QStringLiteral("blue")).front(),
      {{.at_seconds = 4.0, .attacking = true, .attack_phase = 0.20F},
       {.at_seconds = 4.0167, .attacking = true, .attack_phase = 0.25F},
       {.at_seconds = 4.0333, .attacking = true, .attack_phase = 0.02F}});
  ASSERT_FALSE(runner->report().passed());
  EXPECT_EQ(first_issue_code(*runner), QStringLiteral("attack_presentation_restart"));
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeAcceptsTheNextSwingAfterAFinishedOne) {
  Engine::Core::World world;
  auto runner = continuity_runner(world, Arena::ArenaExpectationKind::NoAttackRestart);
  ASSERT_TRUE(runner->start());
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  submit_continuity_frames(
      *runner,
      runner->group_entities(QStringLiteral("blue")).front(),
      {{.at_seconds = 4.0, .attacking = true, .attack_phase = 0.90F},
       {.at_seconds = 4.0167, .attacking = true, .attack_phase = 0.97F},
       {.at_seconds = 4.0333, .attacking = true, .attack_phase = 0.02F}});
  EXPECT_TRUE(runner->report().passed()) << first_issue_code(*runner).toStdString();
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsABodyThatSnapsBetweenPoses) {
  Engine::Core::World world;
  auto runner = continuity_runner(world, Arena::ArenaExpectationKind::NoBodyPoseSnap);
  ASSERT_TRUE(runner->start());
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  submit_continuity_frames(*runner,
                           runner->group_entities(QStringLiteral("blue")).front(),
                           {{.at_seconds = 4.0, .hand_r = {-2.0F, 1.0F, -0.2F}},
                            {.at_seconds = 4.0167, .hand_r = {-2.0F, 1.0F, -0.21F}},
                            {.at_seconds = 4.0333, .hand_r = {-2.0F, 0.5F, 0.3F}}});
  ASSERT_FALSE(runner->report().passed());
  EXPECT_EQ(first_issue_code(*runner), QStringLiteral("body_pose_snap"));
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeAcceptsAFastButContinuousSwing) {
  Engine::Core::World world;
  auto runner = continuity_runner(world, Arena::ArenaExpectationKind::NoBodyPoseSnap);
  ASSERT_TRUE(runner->start());
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  submit_continuity_frames(*runner,
                           runner->group_entities(QStringLiteral("blue")).front(),
                           {{.at_seconds = 4.0, .hand_r = {-2.0F, 1.40F, 0.0F}},
                            {.at_seconds = 4.0167, .hand_r = {-2.0F, 1.30F, 0.05F}},
                            {.at_seconds = 4.0333, .hand_r = {-2.0F, 1.10F, 0.15F}},
                            {.at_seconds = 4.05, .hand_r = {-2.0F, 0.80F, 0.30F}},
                            {.at_seconds = 4.0667, .hand_r = {-2.0F, 0.75F, 0.32F}}});
  EXPECT_TRUE(runner->report().passed()) << first_issue_code(*runner).toStdString();
  diagnostics.set_enabled(false);
}

} // namespace TestSupport::ArenaRunner
