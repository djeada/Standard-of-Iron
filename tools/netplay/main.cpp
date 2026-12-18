// soi_netplay: play a networked skirmish with no window.
//
// `host` and `join` run a real lockstep peer that listens for one-line commands
// on a local control port; `send` delivers one command and prints the reply.
// A script or an agent plays a match by calling `send` repeatedly.

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QStringList>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <optional>
#include <set>
#include <string>

#include "animation/bpat/bpat_registry.h"
#include "game/command/command_queue.h"
#include "game/command/command_validator.h"
#include "game/core/world.h"
#include "game/map/map_context.h"
#include "game/map/map_definition.h"
#include "game/mission/skirmish_setup.h"
#include "game/net/guest_session.h"
#include "game/net/host_session.h"
#include "game/net/lobby_builder.h"
#include "game/net/tcp_link.h"
#include "game/save/replay_checkpoint.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/session/world_digest.h"
#include "game/systems/global_stats_registry.h"
#include "game/systems/nation_id.h"
#include "game/systems/runtime_system_registry.h"
#include "game/systems/victory_service.h"
#include "match_view.h"
#include "utils/resource_utils.h"

namespace {

using Game::Net::GuestSession;
using Game::Net::HostSession;
using Game::Net::Lobby;
using Game::Net::SeatKind;

constexpr std::uint16_t k_default_control_port = 47700;
constexpr int k_frame_milliseconds = 8;
constexpr double k_longest_wait_seconds = 600.0;
constexpr int k_remembered_rejections = 20;

struct Options {
  QString mode;
  QString map = QStringLiteral("assets/maps/map_forest.json");
  QString address = QStringLiteral("127.0.0.1");
  QString name;
  QString nation;
  QString rejoin;
  QString difficulty = QStringLiteral("normal");
  std::uint16_t port = Game::Net::k_default_port;
  std::uint16_t control = k_default_control_port;
  std::set<int> computers;
  std::set<int> allies;
  int starting_gold = -1;
  std::uint64_t seed = Game::Session::SessionContext::Config{}.rng_seed;
  bool think_pause = false;
  bool manual_start = false;
  bool solo = false;
};

void usage() {
  std::fputs(
      "usage: soi_netplay host [--map path] [--port p] [--control p] [--name n]\n"
      "                        [--nation id] [--computer seat]... [--difficulty d]\n"
      "                        [--ally seat]... [--gold n] [--seed n] [--think-pause]"
      " [--manual-start] [--solo]\n"
      "       soi_netplay join [--address host] [--port p] [--control p] [--name n]\n"
      "                        [--nation id] [--think-pause] [--rejoin token]\n"
      "       soi_netplay send <control port> <command...>\n"
      "Run it from the repository root so the assets are found.\n",
      stderr);
}

auto parse(const QStringList& args, Options& out) -> bool {
  out.mode = args.value(1);
  if (out.mode != QLatin1String("host") && out.mode != QLatin1String("join")) {
    return false;
  }
  for (int i = 2; i < args.size(); ++i) {
    const QString& arg = args[i];
    if (arg == QLatin1String("--think-pause")) {
      out.think_pause = true;
      continue;
    }
    if (arg == QLatin1String("--manual-start")) {
      out.manual_start = true;
      continue;
    }
    if (arg == QLatin1String("--solo")) {
      out.solo = true;
      continue;
    }
    if (i + 1 >= args.size()) {
      return false;
    }
    const QString value = args[++i];
    if (arg == QLatin1String("--map")) {
      out.map = value;
    } else if (arg == QLatin1String("--address")) {
      out.address = value;
    } else if (arg == QLatin1String("--name")) {
      out.name = value;
    } else if (arg == QLatin1String("--rejoin")) {
      out.rejoin = value;
    } else if (arg == QLatin1String("--nation")) {
      out.nation = value;
    } else if (arg == QLatin1String("--difficulty")) {
      out.difficulty = value;
    } else if (arg == QLatin1String("--port")) {
      out.port = static_cast<std::uint16_t>(value.toUInt());
    } else if (arg == QLatin1String("--control")) {
      out.control = static_cast<std::uint16_t>(value.toUInt());
    } else if (arg == QLatin1String("--computer")) {
      out.computers.insert(value.toInt());
    } else if (arg == QLatin1String("--ally")) {
      out.allies.insert(value.toInt());
    } else if (arg == QLatin1String("--gold")) {
      out.starting_gold = value.toInt();
    } else if (arg == QLatin1String("--seed")) {
      out.seed = value.toULongLong();
    } else {
      return false;
    }
  }
  if (out.name.isEmpty()) {
    out.name = out.mode == QLatin1String("host") ? QStringLiteral("Host")
                                                 : QStringLiteral("Guest");
  }
  return true;
}

// The shared opening lobby, with computers in the seats that were asked for and
// the first other seat left open for a player unless the match is solo.
auto make_lobby(const Options& options, QString& why) -> std::optional<Lobby> {
  auto lobby = Game::Net::lobby_for_map(options.map, options.name, &why);
  if (!lobby) {
    return std::nullopt;
  }
  lobby->starting_gold = options.starting_gold;
  bool guest_seat_open = false;
  for (auto& seat : lobby->seats) {
    if (seat.owner_id == lobby->host_owner) {
      if (!options.nation.isEmpty()) {
        seat.nation_id = options.nation;
      }
    } else if (options.computers.contains(seat.owner_id)) {
      seat.kind = Game::Net::SeatKind::Computer;
      seat.difficulty = options.difficulty;
    } else if (!guest_seat_open && !options.solo) {
      seat.kind = Game::Net::SeatKind::Human;
      guest_seat_open = true;
    } else {
      seat.kind = Game::Net::SeatKind::Closed;
    }
  }
  const auto* host_seat = lobby->seat(lobby->host_owner);
  for (auto& seat : lobby->seats) {
    if (host_seat != nullptr && options.allies.contains(seat.owner_id)) {
      seat.team_id = host_seat->team_id;
    }
  }
  return lobby;
}

auto blocker_name(Game::Net::StartBlocker blocker) -> QString {
  using Blocker = Game::Net::StartBlocker;
  switch (blocker) {
  case Blocker::None:
    return QStringLiteral("none");
  case Blocker::NoMap:
    return QStringLiteral("no map");
  case Blocker::OpenSeat:
    return QStringLiteral("a seat is waiting for a player");
  case Blocker::TooFewPlayers:
    return QStringLiteral("too few players");
  case Blocker::OneTeam:
    return QStringLiteral("only one team");
  case Blocker::NoBase:
    return QStringLiteral("a player has no starting base");
  case Blocker::NotReady:
    return QStringLiteral("a player is not ready");
  }
  return {};
}

auto failure_name(Game::Net::Failure failure) -> QString {
  using Failure = Game::Net::Failure;
  switch (failure) {
  case Failure::None:
    return QStringLiteral("none");
  case Failure::Unreachable:
    return QStringLiteral("host unreachable");
  case Failure::VersionMismatch:
    return QStringLiteral("different game version");
  case Failure::ContentMismatch:
    return QStringLiteral("different game content");
  case Failure::LobbyFull:
    return QStringLiteral("lobby full");
  case Failure::AlreadyStarted:
    return QStringLiteral("match already started");
  case Failure::ConnectionLost:
    return QStringLiteral("connection lost");
  case Failure::ProtocolError:
    return QStringLiteral("protocol error");
  case Failure::HostLeft:
    return QStringLiteral("host left");
  case Failure::Desync:
    return QStringLiteral("games diverged");
  }
  return {};
}

const char* const k_help =
    "status | lobby | nation <id> | ready | unready | start\n"
    "say <text> | chat\n"
    "me | units [mine|enemy|all] | buildings [mine|enemy|all] | roster <building>\n"
    "move <ids> <x> <z> | attackmove <ids> <x> <z> | attack <ids> <target>\n"
    "stop <ids> | hold <ids> [off] | gather <ids> wood|stone|iron|food|any|off\n"
    "build <builder ids> <type> <x> <z> | repair <builder ids> <building>\n"
    "produce <building> <troop> [count] | rally <building> <x> <z>\n"
    "wait <seconds> | pause | resume | quit\n"
    "<ids> is a list such as 3,7 or a troop type, army or all.\n"
    "Buildable: home farm barracks defense_tower temple marketplace\n"
    "mercenary_camp. A build reply states the cost and where it went, which is\n"
    "the nearest clear ground. Refused orders are listed in status.\n"
    "gather sets what builders prefer; they take other work if none is left.\n"
    "wait ends early when another player says something and lists it.\n"
    "troops counts soldiers against the army limit. manpower is the recruits a\n"
    "building has ready; homes send civilians to refill the barracks. roster\n"
    "gives each recruit's price. lobby, nation, ready and start work only\n"
    "before the match. wait also lists what you lost since your last wait.";

class Peer : public QObject {
public:
  explicit Peer(Options options)
      : m_options(std::move(options))
      , m_session(Game::Session::SessionContext::Config{.rng_seed = m_options.seed})
      , m_active(m_session)
      , m_victory({.stats = m_session.stats(),
                   .owners = m_session.owners(),
                   .nations = m_session.nations(),
                   .economy = m_session.economy()}) {
    m_session.stats().initialize();
    Game::Systems::register_runtime_systems(m_session.world());
    m_session.commands().set_rejection_observer(
        [this](const Game::Command::Command& command, Game::Command::Rejection reason) {
          if (!m_view || command.owner_id != m_owner) {
            return;
          }
          m_rejections.append(
              QStringLiteral("tick %1: %2 refused (%3)")
                  .arg(m_session.clock().tick())
                  .arg(QLatin1String(Game::Command::payload_name(command.payload)))
                  .arg(QLatin1String(Game::Command::rejection_name(reason))));
          while (m_rejections.size() > k_remembered_rejections) {
            m_rejections.removeFirst();
          }
        });
  }

