#include "guest_session.h"

#include <QJsonArray>

#include "../command/command_codec.h"
#include "../command/command_queue.h"
#include "../command/log_format.h"
#include "../command/replay.h"
#include "../save/replay_checkpoint.h"
#include "../session/session_context.h"
#include "../systems/owner_registry.h"

namespace Game::Net {
namespace {

// Records that arrive while the battlefield is still loading: ten minutes' worth.
constexpr std::size_t k_max_waiting_records = 100000;

auto failure_from(const QJsonObject& body, Failure fallback) -> Failure {
  const int value = body.value(QLatin1String("reason")).toInt(-1);
  return value > 0 && value <= static_cast<int>(Failure::Desync)
             ? static_cast<Failure>(value)
             : fallback;
}

} // namespace

GuestSession::GuestSession(std::unique_ptr<Link> link,
                           const QString& player_name,
                           const Identity& identity,
                           const QString& rejoin_token)
    : m_link(std::move(link))
    , m_token(rejoin_token) {
  QJsonObject hello{{"protocol", k_protocol_version},
                    {"build", identity.build_id},
                    {"content", identity.content_digest},
                    {"name", clean_player_name(player_name)}};
  if (!rejoin_token.isEmpty()) {
    hello["token"] = rejoin_token;
  }
  m_link->send({MessageType::Hello, hello, {}});
}

GuestSession::~GuestSession() {
  leave();
}

void GuestSession::pump() {
  while (m_phase != Phase::Ended) {
    const auto message = m_link->receive();
    if (!message) {
      break;
    }
    handle(*message);
  }
  if (m_phase != Phase::Ended && !m_link->open()) {
    end(m_owner == 0 ? Failure::Unreachable : Failure::ConnectionLost);
  }
  if (m_phase == Phase::Playing && m_session != nullptr) {
    if (const auto* divergence = m_session->divergence()) {
      m_desync = DesyncReport{.player_name = {},
                              .tick = divergence->tick,
                              .subsystem = QString::fromLatin1(divergence->subsystem)};
      m_link->send({MessageType::Desync,
                    {{"tick", static_cast<double>(divergence->tick)},
                     {"subsystem", m_desync->subsystem}},
                    {}});
      end(Failure::Desync);
    }
  }
}

void GuestSession::handle(const Message& message) {
  switch (message.type) {
  case MessageType::Welcome:
    m_owner = message.body.value(QLatin1String("owner")).toInt();
    m_token = message.body.value(QLatin1String("token")).toString();
    if (m_phase == Phase::Connecting) {
      m_phase = Phase::Lobby;
    }
    break;
  case MessageType::Reject:
    end(failure_from(message.body, Failure::ProtocolError));
    break;
  case MessageType::Lobby:
    if (auto lobby = Lobby::from_json(message.body)) {
      m_lobby = std::move(*lobby);
    } else {
      end(Failure::ProtocolError);
    }
    break;
  case MessageType::Start: {
    auto lobby =
        Lobby::from_json(message.body.value(QLatin1String("lobby")).toObject());
    bool seed_ok = false;
    const auto seed =
        message.body.value(QLatin1String("seed")).toString().toULongLong(&seed_ok);
    if (!lobby || !seed_ok || m_owner == 0 || lobby->seat(m_owner) == nullptr ||
        m_start) {
      end(Failure::ProtocolError);
      break;
    }
    m_lobby = *lobby;
    m_start = MatchStart{.lobby = std::move(*lobby),
                         .owner_id = m_owner,
                         .seed = seed,
                         .input_delay = static_cast<std::uint32_t>(
                             message.body.value(QLatin1String("input_delay")).toInt()),
                         .checkpoint = message.blob};
    m_phase = Phase::Starting;
    break;
  }
  case MessageType::Records:
    take_records(message.body);
    break;
  case MessageType::Chat: {
    const auto text =
        clean_chat_text(message.body.value(QLatin1String("text")).toString());
    if (!text.isEmpty()) {
      m_chat.add(
          message.body.value(QLatin1String("owner")).toInt(),
          clean_player_name(message.body.value(QLatin1String("name")).toString()),
          text);
    }
    break;
  }
  case MessageType::Status:
    m_status = MatchStatus::from_json(message.body);
    break;
  case MessageType::Bye:
    end(failure_from(message.body, Failure::HostLeft));
    break;
  default:
    end(Failure::ProtocolError);
    break;
  }
}

void GuestSession::take_records(const QJsonObject& body) {
  const auto records = body.value(QLatin1String("records")).toArray();
  for (const auto& value : records) {
    const auto entry = Game::Command::log_entry_from_json(value.toObject());
    if (!entry) {
      end(Failure::ProtocolError);
      return;
    }
    if (m_session != nullptr) {
      apply(*entry);
    } else if (m_waiting.size() < k_max_waiting_records) {
      m_waiting.push_back(*entry);
    } else {
      end(Failure::ConnectionLost);
      return;
    }
  }
}

void GuestSession::apply(const Game::Command::LogEntry& entry) {
  // A refused record means the stream has a hole in it.
  if (!m_session->commands().log().append_replicated(entry)) {
    end(Failure::ProtocolError);
  }
}

auto GuestSession::attach(
    Game::Session::SessionContext& session,
    const std::function<void(const QJsonObject&)>& restore_runtime) -> bool {
  if (m_phase != Phase::Starting || !m_start) {
    return false;
  }
  if (!m_start->checkpoint.isEmpty()) {
    if (!Game::Save::restore_replay_checkpoint(
            session, m_start->checkpoint, restore_runtime)) {
      end(Failure::ProtocolError);
      return false;
    }
    // The checkpoint carries the host's idea of who is at the keyboard.
    session.owners().set_local_player_id(m_owner);
  }
  session.follow_authority();
  session.commands().log().set_forwarder([this](int owner,
                                                const Game::Command::Payload& order) {
    if (owner != m_owner || m_phase != Phase::Playing || !is_player_order(order)) {
      return;
    }
    m_link->send({MessageType::Order,
                  Game::Command::to_json(
                      Game::Command::Command{.source = Game::Command::Source::Network,
                                             .owner_id = owner,
                                             .submitted_tick = 0,
                                             .payload = order}),
                  {}});
  });
  m_session = &session;
  m_phase = Phase::Playing;
  const auto waiting = std::exchange(m_waiting, {});
  for (const auto& entry : waiting) {
    if (m_phase != Phase::Playing) {
      break;
    }
    apply(entry);
  }
  m_link->send({MessageType::Loaded, {}, {}});
  return m_phase == Phase::Playing;
}

void GuestSession::detach() {
  if (m_session != nullptr) {
    m_session->commands().log().set_forwarder({});
    m_session = nullptr;
  }
}

void GuestSession::choose(const SeatChoice& choice) {
  if (m_phase == Phase::Lobby) {
    m_link->send({MessageType::SeatRequest, choice.to_json(), {}});
  }
}

void GuestSession::set_ready(bool ready) {
  if (m_phase == Phase::Lobby) {
    m_link->send({MessageType::SeatRequest, {{"ready", ready}}, {}});
  }
}

void GuestSession::say(const QString& text) {
  const auto clean = clean_chat_text(text);
  if (!clean.isEmpty() && m_phase != Phase::Connecting && m_phase != Phase::Ended) {
    m_link->send({MessageType::Chat, {{"text", clean}}, {}});
  }
}

void GuestSession::set_pause_vote(bool wanted) {
  if (m_phase == Phase::Playing) {
    m_link->send({MessageType::PauseVote, {{"paused", wanted}}, {}});
  }
}

void GuestSession::end(Failure reason) {
  if (m_phase == Phase::Ended) {
    return;
  }
  // The session stays a follower: this game must not carry on alone.
  m_phase = Phase::Ended;
  m_failure = reason;
  m_link->close();
}

void GuestSession::leave() {
  if (m_phase != Phase::Ended) {
    m_link->send({MessageType::Bye, {}, {}});
    end(Failure::None);
  }
  detach();
}

} // namespace Game::Net
