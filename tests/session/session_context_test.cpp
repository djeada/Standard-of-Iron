#include <QJsonArray>

#include <algorithm>
#include <cstdint>
#include <gtest/gtest.h>
#include <string>
#include <thread>
#include <utility>

#include "game/command/command.h"
#include "game/command/command_queue.h"
#include "game/core/component_core.h"
#include "game/core/component_presentation.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/session/deterministic_rng.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"
#include "game/session/session_snapshot.h"
#include "game/session/simulation_clock.h"
#include "game/session/world_digest.h"
#include "game/systems/global_stats_registry.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/resource_types.h"

namespace {

using Game::Session::ScopedSession;
using Game::Session::ScopedThreadSession;
using Game::Session::SessionContext;

TEST(SessionContextTest, ALogFollowerWaitsUntilTheAuthorityCompletesATick) {
  using namespace Game::Command;
  SessionContext follower;
  auto& queue = follower.commands();
  queue.set_replay_only(true);
  EXPECT_EQ(follower.advance_from_log(100), 0);
  ASSERT_TRUE(queue.log().append_replicated({1, 1, 0, Source::Script, TickComplete{}}));
  ASSERT_TRUE(queue.log().append_replicated(
      {2, 2, 0, Source::LocalPlayer, ClockChange{.speed = 2.0}}));
  EXPECT_EQ(follower.advance_from_log(100), 1);
  EXPECT_EQ(follower.clock().tick(), 1U);
  ASSERT_TRUE(queue.log().append_replicated({2, 3, 0, Source::Script, TickComplete{}}));
  EXPECT_FALSE(
      queue.log().append_replicated({2, 4, 1, Source::LocalPlayer, Payload{Stop{}}}));
  EXPECT_EQ(follower.advance_from_log(100), 1);
  EXPECT_EQ(follower.clock().tick(), 2U);
  EXPECT_DOUBLE_EQ(follower.clock().time_scale(), 2.0);
  EXPECT_EQ(follower.clock().dropped_ticks(), 0U);
}

TEST(SessionContextTest, TwoMatchesCoexistWithoutSharingState) {
  SessionContext first;
  SessionContext second;

  {
    const ScopedSession scope(first);
    Game::Systems::OwnerRegistry::instance().register_owner_with_id(
        1, Game::Systems::OwnerType::Player, "first-player");
    Game::Systems::PlayerResourceRegistry::instance().set(
        1, Game::Systems::ResourceType::Gold, 500);
  }

  {
    const ScopedSession scope(second);
    EXPECT_TRUE(Game::Systems::OwnerRegistry::instance().get_all_owners().empty());
    EXPECT_EQ(Game::Systems::PlayerResourceRegistry::instance().get(
                  1, Game::Systems::ResourceType::Gold),
              0);

    Game::Systems::PlayerResourceRegistry::instance().set(
        1, Game::Systems::ResourceType::Gold, 100);
  }

  const ScopedSession scope(first);
  EXPECT_EQ(Game::Systems::PlayerResourceRegistry::instance().get(
                1, Game::Systems::ResourceType::Gold),
            500);
  EXPECT_EQ(Game::Systems::OwnerRegistry::instance().get_all_owners().size(), 1U);
}

TEST(SessionContextTest, WorldsAreSessionScoped) {
  SessionContext first;
  SessionContext second;

  auto* entity = first.world().create_entity();
  ASSERT_NE(entity, nullptr);
  entity->add_component<Engine::Core::TransformComponent>();

  EXPECT_EQ(
      first.world().collect_entities_with<Engine::Core::TransformComponent>().size(),
      1U);
  EXPECT_TRUE(
      second.world().collect_entities_with<Engine::Core::TransformComponent>().empty());
}

TEST(SessionContextTest, WorldResolvesBackToItsOwningSession) {
  SessionContext first;
  SessionContext second;

  EXPECT_EQ(SessionContext::for_world(first.world()), &first);
  EXPECT_EQ(SessionContext::for_world(second.world()), &second);

  Engine::Core::World orphan;
  EXPECT_EQ(SessionContext::for_world(orphan), nullptr);
}

TEST(SessionContextTest, ScopedSessionRestoresPreviousBinding) {
  SessionContext outer;
  SessionContext inner;

  const ScopedSession outer_scope(outer);
  EXPECT_EQ(SessionContext::active_or_null(), &outer);
  {
    const ScopedSession inner_scope(inner);
    EXPECT_EQ(SessionContext::active_or_null(), &inner);
  }
  EXPECT_EQ(SessionContext::active_or_null(), &outer);
}

TEST(SessionContextTest, ThreadBindingDoesNotDisturbTheMainSession) {
  SessionContext match;
  SessionContext hypothetical;

  const ScopedSession scope(match);
  Game::Systems::PlayerResourceRegistry::instance().set(
      1, Game::Systems::ResourceType::Gold, 42);

  std::thread worker([&hypothetical] {
    const ScopedThreadSession thread_scope(hypothetical);

    EXPECT_EQ(Game::Systems::PlayerResourceRegistry::instance().get(
                  1, Game::Systems::ResourceType::Gold),
              0);
    Game::Systems::PlayerResourceRegistry::instance().set(
        1, Game::Systems::ResourceType::Gold, 999);
  });
  worker.join();

  EXPECT_EQ(Game::Systems::PlayerResourceRegistry::instance().get(
                1, Game::Systems::ResourceType::Gold),
            42);
}

TEST(SessionContextTest, ResetClearsEveryPerMatchStore) {
  SessionContext session;
  const ScopedSession scope(session);

  session.world().create_entity();
  Game::Systems::OwnerRegistry::instance().register_owner_with_id(
      1, Game::Systems::OwnerType::Player, "p1");
  Game::Systems::PlayerResourceRegistry::instance().set(
      1, Game::Systems::ResourceType::Gold, 7);
  session.clock().advance(1.0);
  while (session.clock().consume_tick()) {
  }
  session.rng().next_u64();
  session.selection().set_control_group(3, {11, 12});

  session.reset();

  EXPECT_EQ(session.world().entity_count(), 0U);
  EXPECT_TRUE(Game::Systems::OwnerRegistry::instance().get_all_owners().empty());
  EXPECT_EQ(Game::Systems::PlayerResourceRegistry::instance().get(
                1, Game::Systems::ResourceType::Gold),
            0);
  EXPECT_EQ(session.clock().tick(), 0U);
  EXPECT_EQ(session.rng().draw_count(), 0U);
  EXPECT_TRUE(session.selection().control_group(3).empty())
      << "control groups belong to the match they were made in";
}

TEST(SimulationClockTest, ConvertsVariableFramesIntoWholeFixedTicks) {
  Game::Session::SimulationClock clock(1.0 / 60.0);

  EXPECT_EQ(clock.advance(1.0 / 60.0), 1);
  EXPECT_TRUE(clock.consume_tick());
  EXPECT_FALSE(clock.consume_tick());
  EXPECT_EQ(clock.tick(), 1U);

  EXPECT_EQ(clock.advance(1.0 / 240.0), 0);
  EXPECT_EQ(clock.advance(1.0 / 240.0), 0);
  EXPECT_EQ(clock.advance(1.0 / 240.0), 0);
  EXPECT_EQ(clock.advance(1.0 / 240.0), 1);
}

TEST(SimulationClockTest, PausedAndScaledTimeDivergeFromWallClock) {
  Game::Session::SimulationClock clock(1.0 / 60.0);

  clock.set_paused(true);
  EXPECT_EQ(clock.advance(1.0), 0);
  EXPECT_DOUBLE_EQ(clock.now_seconds(), 0.0);

  clock.set_paused(false);
  clock.set_time_scale(2.0);
  EXPECT_EQ(clock.advance(1.0 / 60.0), 2);
}

TEST(SimulationClockTest, TheStallGuardClampsRealSecondsNotScaledSeconds) {
  Game::Session::SimulationClock normal(1.0 / 60.0);
  Game::Session::SimulationClock quadruple(1.0 / 60.0);
  quadruple.set_time_scale(4.0);

  EXPECT_EQ(normal.advance(0.1), 6);
  EXPECT_EQ(quadruple.advance(0.1), 24);

  Game::Session::SimulationClock stalled(1.0 / 60.0);
  stalled.set_time_scale(4.0);
  const double guard = Game::Session::SimulationClock::k_max_frame_seconds;
  EXPECT_EQ(stalled.advance(guard * 4.0), static_cast<int>(guard * 4.0 * 60.0));
  EXPECT_EQ(stalled.dropped_ticks(),
            static_cast<std::uint64_t>(guard * 3.0 * 4.0 * 60.0));
}

TEST(SimulationClockTest, TicksTheFrameCouldNotRunAreCountedNotSilentlyDiscarded) {
  Game::Session::SimulationClock clock(1.0 / 60.0);
  clock.set_time_scale(4.0);

  ASSERT_EQ(clock.advance(0.25), 60);
  for (int step = 0; step < 32; ++step) {
    ASSERT_TRUE(clock.consume_tick());
  }

  clock.drop_pending_ticks();
  EXPECT_EQ(clock.dropped_ticks(), 28U);
  EXPECT_EQ(clock.consume_dropped_ticks(), 28U);
  EXPECT_EQ(clock.dropped_ticks(), 0U);

  ASSERT_EQ(clock.advance(1.0 / 240.0), 1);
  ASSERT_TRUE(clock.consume_tick());
  clock.drop_pending_ticks();
  EXPECT_EQ(clock.dropped_ticks(), 0U);
}

TEST(SimulationClockTest, LoadingASaveIsNotCountedAsADroppedTick) {
  Game::Session::SimulationClock clock(1.0 / 60.0);
  ASSERT_GT(clock.advance(0.2), 0);

  clock.restore(4096);

  EXPECT_EQ(clock.tick(), 4096U);
  EXPECT_EQ(clock.pending_ticks(), 0);
  EXPECT_EQ(clock.dropped_ticks(), 0U);
}

TEST(SimulationClockTest, ClampsStallsInsteadOfCatchingUp) {
  Game::Session::SimulationClock clock(1.0 / 60.0);

  const int ticks = clock.advance(10.0);
  EXPECT_LE(
      ticks,
      static_cast<int>(Game::Session::SimulationClock::k_max_frame_seconds * 60.0) + 1);
}

TEST(DeterministicRngTest, SameSeedProducesSameStream) {
  Game::Session::DeterministicRng first(1234);
  Game::Session::DeterministicRng second(1234);

  for (int i = 0; i < 32; ++i) {
    EXPECT_EQ(first.next_u64(), second.next_u64());
  }
}

TEST(DeterministicRngTest, RestoreResumesTheStreamAtTheSavedPosition) {
  Game::Session::DeterministicRng live(99);
  for (int i = 0; i < 10; ++i) {
    live.next_u64();
  }
  const std::uint64_t expected = live.next_u64();

  Game::Session::DeterministicRng restored(0);
  restored.restore(99, 10);
  EXPECT_EQ(restored.next_u64(), expected);
}

TEST(SessionStatsTest, PlayTimeFollowsSimulationTimeNotWallClock) {
  SessionContext session;
  const ScopedSession scope(session);

  auto& stats = session.stats();
  stats.mark_game_start(1);

  for (int i = 0; i < 120; ++i) {
    session.clock().advance(1.0 / 60.0);
    while (session.clock().consume_tick()) {
    }
  }

  stats.mark_game_end(1);
  const auto* player = stats.get_stats(1);
  ASSERT_NE(player, nullptr);
  EXPECT_NEAR(player->play_time_sec, 2.0F, 0.02F);
}

TEST(SessionStatsTest, ALoadedBattleCountsTheTimeBeforeItsSave) {
  SessionContext session;
  const ScopedSession scope(session);
  const double tick = session.clock().tick_seconds();
  session.clock().restore(static_cast<std::uint64_t>(600.0 / tick));

  auto& stats = session.stats();
  stats.mark_game_start(1);
  for (double elapsed = 0.0; elapsed < 2.0; elapsed += tick) {
    session.clock().advance(tick);
    while (session.clock().consume_tick()) {
    }
  }

  stats.mark_game_end(1);
  const auto* player = stats.get_stats(1);
  ASSERT_NE(player, nullptr);
  EXPECT_NEAR(player->play_time_sec, 602.0F, 0.1F);
}

TEST(SessionStatsTest, PausedTimeDoesNotCountAsPlayTime) {
  SessionContext session;
  const ScopedSession scope(session);

  auto& stats = session.stats();
  stats.mark_game_start(1);

  session.clock().set_paused(true);
  for (int i = 0; i < 120; ++i) {
    session.clock().advance(1.0 / 60.0);
    while (session.clock().consume_tick()) {
    }
  }

  stats.mark_game_end(1);
  const auto* player = stats.get_stats(1);
  ASSERT_NE(player, nullptr);
  EXPECT_FLOAT_EQ(player->play_time_sec, 0.0F);
}

TEST(SessionContextTest, TerrainIsSessionScoped) {
  SessionContext first;
  SessionContext second;

  Game::Map::MapDefinition map_def;
  map_def.grid.width = 8;
  map_def.grid.height = 8;
  first.terrain().initialize(map_def);

  EXPECT_TRUE(first.terrain().is_initialized());
  EXPECT_FALSE(second.terrain().is_initialized());
}

} // namespace

