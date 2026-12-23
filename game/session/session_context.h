#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "../core/match_rules.h"
#include "../core/simulation_timing.h"

namespace Engine::Core {
class EventManager;
class World;
} // namespace Engine::Core

namespace Game::Map {
class TerrainService;
class VisibilityService;
class SimulationVisibility;
} // namespace Game::Map

namespace Game::Systems {
class BuildingCollisionRegistry;
class GlobalStatsRegistry;
class AllianceBoard;
class MarketplaceSystem;
class NationRegistry;
class NavigationService;
class OwnerRegistry;
class PlayerResourceRegistry;
class TroopCountRegistry;
} // namespace Game::Systems

namespace Game::Formation {
class ArmyFormationRegistry;
}

namespace Game::Units {
class UnitFactoryRegistry;
}

namespace Game::Wildlife {
class BirdFlockManager;
}

namespace Game::Command {
class CommandQueue;
struct ReplayDivergence;
class ReplayPlayer;
class ReplayRecorder;
struct ClockChange;
} // namespace Game::Command

namespace Game::Session {

class SelectionService;

class DeterministicRng;
class SimulationClock;

class SessionContext {
public:
  struct Config {
    std::uint64_t rng_seed = 0x5EED5EED5EED5EEDULL;
    double tick_seconds = Engine::Core::Timing::k_tick_seconds;
  };

  SessionContext();
  explicit SessionContext(const Config& config);
  ~SessionContext();

  SessionContext(const SessionContext&) = delete;
  SessionContext(SessionContext&&) = delete;
  auto operator=(const SessionContext&) -> SessionContext& = delete;
  auto operator=(SessionContext&&) -> SessionContext& = delete;

  [[nodiscard]] auto world() -> Engine::Core::World&;
  [[nodiscard]] auto world() const -> const Engine::Core::World&;

  [[nodiscard]] auto events() -> Engine::Core::EventManager&;

  [[nodiscard]] auto terrain() -> Game::Map::TerrainService&;
  [[nodiscard]] auto terrain() const -> const Game::Map::TerrainService&;

  [[nodiscard]] auto visibility() -> Game::Map::VisibilityService&;
  [[nodiscard]] auto visibility() const -> const Game::Map::VisibilityService&;
  [[nodiscard]] auto simulation_visibility() -> Game::Map::SimulationVisibility&;

  [[nodiscard]] auto owners() -> Game::Systems::OwnerRegistry&;
  [[nodiscard]] auto owners() const -> const Game::Systems::OwnerRegistry&;
  [[nodiscard]] auto human_owners() const -> std::vector<int>;
  [[nodiscard]] auto local_owner() const -> std::optional<int>;

  [[nodiscard]] auto economy() -> Game::Systems::PlayerResourceRegistry&;
  [[nodiscard]] auto economy() const -> const Game::Systems::PlayerResourceRegistry&;

  [[nodiscard]] auto nations() -> Game::Systems::NationRegistry&;
  [[nodiscard]] auto nations() const -> const Game::Systems::NationRegistry&;

  [[nodiscard]] auto stats() -> Game::Systems::GlobalStatsRegistry&;

  [[nodiscard]] auto troop_counts() -> Game::Systems::TroopCountRegistry&;

  [[nodiscard]] auto selection() -> SelectionService&;
  [[nodiscard]] auto selection() const -> const SelectionService&;

  [[nodiscard]] auto building_collision() -> Game::Systems::BuildingCollisionRegistry&;

  [[nodiscard]] auto marketplace() -> Game::Systems::MarketplaceSystem&;

  [[nodiscard]] auto alliance() -> Game::Systems::AllianceBoard&;

  [[nodiscard]] auto navigation() -> Game::Systems::NavigationService&;
  [[nodiscard]] auto navigation() const -> const Game::Systems::NavigationService&;

  [[nodiscard]] auto army_formations() -> Game::Formation::ArmyFormationRegistry&;

  [[nodiscard]] auto birds() const -> const Game::Wildlife::BirdFlockManager&;

