#include <QElapsedTimer>
#include <QFile>
#include <QString>
#include <QTemporaryDir>
#include <QThread>
#include <QVector3D>

#include <functional>
#include <gtest/gtest.h>

#include "app/session/multiplayer_coordinator.h"
#include "game/command/command_queue.h"
#include "game/core/component_core.h"
#include "game/core/world.h"
#include "game/mission/skirmish_setup.h"
#include "game/net/guest_session.h"
#include "game/net/host_session.h"
#include "game/net/lobby_builder.h"
#include "game/net/protocol.h"
#include "game/save/replay_checkpoint.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/session/world_digest.h"
#include "game/systems/global_stats_registry.h"
#include "game/systems/runtime_system_registry.h"
#include "game/systems/victory_service.h"
#include "utils/resource_utils.h"

namespace {

using App::Session::MultiplayerCoordinator;
using Game::Net::Lobby;
using Game::Session::SessionContext;

constexpr const char* k_map = ":/assets/maps/map_forest.json";

auto forest_lobby() -> Lobby {
  QString error;
  auto lobby = Game::Net::lobby_for_map(
      QString::fromLatin1(k_map), QStringLiteral("Host"), &error);
  EXPECT_TRUE(lobby.has_value()) << error.toStdString();
  return lobby.value_or(Lobby{});
}

// One game's worth of simulation, loaded the way a player's would be.
struct Peer {
  SessionContext session;
  Game::Systems::VictoryService victory{{.stats = session.stats(),
                                         .owners = session.owners(),
                                         .nations = session.nations(),
                                         .economy = session.economy()}};

  Peer() {
    const Game::Session::ScopedSession active(session);
    session.stats().initialize();
    Game::Systems::register_runtime_systems(session.world());
  }

  [[nodiscard]] auto load(const Game::Net::MatchStart& start) -> bool {
    const Game::Session::ScopedSession active(session);
    return Game::Mission::set_up_skirmish(
               session,
               {.map_path = Utils::Resources::resolve_resource_path(start.lobby.map),
                .player_configs = start.lobby.player_configs(),
                .local_owner = start.owner_id,
                .anchor_owner = start.lobby.host_owner,
                .starting_gold = std::nullopt,
                .seed = start.seed},
               &victory)
        .ok;
  }

  [[nodiscard]] auto capture() -> QByteArray {
    return Game::Save::capture_replay_checkpoint(session);
  }

  void advance(MultiplayerCoordinator& match) {
    const Game::Session::ScopedSession active(session);
    match.pump();
    if (!match.may_tick()) {
      return;
    }
    session.advance(session.clock().tick_seconds(),
                    4,
                    SessionContext::OverloadPolicy::DiscardBacklog,
                    [this](float step) {
                      session.world().update(step);
                      victory.update(session.world(), step);
                    });
    if (session.clock().paused()) {
      session.service_stopped_clock();
    }
  }

  [[nodiscard]] auto first_unit_of(int owner) -> Engine::Core::EntityID {
    for (auto [id, unit] : session.world().view<const Engine::Core::UnitComponent>()) {
      if (unit.owner_id == owner &&
          unit.spawn_type == Game::Units::SpawnType::Builder) {
        return id;
      }
    }
    return 0;
  }
};

auto wait_for(const std::function<bool()>& done,
              const std::function<void()>& step) -> bool {
  QElapsedTimer timer;
  timer.start();
  while (!done()) {
    if (timer.elapsed() > 60000) {
      return false;
    }
    step();
    QThread::usleep(200);
  }
  return true;
}

struct Pair {
  Peer host_game;
  Peer guest_game;
  MultiplayerCoordinator host;
  MultiplayerCoordinator guest;

  void step() {
    host_game.advance(host);
    guest_game.advance(guest);
  }

  [[nodiscard]] auto open_lobby() -> bool {
    QString error;
    if (!host.host(forest_lobby(),
                   QStringLiteral("Host"),
                   0,
                   host_game.session.rng_seed(),
                   &error)) {
      return false;
    }
    guest.join(QStringLiteral("127.0.0.1"), host.port(), QStringLiteral("Guest"), {});
    return wait_for(
        [this] { return guest.phase() == MultiplayerCoordinator::Phase::Lobby; },
        [this] { step(); });
  }

