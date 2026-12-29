#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QString>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include <gtest/gtest.h>

#include "app/session/replay_coordinator.h"
#include "app/session/replay_library.h"
#include "game/command/command_queue.h"
#include "game/command/log_format.h"
#include "game/save/replay_checkpoint.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"

namespace {

using App::Session::ReplayCoordinator;
using App::Session::ReplayLaunch;
using App::Session::ReplayLibrary;
using App::Session::ReplayPlaybackResult;
using App::Session::ReplayStarters;

auto refresh_library(ReplayLibrary& library) -> bool {
  QEventLoop loop;
  QObject::connect(&library, &ReplayLibrary::scanning_changed, &loop, [&] {
    if (!library.scanning()) {
      loop.quit();
    }
  });
  QTimer::singleShot(5000, &loop, &QEventLoop::quit);
  library.refresh();
  loop.exec();
  return !library.scanning();
}

struct Calls {
  QString campaign_reference;
  QString mission_reference;
  QString skirmish_reference;
  QVariantList skirmish_configs;
  bool economy_only = false;
  QString difficulty;
  int total = 0;
};

auto recording_starters(Calls& calls) -> ReplayStarters {
  return {.campaign_mission =
              [&calls](const QString& reference, const QString& difficulty) {
                calls.campaign_reference = reference;
                calls.difficulty = difficulty;
                ++calls.total;
              },
          .mission_file =
              [&calls](const QString& reference, const QString& difficulty) {
                calls.mission_reference = reference;
                calls.difficulty = difficulty;
                ++calls.total;
              },
          .skirmish =
              [&calls](const QString& reference,
                       const QVariantList& configs,
                       bool economy_only) {
                calls.economy_only = economy_only;
                calls.skirmish_reference = reference;
                calls.skirmish_configs = configs;
                ++calls.total;
              }};
}

auto record_launch(const QString& path, const ReplayLaunch& launch) -> bool {
  Game::Session::SessionContext session;
  ReplayCoordinator coordinator;
  coordinator.set_record_path(path);
  coordinator.note_launch(launch);
  coordinator.arm_for_started_match(&session);
  auto* recorder = session.replay_recorder();
  if (recorder == nullptr) {
    return false;
  }
  recorder->finish();
  return true;
}

TEST(ReplayCoordinatorTest, EconomyOnlyIsRecordedEvenOnMapsWithScriptedOpposition) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("settlement.replay"));
  Game::Session::SessionContext session;
  session.set_match_mode(Game::Session::MatchMode::EconomyOnly);
  ReplayCoordinator coordinator;
  coordinator.set_record_path(path);
  coordinator.note_launch({.kind = QStringLiteral("skirmish"),
                           .reference = QStringLiteral("maps/forest.json")});
  ASSERT_TRUE(coordinator.arm_for_started_match(&session).isEmpty());
  ASSERT_NE(session.replay_recorder(), nullptr);
  session.replay_recorder()->finish();
  Calls calls;
  ASSERT_TRUE(coordinator.begin_playback(path, recording_starters(calls)).ok());
  EXPECT_TRUE(calls.economy_only);
}

TEST(ReplayCoordinatorTest, ArmingWithNothingRequestedLeavesTheSessionAlone) {
  Game::Session::SessionContext session;
  ReplayCoordinator coordinator;
  coordinator.arm_for_started_match(&session);
  EXPECT_EQ(session.replay_recorder(), nullptr);
  EXPECT_EQ(session.replay_player(), nullptr);
  coordinator.arm_for_started_match(nullptr);
}

TEST(ReplayCoordinatorTest, AnUnreadableReplayReportsALoadFailureAndStartsNothing) {
  ReplayCoordinator coordinator;
  Calls calls;
  const auto result = coordinator.begin_playback(
      QStringLiteral("/nonexistent/replay.soi"), recording_starters(calls));
  EXPECT_EQ(result.failure, ReplayPlaybackResult::Failure::LoadFailed);
  EXPECT_FALSE(result.ok());
  EXPECT_FALSE(result.detail.isEmpty());
  EXPECT_EQ(calls.total, 0);
}

