#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QString>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include "link.h"
#include "match.h"

namespace Game::Session {
class SessionContext;
}

namespace Game::Net {

// The authority: owns the lobby, orders every player's input into the command
// log and mirrors that log to the guests. Not thread safe: call it from one
// thread, between simulation ticks.
class HostSession {
public:
  using CaptureCheckpoint = std::function<QByteArray()>;

  HostSession(Lobby lobby,
              const QString& player_name,
              Identity identity,
              std::uint64_t seed);
  ~HostSession();
  HostSession(const HostSession&) = delete;
  auto operator=(const HostSession&) -> HostSession& = delete;

  void add_link(std::unique_ptr<Link> link);
  void pump();

  [[nodiscard]] auto lobby() const -> const Lobby& { return m_lobby; }
  // The host's edit of the battlefield, rules or seats. Guests keep their seats
  // where possible and must confirm again.
  void change_lobby(Lobby next);
  // The host picking for a seat, taking what it needs from other seats. Only the
  // seats that change have to confirm again.
  void choose(int owner_id, const SeatChoice& choice);
  // The host's own confirmation; every player has to give one before a start.
  void set_ready(bool ready);
  // Says a line to every player, in the lobby or during the match.
  void say(const QString& text);
  [[nodiscard]] auto chat() const -> const ChatLog& { return m_chat; }
  [[nodiscard]] auto start() -> bool;
  [[nodiscard]] auto match_start() const -> const std::optional<MatchStart>& {
    return m_start;
  }

  // Replicates the loaded match. `capture` serves players who rejoin.
  void attach(Game::Session::SessionContext& session, CaptureCheckpoint capture);
  void detach();
  [[nodiscard]] auto everyone_loaded() const -> bool;

  void set_pause_vote(bool wanted);
  [[nodiscard]] auto status() const -> MatchStatus;
  [[nodiscard]] auto desync() const -> const std::optional<DesyncReport>& {
    return m_desync;
  }
  void close();

private:
  struct Peer;

  void handle(Peer& peer, const Message& message);
  void welcome(Peer& peer, const QJsonObject& body);
  void reject(Peer& peer, Failure reason);
  void take_order(Peer& peer, const QJsonObject& body);
  void take_chat(Peer& peer, const QJsonObject& body);
  void relay_chat(int owner_id, const QString& text);
  void subscribe(Peer& peer, std::uint64_t after_tick);
  void unsubscribe(Peer& peer);
  void drop(Peer& peer);
  void flush(Peer& peer);
  void broadcast(const Message& message);
  void broadcast_lobby();
  void update_pause();
  void update_status();
  [[nodiscard]] auto start_message(const QByteArray& checkpoint) const -> Message;

  Lobby m_lobby;
  QString m_name;
  Identity m_identity;
  std::uint64_t m_seed = 0;
  std::optional<MatchStart> m_start;
  std::vector<std::unique_ptr<Peer>> m_peers;
  std::map<int, QString> m_seat_tokens;
  Game::Session::SessionContext* m_session = nullptr;
  CaptureCheckpoint m_capture;
  bool m_wants_pause = false;
  bool m_paused = false;
  std::optional<DesyncReport> m_desync;
  QJsonObject m_sent_status;
  ChatLog m_chat;
};

} // namespace Game::Net
