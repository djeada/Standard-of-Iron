#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

#include "game/net/lobby.h"
#include "game/net/match.h"

namespace Game::Net {
class GuestSession;
class HostSession;
class TcpListener;
} // namespace Game::Net

namespace Game::Session {
class SessionContext;
}

namespace App::Session {

// One game's part in a networked match, from opening the lobby to leaving the
// battle. Not thread safe: callers hold the frame lock.
class MultiplayerCoordinator {
public:
  enum class Role : std::uint8_t {
    None,
    Host,
    Guest
  };
  enum class Phase : std::uint8_t {
    Idle,
    Connecting,
    Lobby,
    Starting,
    Playing,
    Ended
  };

  MultiplayerCoordinator();
  ~MultiplayerCoordinator();
  MultiplayerCoordinator(const MultiplayerCoordinator&) = delete;
  MultiplayerCoordinator(MultiplayerCoordinator&&) = delete;
  auto operator=(const MultiplayerCoordinator&) -> MultiplayerCoordinator& = delete;
  auto operator=(MultiplayerCoordinator&&) -> MultiplayerCoordinator& = delete;

  [[nodiscard]] auto host(Game::Net::Lobby lobby,
                          const QString& player_name,
                          std::uint16_t port,
                          std::uint64_t seed,
                          QString* error) -> bool;
  auto join(const QString& address,
            std::uint16_t port,
            const QString& player_name,
            const QString& rejoin_token,
            QString* error = nullptr) -> bool;
  void leave();
  void pump();

  [[nodiscard]] auto role() const -> Role;
  [[nodiscard]] auto phase() const -> Phase;
  [[nodiscard]] auto failure() const -> Game::Net::Failure;
  [[nodiscard]] auto lobby() const -> const Game::Net::Lobby*;
  [[nodiscard]] auto local_owner() const -> int;
  [[nodiscard]] auto port() const -> std::uint16_t;
  [[nodiscard]] auto rejoin_token() const -> QString;

  void change_lobby(Game::Net::Lobby lobby);
  // The host may pick for any seat, a guest only for its own.
  void choose(int owner_id, const Game::Net::SeatChoice& choice);
  // This player's confirmation, whether hosting or joined.
  void set_ready(bool ready);
  void say(const QString& text);
  // The lines heard since hosting or joining; null while neither.
  [[nodiscard]] auto chat() const -> const Game::Net::ChatLog*;
  [[nodiscard]] auto start() -> bool;

  // Hands out a started match once, for the game to load.
  [[nodiscard]] auto take_match_start() -> std::optional<Game::Net::MatchStart>;
  // True from loading a networked match until leaving it.
  [[nodiscard]] auto in_match() const -> bool { return m_match_taken; }
  [[nodiscard]] auto match_start() const -> const Game::Net::MatchStart*;

  [[nodiscard]] auto
  attach(Game::Session::SessionContext& session,
         std::function<QByteArray()> capture,
         const std::function<void(const QJsonObject&)>& restore) -> bool;
  [[nodiscard]] auto attached() const -> bool { return m_session != nullptr; }
  // False while the host still waits for players to load and after the link to
  // the host is lost.
  [[nodiscard]] auto may_tick() const -> bool;

  void set_pause_vote(bool wanted);
  [[nodiscard]] auto pause_vote() const -> bool { return m_pause_vote; }
  [[nodiscard]] auto status() const -> Game::Net::MatchStatus;
  [[nodiscard]] auto desync() const -> std::optional<Game::Net::DesyncReport>;

private:
  std::unique_ptr<Game::Net::TcpListener> m_listener;
  std::unique_ptr<Game::Net::HostSession> m_host;
  std::unique_ptr<Game::Net::GuestSession> m_guest;
  Game::Session::SessionContext* m_session = nullptr;
  bool m_match_taken = false;
  bool m_pause_vote = false;
  std::optional<Game::Net::MatchStart> m_taken_start;
};

} // namespace App::Session