TEST(ReplayCoordinatorTest, ARecordedSkirmishIsReplayedThroughItsOwnStarter) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("skirmish.replay"));
  QVariantMap config;
  config["player_id"] = 2;
  ASSERT_TRUE(record_launch(path,
                            {.kind = QStringLiteral("skirmish"),
                             .reference = QStringLiteral("maps/arena.json"),
                             .player_configs = {config},
                             .difficulty = QStringLiteral("hard")}));

  ReplayCoordinator coordinator;
  Calls calls;
  const auto result = coordinator.begin_playback(path, recording_starters(calls));
  ASSERT_TRUE(result.ok());
  EXPECT_EQ(calls.total, 1);
  EXPECT_EQ(calls.skirmish_reference, QStringLiteral("maps/arena.json"));
  EXPECT_FALSE(calls.economy_only);
  ASSERT_EQ(calls.skirmish_configs.size(), 1);
  EXPECT_EQ(calls.skirmish_configs.front().toMap().value("player_id").toInt(), 2);

  Game::Session::SessionContext session;
  coordinator.arm_for_started_match(&session);
  EXPECT_NE(session.replay_player(), nullptr) << "the pending replay drives the match";
  EXPECT_EQ(session.replay_recorder(), nullptr);

  Game::Session::SessionContext next_match;
  coordinator.arm_for_started_match(&next_match);
  EXPECT_EQ(next_match.replay_player(), nullptr) << "a replay drives one match only";
}

TEST(ReplayCoordinatorTest, CampaignReplaysCarryTheirDifficultyToTheStarter) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("campaign.replay"));
  ASSERT_TRUE(record_launch(path,
                            {.kind = QStringLiteral("campaign-mission"),
                             .reference = QStringLiteral("campaign/first.json"),
                             .player_configs = {},
                             .difficulty = QStringLiteral("hard")}));

  ReplayCoordinator coordinator;
  Calls calls;
  ASSERT_TRUE(coordinator.begin_playback(path, recording_starters(calls)).ok());
  EXPECT_EQ(calls.campaign_reference, QStringLiteral("campaign/first.json"));
  EXPECT_EQ(calls.total, 1);
  EXPECT_FALSE(calls.difficulty.isEmpty());
}

TEST(ReplayCoordinatorTest, AnUnknownLaunchKindIsRefusedAndForgotten) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("odd.replay"));
  ASSERT_TRUE(record_launch(path,
                            {.kind = QStringLiteral("hologram"),
                             .reference = QStringLiteral("x"),
                             .player_configs = {},
                             .difficulty = QString()}));

  ReplayCoordinator coordinator;
  Calls calls;
  const auto result = coordinator.begin_playback(path, recording_starters(calls));
  EXPECT_EQ(result.failure, ReplayPlaybackResult::Failure::UnknownKind);
  EXPECT_EQ(result.detail, QStringLiteral("hologram"));
  EXPECT_EQ(calls.total, 0);

  Game::Session::SessionContext session;
  coordinator.arm_for_started_match(&session);
  EXPECT_EQ(session.replay_player(), nullptr);
}

TEST(ReplayCoordinatorTest, RecordingIsArmedFromTheNoteLaunchAndPath) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  Game::Session::SessionContext session;
  ReplayCoordinator coordinator;
  coordinator.set_record_path(dir.filePath(QStringLiteral("rec.replay")));
  coordinator.note_launch({.kind = QStringLiteral("skirmish"),
                           .reference = QStringLiteral("m.json"),
                           .player_configs = {},
                           .difficulty = QString()});
  coordinator.arm_for_started_match(&session);
  ASSERT_NE(session.replay_recorder(), nullptr);
  EXPECT_TRUE(session.replay_recorder()->recording());
  EXPECT_EQ(session.replay_player(), nullptr);
}