  [[nodiscard]] auto begin_match() -> bool {
    guest.request_seat(QStringLiteral("carthage"), true);
    if (!wait_for([this] { return host.start(); }, [this] { step(); })) {
      return false;
    }
    if (!wait_for(
            [this] { return guest.phase() == MultiplayerCoordinator::Phase::Starting; },
            [this] { step(); })) {
      return false;
    }
    const auto host_start = host.take_match_start();
    const auto guest_start = guest.take_match_start();
    if (!host_start || !guest_start || !host_game.load(*host_start) ||
        !guest_game.load(*guest_start)) {
      return false;
    }
    {
      const Game::Session::ScopedSession active(host_game.session);
      if (!host.attach(host_game.session, [this] { return host_game.capture(); }, {})) {
        return false;
      }
    }
    const Game::Session::ScopedSession active(guest_game.session);
    return guest.attach(guest_game.session, {}, {});
  }

  // Runs the authority to `tick`, then lets the follower catch up.
  [[nodiscard]] auto run_to(std::uint64_t tick) -> bool {
    return wait_for([this, tick] { return host_game.session.clock().tick() >= tick; },
                    [this] { step(); }) &&
           wait_for(
               [this] {
                 return guest_game.session.clock().tick() >=
                        host_game.session.clock().tick();
               },
               [this] {
                 const Game::Session::ScopedSession active(host_game.session);
                 host.pump();
                 guest_game.advance(guest);
               });
  }

  [[nodiscard]] auto digest_of(Peer& game) -> std::uint64_t {
    const Game::Session::ScopedSession active(game.session);
    return Game::Session::session_digest(game.session);
  }
};

} // namespace

TEST(MultiplayerWire, FramesSurviveArbitraryChunking) {
  const Game::Net::Message sent{
      Game::Net::MessageType::Lobby, {{"map", "x"}}, QByteArray("blob")};
  const QByteArray bytes = Game::Net::encode(sent) + Game::Net::encode(sent);
  Game::Net::Decoder decoder;
  int received = 0;
  for (const char byte : bytes) {
    decoder.feed(QByteArray(1, byte));
    while (const auto message = decoder.next()) {
      EXPECT_EQ(message->type, sent.type);
      EXPECT_EQ(message->body, sent.body);
      EXPECT_EQ(message->blob, sent.blob);
      ++received;
    }
  }
  EXPECT_EQ(received, 2);
  EXPECT_FALSE(decoder.failed());
}

TEST(MultiplayerWire, ForeignBytesAreRefused) {
  Game::Net::Decoder decoder;
  decoder.feed(QByteArray("GET / HTTP/1.1\r\nHost: example\r\n\r\n"));
  EXPECT_FALSE(decoder.next().has_value());
  EXPECT_TRUE(decoder.failed());
}

TEST(MultiplayerLobby, OnlyShippedMapsCanBeShared) {
  EXPECT_EQ(Game::Net::portable_map_path(QString::fromLatin1(k_map)),
            QString::fromLatin1(k_map));
  EXPECT_TRUE(Game::Net::portable_map_path(QStringLiteral("/etc/passwd")).isEmpty());
  EXPECT_TRUE(
      Game::Net::portable_map_path(QStringLiteral(":/assets/maps/../../secret.json"))
          .isEmpty());

  EXPECT_EQ(Game::Net::portable_map_path(QStringLiteral("assets/maps/map_forest.json")),
            QString::fromLatin1(k_map));
  const QTemporaryDir scratch;
  QFile edited(scratch.filePath(QStringLiteral("map_forest.json")));
  ASSERT_TRUE(edited.open(QIODevice::WriteOnly));
  edited.write("{}");
  edited.close();
  EXPECT_TRUE(Game::Net::portable_map_path(edited.fileName()).isEmpty());
}

TEST(MultiplayerLobby, WaitsForEveryOpenSeatAndEveryReadyPlayer) {
  using Blocker = Game::Net::StartBlocker;
  Lobby lobby = forest_lobby();
  ASSERT_GE(lobby.seats.size(), 2U);
  EXPECT_EQ(lobby.start_blocker(), Blocker::OpenSeat);

  lobby.seats[1].player_name = QStringLiteral("Guest");
  EXPECT_EQ(lobby.start_blocker(), Blocker::NotReady);
  lobby.seats[1].ready = true;
  EXPECT_EQ(lobby.start_blocker(), Blocker::None);

  lobby.seats[1].team_id = lobby.seats[0].team_id;
  EXPECT_EQ(lobby.start_blocker(), Blocker::OneTeam);

  const auto copy = Lobby::from_json(lobby.to_json());
  ASSERT_TRUE(copy.has_value());
  EXPECT_EQ(copy->to_json(), lobby.to_json());
}