TEST(SessionContextTest, TheRuntimeLoopSaysWhatToDoWithATickItCouldNotRun) {
  using Policy = Game::Session::SessionContext::OverloadPolicy;

  const auto run = [](Policy overload) {
    Game::Session::SessionContext session;
    const int first = session.advance(0.25, 4, overload, [](float) {});
    const int second = session.advance(1.0 / 60.0, 64, overload, [](float) {});
    return std::pair<int, int>{first, second};
  };

  const auto discarded = run(Policy::DiscardBacklog);
  EXPECT_EQ(discarded.first, 4);
  EXPECT_EQ(discarded.second, 1)
      << "a discarded backlog must not come back on the next frame";

  const auto kept = run(Policy::KeepBacklog);
  EXPECT_EQ(kept.first, 4);
  EXPECT_EQ(kept.second, 12)
      << "a kept backlog must be waiting for the next turn of the loop";
}

TEST(SessionStatsTest, BattleCountersSurviveASaveRoundTrip) {
  SessionContext saved_session;
  QJsonArray counters;
  {
    const ScopedSession scope(saved_session);
    auto& stats = saved_session.stats();
    stats.mark_game_start(1);
    stats.mark_game_start(2);
    auto* player = stats.get_stats(1);
    ASSERT_NE(player, nullptr);
    player->enemies_killed = 91;
    player->losses = 73;
    player->troops_recruited = 4;
    stats.get_stats(2)->enemies_killed = 12;
    counters = stats.serialize_counters();
  }

  SessionContext loaded_session;
  const ScopedSession scope(loaded_session);
  auto& stats = loaded_session.stats();
  stats.mark_game_start(1);
  stats.restore_counters(counters);

  const auto* player = stats.get_stats(1);
  ASSERT_NE(player, nullptr);
  EXPECT_EQ(player->enemies_killed, 91) << "a loaded match forgot its kills";
  EXPECT_EQ(player->losses, 73);
  EXPECT_EQ(player->troops_recruited, 4);
  ASSERT_NE(stats.get_stats(2), nullptr);
  EXPECT_EQ(stats.get_stats(2)->enemies_killed, 12);

  stats.restore_counters(QJsonArray{});
  EXPECT_EQ(stats.get_stats(1)->enemies_killed, 91)
      << "a save without counters must not wipe the ones the match has";
}