  [[nodiscard]] auto
  units() const -> const std::shared_ptr<Game::Units::UnitFactoryRegistry>&;
  void set_units(std::shared_ptr<Game::Units::UnitFactoryRegistry> units);

  [[nodiscard]] auto clock() -> SimulationClock&;
  [[nodiscard]] auto clock() const -> const SimulationClock&;

  [[nodiscard]] auto rng() -> DeterministicRng&;

  [[nodiscard]] auto commands() -> Game::Command::CommandQueue&;

  void set_replay_player(std::unique_ptr<Game::Command::ReplayPlayer> player);
  [[nodiscard]] auto replay_player() -> Game::Command::ReplayPlayer*;

  void set_replay_recorder(std::unique_ptr<Game::Command::ReplayRecorder> recorder);
  [[nodiscard]] auto replay_recorder() -> Game::Command::ReplayRecorder*;

  void submit_clock_change(Game::Command::ClockChange change);
  [[nodiscard]] auto log_follower() const -> bool;

  // Follows a match another process is running: the session advances only through
  // ticks replicated into the log. Give the log a forwarder afterwards to keep
  // the local player and send that player's orders to the authority; without one
  // the follower is a spectator.
  void follow_authority();
  void stop_following();
  [[nodiscard]] auto live_follower() const -> bool;

  // Records subsystem digests every `ticks` so followers can check themselves.
  void set_digest_interval(std::uint32_t ticks);
  // The first tick at which a live follower disagreed with the authority.
  [[nodiscard]] auto divergence() const -> const Game::Command::ReplayDivergence*;

  [[nodiscard]] auto rng_seed() const -> std::uint64_t;
  // The seed the next match starts from. A networked match uses the host's.
  void set_rng_seed(std::uint64_t seed);

  void set_match_mode(MatchMode mode);
  [[nodiscard]] auto rules() const -> MatchRules;

  enum class OverloadPolicy : std::uint8_t {

    DiscardBacklog,

    KeepBacklog,
  };

  using TickFn = std::function<void(float tick_seconds)>;
  auto advance(double real_dt,
               int max_steps,
               OverloadPolicy overload,
               const TickFn& per_tick = {},
               double pacing = 1.0,
               std::optional<double> playback_speed = {}) -> int;
  auto advance_from_log(int max_steps, const TickFn& per_tick = {}) -> int;

  void step();

  void service_stopped_clock();

  void reset();

  static auto active() -> SessionContext&;
  static auto active_or_null() -> SessionContext*;

  static auto for_world(const Engine::Core::World& world) -> SessionContext*;

  static auto set_active(SessionContext* session) -> SessionContext*;

  static auto set_thread_active(SessionContext* session) -> SessionContext*;

private:
  void prepare_tick();
  void run_tick(const TickFn& per_tick);
  void check_against_authority(std::uint64_t tick);

  struct State;
  std::unique_ptr<State> m_state;
};

[[nodiscard]] auto session_for(const Engine::Core::World& world) -> SessionContext&;

class ScopedSession {
public:
  explicit ScopedSession(SessionContext& session)
      : m_previous(SessionContext::set_active(&session)) {}

  ScopedSession(const ScopedSession&) = delete;
  ScopedSession(ScopedSession&&) = delete;
  auto operator=(const ScopedSession&) -> ScopedSession& = delete;
  auto operator=(ScopedSession&&) -> ScopedSession& = delete;

  ~ScopedSession() { SessionContext::set_active(m_previous); }

private:
  SessionContext* m_previous;
};

class ScopedThreadSession {
public:
  explicit ScopedThreadSession(SessionContext& session)
      : m_previous(SessionContext::set_thread_active(&session)) {}

  ScopedThreadSession(const ScopedThreadSession&) = delete;
  ScopedThreadSession(ScopedThreadSession&&) = delete;
  auto operator=(const ScopedThreadSession&) -> ScopedThreadSession& = delete;
  auto operator=(ScopedThreadSession&&) -> ScopedThreadSession& = delete;

  ~ScopedThreadSession() { SessionContext::set_thread_active(m_previous); }

private:
  SessionContext* m_previous;
};

} // namespace Game::Session