  auto open() -> bool {
    if (m_options.mode == QLatin1String("host")) {
      QString why;
      auto lobby = make_lobby(m_options, why);
      if (!lobby) {
        std::fprintf(stderr, "soi_netplay: %s\n", qPrintable(why));
        return false;
      }
      m_owner = lobby->host_owner;
      if (!m_listener.listen(m_options.port)) {
        std::fprintf(
            stderr, "soi_netplay: cannot listen: %s\n", qPrintable(m_listener.error()));
        return false;
      }
      m_host = std::make_unique<HostSession>(std::move(*lobby),
                                             m_options.name,
                                             Game::Net::Identity::current(),
                                             m_options.seed);
      std::printf("soi_netplay: hosting on port %u\n", m_listener.port());
    } else {
      m_guest = std::make_unique<GuestSession>(
          Game::Net::connect_tcp(m_options.address, m_options.port),
          m_options.name,
          Game::Net::Identity::current(),
          m_options.rejoin);
    }
    if (!m_control.listen(QHostAddress::LocalHost, m_options.control)) {
      std::fprintf(stderr,
                   "soi_netplay: cannot open control port: %s\n",
                   qPrintable(m_control.errorString()));
      return false;
    }
    std::printf("soi_netplay: control port %u\n", m_control.serverPort());
    std::fflush(stdout);
    connect(&m_control, &QTcpServer::newConnection, this, [this]() { accept(); });
    connect(&m_frame, &QTimer::timeout, this, [this]() { frame(); });
    m_frame_clock.start();
    m_frame.start(k_frame_milliseconds);
    return true;
  }

private:
  struct Waiting {
    QPointer<QTcpSocket> socket;
    std::uint64_t until_tick = 0;
    Netplay::MatchView::Holdings before;
    QElapsedTimer stalled;
    std::uint64_t last_tick = 0;
  };

