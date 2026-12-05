#include "host_session.h"

#include <QJsonArray>
#include <QRandomGenerator>

#include <algorithm>
#include <mutex>

#include "../command/command_codec.h"
#include "../command/command_queue.h"
#include "../command/log_format.h"
#include "../session/session_context.h"
#include "../session/simulation_clock.h"

namespace Game::Net {
namespace {

constexpr int k_records_per_message = 512;
constexpr int k_max_orders_per_second = 200;
constexpr int k_chat_window_milliseconds = 5000;
constexpr int k_max_chat_lines_per_window = 8;

// Filled by the command log under its own lock, drained by pump().
struct Outbox {
  std::mutex mutex;
  QJsonArray records;
};

auto new_token() -> QString {
  return QString::number(QRandomGenerator::system()->generate64(), 16);
}

} // namespace

struct HostSession::Peer {
  std::unique_ptr<Link> link;
  // Zero until the guest has introduced itself.
  int owner_id = 0;
  bool loaded = false;
  bool wants_pause = false;
  bool gone = false;
  int sink = 0;
  std::shared_ptr<Outbox> outbox = std::make_shared<Outbox>();
  QElapsedTimer order_window;
  int orders_in_window = 0;
  QElapsedTimer chat_window;
  int chat_in_window = 0;
};

HostSession::HostSession(Lobby lobby,
                         const QString& player_name,
                         Identity identity,
                         std::uint64_t seed)
    : m_name(clean_player_name(player_name))
    , m_identity(std::move(identity))
    , m_seed(seed) {
  change_lobby(std::move(lobby));
}

HostSession::~HostSession() {
  close();
}

void HostSession::add_link(std::unique_ptr<Link> link) {
  if (link == nullptr) {
    return;
  }
  auto peer = std::make_unique<Peer>();
  peer->link = std::move(link);
  m_peers.push_back(std::move(peer));
}

void HostSession::pump() {
  for (auto& peer : m_peers) {
    while (!peer->gone) {
      const auto message = peer->link->receive();
      if (!message) {
        break;
      }
      handle(*peer, *message);
    }
    if (!peer->link->open()) {
      peer->gone = true;
    }
  }
  bool dropped = false;
  for (auto& peer : m_peers) {
    if (peer->gone) {
      drop(*peer);
      dropped = true;
    } else {
      flush(*peer);
    }
  }
  std::erase_if(m_peers, [](const auto& peer) { return peer->gone; });
  if (dropped && !m_start) {
    broadcast_lobby();
  }
  update_pause();
  update_status();
}

void HostSession::handle(Peer& peer, const Message& message) {
  if (peer.owner_id == 0) {
    if (message.type == MessageType::Hello) {
      welcome(peer, message.body);
    } else {
      reject(peer, Failure::ProtocolError);
    }
    return;
  }
  switch (message.type) {
  case MessageType::SeatRequest: {
    auto* seat = m_lobby.seat(peer.owner_id);
    if (m_start || seat == nullptr) {
      break;
    }
    const auto choice = SeatChoice::from_json(message.body);
    if (!m_lobby.apply_choice(peer.owner_id, choice, false).empty()) {
      seat->ready = false;
    }
    if (const auto ready = message.body.value(QLatin1String("ready"));
        ready.isBool()) {
      seat->ready = ready.toBool();
    }
    broadcast_lobby();
    break;
  }
  case MessageType::Loaded:
    peer.loaded = true;
    break;
  case MessageType::Order:
    take_order(peer, message.body);
    break;
  case MessageType::Chat:
    take_chat(peer, message.body);
    break;
  case MessageType::PauseVote:
    peer.wants_pause = message.body.value(QLatin1String("paused")).toBool();
    break;
  case MessageType::Desync:
    if (const auto* seat = m_lobby.seat(peer.owner_id)) {
      m_desync = DesyncReport{
          .player_name = seat->player_name,
          .tick = static_cast<std::uint64_t>(
              message.body.value(QLatin1String("tick")).toDouble()),
          .subsystem =
              message.body.value(QLatin1String("subsystem")).toString().left(32)};
    }
    break;
  case MessageType::Bye:
    peer.gone = true;
    break;
  default:
    reject(peer, Failure::ProtocolError);
    break;
  }
}

void HostSession::welcome(Peer& peer, const QJsonObject& body) {
  if (body.value(QLatin1String("protocol")).toInt() != k_protocol_version ||
      body.value(QLatin1String("build")).toString() != m_identity.build_id) {
    reject(peer, Failure::VersionMismatch);
    return;
  }
  if (body.value(QLatin1String("content")).toString() != m_identity.content_digest) {
    reject(peer, Failure::ContentMismatch);
    return;
  }
  const auto token = body.value(QLatin1String("token")).toString();
  int owner = 0;
  if (m_start) {
    // Only the player who held a seat may take it back.
    for (const auto& [seat_owner, seat_token] : m_seat_tokens) {
      if (!token.isEmpty() && seat_token == token) {
        owner = seat_owner;
      }
    }
    const bool still_connected =
        std::ranges::any_of(m_peers, [owner](const auto& other) {
          return !other->gone && other->owner_id == owner;
        });
    if (owner == 0 || still_connected) {
      reject(peer, Failure::AlreadyStarted);
      return;
    }
  } else {
    const auto open = std::ranges::find_if(m_lobby.seats, [](const Seat& seat) {
      return seat.kind == SeatKind::Human && !seat.taken();
    });
    if (open == m_lobby.seats.end()) {
      reject(peer, Failure::LobbyFull);
      return;
    }
    owner = open->owner_id;
    auto name = clean_player_name(body.value(QLatin1String("name")).toString());
    open->player_name = name.isEmpty() ? QStringLiteral("Player %1").arg(owner) : name;
    open->ready = false;
    m_seat_tokens[owner] = new_token();
  }

  peer.owner_id = owner;
  peer.link->send(
      {MessageType::Welcome, {{"owner", owner}, {"token", m_seat_tokens[owner]}}, {}});
  if (!m_start) {
    broadcast_lobby();
    return;
  }
  peer.link->send({MessageType::Lobby, m_lobby.to_json(), {}});
  // The newcomer needs the status even though nothing in it may change.
  m_sent_status = {};
  if (m_session == nullptr) {
    // Still loading: the newcomer loads alongside everyone else.
    peer.link->send(start_message({}));
    return;
  }
  const auto tick = m_session->clock().tick();
  const auto checkpoint = tick == 0 || !m_capture ? QByteArray{} : m_capture();
  peer.link->send(start_message(checkpoint));
  subscribe(peer, tick);
}

void HostSession::reject(Peer& peer, Failure reason) {
  peer.link->send({MessageType::Reject, {{"reason", static_cast<int>(reason)}}, {}});
  peer.link->close();
  peer.gone = true;
}

void HostSession::take_order(Peer& peer, const QJsonObject& body) {
  if (m_session == nullptr) {
    return;
  }
  if (!peer.order_window.isValid() || peer.order_window.elapsed() >= 1000) {
    peer.order_window.restart();
    peer.orders_in_window = 0;
  }
  if (++peer.orders_in_window > k_max_orders_per_second) {
    return;
  }
  auto command = Game::Command::from_json(body);
  if (!command || !is_player_order(command->payload)) {
    return;
  }
  // The seat comes from the connection, never from the message.
  m_session->commands().submit(
      Game::Command::Source::Network, peer.owner_id, std::move(command->payload));
}

void HostSession::take_chat(Peer& peer, const QJsonObject& body) {
  if (!peer.chat_window.isValid() ||
      peer.chat_window.elapsed() >= k_chat_window_milliseconds) {
    peer.chat_window.restart();
    peer.chat_in_window = 0;
  }
  if (++peer.chat_in_window > k_max_chat_lines_per_window) {
    return;
  }
  relay_chat(peer.owner_id, body.value(QLatin1String("text")).toString());
}

void HostSession::say(const QString& text) {
  relay_chat(m_lobby.host_owner, text);
}

// The speaker comes from the connection, never from the message.
void HostSession::relay_chat(int owner_id, const QString& text) {
  const auto* seat = m_lobby.seat(owner_id);
  const QString clean = clean_chat_text(text);
  if (seat == nullptr || clean.isEmpty()) {
    return;
  }
  m_chat.add(owner_id, seat->player_name, clean);
  broadcast({MessageType::Chat,
             {{"owner", owner_id}, {"name", seat->player_name}, {"text", clean}},
             {}});
}

void HostSession::choose(int owner_id, const SeatChoice& choice) {
  if (m_start) {
    return;
  }
  const auto changed = m_lobby.apply_choice(owner_id, choice, true);
  for (const int owner : changed) {
    m_lobby.seat(owner)->ready = false;
  }
  if (!changed.empty()) {
    broadcast_lobby();
  }
}

void HostSession::set_ready(bool ready) {
  if (m_start) {
    return;
  }
  if (auto* seat = m_lobby.seat(m_lobby.host_owner)) {
    seat->ready = ready;
    broadcast_lobby();
  }
}

void HostSession::change_lobby(Lobby next) {
  if (m_start) {
    return;
  }
  std::vector<std::pair<int, QString>> guests;
  for (const auto& seat : m_lobby.seats) {
    if (seat.taken() && seat.owner_id != m_lobby.host_owner) {
      guests.emplace_back(seat.owner_id, seat.player_name);
    }
  }
  for (auto& seat : next.seats) {
    seat.player_name.clear();
    seat.ready = false;
  }
  if (auto* host = next.seat(next.host_owner)) {
    host->kind = SeatKind::Human;
    host->player_name = m_name.isEmpty() ? QStringLiteral("Host") : m_name;
  }
  std::map<int, int> moved;
  for (const auto& [previous, name] : guests) {
    auto* seat = next.seat(previous);
    if (seat == nullptr || seat->kind != SeatKind::Human || seat->taken()) {
      const auto open = std::ranges::find_if(next.seats, [](const Seat& entry) {
        return entry.kind == SeatKind::Human && !entry.taken();
      });
      seat = open != next.seats.end() ? &*open : nullptr;
    }
    if (seat != nullptr) {
      seat->player_name = name;
      moved[previous] = seat->owner_id;
    }
  }
  next.settle_bases();
  m_lobby = std::move(next);

  const auto tokens = std::exchange(m_seat_tokens, {});
  for (auto& peer : m_peers) {
    if (peer->owner_id == 0 || peer->gone) {
      continue;
    }
    const auto seat = moved.find(peer->owner_id);
    if (seat == moved.end()) {
      reject(*peer, Failure::LobbyFull);
      continue;
    }
    const auto token = tokens.find(peer->owner_id);
    const QString kept = token != tokens.end() ? token->second : new_token();
    m_seat_tokens[seat->second] = kept;
    if (seat->second != peer->owner_id) {
      peer->owner_id = seat->second;
      peer->link->send(
          {MessageType::Welcome, {{"owner", seat->second}, {"token", kept}}, {}});
    }
  }
  broadcast_lobby();
}

auto HostSession::start() -> bool {
  if (m_start || m_lobby.start_blocker() != StartBlocker::None) {
    return false;
  }
  m_start = MatchStart{.lobby = m_lobby,
                       .owner_id = m_lobby.host_owner,
                       .seed = m_seed,
                       .input_delay = k_default_input_delay_ticks,
                       .checkpoint = {}};
  broadcast_lobby();
  for (auto& peer : m_peers) {
    if (peer->owner_id != 0 && !peer->gone) {
      peer->link->send(start_message({}));
    }
  }
  return true;
}

auto HostSession::start_message(const QByteArray& checkpoint) const -> Message {
  return {MessageType::Start,
          {{"lobby", m_start->lobby.to_json()},
           {"seed", QString::number(m_start->seed)},
           {"input_delay", static_cast<int>(m_start->input_delay)}},
          checkpoint};
}

void HostSession::attach(Game::Session::SessionContext& session,
                         CaptureCheckpoint capture) {
  if (!m_start) {
    return;
  }
  m_session = &session;
  m_capture = std::move(capture);
  session.commands().log().set_input_delay(m_start->input_delay);
  session.set_digest_interval(k_digest_interval_ticks);
  for (auto& peer : m_peers) {
    if (peer->owner_id != 0 && !peer->gone) {
      subscribe(*peer, session.clock().tick());
    }
  }
}

void HostSession::detach() {
  if (m_session == nullptr) {
    return;
  }
  for (auto& peer : m_peers) {
    unsubscribe(*peer);
  }
  m_session->commands().log().set_input_delay(0);
  m_session->set_digest_interval(0);
  m_session = nullptr;
  m_capture = {};
}

void HostSession::subscribe(Peer& peer, std::uint64_t after_tick) {
  unsubscribe(peer);
  peer.sink = m_session->commands().log().add_sink(
      after_tick, [outbox = peer.outbox](const Game::Command::LogEntry& entry) {
        // Checkpoints are large and each guest can make its own.
        if (std::holds_alternative<Game::Command::Checkpoint>(entry.payload)) {
          return;
        }
        const std::lock_guard lock(outbox->mutex);
        outbox->records.append(Game::Command::to_json(entry));
      });
}

void HostSession::unsubscribe(Peer& peer) {
  if (m_session != nullptr && peer.sink != 0) {
    m_session->commands().log().remove_sink(peer.sink);
  }
  peer.sink = 0;
}

void HostSession::flush(Peer& peer) {
  QJsonArray records;
  {
    const std::lock_guard lock(peer.outbox->mutex);
    records = std::exchange(peer.outbox->records, {});
  }
  for (qsizetype first = 0; first < records.size(); first += k_records_per_message) {
    QJsonArray batch;
    const auto end = std::min(records.size(), first + k_records_per_message);
    for (auto index = first; index < end; ++index) {
      batch.append(records.at(index));
    }
    peer.link->send({MessageType::Records, {{"records", batch}}, {}});
  }
}

void HostSession::drop(Peer& peer) {
  unsubscribe(peer);
  peer.link->close();
  if (!m_start && peer.owner_id != 0) {
    if (auto* seat = m_lobby.seat(peer.owner_id);
        seat != nullptr && seat->owner_id != m_lobby.host_owner) {
      seat->player_name.clear();
      seat->ready = false;
    }
    m_seat_tokens.erase(peer.owner_id);
  }
}

auto HostSession::everyone_loaded() const -> bool {
  if (!m_start) {
    return false;
  }
  // A player who is gone is not waited for; one still connected is.
  return std::ranges::all_of(m_peers, [](const auto& peer) {
    return peer->gone || peer->owner_id == 0 || peer->loaded;
  });
}

void HostSession::set_pause_vote(bool wanted) {
  m_wants_pause = wanted;
}

void HostSession::update_pause() {
  if (m_session == nullptr) {
    return;
  }
  // No player pauses alone: every connected player has to ask.
  const bool paused =
      m_wants_pause && std::ranges::all_of(m_peers, [](const auto& peer) {
        return peer->gone || peer->owner_id == 0 || peer->wants_pause;
      });
  if (paused != m_paused) {
    m_paused = paused;
    m_session->submit_clock_change({.paused = paused});
  }
}

auto HostSession::status() const -> MatchStatus {
  MatchStatus status;
  status.paused = m_paused;
  status.waiting_for_players = m_start.has_value() && !everyone_loaded();
  for (const auto& seat : m_lobby.seats) {
    if (!seat.taken()) {
      continue;
    }
    PlayerStatus player{.owner_id = seat.owner_id, .name = seat.player_name};
    if (seat.owner_id == m_lobby.host_owner) {
      player.loaded = m_session != nullptr;
      player.wants_pause = m_wants_pause;
    } else {
      const auto peer = std::ranges::find_if(m_peers, [&](const auto& entry) {
        return !entry->gone && entry->owner_id == seat.owner_id;
      });
      player.connected = peer != m_peers.end();
      if (player.connected) {
        player.loaded = (*peer)->loaded;
        player.wants_pause = (*peer)->wants_pause;
      }
    }
    status.players.push_back(std::move(player));
  }
  return status;
}

void HostSession::update_status() {
  if (!m_start) {
    return;
  }
  const auto current = status().to_json();
  if (current == m_sent_status) {
    return;
  }
  m_sent_status = current;
  broadcast({MessageType::Status, current, {}});
}

void HostSession::broadcast(const Message& message) {
  for (auto& peer : m_peers) {
    if (peer->owner_id != 0 && !peer->gone) {
      peer->link->send(message);
    }
  }
}

void HostSession::broadcast_lobby() {
  broadcast({MessageType::Lobby, m_lobby.to_json(), {}});
}

void HostSession::close() {
  for (auto& peer : m_peers) {
    flush(*peer);
    peer->link->send(
        {MessageType::Bye, {{"reason", static_cast<int>(Failure::HostLeft)}}, {}});
    peer->link->close();
  }
  detach();
  m_peers.clear();
}

} // namespace Game::Net
