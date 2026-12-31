#include <QStringList>

#include <algorithm>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

#include "game/core/component.h"
#include "game/core/component_gameplay.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/units/spawn_type.h"
#include "render/creature/combat_animation_diagnostics.h"
#include "render/creature/humanoid/runtime/instance_state.h"
#include "tests/tools/arena_scenario_runner/runner_support.h"
#include "tools/arena/arena_scenarios.h"

namespace TestSupport::ArenaRunner {

namespace {

struct MotionFrame {
  float x{0.0F};
  float z{0.0F};
  float yaw{0.0F};
};

auto motion_issues(const std::vector<MotionFrame>& frames) -> QStringList {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.duration_seconds = 10.0F;
  scenario.expectations = {
      {Arena::ArenaExpectationKind::EntityMotionIsSmooth, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  EXPECT_TRUE(runner.start());
  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto* transform =
      world.get_entity(entity_id)->get_component<Engine::Core::TransformComponent>();
  for (int settle = 0; settle < 15; ++settle) {
    runner.update(1.0F / 60.0F);
  }
  for (auto const& frame : frames) {
    transform->position.x = frame.x;
    transform->position.z = frame.z;
    transform->rotation.y = frame.yaw;
    runner.update(1.0F / 60.0F);
    runner.observe_rendered_frame(16.0);
  }
  QStringList codes;
  for (auto const& issue : runner.report().issues) {
    codes.push_back(issue.code);
  }
  return codes;
}

} // namespace

TEST(ArenaScenarioRunnerTest, MotionProbeRejectsAnEntityThatTeleports) {
  auto const codes =
      motion_issues({{0.0F, 0.0F, 0.0F}, {0.0F, 0.02F, 0.0F}, {3.0F, 0.0F, 0.0F}});
  EXPECT_TRUE(codes.contains(QStringLiteral("entity_teleport")))
      << codes.join(',').toStdString();
}

TEST(ArenaScenarioRunnerTest, MotionProbeRejectsAFacingThatSnapsAndSwingsBack) {
  auto const snap = motion_issues({{0.0F, 0.0F, 0.0F}, {0.0F, 0.0F, 120.0F}});
  EXPECT_TRUE(snap.contains(QStringLiteral("facing_snap")))
      << snap.join(',').toStdString();

  std::vector<MotionFrame> jitter;
  for (int frame = 0; frame < 20; ++frame) {
    jitter.push_back({0.0F, 0.0F, frame % 2 == 0 ? 0.0F : 8.0F});
  }
  auto const swinging = motion_issues(jitter);
  EXPECT_TRUE(swinging.contains(QStringLiteral("facing_jitter")))
      << swinging.join(',').toStdString();
}

TEST(ArenaScenarioRunnerTest, MotionProbeRejectsABodyThatShuttlesBackAndForth) {
  std::vector<MotionFrame> shuttle;
  for (int frame = 0; frame < 20; ++frame) {
    shuttle.push_back({frame % 2 == 0 ? 0.0F : 0.06F, 0.0F, 0.0F});
  }
  auto const codes = motion_issues(shuttle);
  EXPECT_TRUE(codes.contains(QStringLiteral("position_jitter")))
      << codes.join(',').toStdString();
}

TEST(ArenaScenarioRunnerTest, MotionProbeAcceptsASteadyWalkAndAMeasuredTurn) {
  std::vector<MotionFrame> walk;
  for (int frame = 0; frame < 60; ++frame) {
    walk.push_back(
        {0.0F, 0.025F * static_cast<float>(frame), 3.0F * static_cast<float>(frame)});
  }
  auto const codes = motion_issues(walk);
  EXPECT_TRUE(codes.isEmpty()) << codes.join(',').toStdString();
}

} // namespace TestSupport::ArenaRunner