  void accept() {
    while (auto* socket = m_control.nextPendingConnection()) {
      connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
      connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
        if (!socket->canReadLine()) {
          return;
        }
        const auto line = QString::fromUtf8(socket->readLine()).simplified();
        handle(socket, line.split(' ', Qt::SkipEmptyParts));
      });
    }
  }

  static void reply(QTcpSocket* socket, const QJsonObject& body) {
    socket->write(QJsonDocument(body).toJson(QJsonDocument::Compact) + '\n');
    socket->disconnectFromHost();
  }

  [[nodiscard]] auto lobby() const -> const Lobby& {
    return m_host ? m_host->lobby() : m_guest->lobby();
  }

  [[nodiscard]] auto match_status() const -> Game::Net::MatchStatus {
    return m_host ? m_host->status() : m_guest->status();
  }

  [[nodiscard]] auto ended() const -> bool {
    return m_guest && m_guest->phase() == GuestSession::Phase::Ended;
  }

  [[nodiscard]] auto chat_log() const -> const Game::Net::ChatLog& {
    return m_host ? m_host->chat() : m_guest->chat();
  }

  // Lines other players said since `wait` last reported them.
  [[nodiscard]] auto unheard() const -> QJsonArray {
    QJsonArray lines;
    for (const auto& line : chat_log().lines()) {
      if (line.id > m_heard && line.owner_id != m_owner) {
        lines.append(QJsonObject{{"name", line.name}, {"text", line.text}});
      }
    }
    return lines;
  }

  [[nodiscard]] auto status() -> QJsonObject {
    QJsonObject body{{"ok", true},
                     {"role", m_options.mode},
                     {"seat", m_owner},
                     {"phase",
                      ended()                    ? "ended"
                      : m_victory.is_game_over() ? "over"
                      : m_view                   ? "playing"
                                                 : "lobby"},
                     {"tick", static_cast<qint64>(m_session.clock().tick())},
                     {"seconds",
                      static_cast<int>(static_cast<double>(m_session.clock().tick()) *
                                       m_session.clock().tick_seconds())}};
    if (m_guest) {
      body["failure"] = failure_name(m_guest->failure());
      body["rejoin_token"] = m_guest->rejoin_token();
    }
    // Peers at the same tick must report the same value.
    if (m_view) {
      body["digest"] = QString::number(Game::Session::session_digest(m_session), 16);
    }
    const auto& desync = m_host ? m_host->desync() : m_guest->desync();
    if (desync) {
      body["desync"] =
          QStringLiteral("tick %1 in %2").arg(desync->tick).arg(desync->subsystem);
    }
    if (m_view) {
      const auto state = m_victory.get_victory_state();
      body["result"] = state.isEmpty() ? QStringLiteral("undecided") : state;
      body["match"] = match_status().to_json();
      body["rejections"] = QJsonArray::fromStringList(m_rejections);
      body["map_size"] =
          QStringLiteral("%1x%2 centred on 0,0").arg(m_width).arg(m_height);
    }
    return body;
  }

  void handle(QTcpSocket* socket, const QStringList& words) {
    const QString verb = words.value(0);
    if (verb == QLatin1String("help")) {
      reply(socket, {{"ok", true}, {"help", QLatin1String(k_help)}});
    } else if (verb == QLatin1String("status")) {
      reply(socket, status());
    } else if (verb == QLatin1String("quit")) {
      reply(socket, {{"ok", true}});
      if (m_host) {
        m_host->close();
      } else {
        m_guest->leave();
      }
      QTimer::singleShot(200, qApp, &QCoreApplication::quit);
    } else if (verb == QLatin1String("lobby")) {
      QJsonObject body{{"ok", true}, {"lobby", lobby().to_json()}};
      if (m_host) {
        body["blocker"] = blocker_name(m_host->lobby().start_blocker());
      }
      reply(socket, body);
    } else if (verb == QLatin1String("say")) {
      const QString text = words.mid(1).join(QLatin1Char(' '));
      if (m_host) {
        m_host->say(text);
      } else {
        m_guest->say(text);
      }
      reply(socket, {{"ok", true}});
    } else if (verb == QLatin1String("chat")) {
      QJsonArray lines;
      for (const auto& line : chat_log().lines()) {
        lines.append(QJsonObject{{"name", line.name}, {"text", line.text}});
      }
      // Read here, so `wait` has nothing left to say about these.
      m_heard = chat_log().revision();
      reply(socket, {{"ok", true}, {"chat", lines}});
    } else if (verb == QLatin1String("nation") || verb == QLatin1String("ready") ||
               verb == QLatin1String("unready") || verb == QLatin1String("start")) {
      reply(socket, lobby_command(words));
    } else if (!m_view) {
      reply(socket, {{"ok", false}, {"error", "the match has not started"}});
    } else if (verb == QLatin1String("me")) {
      reply(socket, m_view->resources());
    } else if (verb == QLatin1String("units")) {
      reply(socket, m_view->units(words.value(1)));
    } else if (verb == QLatin1String("buildings")) {
      reply(socket, m_view->buildings(words.value(1)));
    } else if (verb == QLatin1String("roster")) {
      reply(socket, m_view->roster(words.value(1)));
    } else if (verb == QLatin1String("pause") || verb == QLatin1String("resume")) {
      m_wants_pause = verb == QLatin1String("pause");
      reply(socket, status());
    } else if (verb == QLatin1String("wait")) {
      wait(socket, words.value(1));
    } else {
      reply(socket, m_view->order(words));
    }
  }

  auto lobby_command(const QStringList& words) -> QJsonObject {
    const QString verb = words.value(0);
    if (m_view) {
      return {{"ok", false}, {"error", "the match is already running"}};
    }
    if (verb == QLatin1String("start")) {
      if (!m_host) {
        return {{"ok", false}, {"error", "only the host starts the match"}};
      }
      if (!m_host->start()) {
        return {{"ok", false},
                {"error", blocker_name(m_host->lobby().start_blocker())}};
      }
      return {{"ok", true}};
    }
    if (verb == QLatin1String("nation")) {
      if (!Game::Systems::nation_id_from_string(words.value(1).toStdString())) {
        return {{"ok", false}, {"error", "nations: roman_republic, carthage"}};
      }
      m_options.nation = words.value(1);
    } else {
      m_ready = verb == QLatin1String("ready");
    }
    Game::Net::SeatChoice choice;
    if (verb == QLatin1String("nation")) {
      choice.nation_id = m_options.nation;
    }
    if (m_guest) {
      m_guest->choose(choice);
      m_guest->set_ready(m_ready);
    } else {
      m_host->choose(m_host->lobby().host_owner, choice);
      m_host->set_ready(m_ready);
    }
    return {{"ok", true}};
  }

  // Lets the battle run, then answers; early if the battle turns on this seat.
  void wait(QTcpSocket* socket, const QString& seconds) {
    bool ok = false;
    const double wanted = seconds.toDouble(&ok);
    if (!ok || wanted <= 0.0 || wanted > k_longest_wait_seconds) {
      reply(socket, {{"ok", false}, {"error", "wait <seconds>"}});
      return;
    }
    if (m_waiting) {
      reply(socket, {{"ok", false}, {"error", "already waiting"}});
      return;
    }
    m_waiting = Waiting{.socket = socket,
                        .until_tick = m_session.clock().tick() +
                                      static_cast<std::uint64_t>(
                                          wanted / m_session.clock().tick_seconds()),
                        .before = m_view->holdings(),
                        .stalled = {},
                        .last_tick = m_session.clock().tick()};
    m_waiting->stalled.start();
  }

  void finish_wait() {
    if (!m_waiting) {
      return;
    }
    if (m_waiting->socket.isNull()) {
      m_waiting.reset();
      return;
    }
    const auto tick = m_session.clock().tick();
    if (tick != m_waiting->last_tick) {
      m_waiting->last_tick = tick;
      m_waiting->stalled.restart();
    }
    const auto now = m_view->holdings();
    // Health is compared unit by unit, so fresh recruits cannot hide a loss.
    const bool hurt = std::ranges::any_of(m_waiting->before, [&now](const auto& entry) {
      const auto found = now.find(entry.first);
      return found == now.end() || found->second.health < entry.second.health;
    });
    const auto messages = unheard();
    QString reason;
    if (ended()) {
      reason = QStringLiteral("match ended");
    } else if (m_victory.is_game_over()) {
      reason = QStringLiteral("game over");
    } else if (!messages.isEmpty()) {
      reason = QStringLiteral("a message arrived");
    } else if (!m_alarmed && hurt) {
      reason = QStringLiteral("your forces are taking damage");
      m_alarmed = true;
    } else if (tick >= m_waiting->until_tick) {
      reason = QStringLiteral("time passed");
      m_alarmed = hurt;
    } else if (m_waiting->stalled.elapsed() > 30000) {
      reason = QStringLiteral("the clock is not moving");
    } else {
      return;
    }
    // The clock also runs while the other player waits, so losses are counted
    // from the last report rather than from the start of this wait.
    QJsonArray lost;
    for (const auto& [id, holding] : m_reported) {
      if (!now.contains(id)) {
        lost.append(
            QJsonObject{{"id", static_cast<qint64>(id)}, {"type", holding.type}});
      }
    }
    m_reported = now;
    auto body = status();
    body["reason"] = reason;
    body["lost"] = lost;
    body["messages"] = messages;
    m_heard = chat_log().revision();
    reply(m_waiting->socket, body);
    m_waiting.reset();
  }

  [[nodiscard]] auto load(const Game::Net::MatchStart& start) -> bool {
    const QString resolved = Utils::Resources::resolve_resource_path(start.lobby.map);
    if (Game::Net::hash_map_file(resolved) != start.lobby.map_hash) {
      std::fputs("soi_netplay: this installation's map differs from the host's\n",
                 stderr);
      return false;
    }
    std::optional<int> gold;
    if (start.lobby.starting_gold >= 0) {
      gold = start.lobby.starting_gold;
    }
    const auto result =
        Game::Mission::set_up_skirmish(m_session,
                                       {.map_path = resolved,
                                        .player_configs = start.lobby.player_configs(),
                                        .local_owner = start.owner_id,
                                        .anchor_owner = start.lobby.host_owner,
                                        .starting_gold = gold,
                                        .seed = start.seed},
                                       &m_victory);
    if (!result.ok) {
      std::fprintf(stderr, "soi_netplay: %s\n", qPrintable(result.error));
      return false;
    }
    m_owner = start.owner_id;
    m_width =
        static_cast<int>(static_cast<float>(result.grid_width) * result.tile_size);
    m_height =
        static_cast<int>(static_cast<float>(result.grid_height) * result.tile_size);
    return true;
  }

  void frame() {
    // Retain the fraction of a millisecond between timer events.
    const auto now_ns = m_frame_clock.nsecsElapsed();
    const double elapsed = static_cast<double>(now_ns - m_previous_ns) / 1.0e9;
    m_previous_ns = now_ns;
    if (m_host) {
      while (auto link = m_listener.accept()) {
        m_host->add_link(std::move(link));
      }
      m_host->pump();
      if (!m_view) {
        const auto* mine = m_host->lobby().seat(m_host->lobby().host_owner);
        if (m_ready && mine != nullptr && !mine->ready) {
          m_host->set_ready(true);
        }
        if (!m_options.manual_start) {
          (void)m_host->start();
        }
        if (const auto& start = m_host->match_start()) {
          if (!load(*start)) {
            QCoreApplication::exit(2);
            return;
          }
          m_host->attach(m_session, [this]() {
            return Game::Save::capture_replay_checkpoint(m_session);
          });
          m_view.emplace(m_session, m_owner);
          m_reported = m_view->holdings();
        }
      }
    } else {
      m_guest->pump();
      if (!m_view && m_guest->phase() == GuestSession::Phase::Lobby) {
        const auto* seat = m_guest->lobby().seat(m_guest->owner_id());
        if (seat != nullptr && m_ready && !seat->ready &&
            m_ready_asked.elapsed_or_invalid()) {
          if (!m_options.nation.isEmpty()) {
            m_guest->choose({.nation_id = m_options.nation});
          }
          m_guest->set_ready(true);
          m_ready_asked.restart();
        }
      }
      if (!m_view && m_guest->phase() == GuestSession::Phase::Starting) {
        if (!load(*m_guest->match_start()) || !m_guest->attach(m_session)) {
          QCoreApplication::exit(2);
          return;
        }
        m_view.emplace(m_session, m_owner);
        m_reported = m_view->holdings();
      }
    }
    if (m_view) {
      advance(elapsed);
      finish_wait();
    }
  }

  void advance(double elapsed) {
    const bool pause =
        m_wants_pause || (m_options.think_pause && !m_waiting.has_value());
    if (m_host) {
      m_host->set_pause_vote(pause);
      if (!m_host->everyone_loaded()) {
        return;
      }
    } else {
      m_guest->set_pause_vote(pause);
    }
    constexpr int k_steps_per_frame = 8;
    m_session.advance(elapsed,
                      k_steps_per_frame,
                      Game::Session::SessionContext::OverloadPolicy::DiscardBacklog,
                      [this](float step) {
                        m_session.world().update(step);
                        m_victory.update(m_session.world(), step);
                      });
    if (m_session.clock().paused()) {
      m_session.service_stopped_clock();
    }
  }

  // Resends a readiness request only after the host had time to answer.
  struct Throttle {
    QElapsedTimer timer;
    [[nodiscard]] auto elapsed_or_invalid() const -> bool {
      return !timer.isValid() || timer.elapsed() > 500;
    }
    void restart() { timer.start(); }
  };

  Options m_options;
  Game::Session::SessionContext m_session;
  Game::Session::ScopedSession m_active;
  Game::Systems::VictoryService m_victory;
  Game::Net::TcpListener m_listener;
  std::unique_ptr<HostSession> m_host;
  std::unique_ptr<GuestSession> m_guest;
  std::optional<Netplay::MatchView> m_view;
  std::optional<Waiting> m_waiting;
  Netplay::MatchView::Holdings m_reported;
  QTcpServer m_control;
  QTimer m_frame;
  QElapsedTimer m_frame_clock;
  qint64 m_previous_ns{0};
  QStringList m_rejections;
  std::uint64_t m_heard = 0;
  Throttle m_ready_asked;
  int m_owner = 0;
  int m_width = 0;
  int m_height = 0;
  bool m_ready = true;
  bool m_wants_pause = false;
  bool m_alarmed = false;
};