namespace {

TEST(SessionDigestTest, ReplayHashCoversAllAuthoritativeState) {
  SessionContext session;
  int authoritative = 1;
  int presentation = 1;
  Game::Session::SessionSnapshot::register_contributor(
      {.key = "digest_probe",
       .capture = [&authoritative, &presentation](const Game::Session::SnapshotScope&)
           -> QJsonValue { return QJsonArray{authoritative, presentation}; },
       .restore = {},
       .digest = [&authoritative](const Game::Session::SnapshotScope&) -> QJsonValue {
         return authoritative;
       }});

  const auto before = Game::Session::subsystem_digests(session);
  const auto before_root = Game::Session::session_digest(session);

  presentation = 2;
  EXPECT_EQ(Game::Session::subsystem_digests(session).root, before.root)
      << "state a contributor leaves out of its digest view moved the replay hash";

  authoritative = 2;
  const auto after = Game::Session::subsystem_digests(session);
  EXPECT_NE(after.systems, before.systems);
  EXPECT_NE(after.root, before.root);
  EXPECT_STREQ(Game::Session::name_of_first_difference(before, after), "systems");
  EXPECT_NE(Game::Session::session_digest(session), before_root);

  Game::Session::SessionSnapshot::forget_contributor("digest_probe");
}

TEST(SessionDigestTest, EveryBuiltInSnapshotContributorIsHashed) {
  Game::Session::register_built_in_snapshot_contributors();
  const auto hashed = Game::Session::SessionSnapshot::digest_keys();
  for (const char* key :
       {"undead_zones", "cursed_gold_veins", "rockfall", "rafts", "wildlife"}) {
    EXPECT_NE(std::find(hashed.begin(), hashed.end(), std::string(key)), hashed.end())
        << key << " is saved but not covered by the replay digest";
  }
}

} // namespace

