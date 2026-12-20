#include <QElapsedTimer>
#include <QFile>
#include <QString>
#include <QTemporaryDir>
#include <QThread>
#include <QVector3D>

#include <functional>
#include <gtest/gtest.h>

#include "app/mission/campaign_armoury.h"
#include "app/session/multiplayer_coordinator.h"
#include "game/command/command_queue.h"
#include "game/core/component_core.h"
#include "game/core/world.h"
#include "game/map/mission_context.h"
#include "game/mission/skirmish_setup.h"
#include "game/net/guest_session.h"
#include "game/net/host_session.h"
#include "game/net/lobby_builder.h"
#include "game/net/match.h"
#include "game/net/protocol.h"
#include "game/save/replay_checkpoint.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/session/world_digest.h"
#include "game/systems/global_stats_registry.h"
#include "game/systems/owner_registry.h"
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
    // The seats arrive a message after the welcome that opens the lobby.
    return wait_for(
        [this] {
          return guest.phase() == MultiplayerCoordinator::Phase::Lobby &&
                 guest.lobby()->seat(guest.local_owner()) != nullptr;
        },
        [this] { step(); });
  }

  [[nodiscard]] auto begin_match() -> bool {
    host.set_ready(true);
    guest.choose(guest.local_owner(), {.nation_id = QStringLiteral("carthage")});
    guest.set_ready(true);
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

  [[nodiscard]] auto run_to(std::uint64_t tick) -> bool {
    return run_to(tick, guest_game, guest);
  }

  // Runs the authority to `tick`, then lets the follower catch up.
  [[nodiscard]] auto
  run_to(std::uint64_t tick, Peer& game, MultiplayerCoordinator& follower) -> bool {
    const auto& host_clock = host_game.session.clock();
    if (!wait_for([&] { return host_clock.tick() >= tick; },
                  [&] {
                    host_game.advance(host);
                    game.advance(follower);
                  })) {
      return false;
    }
    return wait_for([&] { return game.session.clock().tick() >= host_clock.tick(); },
                    [&] {
                      const Game::Session::ScopedSession active(host_game.session);
                      host.pump();
                      game.advance(follower);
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
  EXPECT_EQ(lobby.start_blocker(), Blocker::NotReady);
  lobby.seats[0].ready = true;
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

TEST(MultiplayerLobby, ChatLinesAreShortSingleAndPrintable) {
  EXPECT_EQ(Game::Net::clean_chat_text(QStringLiteral("  hold\nthe   line\x07 ")),
            QStringLiteral("hold the line"));
  EXPECT_TRUE(Game::Net::clean_chat_text(QStringLiteral(" \t\n ")).isEmpty());
  EXPECT_EQ(Game::Net::clean_chat_text(QString(500, QLatin1Char('a'))).size(),
            Game::Net::k_max_chat_length);
  const QString swords = QString::fromUtf8("\xf0\x9f\x97\xa1 charge");
  EXPECT_EQ(Game::Net::clean_chat_text(swords), swords);

  Game::Net::ChatLog log;
  for (std::size_t i = 0; i < Game::Net::k_chat_history_lines + 5; ++i) {
    log.add(1, QStringLiteral("Host"), QString::number(i));
  }
  EXPECT_EQ(log.lines().size(), Game::Net::k_chat_history_lines);
  EXPECT_EQ(log.lines().front().text, QStringLiteral("5"));
  EXPECT_EQ(log.revision(), Game::Net::k_chat_history_lines + 5);
}

TEST(MultiplayerMatch, NobodyStartsUntilEveryPlayerIsReady) {
  Pair pair;
  ASSERT_TRUE(pair.open_lobby());

  // The guest alone being ready is not enough: the host confirms too.
  pair.guest.set_ready(true);
  ASSERT_TRUE(wait_for(
      [&] {
        const auto* lobby = pair.host.lobby();
        const auto* seat = lobby->seat(pair.guest.local_owner());
        return seat != nullptr && seat->ready;
      },
      [&] { pair.step(); }));
  EXPECT_FALSE(pair.host.start());

  pair.host.set_ready(true);
  EXPECT_EQ(pair.host.lobby()->start_blocker(), Game::Net::StartBlocker::None);

  // A change of rules asks everyone again.
  Lobby changed = *pair.host.lobby();
  changed.starting_gold = 2000;
  pair.host.change_lobby(changed);
  EXPECT_EQ(pair.host.lobby()->start_blocker(), Game::Net::StartBlocker::NotReady);
  EXPECT_FALSE(pair.host.start());
}

TEST(MultiplayerLobby, NoTwoSidesShareAColourOrABase) {
  Lobby lobby = forest_lobby();
  ASSERT_GE(lobby.seats.size(), 2U);
  ASSERT_GE(lobby.bases.size(), 2U);
  const int host = lobby.seats[0].owner_id;
  const int guest = lobby.seats[1].owner_id;
  const auto host_base = lobby.seats[0].base_key;
  const auto guest_base = lobby.seats[1].base_key;
  EXPECT_FALSE(host_base.isEmpty());
  EXPECT_NE(host_base, guest_base);
  EXPECT_NE(lobby.seats[0].color, lobby.seats[1].color);

  // A player cannot take what another player holds, the host can swap.
  EXPECT_TRUE(lobby.apply_choice(guest, {.base_key = host_base}, false).empty());
  EXPECT_TRUE(
      lobby.apply_choice(guest, {.color = lobby.seats[0].color}, false).empty());
  EXPECT_EQ(lobby.apply_choice(host, {.base_key = guest_base}, true),
            (std::vector<int>{host, guest}));
  EXPECT_EQ(lobby.seats[0].base_key, guest_base);
  EXPECT_EQ(lobby.seats[1].base_key, host_base);

  EXPECT_TRUE(
      lobby.apply_choice(guest, {.base_key = QStringLiteral("nowhere")}, true).empty());
  EXPECT_TRUE(
      lobby.apply_choice(host, {.commander = QStringLiteral("not_a_commander")}, true)
          .empty());

  const auto copy = Lobby::from_json(lobby.to_json());
  ASSERT_TRUE(copy.has_value());
  EXPECT_EQ(copy->to_json(), lobby.to_json());
  const auto config = copy->player_configs().first().toMap();
  EXPECT_EQ(config.value(QStringLiteral("baseKey")).toString(), guest_base);
  EXPECT_EQ(config.value(QStringLiteral("colorHex")).toString(),
            Game::Net::color_hex(lobby.seats[0].color));
}

TEST(MultiplayerMatch, GroundChosenInTheLobbyHoldsOnEveryMachine) {
  Pair pair;
  ASSERT_TRUE(pair.open_lobby());
  const int guest_seat = pair.guest.local_owner();
  const auto& opening = *pair.host.lobby();
  const auto taken = opening.seat(opening.host_owner)->base_key;
  const auto free_base = std::ranges::find_if(opening.bases, [&](const QString& key) {
    return std::ranges::none_of(
        opening.seats, [&key](const auto& seat) { return seat.base_key == key; });
  });
  ASSERT_NE(free_base, opening.bases.end());
  const QString wanted = *free_base;

  pair.guest.choose(guest_seat, {.base_key = taken});
  pair.guest.choose(guest_seat, {.base_key = wanted});
  ASSERT_TRUE(
      wait_for([&] { return pair.guest.lobby()->seat(guest_seat)->base_key == wanted; },
               [&] { pair.step(); }));
  EXPECT_EQ(pair.host.lobby()->seat(pair.host.local_owner())->base_key, taken);

  ASSERT_TRUE(pair.begin_match());
  ASSERT_TRUE(pair.run_to(120));
  EXPECT_EQ(pair.digest_of(pair.host_game), pair.digest_of(pair.guest_game));
}

TEST(MultiplayerMatch, PlayersTalkInTheLobbyAndInTheBattle) {
  Pair pair;
  ASSERT_TRUE(pair.open_lobby());

  const auto heard = [](const MultiplayerCoordinator& game, std::size_t count) {
    return game.chat() != nullptr && game.chat()->lines().size() >= count;
  };
  const auto both_heard = [&](std::size_t count) {
    return wait_for([&] { return heard(pair.host, count) && heard(pair.guest, count); },
                    [&] { pair.step(); });
  };

  pair.guest.say(QStringLiteral("  ave  "));
  ASSERT_TRUE(both_heard(1));
  pair.host.say(QStringLiteral("salve"));
  ASSERT_TRUE(both_heard(2));
  pair.host.say(QStringLiteral("   "));

  for (const auto* game : {&pair.host, &pair.guest}) {
    const auto& lines = game->chat()->lines();
    ASSERT_EQ(lines.size(), 2U);
    EXPECT_EQ(lines[0].name, QStringLiteral("Guest"));
    EXPECT_EQ(lines[0].text, QStringLiteral("ave"));
    EXPECT_EQ(lines[0].owner_id, pair.guest.local_owner());
    EXPECT_EQ(lines[1].name, QStringLiteral("Host"));
    EXPECT_EQ(lines[1].owner_id, pair.host.local_owner());
  }

  ASSERT_TRUE(pair.begin_match());
  ASSERT_TRUE(pair.run_to(60));
  pair.guest.say(QStringLiteral("to battle"));
  ASSERT_TRUE(both_heard(3));
  EXPECT_EQ(pair.host.chat()->lines().back().text, QStringLiteral("to battle"));
  EXPECT_FALSE(pair.guest.desync().has_value());
}

TEST(MultiplayerMatch, TwoGamesStayIdenticalOverTheNetwork) {
  constexpr auto k_initial_tick = 2 * Game::Net::k_digest_interval_ticks;
  constexpr auto k_moved_tick = k_initial_tick + 4 * Game::Net::k_digest_interval_ticks;
  Pair pair;
  ASSERT_TRUE(pair.open_lobby());
  ASSERT_TRUE(pair.begin_match());
  // One side takes the extra equipment setup step of the graphical
  // client. A different loot origin breaks the very first digest.
  {
    const Game::Session::ScopedSession active(pair.host_game.session);
    App::Mission::CampaignArmoury::bring(pair.host_game.session.world(),
                                         pair.host.local_owner(),
                                         App::Mission::CampaignArmoury::origin_for({}),
                                         {});
  }
  ASSERT_TRUE(pair.run_to(k_initial_tick));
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
  ASSERT_TRUE(pair.run_to(k_moved_tick));

  const auto* moved =
      pair.host_game.session.world().try_get<Engine::Core::TransformComponent>(unit);
  ASSERT_NE(moved, nullptr);
  EXPECT_NE(moved->position.x, start_x);
  EXPECT_EQ(pair.digest_of(pair.host_game), pair.digest_of(pair.guest_game));
  EXPECT_FALSE(pair.guest.desync().has_value());
  EXPECT_FALSE(pair.host.desync().has_value());
}

TEST(MultiplayerMatch, APlayerWhoDropsCanTakeTheSeatBack) {
  // Cross two digest boundaries per connection. Miss one digest and
  // reconnect midway through the next interval.
  constexpr auto k_interval = Game::Net::k_digest_interval_ticks;
  constexpr auto k_rejoin_tick = 3 * k_interval + k_interval / 2;
  Pair pair;
  ASSERT_TRUE(pair.open_lobby());
  ASSERT_TRUE(pair.begin_match());
  ASSERT_TRUE(pair.run_to(2 * k_interval));
  const int guest_seat = pair.guest.local_owner();
  const QString token = pair.guest.rejoin_token();
  ASSERT_FALSE(token.isEmpty());
  pair.guest.leave();
  ASSERT_TRUE(
      wait_for([&] { return pair.host_game.session.clock().tick() >= k_rejoin_tick; },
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
  EXPECT_EQ(start->owner_id, guest_seat);
  EXPECT_FALSE(start->checkpoint.isEmpty());
  ASSERT_TRUE(returned.load(*start));
  {
    const Game::Session::ScopedSession active(returned.session);
    ASSERT_TRUE(again.attach(returned.session, {}, {}));
  }

  const auto restored_tick = returned.session.clock().tick();
  EXPECT_EQ(restored_tick, pair.host_game.session.clock().tick());
  EXPECT_EQ(returned.session.owners().get_local_player_id(), guest_seat);
  ASSERT_TRUE(pair.run_to(restored_tick + 2 * k_interval, returned, again));
  EXPECT_EQ(pair.digest_of(pair.host_game), pair.digest_of(returned));
  EXPECT_FALSE(again.desync().has_value());
  EXPECT_FALSE(pair.host.desync().has_value());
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