auto send(const QStringList& args) -> int {
  if (args.size() < 4) {
    usage();
    return 2;
  }
  QTcpSocket socket;
  socket.connectToHost(QHostAddress(QHostAddress::LocalHost),
                       static_cast<std::uint16_t>(args[2].toUInt()));
  if (!socket.waitForConnected(3000)) {
    std::fputs("soi_netplay: no player is listening on that port\n", stderr);
    return 2;
  }
  socket.write(args.mid(3).join(' ').toUtf8() + '\n');
  QByteArray answer;
  QElapsedTimer timer;
  timer.start();
  const auto longest = static_cast<qint64>(k_longest_wait_seconds + 60.0) * 1000;
  while (!answer.endsWith('\n') && timer.elapsed() < longest) {
    if (!socket.waitForReadyRead(1000) &&
        socket.state() == QAbstractSocket::UnconnectedState) {
      break;
    }
    answer += socket.readAll();
  }
  answer += socket.readAll();
  std::fwrite(answer.constData(), 1, static_cast<std::size_t>(answer.size()), stdout);
  return answer.contains("\"ok\":true") ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
  QCoreApplication app(argc, argv);
  const QStringList args = app.arguments();
  if (args.value(1) == QLatin1String("send")) {
    return send(args);
  }
  Options options;
  if (!parse(args, options)) {
    usage();
    return 2;
  }
  // Melee hit tests sample the baked weapon sockets even without a renderer.
  // Load just the two poses used by weapon_trace_baked before joining lockstep.
  namespace Bpat = Render::Creature::Bpat;
  auto& poses = Bpat::BpatRegistry::instance();
  const auto root =
      Utils::Resources::resolve_resource_path(QStringLiteral(":/assets/creatures"));
  if (!poses.load_species(
          Bpat::k_species_humanoid_sword,
          (root + QStringLiteral("/humanoid_sword.bpat")).toStdString()) ||
      !poses.load_species(
          Bpat::k_species_humanoid_spear,
          (root + QStringLiteral("/humanoid_spear.bpat")).toStdString())) {
    std::fprintf(stderr,
                 "soi_netplay: cannot load melee poses from %s: %s\n",
                 qPrintable(root),
                 std::string(poses.last_error()).c_str());
    return 2;
  }
  Peer peer(std::move(options));
  if (!peer.open()) {
    return 2;
  }
  return app.exec();
}
