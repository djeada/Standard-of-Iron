#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <QTemporaryDir>

#include <algorithm>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

#include "game/core/component.h"
#include "game/core/component_gameplay.h"
#include "game/units/spawn_type.h"
#include "render/creature/combat_animation_diagnostics.h"
#include "render/creature/humanoid/runtime/instance_state.h"
#include "tests/tools/arena_scenario_runner/runner_support.h"
#include "tools/arena/arena_scenarios.h"

namespace TestSupport::ArenaRunner {

TEST(ArenaScenarioRunnerTest, WritesStructuredReportAndRenderedTraceLocally) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());
  runner.observe_rendered_frame(5.0);

  QTemporaryDir const directory;
  ASSERT_TRUE(directory.isValid());
  QString error;
  ASSERT_TRUE(runner.write_artifacts(directory.path(), &error)) << error.toStdString();
  EXPECT_TRUE(QFile::exists(directory.filePath(QStringLiteral("report.json"))));
  EXPECT_TRUE(QFile::exists(directory.filePath(QStringLiteral("trace.jsonl"))));
}

TEST(ArenaScenarioRunnerTest, WildlifeTracePreservesTheCommittedContactPhase) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());
  auto* animal = world.create_entity();
  animal->add_component<Engine::Core::TransformComponent>();
  animal->add_component<Engine::Core::UnitComponent>();
  auto* wildlife = animal->add_component<Engine::Core::WildlifeComponent>();
  wildlife->species = Game::Wildlife::Species::Wolf;
  wildlife->bite_timer =
      Engine::Core::WildlifeComponent::k_bite_animation_seconds * 0.75F;
  wildlife->bite_target_id = 42;
  wildlife->bite_impact_pending = true;
  runner.observe_rendered_frame(5.0);
  QTemporaryDir const directory;
  ASSERT_TRUE(directory.isValid());
  QString error;
  ASSERT_TRUE(runner.write_artifacts(directory.path(), &error)) << error.toStdString();
  QFile trace(directory.filePath(QStringLiteral("trace.jsonl")));
  ASSERT_TRUE(trace.open(QIODevice::ReadOnly));
  auto const animals =
      QJsonDocument::fromJson(trace.readLine()).object().value("animals").toArray();
  ASSERT_EQ(animals.size(), 1);
  auto const sample = animals.first().toObject();
  EXPECT_NEAR(sample.value("bite_phase").toDouble(), 0.25, 1e-5);
  EXPECT_EQ(sample.value("bite_target_id").toInt(), 42);
  EXPECT_TRUE(sample.value("impact_pending").toBool());
}

TEST(ArenaScenarioRunnerTest, FrameBudgetReportsMeasuredPercentilesAndFps) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  Arena::ArenaExpectation budget;
  budget.kind = Arena::ArenaExpectationKind::FrameBudget;
  budget.threshold = 9.99F;
  scenario.expectations = {budget};
  scenario.duration_seconds = 3.0F;
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  runner.update(Arena::k_arena_prewarm_seconds + 0.05F);
  for (double const frame_ms : {4.0, 5.0, 6.0, 7.0, 8.0}) {
    Arena::ArenaRenderedFrameTimings timings;
    timings.total_ms = frame_ms;
    timings.visible_soldiers = 24U;
    timings.draw_calls = 12U;
    timings.gpu_color_ms = 1.0;
    runner.observe_rendered_frame(timings);
  }
  runner.update(3.0F);

  auto const& report = runner.report();
  ASSERT_TRUE(report.passed()) << report.summary().toStdString();
  EXPECT_EQ(report.frame_time_samples, 5U);
  EXPECT_DOUBLE_EQ(report.frame_budget_ms, 9.99F);
  EXPECT_DOUBLE_EQ(report.frame_time_p50_ms, 6.0);
  EXPECT_DOUBLE_EQ(report.frame_time_p95_ms, 8.0);
  EXPECT_DOUBLE_EQ(report.frame_time_max_ms, 8.0);
  EXPECT_EQ(report.peak_visible_soldiers, 24U);
  EXPECT_EQ(report.peak_draw_commands, 12U);
  EXPECT_TRUE(report.summary().contains(QStringLiteral("125.0 FPS")));
  EXPECT_TRUE(report.summary().contains(QStringLiteral("peak rigged 0 commands/0 "
                                                       "instanced instances")));
}

TEST(ArenaScenarioRunnerTest, PrewarmFramesAreReportedButNotBudgeted) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.duration_seconds = 3.0F;
  Arena::ArenaExpectation budget;
  budget.kind = Arena::ArenaExpectationKind::FrameBudget;
  budget.threshold = 9.99F;
  scenario.expectations = {budget};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  {

    Arena::ArenaRenderedFrameTimings startup;
    startup.total_ms = 480.0;
    startup.visible_soldiers = 24U;
    startup.draw_calls = 12U;
    startup.gpu_color_ms = 1.0;
    runner.observe_rendered_frame(startup);
  }

  runner.update(Arena::k_arena_prewarm_seconds + 0.05F);
  for (int frame = 0; frame < 5; ++frame) {
    Arena::ArenaRenderedFrameTimings timings;
    timings.total_ms = 6.0;
    timings.visible_soldiers = 24U;
    timings.draw_calls = 12U;
    timings.gpu_color_ms = 1.0;
    runner.observe_rendered_frame(timings);
  }
  runner.update(3.0F);

  auto const& report = runner.report();
  EXPECT_TRUE(report.passed()) << report.summary().toStdString();
  EXPECT_EQ(report.frame_time_samples, 5U);
  EXPECT_DOUBLE_EQ(report.frame_time_max_ms, 6.0);
  EXPECT_EQ(report.prewarm_frames, 1U);
  EXPECT_DOUBLE_EQ(report.prewarm_max_ms, 480.0);
  EXPECT_EQ(report.gpu_timed_frames, 5U);
}

TEST(ArenaScenarioRunnerTest, AFrameBudgetWithoutGpuTimingIsReportedAsMissing) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.duration_seconds = 3.0F;
  Arena::ArenaExpectation budget;
  budget.kind = Arena::ArenaExpectationKind::FrameBudget;
  budget.threshold = 9.99F;
  scenario.expectations = {budget};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  runner.update(Arena::k_arena_prewarm_seconds + 0.05F);
  for (int frame = 0; frame < 5; ++frame) {
    Arena::ArenaRenderedFrameTimings timings;
    timings.total_ms = 6.0;
    timings.visible_soldiers = 24U;
    timings.draw_calls = 12U;
    runner.observe_rendered_frame(timings);
  }
  runner.update(3.0F);

  auto const& report = runner.report();
  EXPECT_EQ(report.gpu_timed_frames, 0U);
  auto const& issues = report.issues;
  EXPECT_TRUE(std::any_of(issues.begin(), issues.end(), [](auto const& issue) {
    return issue.code == QStringLiteral("performance_gpu_timing_missing");
  }));
}

TEST(ArenaScenarioRunnerTest, FrameBudgetRejectsAnEmptyTroopRender) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  Arena::ArenaExpectation budget;
  budget.kind = Arena::ArenaExpectationKind::FrameBudget;
  budget.threshold = 9.99F;
  scenario.expectations = {budget};
  scenario.duration_seconds = 3.0F;
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  runner.update(Arena::k_arena_prewarm_seconds + 0.05F);
  runner.observe_rendered_frame(1.0);
  runner.update(3.0F);

  EXPECT_TRUE(contains_code(runner.report(),
                            QStringLiteral("performance_scene_rendered_no_creatures")));
}

} // namespace TestSupport::ArenaRunner