TEST(ReplayLibraryTest, RecordedMatchCanBeFoundAndWatchedRepeatedlyWithoutASidecar) {
  using Game::Command::Source;
  using Game::Session::SessionContext;
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  ReplayLibrary library(directory.filePath("replays"));
  ReplayCoordinator coordinator;
  SessionContext match;
  const auto path = library.new_recording_path();
  ASSERT_FALSE(path.isEmpty());
  coordinator.note_launch(
      {.kind = QStringLiteral("skirmish"), .reference = QStringLiteral("arena.json")});
  coordinator.set_match_record_path(path, false);
  ASSERT_TRUE(coordinator
                  .arm_for_started_match(
                      &match, {}, {{"title", "Arena"}, {"faction", "Romans"}})
                  .isEmpty());
  ASSERT_NE(match.replay_recorder(), nullptr);
  ASSERT_TRUE(match.commands().submit(Source::AI, 2, Game::Command::Stop{}));
  match.submit_clock_change({.speed = 2.0});
  ASSERT_EQ(match.advance(0.25, 30, SessionContext::OverloadPolicy::DiscardBacklog),
            30);
  const auto recorded = Game::Session::subsystem_digests(match);
  match.reset();
  coordinator.reset_match();

  ASSERT_TRUE(refresh_library(library));
  ASSERT_EQ(library.entries().size(), 1);
  const auto entry = library.entries().front().toMap();
  EXPECT_EQ(entry.value("path").toString(), path);
  EXPECT_EQ(entry.value("title").toString(), "Arena");
  EXPECT_EQ(entry.value("faction").toString(), "Romans");
  EXPECT_EQ(entry.value("ticks").toULongLong(), 30U);
  EXPECT_EQ(entry.value("build").toString(), Game::Command::simulation_build_id());
  EXPECT_TRUE(entry.value("error").toString().isEmpty());
  EXPECT_FALSE(entry.value("has_view").toBool());
  EXPECT_FALSE(entry.value("recovered").toBool());

  for (int attempt = 0; attempt < 2; ++attempt) {
    Calls calls;
    ASSERT_TRUE(
        coordinator
            .begin_playback(entry.value("path").toString(), recording_starters(calls))
            .ok());
    ASSERT_EQ(calls.skirmish_reference, "arena.json");
    ASSERT_TRUE(coordinator.arm_for_started_match(&match).isEmpty());
    auto* player = match.replay_player();
    ASSERT_NE(player, nullptr);
    EXPECT_FALSE(coordinator.has_view());
    EXPECT_FALSE(coordinator.following_view());
    EXPECT_EQ(match.replay_recorder(), nullptr);
    EXPECT_FALSE(
        match.commands().submit(Source::LocalPlayer, 1, Game::Command::Stop{}));
    EXPECT_FALSE(match.commands().submit(Source::AI, 2, Game::Command::Stop{}));
    EXPECT_EQ(match.advance(
                  0.25, 30, SessionContext::OverloadPolicy::KeepBacklog, {}, 0.0, 0.5),
              0);
    EXPECT_EQ(match.advance(
                  0.25, 30, SessionContext::OverloadPolicy::KeepBacklog, {}, 1.0, 0.5),
              7);
    EXPECT_DOUBLE_EQ(match.clock().time_scale(), 2.0);
    EXPECT_EQ(match.advance_from_log(30), 23);
    EXPECT_TRUE(player->finished());
    EXPECT_FALSE(player->divergence());
    EXPECT_EQ(player->checked_count(), 1U);
    EXPECT_EQ(Game::Session::subsystem_digests(match).root, recorded.root);
    match.reset();
    coordinator.reset_match();
    EXPECT_FALSE(match.log_follower());
  }
}

TEST(ReplayLibraryTest, ImportAndExportCopyTheReplayAndItsViewTrack) {
  using App::Session::ReplayViewTrack;
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const auto source = directory.filePath("source.soireplay");
  ASSERT_TRUE(record_launch(
      source,
      {.kind = QStringLiteral("skirmish"), .reference = QStringLiteral("arena.json")}));
  ASSERT_TRUE(QFileInfo::exists(ReplayViewTrack::sidecar_path(source)));
  ReplayLibrary library(directory.filePath("replays"));
  ASSERT_TRUE(library.import_replay(QUrl::fromLocalFile(source)).isEmpty());
  ASSERT_TRUE(refresh_library(library));
  ASSERT_EQ(library.entries().size(), 1);
  const auto copy = library.entries().front().toMap().value("path").toString();
  EXPECT_NE(copy, source);
  EXPECT_TRUE(library.contains(copy));
  EXPECT_FALSE(library.contains(source));
  const auto destination = directory.filePath("export.soireplay");
  EXPECT_TRUE(library.export_replay(copy, QUrl::fromLocalFile(destination)).isEmpty());
  EXPECT_FALSE(library.export_replay(copy, QUrl::fromLocalFile(destination)).isEmpty());
  EXPECT_FALSE(library.remove_replay(source).isEmpty());
  EXPECT_TRUE(library.remove_replay(copy).isEmpty());
  EXPECT_FALSE(QFileInfo::exists(copy));
  EXPECT_FALSE(QFileInfo::exists(ReplayViewTrack::sidecar_path(copy)));
  EXPECT_TRUE(QFileInfo::exists(source));
  EXPECT_TRUE(QFileInfo::exists(ReplayViewTrack::sidecar_path(source)));
  EXPECT_TRUE(QFileInfo::exists(destination));
  EXPECT_TRUE(QFileInfo::exists(ReplayViewTrack::sidecar_path(destination)));
}