TEST(MultiplayerLobby, PlayerNamesCarryNoMarkup) {
  EXPECT_EQ(Game::Net::clean_player_name(QStringLiteral("  <b>Ann</b>&  ")),
            QStringLiteral("bAnn/b"));
}

TEST(MultiplayerMatch, TwoGamesStayIdenticalOverTheNetwork) {
  Pair pair;
  ASSERT_TRUE(pair.open_lobby());
  ASSERT_TRUE(pair.begin_match());
  ASSERT_TRUE(pair.run_to(120));
  EXPECT_EQ(pair.digest_of(pair.host_game), pair.digest_of(pair.guest_game));

  // An order given on the guest's machine moves that unit on both.
  const int guest_seat = pair.guest.local_owner();
  const auto unit = pair.guest_game.first_unit_of(guest_seat);
  ASSERT_NE(unit, 0U);
  const auto* before =
      pair.host_game.session.world().try_get<Engine::Core::TransformComponent>(unit);
  ASSERT_NE(before, nullptr);
  const float start_x = before->position.x;
  {
    const Game::Session::ScopedSession active(pair.guest_game.session);
    pair.guest_game.session.commands().submit(
        Game::Command::Source::LocalPlayer,
        guest_seat,
        Game::Command::Move{
            .units = {unit},
            .targets = {QVector3D(start_x + 8.0F, 0.0F, before->position.z)}});
  }
  ASSERT_TRUE(pair.run_to(420));

  const auto* moved =
      pair.host_game.session.world().try_get<Engine::Core::TransformComponent>(unit);
  ASSERT_NE(moved, nullptr);
  EXPECT_NE(moved->position.x, start_x);
  EXPECT_EQ(pair.digest_of(pair.host_game), pair.digest_of(pair.guest_game));
  EXPECT_FALSE(pair.guest.desync().has_value());
  EXPECT_FALSE(pair.host.desync().has_value());
}

TEST(MultiplayerMatch, APlayerWhoDropsCanTakeTheSeatBack) {
  Pair pair;
  ASSERT_TRUE(pair.open_lobby());
  ASSERT_TRUE(pair.begin_match());
  ASSERT_TRUE(pair.run_to(90));
  const QString token = pair.guest.rejoin_token();
  ASSERT_FALSE(token.isEmpty());
  pair.guest.leave();
  ASSERT_TRUE(wait_for([&] { return pair.host_game.session.clock().tick() >= 200; },
                       [&] { pair.host_game.advance(pair.host); }));

  Peer returned;
  MultiplayerCoordinator again;
  again.join(
      QStringLiteral("127.0.0.1"), pair.host.port(), QStringLiteral("Guest"), token);
  ASSERT_TRUE(
      wait_for([&] { return again.phase() == MultiplayerCoordinator::Phase::Starting; },
               [&] {
                 pair.host_game.advance(pair.host);
                 returned.advance(again);
               }));
  const auto start = again.take_match_start();
  ASSERT_TRUE(start.has_value());
  EXPECT_FALSE(start->checkpoint.isEmpty());
  ASSERT_TRUE(returned.load(*start));
  {
    const Game::Session::ScopedSession active(returned.session);
    ASSERT_TRUE(again.attach(returned.session, {}, {}));
  }

  const auto target = pair.host_game.session.clock().tick() + 120;
  ASSERT_TRUE(wait_for([&] { return pair.host_game.session.clock().tick() >= target; },
                       [&] {
                         pair.host_game.advance(pair.host);
                         returned.advance(again);
                       }));
  ASSERT_TRUE(wait_for(
      [&] {
        return returned.session.clock().tick() >= pair.host_game.session.clock().tick();
      },
      [&] {
        const Game::Session::ScopedSession active(pair.host_game.session);
        pair.host.pump();
        returned.advance(again);
      }));
  EXPECT_EQ(pair.digest_of(pair.host_game), pair.digest_of(returned));
  EXPECT_FALSE(again.desync().has_value());
}

TEST(MultiplayerMatch, TheGuestLearnsWhenTheHostLeaves) {
  Pair pair;
  ASSERT_TRUE(pair.open_lobby());
  pair.host.leave();
  ASSERT_TRUE(wait_for(
      [&] { return pair.guest.phase() == MultiplayerCoordinator::Phase::Ended; },
      [&] { pair.guest.pump(); }));
  EXPECT_EQ(pair.guest.failure(), Game::Net::Failure::HostLeft);
}
