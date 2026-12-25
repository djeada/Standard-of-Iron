#include "app/session/replay_coordinator.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QJsonArray>
#include <QJsonObject>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <utility>

#include "game/mission/difficulty_profile.h"
#include "game/save/replay_checkpoint.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"

namespace App::Session {

void ReplayCoordinator::set_match_record_path(QString path, bool record_view) {
  m_match_record_path = std::move(path);
  m_record_match_view = record_view;
}

auto ReplayCoordinator::supports_kind(const QString& kind) -> bool {
  return kind == QLatin1String("campaign-mission") ||
         kind == QLatin1String("mission-file") || kind == QLatin1String("skirmish");
}

auto ReplayCoordinator::begin_playback(const QString& path,
                                       const ReplayStarters& starters,
                                       std::optional<std::uint64_t> seek_tick)
    -> ReplayPlaybackResult {
  cancel_pending_playback();
  QString error;
  auto file = Game::Command::ReplayFile::load(path, &error);
  if (!file.has_value()) {
    return {ReplayPlaybackResult::Failure::LoadFailed, error};
  }
  const Game::Command::ReplayHeader header = file->header;
  if (!supports_kind(header.kind)) {
    return {ReplayPlaybackResult::Failure::UnknownKind, header.kind};
  }
  if (header.reference.isEmpty() || (seek_tick && *seek_tick > file->last_tick())) {
    return {ReplayPlaybackResult::Failure::LoadFailed,
            QCoreApplication::translate("ReplayCoordinator",
                                        "Invalid replay launch or seek position.")};
  }
  m_pending = std::move(file);
  m_pending_path = path;
  m_seek_tick = seek_tick;

  const QString difficulty = Game::Mission::normalize_difficulty_id(
      header.launch.value(QLatin1String("difficulty")).toString());
  if (header.kind == QLatin1String("campaign-mission")) {
    starters.campaign_mission(header.reference, difficulty);
  } else if (header.kind == QLatin1String("mission-file")) {
    starters.mission_file(header.reference, difficulty);
  } else {
    starters.skirmish(
        header.reference,
        header.launch.value(QLatin1String("player_configs")).toArray().toVariantList(),
        header.launch.value("economy_only").toBool());
  }
  return {};
}

void ReplayCoordinator::cancel_pending_playback() {
  m_pending.reset();
  m_pending_path.clear();
  m_seek_tick.reset();
}

void ReplayCoordinator::reset_match() {
  cancel_pending_playback();
  m_match_record_path.clear();
  m_playback_path.clear();
  m_follow_view = true;
  m_view.finish();
  m_view.clear();
}

auto ReplayCoordinator::arm_for_started_match(
    Game::Session::SessionContext* session,
    Game::Command::ReplayRecorder::CaptureCheckpoint capture,
    const QJsonObject& metadata) -> QString {
  if (session == nullptr || session->replay_player() != nullptr ||
      session->replay_recorder() != nullptr) {
    return {};
  }
  m_view.finish();
  m_view.clear();
  if (m_pending.has_value()) {
    auto file = std::move(*m_pending);
    m_pending.reset();
    m_playback_path = std::exchange(m_pending_path, {});
    if (!m_seek_tick) {
      m_follow_view = true;
    }
    qInfo() << "Replay: driving" << m_launch.kind << m_launch.reference << "from"
            << file.command_count() << "commands, last tick" << file.last_tick();
    if (file.recovered_tail) {
      qInfo() << "Replay: recovered through tick" << file.last_tick();
    }
    session->set_replay_player(
        std::make_unique<Game::Command::ReplayPlayer>(std::move(file)));
    if (m_view.load(ReplayViewTrack::sidecar_path(m_playback_path))) {
      qInfo() << "Replay: following the recorded view from"
              << ReplayViewTrack::sidecar_path(m_playback_path);
    }
    return {};
  }
  m_playback_path.clear();
  const QString match_path = std::exchange(m_match_record_path, {});
  const QString path = match_path.isEmpty() ? m_record_path : match_path;
  if (path.isEmpty()) {
    return {};
  }
  const bool record_view = match_path.isEmpty() || m_record_match_view;
  Game::Command::ReplayHeader header;
  header.kind = m_launch.kind;
  header.reference = m_launch.reference;
  header.launch = metadata;
  if (session->rules().economy_only()) {
    header.launch["economy_only"] = true;
  }
  header.launch["player_configs"] =
      QJsonArray::fromVariantList(m_launch.player_configs);
  header.launch["starting_gold"] = m_launch.starting_gold;
  header.launch["difficulty"] = m_launch.difficulty;
  header.launch["game_version"] = QCoreApplication::applicationVersion();
  header.launch["recorded_utc"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
  header.tick_seconds = session->clock().tick_seconds();
  header.rng_seed = session->rng_seed();
  auto recorder = std::make_unique<Game::Command::ReplayRecorder>();
  if (!capture) {
    capture = [session] {
      return Game::Save::capture_replay_checkpoint(*session);
    };
  }
  if (!recorder->begin(path, header, session->commands(), std::move(capture))) {
    return QCoreApplication::translate(
               "ReplayCoordinator",
               "Cannot write the replay to %1. Check available storage.")
        .arg(path);
  }
  qInfo() << "Replay: recording to" << path;
  session->set_replay_recorder(std::move(recorder));
  if (record_view && !m_view.begin_recording(ReplayViewTrack::sidecar_path(path))) {
    return QCoreApplication::translate(
        "ReplayCoordinator",
        "The match is recording. The camera track could not be saved.");
  }
  return {};
}

void ReplayCoordinator::set_following_view(bool following,
                                           Game::Session::SessionContext& session) {
  if (!m_view.loaded() || m_follow_view == following) {
    return;
  }
  m_follow_view = following;
  m_view.reset_application();
  session.selection().clear_selection();
}

void ReplayCoordinator::present_view(Game::Session::SessionContext* session,
                                     Render::GL::Camera* camera) {
  if (session == nullptr || camera == nullptr) {
    return;
  }
  const std::uint64_t tick = session->clock().tick();
  if (session->replay_player() != nullptr) {
    if (following_view()) {
      m_view.apply(tick, *camera, session->selection());
    }
    return;
  }
  if (m_view.recording() && session->replay_recorder() != nullptr) {
    m_view.record(tick, *camera, session->selection().get_selected_units());
  }
}

void ReplayCoordinator::finish_verification_if_done(
    Game::Session::SessionContext* session) {
  if (!m_verify_exit || session == nullptr) {
    return;
  }
  auto* player = session->replay_player();
  if (player == nullptr) {
    return;
  }
  const auto& file = player->file();
  if (const auto& divergence = player->divergence(); divergence.has_value()) {
    qCritical() << "SOI_REPLAY_VERIFY: FAIL - diverged at tick" << divergence->tick
                << "(recorded" << divergence->recorded << ", observed"
                << divergence->observed << ")";
    QCoreApplication::exit(12);
  } else if (!player->finished() || session->clock().tick() < file.last_tick()) {
    return;
  } else if (player->checked_count() != file.digest_count()) {
    qCritical() << "SOI_REPLAY_VERIFY: FAIL - missed recorded digests";
    QCoreApplication::exit(12);
  } else {
    qInfo() << "SOI_REPLAY_VERIFY: PASS -" << player->fed_count() << "commands,"
            << player->checked_count() << "digests matched";
    QCoreApplication::exit(0);
  }
  m_verify_exit = false;
}

} // namespace App::Session
