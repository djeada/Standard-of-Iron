

#include <QTemporaryDir>

#include <gtest/gtest.h>
#include <limits>
#include <thread>

#include "render/profiling/benchmark_trace.h"
#include "render/profiling/frame_pacing.h"
#include "render/profiling/frame_profile.h"
#include "render/profiling/frame_swap_clock.h"
#include "render/profiling/presentation_cycle.h"

using Render::Profiling::format_overlay;
using Render::Profiling::FrameProfile;
using Render::Profiling::Phase;
using Render::Profiling::PhaseScope;

TEST(FrameProfileTest, ResetZeroes) {
  FrameProfile p;
  p.enabled = true;
  p.add_phase_us(Phase::Sort, 123);
  p.draw_calls = 10;
  p.triangles = 5000;
  p.reset();
  EXPECT_EQ(p.total_us(), 0U);
  EXPECT_EQ(p.draw_calls, 0U);
  EXPECT_EQ(p.triangles, 0U);
}

TEST(FrameProfileTest, DisabledProfileIgnoresWrites) {
  FrameProfile p;
  p.enabled = false;
  p.add_phase_us(Phase::Sort, 999);
  EXPECT_EQ(p.total_us(), 0U);
}

TEST(FrameProfileTest, PhaseScopeRecordsElapsed) {
  FrameProfile p;
  p.enabled = true;
  {
    PhaseScope const scope(&p, Phase::Submit);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  auto const us = p.phase_us[static_cast<std::size_t>(Phase::Submit)];
  EXPECT_GE(us, 1000U);
  EXPECT_LT(us, 100000U);
}

TEST(FrameProfileTest, PhaseScopeSkipsWhenDisabled) {
  FrameProfile p;
  p.enabled = false;
  {
    PhaseScope const scope(&p, Phase::Sort);
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  EXPECT_EQ(p.total_us(), 0U);
}

TEST(FrameProfileTest, TotalSumsAllPhases) {
  FrameProfile p;
  p.enabled = true;
  p.add_phase_us(Phase::Collection, 100);
  p.add_phase_us(Phase::Sort, 200);
  p.add_phase_us(Phase::Playback, 300);
  EXPECT_EQ(p.total_us(), 600U);
}

TEST(FrameProfileTest, FormatOverlayIncludesAllPhases) {
  FrameProfile p;
  p.enabled = true;
  p.frame_index = 42;
  p.add_phase_us(Phase::Collection, 1000);
  p.add_phase_us(Phase::Sort, 500);
  p.add_phase_us(Phase::Playback, 2500);
  p.combat_state_update_us = 250;
  p.animation_input_sampling_us = 500;
  p.humanoid_preparation_us = 750;
  p.bpat_playback_us = 1000;
  p.render_asset_cache_lookup_us = 125;
  p.soldier_layout_generation_us = 375;
  p.visible_soldiers = 64;
  p.render_asset_cache_hits = 120;
  p.render_asset_cache_misses = 8;
  p.draw_calls = 123;
  p.triangles = 4567;
  p.instances = 890;
  p.budget_headroom_ms = 5.5;
  p.finish_frame_sample();

  std::string const s = format_overlay(p);
  EXPECT_NE(s.find("frame #42"), std::string::npos);
  EXPECT_NE(s.find("collect"), std::string::npos);
  EXPECT_NE(s.find("sort"), std::string::npos);
  EXPECT_NE(s.find("play"), std::string::npos);
  EXPECT_NE(s.find("draws=123"), std::string::npos);
  EXPECT_NE(s.find("tris=4567"), std::string::npos);
  EXPECT_NE(s.find("inst=890"), std::string::npos);
  EXPECT_NE(s.find("avg/p50/p95/p99"), std::string::npos);
  EXPECT_NE(s.find("soldiers=64"), std::string::npos);
  EXPECT_NE(s.find("cache h/m=120/8"), std::string::npos);
  EXPECT_NE(s.find("combat"), std::string::npos);
}

TEST(FrameProfileTest, FormatOverlayHandlesZeroTotal) {
  FrameProfile const p;
  std::string const s = format_overlay(p);
  EXPECT_NE(s.find("frame #0"), std::string::npos);
  EXPECT_NE(s.find("total"), std::string::npos);
  EXPECT_NE(s.find("draws="), std::string::npos);
}

TEST(FrameProfileTest, GlobalProfileIsSingleton) {
  auto& a = Render::Profiling::global_profile();
  auto& b = Render::Profiling::global_profile();
  EXPECT_EQ(&a, &b);
  bool const was_enabled = a.enabled;
  a.enabled = true;
  a.reset();
  a.add_phase_us(Phase::Sort, 10);
  EXPECT_EQ(b.phase_us[static_cast<std::size_t>(Phase::Sort)], 10U);
  a.reset();
  a.enabled = was_enabled;
}

TEST(FrameProfileTest, ProfilingIsOffUntilSomethingAsksForIt) {
  FrameProfile const p;
  EXPECT_FALSE(p.enabled);
}

TEST(FrameProfileTest, FinishFrameSampleComputesRollingAverageAndPercentiles) {
  FrameProfile p;
  p.enabled = true;
  p.add_phase_us(Phase::Collection, 1000);
  p.finish_frame_sample();
  p.reset();
  p.add_phase_us(Phase::Collection, 3000);
  p.finish_frame_sample();
  p.reset();
  p.add_phase_us(Phase::Collection, 5000);
  p.finish_frame_sample();

  EXPECT_NEAR(p.average_frame_ms, 3.0, 0.01);
  EXPECT_NEAR(p.p50_frame_ms, 3.0, 0.01);
  EXPECT_NEAR(p.p95_frame_ms, 5.0, 0.01);
  EXPECT_NEAR(p.p99_frame_ms, 5.0, 0.01);
}

TEST(FrameProfileTest, RollingStatsDescribeTheRecentWindowOnly) {
  FrameProfile p;
  p.enabled = true;

  p.add_phase_us(Phase::Collection, 100000);
  p.finish_frame_sample();
  for (int frame = 0; frame < 200; ++frame) {
    p.reset();
    p.add_phase_us(Phase::Collection, 1000);
    p.finish_frame_sample();
  }

  EXPECT_NEAR(p.average_frame_ms, 1.0, 0.01);
  EXPECT_NEAR(p.p99_frame_ms, 1.0, 0.01);
}

TEST(FrameProfileTest, PhaseNameMatchesEnum) {
  EXPECT_STREQ(Render::Profiling::phase_name(Phase::Collection), "collect");
  EXPECT_STREQ(Render::Profiling::phase_name(Phase::Playback), "play");
  EXPECT_STREQ(Render::Profiling::phase_name(Phase::Present), "present");
  EXPECT_STREQ(Render::Profiling::phase_name(Phase::Simulation), "sim");
  EXPECT_STREQ(Render::Profiling::phase_name(Phase::Snapshot), "snapshot");
  EXPECT_STREQ(Render::Profiling::phase_name(Phase::Shadow), "shadow");
}

TEST(FrameProfileTest, NestedScopesDoNotDoubleCount) {
  FrameProfile p;
  p.enabled = true;
  {
    PhaseScope const outer(&p, Phase::Playback);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    PhaseScope const inner(&p, Phase::Shadow);
    std::this_thread::sleep_for(std::chrono::milliseconds(4));
  }
  auto const play_us = p.phase_us[static_cast<std::size_t>(Phase::Playback)];
  auto const shadow_us = p.phase_us[static_cast<std::size_t>(Phase::Shadow)];
  EXPECT_GE(shadow_us, 3000U);
  EXPECT_GE(play_us, 1000U);
  EXPECT_LT(play_us, shadow_us);
  EXPECT_EQ(p.total_us(), play_us + shadow_us);
}

TEST(FrameProfileTest, BeginFrameResetsAndAdvancesIndex) {
  FrameProfile p;
  p.enabled = true;
  p.add_phase_us(Phase::Sort, 500);
  p.begin_frame();
  EXPECT_TRUE(p.frame_open);
  EXPECT_EQ(p.frame_index, 1U);
  EXPECT_EQ(p.total_us(), 0U);
  p.add_phase_us(Phase::Sort, 700);
  p.end_frame();
  EXPECT_FALSE(p.frame_open);
  EXPECT_EQ(p.phase_us[static_cast<std::size_t>(Phase::Sort)], 700U);
}

TEST(FrameProfileTest, SimulationPhaseSurvivesARendererOpenedFrame) {
  FrameProfile p;
  p.enabled = true;
  p.begin_frame();
  p.add_phase_us(Phase::Simulation, 4000);
  if (!p.frame_open) {
    p.begin_frame();
  }
  p.add_phase_us(Phase::Collection, 1000);
  EXPECT_EQ(p.phase_us[static_cast<std::size_t>(Phase::Simulation)], 4000U);
  EXPECT_EQ(p.total_us(), 5000U);
}

TEST(FramePacingTest, SmoothSixtyHzPasses) {
  Render::Profiling::FramePacing pacing;
  for (int i = 0; i < 1800; ++i) {
    pacing.observe({16.67, 8, 8, 1024, {}});
  }
  EXPECT_TRUE(pacing.report("high")["passed"].toBool());
}

TEST(FramePacingTest, ConsecutiveHitchesIncludeTrailingClusterAndEvidence) {
  Render::Profiling::FramePacing pacing;
  for (int i = 0; i < 1800; ++i) {
    pacing.observe({16.67, 8, 8, 0, {}});
  }
  Render::Profiling::PacingSample hitch{45, 40, 8, 0, {}};
  hitch.phase_us[static_cast<std::size_t>(Phase::Submit)] = 35000;
  pacing.observe(hitch);
  pacing.observe(hitch);
  const auto report = pacing.report("high");
  EXPECT_FALSE(report["passed"].toBool());
  EXPECT_EQ(report["hitch_frames"].toInt(), 2);
  const auto clusters = report["clusters"].toArray();
  ASSERT_EQ(clusters.size(), 1);
  EXPECT_EQ(clusters[0].toObject()["frames"].toInt(), 2);
  EXPECT_EQ(clusters[0]
                .toObject()["worst_frame_evidence"]
                .toObject()["largest_cpu_phase"]
                .toString(),
            "submit");
}

TEST(FramePacingTest, MissingMeasurementsAndInvalidValuesFailClosed) {
  Render::Profiling::FramePacing pacing;
  EXPECT_FALSE(pacing.report("high")["passed"].toBool());
  for (int i = 0; i < 1800; ++i) {
    pacing.observe({16.67, 8, 0, 0, {}});
  }
  EXPECT_FALSE(pacing.report("high")["passed"].toBool());
  pacing.reset();
  for (int i = 0; i < 1800; ++i) {
    pacing.observe({16.67, 8, 8, 0, {}});
  }
  EXPECT_FALSE(pacing.report("unknown")["passed"].toBool());
  pacing.observe({std::numeric_limits<double>::quiet_NaN(), 8, 8, 0, {}});
  EXPECT_FALSE(pacing.report("high")["passed"].toBool());
}

TEST(FramePacingTest, UploadBudgetsDependOnPresetAndResetClearsHitches) {
  Render::Profiling::FramePacing pacing;
  for (int i = 0; i < 1800; ++i) {
    pacing.observe({16.67, 8, 8, 3 * 1024 * 1024, {}});
  }
  EXPECT_FALSE(pacing.report("low")["passed"].toBool());
  EXPECT_TRUE(pacing.report("medium")["passed"].toBool());
  pacing.observe({100, 90, 8, 0, {}});
  EXPECT_FALSE(pacing.report("medium")["passed"].toBool());
  pacing.reset();
  EXPECT_EQ(pacing.report("medium")["hitch_frames"].toInt(), 0);
}

TEST(FramePacingTest, PresentationInputCycleRepeatsAndDoesNotDependOnFrameCount) {
  using Render::Profiling::presentation_cycle_position;
  const auto start = presentation_cycle_position(0);
  const auto end = presentation_cycle_position(20);
  EXPECT_NEAR(start.x, end.x, 1e-9);
  EXPECT_NEAR(start.z, end.z, 1e-9);
  EXPECT_NEAR(start.zoom, end.zoom, 1e-9);
  const auto first = presentation_cycle_position(7.25);
  const auto repeat = presentation_cycle_position(27.25);
  EXPECT_NEAR(first.x, repeat.x, 1e-9);
  EXPECT_NEAR(first.z, repeat.z, 1e-9);
  EXPECT_NEAR(first.zoom, repeat.zoom, 1e-9);
}

TEST(FramePacingTest, AssetWorkFailsEvenWhenFrameTimeIsWithinBudget) {
  Render::Profiling::FramePacing pacing;
  for (int i = 0; i < 1800; ++i) {
    pacing.observe({16.67, 8, 8, 0, {}});
  }
  Render::Profiling::PacingSample sample{16.67, 8, 8, 0, {}};
  sample.asset_work = 1;
  pacing.observe(sample);
  const auto report = pacing.report("high");
  EXPECT_FALSE(report["passed"].toBool());
  EXPECT_DOUBLE_EQ(report["checks"]
                       .toObject()["post_playable_asset_work"]
                       .toObject()["measured"]
                       .toDouble(),
                   1);
}

TEST(FramePacingTest, OneGpuSampleCannotCertifyAnOtherwiseUntimedRun) {
  Render::Profiling::FramePacing pacing;
  for (int i = 0; i < 1800; ++i) {
    pacing.observe({16.67, 8, 0, 0, {}});
  }
  pacing.observe({16.67, 8, 8, 0, {}});
  const auto report = pacing.report("high");
  EXPECT_FALSE(report["passed"].toBool());
  EXPECT_FALSE(report["checks"]
                   .toObject()["missing_gpu_sample_fraction"]
                   .toObject()["passed"]
                   .toBool());
}

TEST(FramePacingTest, SwapClockKeepsSkippedFrameTimeAndRejectsMissingSwaps) {
  Render::Profiling::FrameSwapClock clock;
  std::int64_t previous = 0;
  EXPECT_DOUBLE_EQ(clock.interval_ms(previous), 0);
  clock.observe(1000000000);
  EXPECT_DOUBLE_EQ(clock.interval_ms(previous), 0);
  clock.observe(1016000000);
  EXPECT_DOUBLE_EQ(clock.interval_ms(previous), 16);
  EXPECT_DOUBLE_EQ(clock.interval_ms(previous), 0);
  clock.observe(1032000000);
  clock.observe(1048000000);
  EXPECT_DOUBLE_EQ(clock.interval_ms(previous), 32);
}

TEST(FramePacingTest, RenderStartFallbackCannotCertifyPresentationTiming) {
  Render::Profiling::FramePacing pacing;
  for (int i = 0; i < 1800; ++i) {
    pacing.observe({16.67, 8, 8, 0, {}});
  }
  Render::Profiling::PacingSample sample{16.67, 8, 8, 0, {}};
  sample.presentation_timed = false;
  pacing.observe(sample);
  EXPECT_FALSE(pacing.report("high")["passed"].toBool());
}

TEST(FramePacingTest, WindowsDistinguishFirstUseWorkFromRecurringWork) {
  Render::Profiling::FramePacing pacing;
  for (int i = 0; i < 2000; ++i) {
    Render::Profiling::PacingSample sample{10, 5, 5, 0, {}};
    sample.asset_work = i == 0 ? 3 : (i == 1000 ? 1 : 0);
    pacing.observe(sample);
  }
  const auto windows = pacing.report("high")["ten_second_windows"].toArray();
  ASSERT_EQ(windows.size(), 2);
  EXPECT_EQ(windows[0].toObject()["asset_work"].toInt(), 3);
  EXPECT_EQ(windows[1].toObject()["asset_work"].toInt(), 1);
}

TEST(FramePacingTest, EveryHitchFrameIsAttributedToItsOwnSubsystem) {
  Render::Profiling::FramePacing pacing;
  Render::Profiling::PacingSample submit{40, 30, 8, 0, {}};
  submit.phase_us[static_cast<std::size_t>(Phase::Submit)] = 30000;
  Render::Profiling::PacingSample wait{60, 5, 8, 0, {}};
  wait.phase_us[static_cast<std::size_t>(Phase::PresentationLockWait)] = 50000;
  Render::Profiling::PacingSample blank{45, 5, 8, 0, {}};
  pacing.observe(submit);
  pacing.observe({16.67, 8, 8, 0, {}});
  pacing.observe(wait);
  pacing.observe({16.67, 8, 8, 0, {}});
  pacing.observe(submit);
  pacing.observe({16.67, 8, 8, 0, {}});
  pacing.observe(blank);
  const auto attribution = pacing.report("high")["hitch_attribution"].toObject();
  EXPECT_EQ(attribution["submit"].toObject()["hitch_frames"].toInt(), 2);
  EXPECT_DOUBLE_EQ(attribution["submit"].toObject()["worst_ms"].toDouble(), 40);
  EXPECT_EQ(attribution["presentation_lock_wait"].toObject()["hitch_frames"].toInt(),
            1);
  EXPECT_EQ(attribution["unattributed"].toObject()["hitch_frames"].toInt(), 1);
}

TEST(FramePacingTest, PresentationWaitIsAttributedSeparatelyFromCpuWork) {
  Render::Profiling::FramePacing pacing;
  Render::Profiling::PacingSample hitch{270, 7, 8, 0, {}};
  hitch.phase_us[static_cast<std::size_t>(Phase::Frame)] = 1000;
  hitch.phase_us[static_cast<std::size_t>(Phase::PresentationLockWait)] = 249000;
  hitch.render_elapsed_ms = 265;
  pacing.observe(hitch);
  const auto evidence = pacing.report("high")["clusters"]
                            .toArray()[0]
                            .toObject()["worst_frame_evidence"]
                            .toObject();
  EXPECT_EQ(evidence["largest_cpu_phase"].toString(), "presentation_lock_wait");
  EXPECT_DOUBLE_EQ(evidence["cpu_ms"].toDouble(), 7);
  EXPECT_DOUBLE_EQ(evidence["phase_ms"].toObject()["presentation_lock_wait"].toDouble(),
                   249);
}

TEST(FrameProfileTest, TwoRenderersHaveIndependentFrameProfiles) {
  auto& gameplay = Render::Profiling::global_profile();
  gameplay.draw_calls = 1234U;

  {
    Render::Profiling::FrameProfile portrait;
    const Render::Profiling::ScopedFrameProfileRedirect redirect(portrait);
    EXPECT_EQ(&Render::Profiling::global_profile(), &portrait);
    Render::Profiling::global_profile().draw_calls = 7U;
  }

  EXPECT_EQ(&Render::Profiling::global_profile(), &gameplay);
  EXPECT_EQ(gameplay.draw_calls, 1234U)
      << "the portrait renderer's frame overwrote the gameplay frame's stats";
  gameplay.draw_calls = 0U;
}

TEST(BenchmarkTraceTest, JoinsDelayedQueriesWithoutFillingMissingFrames) {
  using namespace std::chrono;
  Render::Profiling::BenchmarkTrace trace;
  FrameProfile p;
  const auto origin = steady_clock::time_point(seconds(2));
  p.gpu_submission_frame = 10;
  p.gpu_sample_frame = 7; // Loading, outside this trace.
  trace.observe(origin, 0, {}, p, 0);
  p.reset();
  p.gpu_submission_frame = 11;
  p.simulation_tick = 19;
  p.humanoid_preparation_us = 87;
  Engine::Core::Timing::commander_camera().add(34);
  trace.observe(origin + milliseconds(16), 2015000000, {}, p, 1);
  p.reset();
  p.gpu_submission_frame = 12;
  p.rpg_view = true;
  trace.observe(origin + milliseconds(32), 2015000000, {}, p, 2);
  p.reset();
  p.gpu_submission_frame = 13;
  p.gpu_sample_frame = 10;
  p.gpu_shadow_ms = 1.5;
  p.gpu_color_ms = 6;
  p.gpu_post_ms = 0.25;
  trace.observe(origin + milliseconds(48), 2047000000, {}, p, 3);

  const auto& rows = trace.rows();
  ASSERT_EQ(rows.size(), 4U);
  EXPECT_EQ(rows[0].swap_ns, 2015000000);
  EXPECT_TRUE(rows[0].gpu_timed);
  EXPECT_DOUBLE_EQ(rows[0].shadow_ms, 1.5);
  EXPECT_DOUBLE_EQ(rows[0].color_ms, 6);
  EXPECT_DOUBLE_EQ(rows[0].post_ms, 0.25);
  EXPECT_FALSE(rows[1].gpu_timed);
  EXPECT_EQ(rows[1].swap_ns, 0);
  EXPECT_TRUE(rows[2].rpg);
  EXPECT_FALSE(rows[3].rpg);
  EXPECT_FALSE(rows[3].gpu_timed);
  EXPECT_EQ(rows[3].swap_ns, 0);

  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  QFile file(directory.filePath("frames.csv"));
  ASSERT_TRUE(trace.write(file.fileName()));
  ASSERT_TRUE(file.open(QIODevice::ReadOnly));
  const auto columns = file.readLine().trimmed().split(',');
  auto first = file.readLine().trimmed().split(',');
  auto missing = file.readLine().trimmed().split(',');
  ASSERT_EQ(first.size(), columns.size());
  ASSERT_EQ(missing.size(), columns.size());
  const auto post = columns.indexOf("gpu_post_ms");
  ASSERT_GE(post, 0);
  EXPECT_DOUBLE_EQ(first[post].toDouble(), 0.25);
  EXPECT_TRUE(missing[post].isEmpty());
  const auto tick = columns.indexOf("simulation_tick");
  const auto prepare = columns.indexOf("humanoid_preparation_us");
  const auto camera = columns.indexOf("camera_us");
  ASSERT_GE(tick, 0);
  ASSERT_GE(prepare, 0);
  ASSERT_GE(camera, 0);
  EXPECT_EQ(missing[tick].toInt(), 19);
  EXPECT_EQ(missing[prepare].toInt(), 87);
  EXPECT_TRUE(first[camera].isEmpty());
  EXPECT_EQ(missing[camera].toInt(), 34);
  Engine::Core::Timing::commander_camera().reset();
  trace.reset();
  EXPECT_TRUE(trace.rows().empty());
}
