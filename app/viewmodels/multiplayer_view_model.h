#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <cstdint>
#include <memory>
#include <mutex>

#include "app/session/multiplayer_coordinator.h"

namespace App::Core {
struct ClientContext;
class ClientHost;
} // namespace App::Core

namespace App::ViewModels {

// The multiplayer screens' view of the lobby and the running match. QML reads
// the published state; only its commands take the frame lock.
class MultiplayerViewModel : public QObject {
  Q_OBJECT

  Q_PROPERTY(QVariantMap state READ state NOTIFY state_changed)
  Q_PROPERTY(bool active READ active NOTIFY state_changed)
  // Oldest first; apart from `state`, which changes far more often.
  Q_PROPERTY(QVariantList chat READ chat NOTIFY chat_changed)
  Q_PROPERTY(int default_port READ default_port CONSTANT)

public:
  MultiplayerViewModel(const App::Core::ClientContext& context,
                       App::Core::ClientHost& host,
                       QObject* parent = nullptr);
  ~MultiplayerViewModel() override;

  [[nodiscard]] auto state() const -> QVariantMap;
  [[nodiscard]] auto active() const -> bool;
  [[nodiscard]] auto chat() const -> QVariantList;
  [[nodiscard]] auto default_port() const -> int;

  Q_INVOKABLE bool host(const QString& map_path, const QString& name, int port);
  Q_INVOKABLE bool join(const QString& address, const QString& name, int port);
  Q_INVOKABLE bool rejoin();
  // The player's way out. A loaded networked match ends with it.
  Q_INVOKABLE void leave();
  // Drops the connection only, for a match that is already being torn down.
  void release();

  Q_INVOKABLE void set_map(const QString& map_path);
  Q_INVOKABLE void set_starting_gold(int gold);
  Q_INVOKABLE void set_seat_kind(int owner, const QString& kind);
  Q_INVOKABLE void set_seat_nation(int owner, const QString& nation_id);
  Q_INVOKABLE void set_seat_commander(int owner, const QString& troop);
  Q_INVOKABLE void set_seat_color(int owner, int color);
  Q_INVOKABLE void set_seat_base(int owner, const QString& base_key);
  Q_INVOKABLE void set_seat_team(int owner, int team);
  Q_INVOKABLE void set_seat_difficulty(int owner, const QString& difficulty);
  Q_INVOKABLE void set_ready(bool ready);
  Q_INVOKABLE void say(const QString& text);
  Q_INVOKABLE void start();
  Q_INVOKABLE void copy_to_clipboard(const QString& text) const;

  // The match's side, used by the engine while it holds the frame lock.
  [[nodiscard]] auto match() -> App::Session::MultiplayerCoordinator& {
    return m_coordinator;
  }
  [[nodiscard]] auto match() const -> const App::Session::MultiplayerCoordinator& {
    return m_coordinator;
  }
  // The match is loaded: from here the simulation thread drives the connection.
  void match_attached();
  void pump_match();
  void publish();

signals:
  void state_changed();
  void chat_changed();
  void match_ready(const Game::Net::MatchStart& start);
  void match_dropped();

private:
  void pump_lobby();
  void publish_chat();
  void choose(int owner, const Game::Net::SeatChoice& choice);
  template <typename Edit>
  void edit_lobby(Edit&& edit);
  [[nodiscard]] auto snapshot() const -> QVariantMap;
  [[nodiscard]] auto failure_text(Game::Net::Failure failure) const -> QString;
  [[nodiscard]] auto blocker_text(Game::Net::StartBlocker blocker) const -> QString;
  void remember_error(const QString& message);

  const App::Core::ClientContext& m_context;
  App::Core::ClientHost& m_host;
  App::Session::MultiplayerCoordinator m_coordinator;
  QTimer m_lobby_pump;
  QString m_error;
  QString m_name;
  QString m_address;
  QStringList m_local_addresses;
  std::uint16_t m_port = 0;
  QString m_token;
  bool m_desync_logged = false;

  mutable std::mutex m_state_mutex;
  QVariantMap m_state;
  QVariantList m_chat;
  std::uint64_t m_chat_revision = 0;
};

} // namespace App::ViewModels