TEST(ReplayLibraryTest, IncompatibleAndCorruptRecordingsCanBeBrowsedButCannotLaunch) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  ReplayLibrary library(directory.filePath("replays"));
  const auto incompatible = library.new_recording_path();
  const auto corrupt = library.new_recording_path();
  Game::Session::SessionContext match;
  Game::Command::ReplayHeader header;
  header.kind = QStringLiteral("skirmish");
  header.reference = QStringLiteral("arena.json");
  header.build_id = QStringLiteral("original-build");
  ++header.format_version;
  {
    Game::Command::ReplayRecorder recorder;
    ASSERT_TRUE(recorder.begin(incompatible, header, match.commands()));
  }
  {
    QFile file(corrupt);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    ASSERT_GT(file.write("invalid replay"), 0);
  }
  ASSERT_TRUE(refresh_library(library));
  ASSERT_EQ(library.entries().size(), 2);
  for (const auto& value : library.entries()) {
    const auto entry = value.toMap();
    EXPECT_FALSE(entry.value("error").toString().isEmpty());
    if (entry.value("path").toString() == incompatible) {
      EXPECT_EQ(entry.value("format").toInt(), header.format_version);
      EXPECT_EQ(entry.value("build").toString(), header.build_id);
    }
    ReplayCoordinator coordinator;
    Calls calls;
    EXPECT_FALSE(
        coordinator
            .begin_playback(entry.value("path").toString(), recording_starters(calls))
            .ok());
    EXPECT_EQ(calls.total, 0);
    EXPECT_FALSE(coordinator.playback_pending());
  }
}

TEST(ReplayCoordinatorTest,
     SeekRestoresTheNearestCheckpointAndRunsTheSameTickCallback) {
  using Game::Session::SessionContext;
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const auto path = directory.filePath("match.soireplay");
  SessionContext match;
  int live_ticks = 0;
  Game::Command::ReplayHeader header;
  header.kind = QStringLiteral("skirmish");
  header.reference = QStringLiteral("arena.json");
  header.checkpoint_interval = 2;
  header.digest_interval = 1;
  auto recorder = std::make_unique<Game::Command::ReplayRecorder>();
  ASSERT_TRUE(recorder->begin(path, header, match.commands(), [&] {
    return Game::Save::capture_replay_checkpoint(match, {{"app_ticks", live_ticks}});
  }));
  match.set_replay_recorder(std::move(recorder));
  ASSERT_EQ(match.advance(0.091,
                          5,
                          SessionContext::OverloadPolicy::DiscardBacklog,
                          [&](float) {
                            ++live_ticks;
                            match.step();
                          }),
            5);
  const auto recorded = Game::Session::subsystem_digests(match);
  match.reset();

  ReplayCoordinator coordinator;
  Calls calls;
  ASSERT_TRUE(coordinator.begin_playback(path, recording_starters(calls), 5).ok());
  ASSERT_TRUE(coordinator.arm_for_started_match(&match).isEmpty());
  int replay_ticks = 0;
  const auto checkpoint = Game::Save::seek_replay(
      match,
      5,
      [&](float) {
        ++replay_ticks;
        match.step();
      },
      [&](const QJsonObject& runtime) {
        replay_ticks = runtime.value("app_ticks").toInt();
      });
  ASSERT_TRUE(checkpoint);
  EXPECT_EQ(*checkpoint, 4U);
  EXPECT_EQ(replay_ticks, live_ticks);
  EXPECT_EQ(Game::Session::subsystem_digests(match).root, recorded.root);
}

} // namespace

TEST(ReplayCoordinatorTest, RecordsBothEarlyAssaultChoicesOnTheMissionClock) {
  using namespace Game::Command;
  for (bool endless : {false, true}) {
    ClockChange change;
    change.start_assault_endless = endless;
    const LogEntry entry{329, 1, 0, Source::LocalPlayer, change};
    const auto restored = log_entry_from_json(to_json(entry));
    ASSERT_TRUE(restored);
    EXPECT_EQ(restored->tick, 329U);
    const auto* clock = std::get_if<ClockChange>(&restored->payload);
    ASSERT_NE(clock, nullptr);
    ASSERT_TRUE(clock->start_assault_endless.has_value());
    EXPECT_EQ(*clock->start_assault_endless, endless);
  }
}
