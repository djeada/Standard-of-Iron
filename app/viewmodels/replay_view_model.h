#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

namespace App::ViewModels {

// What the replay screens ask of the match that plays a replay back.
class ReplayPlayback {
public:
  ReplayPlayback() = default;
  ReplayPlayback(const ReplayPlayback&) = delete;
  ReplayPlayback(ReplayPlayback&&) = delete;
  auto operator=(const ReplayPlayback&) -> ReplayPlayback& = delete;
  auto operator=(ReplayPlayback&&) -> ReplayPlayback& = delete;
  virtual ~ReplayPlayback() = default;

  [[nodiscard]] virtual auto replay_library() const -> QObject* = 0;
  [[nodiscard]] virtual auto replay_active() const -> bool = 0;
  [[nodiscard]] virtual auto replay_following_view() const -> bool = 0;
  [[nodiscard]] virtual auto replay_status() const -> QVariantMap = 0;
  [[nodiscard]] virtual auto watch_replay(const QString& path) -> bool = 0;
  [[nodiscard]] virtual auto seek_replay(double tick) -> bool = 0;
  virtual void set_replay_following_view(bool following) = 0;
};

class ReplayViewModel : public QObject {
  Q_OBJECT

  Q_PROPERTY(QObject* library READ library CONSTANT)
  Q_PROPERTY(bool active READ active NOTIFY changed)
  Q_PROPERTY(bool following_view READ following_view NOTIFY changed)

public:
  explicit ReplayViewModel(ReplayPlayback& playback, QObject* parent = nullptr)
      : QObject(parent)
      , m_playback(playback) {}

  [[nodiscard]] auto library() const -> QObject* { return m_playback.replay_library(); }
  [[nodiscard]] auto active() const -> bool { return m_playback.replay_active(); }
  [[nodiscard]] auto following_view() const -> bool {
    return m_playback.replay_following_view();
  }

  Q_INVOKABLE bool watch(const QString& path) { return m_playback.watch_replay(path); }
  Q_INVOKABLE bool seek(double tick) { return m_playback.seek_replay(tick); }
  Q_INVOKABLE [[nodiscard]] QVariantMap status() const {
    return m_playback.replay_status();
  }
  Q_INVOKABLE void set_following_view(bool following) {
    m_playback.set_replay_following_view(following);
  }

signals:
  void changed();

private:
  ReplayPlayback& m_playback;
};

} // namespace App::ViewModels