TEST(SessionContextTest, ServicingAStoppedClockDoesNotPushLaterOrdersIntoTheFuture) {
  Game::Session::SessionContext session;
  const Game::Session::ScopedSession scope(session);
  auto& world = session.world();
  session.clock().set_paused(true);

  int handled = 0;
  session.commands().set_observer([&](const Game::Command::Command&) { ++handled; });
  session.commands().set_rejection_observer(
      [&](const Game::Command::Command&, Game::Command::Rejection) { ++handled; });
  for (int frame = 0; frame < 40; ++frame) {
    Game::Command::submit(
        world, Game::Command::Source::LocalPlayer, 1, Game::Command::Stop{});
    session.service_stopped_clock();
  }
  EXPECT_EQ(handled, 40);

  session.clock().set_paused(false);
  Game::Command::submit(
      world, Game::Command::Source::LocalPlayer, 1, Game::Command::Stop{});
  session.commands().drain(world, session.clock().tick() + 1);
  EXPECT_EQ(handled, 41)
      << "every paused frame used up a tick number, so this order waited for them";
}

TEST(SessionContextTest, AStoppedClockStillAppliesOrdersAndPublishesTheWorld) {
  Game::Session::SessionContext session;
  const Game::Session::ScopedSession scope(session);
  auto& world = session.world();
  world.request_render_snapshots(true);
  session.clock().set_paused(true);

  auto* ghost = world.create_entity();
  ghost->add_component<Engine::Core::TransformComponent>();
  ghost->add_component<Engine::Core::RenderableComponent>()->renderer_id = "ghost";

  int handled = 0;
  session.commands().set_observer([&](const Game::Command::Command&) { ++handled; });
  session.commands().set_rejection_observer(
      [&](const Game::Command::Command&, Game::Command::Rejection) { ++handled; });
  Game::Command::submit(
      world, Game::Command::Source::LocalPlayer, 1, Game::Command::Stop{});
  ASSERT_EQ(session.commands().pending(), 1U);
  const auto before = world.acquire_render_snapshot();
  ASSERT_TRUE(before == nullptr || before->get_entity(ghost->get_id()) == nullptr)
      << "nothing has published the ghost yet: a paused world never ticks";

  const auto tick_before = session.clock().tick();
  session.service_stopped_clock();

  EXPECT_EQ(session.commands().pending(), 0U)
      << "an order given while paused must take effect now, not on resume";
  EXPECT_EQ(handled, 1);
  EXPECT_EQ(session.clock().tick(), tick_before)
      << "servicing a stopped clock must not advance the match";
  const auto published = world.acquire_render_snapshot();
  ASSERT_NE(published, nullptr)
      << "the renderer only draws published snapshots; a placement ghost made while "
         "paused never appeared";
  EXPECT_NE(published->get_entity(ghost->get_id()), nullptr);
}

TEST(SessionContextTest, AStoppedClockPublishesUnitsWithTheirPresentationAlready) {
  Game::Session::SessionContext session;
  const Game::Session::ScopedSession scope(session);
  auto& world = session.world();
  world.request_render_snapshots(true);
  session.clock().set_paused(true);

  auto* soldier = world.create_entity();
  soldier->add_component<Engine::Core::TransformComponent>();
  soldier->add_component<Engine::Core::RenderableComponent>()->renderer_id = "archer";
  soldier->add_component<Engine::Core::UnitComponent>();
  ASSERT_EQ(soldier->get_component<Engine::Core::CreaturePresentationComponent>(),
            nullptr);

  session.service_stopped_clock();

  const auto published = world.acquire_render_snapshot();
  ASSERT_NE(published, nullptr);
  const auto* copy = published->get_entity(soldier->get_id());
  ASSERT_NE(copy, nullptr);
  const auto* presentation =
      copy->get_component<Engine::Core::CreaturePresentationComponent>();
  ASSERT_NE(presentation, nullptr)
      << "a unit published without its presentation is filled in by the render "
         "workers under the registry lock the render thread holds: the menu "
         "Tutorial froze behind its briefing";
  EXPECT_TRUE(presentation->snapshot_valid);
}
