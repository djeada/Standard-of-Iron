#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "../command/command_log.h"
#include "link.h"
#include "match.h"

namespace Game::Session {
class SessionContext;
}

namespace Game::Net {

// A player's end of a match another game hosts. It sends orders and replays the
// authority's log. Not thread safe: call it from one thread, between ticks.
class GuestSession {
public:
  enum class Phase : std::uint8_t {
    Connecting,
    Lobby,
    Starting,
    Playing,
    Ended
  };

  GuestSession(std::unique_ptr<Link> link,
               const QString& player_name,
               const Identity& identity,
               const QString& rejoin_token = {});
  ~GuestSession();
  GuestSession(const GuestSession&) = delete;
  auto operator=(const GuestSession&) -> GuestSession& = delete;

  void pump();

  [[nodiscard]] auto phase() const -> Phase { return m_phase; }
  [[nodiscard]] auto failure() const -> Failure { return m_failure; }
  [[nodiscard]] auto lobby() const -> const Lobby& { return m_lobby; }
  [[nodiscard]] auto owner_id() const -> int { return m_owner; }
  // Keep this to take the same seat back after losing the connection.
  [[nodiscard]] auto rejoin_token() const -> const QString& { return m_token; }
  // Asks the host for something for this player's own seat.
  void choose(const SeatChoice& choice);
  void set_ready(bool ready);
  // Sends a line for the host to pass to every player, this one included.
  void say(const QString& text);
  [[nodiscard]] auto chat() const -> const ChatLog& { return m_chat; }
  [[nodiscard]] auto match_start() const -> const std::optional<MatchStart>& {
    return m_start;
  }

  // Follows the authority in a freshly loaded match. A rejoin first restores the
  // checkpoint, handing its runtime part to `restore_runtime`.
  [[nodiscard]] auto
  attach(Game::Session::SessionContext& session,
         const std::function<void(const QJsonObject&)>& restore_runtime = {}) -> bool;
  void detach();

  void set_pause_vote(bool wanted);
  [[nodiscard]] auto status() const -> const MatchStatus& { return m_status; }
  [[nodiscard]] auto desync() const -> const std::optional<DesyncReport>& {
    return m_desync;
  }
  void leave();

private:
  void handle(const Message& message);
  void take_records(const QJsonObject& body);
  void apply(const Game::Command::LogEntry& entry);
  void end(Failure reason);

  std::unique_ptr<Link> m_link;
  Phase m_phase = Phase::Connecting;
  Failure m_failure = Failure::None;
  Lobby m_lobby;
  int m_owner = 0;
  QString m_token;
  std::optional<MatchStart> m_start;
  std::vector<Game::Command::LogEntry> m_waiting;
  Game::Session::SessionContext* m_session = nullptr;
  MatchStatus m_status;
  ChatLog m_chat;
  std::optional<DesyncReport> m_desync;
};

} // namespace Game::Net
