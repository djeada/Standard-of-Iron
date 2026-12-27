#include "app/viewmodels/multiplayer_view_model.h"

#include <QClipboard>
#include <QDebug>
#include <QGuiApplication>
#include <QHostAddress>
#include <QNetworkInterface>
#include <QVariantList>

#include <algorithm>
#include <utility>

#include "app/core/client_context.h"
#include "game/mods/mod_registry.h"
#include "game/net/lobby_builder.h"
#include "game/net/tcp_link.h"
#include "game/session/session_context.h"

namespace App::ViewModels {

namespace {

constexpr int k_lobby_pump_milliseconds = 16;

// Container and virtual machine bridges lead nowhere for another player.
auto is_virtual_bridge(const QNetworkInterface& adapter) -> bool {
  const QString name = adapter.name();
  return name.startsWith(QLatin1String("docker")) ||
         name.startsWith(QLatin1String("br-")) ||
         name.startsWith(QLatin1String("veth")) ||
         name.startsWith(QLatin1String("virbr"));
}

// The addresses another player on the same network could type in.
auto local_addresses() -> QStringList {
  QStringList result;
  for (const auto& adapter : QNetworkInterface::allInterfaces()) {
    const auto flags = adapter.flags();
    if (!flags.testFlag(QNetworkInterface::IsRunning) ||
        flags.testFlag(QNetworkInterface::IsLoopBack) || is_virtual_bridge(adapter)) {
      continue;
    }
    for (const auto& entry : adapter.addressEntries()) {
      const auto address = entry.ip();
      if (address.protocol() == QAbstractSocket::IPv4Protocol &&
          !address.isLinkLocal()) {
        result.append(address.toString());
      }
    }
  }
  return result;
}

using Coordinator = App::Session::MultiplayerCoordinator;
using Game::Net::SeatKind;

auto phase_key(Coordinator::Phase phase) -> QString {
  switch (phase) {
  case Coordinator::Phase::Idle:
    return QStringLiteral("idle");
  case Coordinator::Phase::Connecting:
    return QStringLiteral("connecting");
  case Coordinator::Phase::Lobby:
    return QStringLiteral("lobby");
  case Coordinator::Phase::Starting:
    return QStringLiteral("starting");
  case Coordinator::Phase::Playing:
    return QStringLiteral("playing");
  case Coordinator::Phase::Ended:
    return QStringLiteral("ended");
  }
  return {};
}

auto role_key(Coordinator::Role role) -> QString {
  switch (role) {
  case Coordinator::Role::None:
    return {};
  case Coordinator::Role::Host:
    return QStringLiteral("host");
  case Coordinator::Role::Guest:
    return QStringLiteral("guest");
  }
  return {};
}

auto kind_key(SeatKind kind) -> QString {
  switch (kind) {
  case SeatKind::Human:
    return QStringLiteral("human");
  case SeatKind::Computer:
    return QStringLiteral("computer");
  case SeatKind::Closed:
    return QStringLiteral("closed");
  }
  return {};
}

auto valid_port(int port) -> bool {
  return port > 0 && port <= 65535;
}

} // namespace

MultiplayerViewModel::MultiplayerViewModel(const App::Core::ClientContext& context,
                                           App::Core::ClientHost& host,
                                           QObject* parent)
    : QObject(parent)
    , m_context(context)
    , m_host(host) {
  m_lobby_pump.setInterval(k_lobby_pump_milliseconds);
  connect(&m_lobby_pump, &QTimer::timeout, this, [this]() { pump_lobby(); });
  m_state = snapshot();
}

MultiplayerViewModel::~MultiplayerViewModel() = default;

auto MultiplayerViewModel::state() const -> QVariantMap {
  const std::lock_guard lock(m_state_mutex);
  return m_state;
}

auto MultiplayerViewModel::active() const -> bool {
  return state().value(QStringLiteral("phase")).toString() != QStringLiteral("idle");
}

auto MultiplayerViewModel::default_port() const -> int {
  return Game::Net::k_default_port;
}

void MultiplayerViewModel::remember_error(const QString& message) {
  m_error = message;
  publish();
}

auto MultiplayerViewModel::host(const QString& map_path,
                                const QString& name,
                                int port) -> bool {
  m_host.ensure_initialized();
  leave();
  const auto frame_lock = m_host.lock_frame();
  if (!valid_port(port)) {
    remember_error(tr("Choose a port between 1 and 65535."));
    return false;
  }
  if (m_context.session == nullptr) {
    return false;
  }
  QString why;
  auto lobby = Game::Net::lobby_for_map(map_path, name, &why);
  if (!lobby) {
    qWarning() << "Multiplayer: cannot host" << map_path << why;
    remember_error(tr("This battlefield cannot be played over the network."));
    return false;
  }
  if (!m_coordinator.host(std::move(*lobby),
                          name,
                          static_cast<std::uint16_t>(port),
                          m_context.session->rng_seed(),
                          &why)) {
    remember_error(Game::Mods::registry().has_active_mods()
                       ? why
                       : tr("Cannot open port %1: %2").arg(port).arg(why));
    return false;
  }
  m_name = name;
  m_local_addresses = local_addresses();
  m_error.clear();
  m_desync_logged = false;
  m_lobby_pump.start();
  publish();
  return true;
}

auto MultiplayerViewModel::join(const QString& address,
                                const QString& name,
                                int port) -> bool {
  m_host.ensure_initialized();
  leave();
  const auto frame_lock = m_host.lock_frame();
  if (address.trimmed().isEmpty() || !valid_port(port)) {
    remember_error(tr("Enter the host's address and a port between 1 and 65535."));
    return false;
  }
  m_name = name;
  m_address = address.trimmed();
  m_port = static_cast<std::uint16_t>(port);
  m_token.clear();
  m_error.clear();
  m_desync_logged = false;
  QString why;
  if (!m_coordinator.join(m_address, m_port, m_name, {}, &why)) {
    remember_error(why);
    return false;
  }
  m_lobby_pump.start();
  publish();
  return true;
}

auto MultiplayerViewModel::rejoin() -> bool {
  if (m_address.isEmpty() || m_token.isEmpty()) {
    return false;
  }
  const QString token = m_token;
  leave();
  const auto frame_lock = m_host.lock_frame();
  m_token = token;
  m_error.clear();
  m_desync_logged = false;
  QString why;
  if (!m_coordinator.join(m_address, m_port, m_name, token, &why)) {
    remember_error(why);
    return false;
  }
  m_lobby_pump.start();
  publish();
  return true;
}

void MultiplayerViewModel::leave() {
  const bool was_in_match = m_coordinator.in_match();
  release();
  if (was_in_match) {
    emit match_dropped();
  }
}

void MultiplayerViewModel::release() {
  if (m_coordinator.role() == Coordinator::Role::None) {
    return;
  }
  const auto frame_lock = m_host.lock_frame();
  m_coordinator.leave();
  m_lobby_pump.stop();
  m_error.clear();
  publish();
}

template <typename Edit>
void MultiplayerViewModel::edit_lobby(Edit&& edit) {
  const auto frame_lock = m_host.lock_frame();
  const auto* current = m_coordinator.lobby();
  if (m_coordinator.role() != Coordinator::Role::Host || current == nullptr ||
      m_coordinator.phase() != Coordinator::Phase::Lobby) {
    return;
  }
  Game::Net::Lobby next = *current;
  edit(next);
  // A change makes everyone confirm again, so re-picking what is already set
  // must not count as one.
  if (next.to_json() != current->to_json()) {
    m_coordinator.change_lobby(std::move(next));
  }
  publish();
}

void MultiplayerViewModel::set_map(const QString& map_path) {
  edit_lobby([this, &map_path](Game::Net::Lobby& lobby) {
    QString why;
    auto next = Game::Net::lobby_for_map(map_path, m_name, &why);
    if (!next) {
      qWarning() << "Multiplayer: cannot use" << map_path << why;
      m_error = tr("This battlefield cannot be played over the network.");
      return;
    }
    // Carry the sides over as the skirmish screen does when the map changes.
    const auto* previous_host = lobby.seat(lobby.host_owner);
    for (auto& seat : next->seats) {
      const bool host_seat = seat.owner_id == next->host_owner;
      const auto* before = host_seat ? previous_host : lobby.seat(seat.owner_id);
      if (before == nullptr) {
        continue;
      }
      if (!host_seat && before->owner_id != lobby.host_owner) {
        seat.kind = before->kind;
        seat.team_id = before->team_id;
        seat.difficulty = before->difficulty;
      }
    }
    // Keep a seat for everyone already in the lobby.
    auto missing = std::ranges::count_if(lobby.seats, [&lobby](const auto& seat) {
      return seat.taken() && seat.owner_id != lobby.host_owner;
    });
    missing -= std::ranges::count_if(next->seats, [&next](const auto& seat) {
      return seat.kind == SeatKind::Human && seat.owner_id != next->host_owner;
    });
    for (const auto wanted : {SeatKind::Closed, SeatKind::Computer}) {
      for (auto& seat : next->seats) {
        if (missing > 0 && seat.kind == wanted && seat.owner_id != next->host_owner) {
          seat.kind = SeatKind::Human;
          --missing;
        }
      }
    }
    next->settle_bases();
    for (const auto& seat : next->seats) {
      const auto* before =
          seat.owner_id == next->host_owner ? previous_host : lobby.seat(seat.owner_id);
      if (before != nullptr) {
        next->apply_choice(seat.owner_id,
                           {.nation_id = before->nation_id,
                            .commander = before->commander,
                            .color = before->color},
                           true);
      }
    }
    next->starting_gold = lobby.starting_gold;
    lobby = std::move(*next);
    m_error.clear();
  });
}

void MultiplayerViewModel::set_starting_gold(int gold) {
  edit_lobby([gold](Game::Net::Lobby& lobby) {
    lobby.starting_gold = std::clamp(gold, -1, 100000);
  });
}

void MultiplayerViewModel::set_seat_kind(int owner, const QString& kind) {
  edit_lobby([owner, &kind](Game::Net::Lobby& lobby) {
    auto* seat = lobby.seat(owner);
    if (seat == nullptr || owner == lobby.host_owner) {
      return;
    }
    if (kind == QStringLiteral("human")) {
      seat->kind = SeatKind::Human;
    } else if (kind == QStringLiteral("computer")) {
      seat->kind = SeatKind::Computer;
    } else {
      seat->kind = SeatKind::Closed;
    }
  });
}

void MultiplayerViewModel::choose(int owner, const Game::Net::SeatChoice& choice) {
  const auto frame_lock = m_host.lock_frame();
  m_coordinator.choose(owner, choice);
  publish();
}

void MultiplayerViewModel::set_seat_nation(int owner, const QString& nation_id) {
  choose(owner, {.nation_id = nation_id});
}

void MultiplayerViewModel::set_seat_commander(int owner, const QString& troop) {
  choose(owner, {.commander = troop});
}

void MultiplayerViewModel::set_seat_color(int owner, int color) {
  choose(owner, {.color = color});
}

void MultiplayerViewModel::set_seat_base(int owner, const QString& base_key) {
  choose(owner, {.base_key = base_key});
}

void MultiplayerViewModel::set_seat_team(int owner, int team) {
  edit_lobby([owner, team](Game::Net::Lobby& lobby) {
    if (auto* seat = lobby.seat(owner)) {
      seat->team_id = std::clamp(team, 1, Game::Net::k_max_seats);
    }
  });
}

void MultiplayerViewModel::set_seat_difficulty(int owner, const QString& difficulty) {
  edit_lobby([owner, &difficulty](Game::Net::Lobby& lobby) {
    if (auto* seat = lobby.seat(owner)) {
      seat->difficulty = difficulty;
    }
  });
}

void MultiplayerViewModel::set_ready(bool ready) {
  const auto frame_lock = m_host.lock_frame();
  m_coordinator.set_ready(ready);
  publish();
}

void MultiplayerViewModel::say(const QString& text) {
  const auto frame_lock = m_host.lock_frame();
  m_coordinator.say(text);
  publish();
}

auto MultiplayerViewModel::chat() const -> QVariantList {
  const std::lock_guard lock(m_state_mutex);
  return m_chat;
}

void MultiplayerViewModel::publish_chat() {
  const auto* log = m_coordinator.chat();
  const std::uint64_t revision = log != nullptr ? log->revision() : 0;
  if (revision == m_chat_revision) {
    return;
  }
  m_chat_revision = revision;
  QVariantList lines;
  if (log != nullptr) {
    const auto* lobby = m_coordinator.lobby();
    for (const auto& line : log->lines()) {
      const auto* seat = lobby != nullptr ? lobby->seat(line.owner_id) : nullptr;
      lines.append(QVariantMap{
          {QStringLiteral("color_hex"),
           seat != nullptr ? Game::Net::color_hex(seat->color) : QString{}},
          {QStringLiteral("id"), static_cast<double>(line.id)},
          {QStringLiteral("owner"), line.owner_id},
          {QStringLiteral("name"), line.name},
          {QStringLiteral("text"), line.text},
          {QStringLiteral("local"), line.owner_id == m_coordinator.local_owner()}});
    }
  }
  {
    const std::lock_guard lock(m_state_mutex);
    m_chat = std::move(lines);
  }
  QMetaObject::invokeMethod(
      this, &MultiplayerViewModel::chat_changed, Qt::QueuedConnection);
}

void MultiplayerViewModel::start() {
  {
    const auto frame_lock = m_host.lock_frame();
    if (!m_coordinator.start()) {
      return;
    }
    publish();
  }
  pump_lobby();
}

void MultiplayerViewModel::copy_to_clipboard(const QString& text) const {
  if (auto* clipboard = QGuiApplication::clipboard(); clipboard != nullptr) {
    clipboard->setText(text);
  }
}

void MultiplayerViewModel::pump_lobby() {
  std::optional<Game::Net::MatchStart> started;
  {
    const auto frame_lock = m_host.lock_frame();
    if (m_coordinator.attached()) {
      return;
    }
    m_coordinator.pump();
    started = m_coordinator.take_match_start();
    publish();
  }
  if (started) {
    emit match_ready(*started);
  }
}

void MultiplayerViewModel::match_attached() {
  m_lobby_pump.stop();
  publish();
}

void MultiplayerViewModel::pump_match() {
  m_coordinator.pump();
  if (const auto desync = m_coordinator.desync(); desync && !m_desync_logged) {
    m_desync_logged = true;
    qWarning() << "Multiplayer: games diverged at tick" << desync->tick << "in"
               << desync->subsystem << desync->player_name;
  }
  publish();
}

void MultiplayerViewModel::publish() {
  if (const auto token = m_coordinator.rejoin_token(); !token.isEmpty()) {
    m_token = token;
  }
  publish_chat();
  auto next = snapshot();
  {
    const std::lock_guard lock(m_state_mutex);
    if (next == m_state) {
      return;
    }
    m_state = std::move(next);
  }
  // May be called from the simulation thread; QML must hear it on its own.
  QMetaObject::invokeMethod(
      this, &MultiplayerViewModel::state_changed, Qt::QueuedConnection);
}

auto MultiplayerViewModel::snapshot() const -> QVariantMap {
  const auto phase = m_coordinator.phase();
  const auto failure = m_coordinator.failure();
  QString error = m_error;
  if (error.isEmpty() && failure != Game::Net::Failure::None) {
    error = failure_text(failure);
  }
  QVariantMap state{{QStringLiteral("phase"), phase_key(phase)},
                    {QStringLiteral("role"), role_key(m_coordinator.role())},
                    {QStringLiteral("error"), error},
                    {QStringLiteral("seat"), m_coordinator.local_owner()},
                    {QStringLiteral("port"), static_cast<int>(m_coordinator.port())},
                    {QStringLiteral("address"), m_address},
                    {QStringLiteral("local_addresses"), m_local_addresses},
                    // A seat is only kept once the match has begun.
                    {QStringLiteral("can_rejoin"),
                     phase == Coordinator::Phase::Ended && !m_token.isEmpty() &&
                         m_coordinator.in_match() &&
                         failure == Game::Net::Failure::ConnectionLost}};

  if (const auto* lobby = m_coordinator.lobby()) {
    QVariantList seats;
    for (const auto& seat : lobby->seats) {
      seats.append(QVariantMap{
          {QStringLiteral("owner"), seat.owner_id},
          {QStringLiteral("kind"), kind_key(seat.kind)},
          {QStringLiteral("name"), seat.player_name},
          {QStringLiteral("nation"), seat.nation_id},
          {QStringLiteral("nation_locked"), seat.nation_locked},
          {QStringLiteral("commander"), seat.commander},
          {QStringLiteral("color"), seat.color},
          {QStringLiteral("color_hex"), Game::Net::color_hex(seat.color)},
          {QStringLiteral("base"), seat.base_key},
          {QStringLiteral("team"), seat.team_id},
          {QStringLiteral("difficulty"), seat.difficulty},
          {QStringLiteral("ready"), seat.ready},
          {QStringLiteral("host"), seat.owner_id == lobby->host_owner},
          {QStringLiteral("local"), seat.owner_id == m_coordinator.local_owner()}});
    }
    const auto blocker = lobby->start_blocker();
    state.insert(QStringLiteral("map"), lobby->map);
    state.insert(QStringLiteral("starting_gold"), lobby->starting_gold);
    state.insert(QStringLiteral("seats"), seats);
    state.insert(QStringLiteral("can_start"), blocker == Game::Net::StartBlocker::None);
    state.insert(QStringLiteral("blocker"), blocker_text(blocker));
    state.insert(QStringLiteral("waiting_for_ready"),
                 blocker == Game::Net::StartBlocker::NotReady);
  }

  const auto status = m_coordinator.status();
  QVariantList players;
  for (const auto& player : status.players) {
    players.append(QVariantMap{{QStringLiteral("owner"), player.owner_id},
                               {QStringLiteral("name"), player.name},
                               {QStringLiteral("connected"), player.connected},
                               {QStringLiteral("loaded"), player.loaded},
                               {QStringLiteral("wants_pause"), player.wants_pause}});
  }
  state.insert(QStringLiteral("players"), players);
  state.insert(QStringLiteral("paused"), status.paused);
  state.insert(QStringLiteral("waiting"), status.waiting_for_players);
  state.insert(QStringLiteral("pause_vote"), m_coordinator.pause_vote());
  const auto desync = m_coordinator.desync();
  state.insert(QStringLiteral("desync_tick"),
               desync ? static_cast<double>(desync->tick) : -1.0);
  return state;
}

auto MultiplayerViewModel::failure_text(Game::Net::Failure failure) const -> QString {
  using Failure = Game::Net::Failure;
  switch (failure) {
  case Failure::None:
    return {};
  case Failure::Unreachable:
    return tr("The host could not be reached. Check the address, the port and the "
              "host's firewall.");
  case Failure::VersionMismatch:
    return tr("The host runs a different game version or operating system.");
  case Failure::ContentMismatch:
    return tr("The host's game files differ from yours.");
  case Failure::LobbyFull:
    return tr("The host has no free seat.");
  case Failure::AlreadyStarted:
    return tr("That match has already started.");
  case Failure::ConnectionLost:
    return tr("The connection to the host was lost.");
  case Failure::ProtocolError:
    return tr("The host sent something this game could not read.");
  case Failure::HostLeft:
    return tr("The host left, so the match is over.");
  case Failure::Desync:
    return tr("Your game and the host's no longer agree, so the match cannot go on.");
  }
  return {};
}

auto MultiplayerViewModel::blocker_text(Game::Net::StartBlocker blocker) const
    -> QString {
  using Blocker = Game::Net::StartBlocker;
  switch (blocker) {
  case Blocker::None:
    return {};
  case Blocker::NoMap:
    return tr("Choose a battlefield.");
  case Blocker::OpenSeat:
    return tr("Waiting for a player to join. Close the seat or give it to the "
              "computer to start without one.");
  case Blocker::TooFewPlayers:
    return tr("At least two seats must be filled.");
  case Blocker::OneTeam:
    return tr("At least two teams are needed.");
  case Blocker::NoBase:
    return tr("Every player in play needs a starting base.");
  case Blocker::NotReady:
    return tr("Waiting for every player to be ready.");
  }
  return {};
}

} // namespace App::ViewModels
