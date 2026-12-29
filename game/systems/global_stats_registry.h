#pragma once

#include <QJsonArray>

#include <array>
#include <chrono>
#include <cstddef>
#include <map>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "../core/event_manager.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems {

// The kinds of troop a battle report breaks losses down by.
enum class TroopClass : std::uint8_t {
  Infantry,
  Ranged,
  Cavalry,
  Elephants,
  Siege,
  Support,
  Commanders,
  Workers,
};
inline constexpr std::size_t k_troop_class_count =
    static_cast<std::size_t>(TroopClass::Workers) + 1U;

[[nodiscard]] auto troop_class_of(Game::Units::SpawnType spawn_type) -> TroopClass;
// Stable key for saves and the battle report: "infantry", "ranged", ...
[[nodiscard]] auto troop_class_key(TroopClass troop_class) -> std::string_view;

struct PlayerStats {

  int troops_recruited = 0;

  int enemies_killed = 0;

  int losses = 0;

  int losses_to_wild = 0;
  int barracks_owned = 0;

  // Men lost, by the kind of troop they served in.
  std::array<int, k_troop_class_count> losses_by_class{};
  // Enemy men cut down, by the kind of troop that struck the killing blow.
  std::array<int, k_troop_class_count> kills_by_class{};

  // Casualties in 12-unit cells, plus the history of captured positions.
  std::map<std::pair<int, int>, int> battlefield_losses;
  QJsonArray captures;
  int all_commander_damage = 0;
  int all_commander_structure_damage = 0;

  // What the player's own commander did while they fought him in Direct
  // Commander mode: damage dealt, and enemy men and buildings it cost.
  int commander_damage = 0;
  int commander_men_felled = 0;
  int commander_structure_damage = 0;

  // How long the match had run when it ended.
  float play_time_sec = 0.0F;
  bool game_ended = false;
};

class GlobalStatsRegistry {
public:
  GlobalStatsRegistry() = default;
  ~GlobalStatsRegistry() = default;
  GlobalStatsRegistry(const GlobalStatsRegistry&) = delete;
  GlobalStatsRegistry(GlobalStatsRegistry&&) = delete;
  auto operator=(const GlobalStatsRegistry&) -> GlobalStatsRegistry& = delete;
  auto operator=(GlobalStatsRegistry&&) -> GlobalStatsRegistry& = delete;

  static auto instance() -> GlobalStatsRegistry&;

  void initialize();
  void clear();

  auto get_stats(int owner_id) const -> const PlayerStats*;
  auto get_stats(int owner_id) -> PlayerStats*;

  void mark_game_start(int owner_id);

  void mark_game_end(int owner_id);

  void on_unit_spawned(const Engine::Core::UnitSpawnedEvent& event);
  void on_unit_recruited(const Engine::Core::UnitRecruitedEvent& event);
  void on_unit_died(const Engine::Core::UnitDiedEvent& event);
  void on_barrack_captured(const Engine::Core::BarrackCapturedEvent& event);
  void on_combat_hit(const Engine::Core::CombatHitEvent& event);

  void rebuild_from_world(Engine::Core::World& world);

  [[nodiscard]] auto is_frozen(int owner_id) const -> bool;

  [[nodiscard]] auto serialize_counters() const -> QJsonArray;
  void restore_counters(const QJsonArray& counters);

private:
  std::unordered_map<int, PlayerStats> m_player_stats;

  Engine::Core::ScopedEventSubscription<Engine::Core::UnitSpawnedEvent>
      m_unit_spawned_subscription;
  Engine::Core::ScopedEventSubscription<Engine::Core::UnitRecruitedEvent>
      m_unit_recruited_subscription;
  Engine::Core::ScopedEventSubscription<Engine::Core::UnitDiedEvent>
      m_unit_died_subscription;
  Engine::Core::ScopedEventSubscription<Engine::Core::BarrackCapturedEvent>
      m_barrack_captured_subscription;
  Engine::Core::ScopedEventSubscription<Engine::Core::CombatHitEvent>
      m_combat_hit_subscription;
};

} // namespace Game::Systems
