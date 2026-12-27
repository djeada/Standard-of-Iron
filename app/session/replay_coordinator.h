#pragma once

#include <QString>
#include <QVariantList>

#include <functional>
#include <optional>

#include "app/session/replay_view_track.h"
#include "game/command/replay.h"

namespace Game::Session {
class SessionContext;
}

namespace Render::GL {
class Camera;
}

namespace App::Session {

struct ReplayLaunch {
  QString kind;
  QString reference;
  QVariantList player_configs;
  int starting_gold = -1;
  QString difficulty;
  bool record_match = false;
  bool record_view = false;
};

struct ReplayStarters {
  std::function<void(const QString& reference, const QString& difficulty)>
      campaign_mission;
  std::function<void(const QString& reference, const QString& difficulty)> mission_file;
  std::function<void(
      const QString& reference, const QVariantList& player_configs, bool economy_only)>
      skirmish;
};

struct ReplayPlaybackResult {
  enum class Failure {
    None,
    LoadFailed,
    UnknownKind
  };
  Failure failure = Failure::None;
  QString detail;

  [[nodiscard]] auto ok() const -> bool { return failure == Failure::None; }
};

class ReplayCoordinator {
public:
  void set_record_path(const QString& path) { m_record_path = path; }
  void set_match_record_path(QString path, bool record_view);
  void set_verify_exit(bool enabled) { m_verify_exit = enabled; }
  void note_launch(ReplayLaunch launch) { m_launch = std::move(launch); }
  [[nodiscard]] auto record_match_requested() const -> bool {
    return m_launch.record_match;
  }
  [[nodiscard]] auto record_view_requested() const -> bool {
    return m_launch.record_view;
  }

  [[nodiscard]] static auto supports_kind(const QString& kind) -> bool;
  [[nodiscard]] auto
  begin_playback(const QString& path,
                 const ReplayStarters& starters,
                 std::optional<std::uint64_t> seek_tick = {}) -> ReplayPlaybackResult;

  auto
  arm_for_started_match(Game::Session::SessionContext* session,
                        Game::Command::ReplayRecorder::CaptureCheckpoint capture = {},
                        const QJsonObject& metadata = {}) -> QString;
  [[nodiscard]] auto playback_pending() const -> bool { return m_pending.has_value(); }
  [[nodiscard]] auto pending_header() const -> const Game::Command::ReplayHeader* {
    return m_pending ? &m_pending->header : nullptr;
  }
  void cancel_pending_playback();
  void reset_match();

  [[nodiscard]] auto playback_path() const -> const QString& { return m_playback_path; }
  [[nodiscard]] auto seek_tick() const -> std::optional<std::uint64_t> {
    return m_seek_tick;
  }
  void clear_seek_tick() { m_seek_tick.reset(); }
  [[nodiscard]] auto following_view() const -> bool {
    return m_follow_view && m_view.loaded();
  }
  [[nodiscard]] auto has_view() const -> bool { return m_view.loaded(); }
  void set_following_view(bool following, Game::Session::SessionContext& session);
  void finish_verification_if_done(Game::Session::SessionContext* session);

  void present_view(Game::Session::SessionContext* session, Render::GL::Camera* camera);

  [[nodiscard]] auto view_track() -> ReplayViewTrack& { return m_view; }

private:
  bool m_verify_exit = false;
  ReplayLaunch m_launch;
  QString m_record_path;
  QString m_match_record_path;
  bool m_record_match_view = false;
  bool m_follow_view = true;
  QString m_playback_path;
  QString m_pending_path;
  std::optional<std::uint64_t> m_seek_tick;
  std::optional<Game::Command::ReplayFile> m_pending;
  ReplayViewTrack m_view;
};

} // namespace App::Session
