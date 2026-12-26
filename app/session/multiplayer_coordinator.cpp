#include "app/session/multiplayer_coordinator.h"

#include <utility>

#include "game/mods/mod_registry.h"
#include "game/net/guest_session.h"
#include "game/net/host_session.h"
#include "game/net/tcp_link.h"
#include "game/session/session_context.h"

namespace App::Session {

using Game::Net::GuestSession;
using Game::Net::HostSession;

namespace {

// Session creation is the last common entry point for UI and direct callers.
// Check the active profile before opening a listener or a client socket.
auto network_available(QString* error) -> bool {
  if (!Game::Mods::registry().has_active_mods()) {
    return true;
  }
  if (error != nullptr) {
    *error = QStringLiteral("Disable all mods and restart to play multiplayer.");
  }
  return false;
}

} // namespace

MultiplayerCoordinator::MultiplayerCoordinator() = default;

MultiplayerCoordinator::~MultiplayerCoordinator() {
  leave();
}

auto MultiplayerCoordinator::host(Game::Net::Lobby lobby,
                                  const QString& player_name,
                                  std::uint16_t port,
                                  std::uint64_t seed,
                                  QString* error) -> bool {
  leave();
  if (!network_available(error)) {
    return false;
  }
  auto listener = std::make_unique<Game::Net::TcpListener>();
  if (!listener->listen(port)) {
    if (error != nullptr) {
      *error = listener->error();
    }
    return false;
  }
  m_listener = std::move(listener);
  m_host = std::make_unique<HostSession>(
      std::move(lobby), player_name, Game::Net::Identity::current(), seed);
  return true;
}

auto MultiplayerCoordinator::join(const QString& address,
                                  std::uint16_t port,
                                  const QString& player_name,
                                  const QString& rejoin_token,
                                  QString* error) -> bool {
  leave();
  if (!network_available(error)) {
    return false;
  }
  m_guest = std::make_unique<GuestSession>(Game::Net::connect_tcp(address, port),
                                           player_name,
                                           Game::Net::Identity::current(),
                                           rejoin_token);
  return true;
}

void MultiplayerCoordinator::leave() {
  if (m_host) {
    m_host->close();
  }
  if (m_guest) {
    m_guest->leave();
  }
  if (m_session != nullptr && m_session->log_follower()) {
    m_session->stop_following();
  }
  m_session = nullptr;
  m_host.reset();
  m_guest.reset();
  m_listener.reset();
  m_match_taken = false;
  m_pause_vote = false;
  m_taken_start.reset();
}

void MultiplayerCoordinator::pump() {
  if (m_host) {
    while (auto link = m_listener->accept()) {
      m_host->add_link(std::move(link));
    }
    m_host->pump();
  } else if (m_guest) {
    m_guest->pump();
  }
}

auto MultiplayerCoordinator::role() const -> Role {
  if (m_host) {
    return Role::Host;
  }
  return m_guest ? Role::Guest : Role::None;
}

auto MultiplayerCoordinator::phase() const -> Phase {
  if (m_host) {
    if (!m_host->match_start()) {
      return Phase::Lobby;
    }
    return m_session != nullptr ? Phase::Playing : Phase::Starting;
  }
  if (!m_guest) {
    return Phase::Idle;
  }
  switch (m_guest->phase()) {
  case GuestSession::Phase::Connecting:
    return Phase::Connecting;
  case GuestSession::Phase::Lobby:
    return Phase::Lobby;
  case GuestSession::Phase::Starting:
    return Phase::Starting;
  case GuestSession::Phase::Playing:
    return Phase::Playing;
  case GuestSession::Phase::Ended:
    break;
  }
  return Phase::Ended;
}

auto MultiplayerCoordinator::failure() const -> Game::Net::Failure {
  return m_guest ? m_guest->failure() : Game::Net::Failure::None;
}

auto MultiplayerCoordinator::lobby() const -> const Game::Net::Lobby* {
  if (m_host) {
    return &m_host->lobby();
  }
  return m_guest ? &m_guest->lobby() : nullptr;
}

auto MultiplayerCoordinator::local_owner() const -> int {
  if (m_host) {
    return m_host->lobby().host_owner;
  }
  return m_guest ? m_guest->owner_id() : 0;
}

auto MultiplayerCoordinator::port() const -> std::uint16_t {
  return m_listener ? m_listener->port() : 0;
}

auto MultiplayerCoordinator::rejoin_token() const -> QString {
  return m_guest ? m_guest->rejoin_token() : QString{};
}

void MultiplayerCoordinator::change_lobby(Game::Net::Lobby lobby) {
  if (m_host) {
    m_host->change_lobby(std::move(lobby));
  }
}

void MultiplayerCoordinator::choose(int owner_id, const Game::Net::SeatChoice& choice) {
  if (m_host) {
    m_host->choose(owner_id, choice);
  } else if (m_guest && owner_id == m_guest->owner_id()) {
    m_guest->choose(choice);
  }
}

void MultiplayerCoordinator::set_ready(bool ready) {
  if (m_host) {
    m_host->set_ready(ready);
  } else if (m_guest) {
    m_guest->set_ready(ready);
  }
}

void MultiplayerCoordinator::say(const QString& text) {
  if (m_host) {
    m_host->say(text);
  } else if (m_guest) {
    m_guest->say(text);
  }
}

auto MultiplayerCoordinator::chat() const -> const Game::Net::ChatLog* {
  if (m_host) {
    return &m_host->chat();
  }
  return m_guest ? &m_guest->chat() : nullptr;
}

auto MultiplayerCoordinator::start() -> bool {
  return m_host && m_host->start();
}

auto MultiplayerCoordinator::take_match_start()
    -> std::optional<Game::Net::MatchStart> {
  if (m_match_taken || phase() != Phase::Starting) {
    return std::nullopt;
  }
  m_taken_start = m_host ? m_host->match_start() : m_guest->match_start();
  m_match_taken = m_taken_start.has_value();
  return m_taken_start;
}

auto MultiplayerCoordinator::match_start() const -> const Game::Net::MatchStart* {
  return m_taken_start ? &*m_taken_start : nullptr;
}

auto MultiplayerCoordinator::attach(
    Game::Session::SessionContext& session,
    std::function<QByteArray()> capture,
    const std::function<void(const QJsonObject&)>& restore) -> bool {
  if (!m_match_taken) {
    return false;
  }
  m_session = &session;
  if (m_host) {
    m_host->attach(session, std::move(capture));
    return true;
  }
  return m_guest && m_guest->attach(session, restore);
}

auto MultiplayerCoordinator::may_tick() const -> bool {
  if (m_session == nullptr) {
    return false;
  }
  if (m_host) {
    return m_host->everyone_loaded();
  }
  return m_guest && m_guest->phase() == GuestSession::Phase::Playing;
}

void MultiplayerCoordinator::set_pause_vote(bool wanted) {
  m_pause_vote = wanted;
  if (m_host) {
    m_host->set_pause_vote(wanted);
  } else if (m_guest) {
    m_guest->set_pause_vote(wanted);
  }
}

auto MultiplayerCoordinator::status() const -> Game::Net::MatchStatus {
  if (m_host) {
    return m_host->status();
  }
  return m_guest ? m_guest->status() : Game::Net::MatchStatus{};
}

auto MultiplayerCoordinator::desync() const -> std::optional<Game::Net::DesyncReport> {
  if (m_host) {
    return m_host->desync();
  }
  return m_guest ? m_guest->desync() : std::nullopt;
}

} // namespace App::Session
