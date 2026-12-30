#pragma once

#include <QHash>
#include <QJsonObject>
#include <QSet>
#include <QString>

#include <array>
#include <compare>
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "game/core/event_manager.h"
#include "game/systems/convoy_query.h"
#include "game/systems/evacuation_query.h"
#include "game/systems/mission_wave_query.h"
#include "game/systems/resource_types.h"
#include "game/systems/undead_zone_query.h"
#include "game/systems/victory_rule_traits.h"
#include "game/systems/victory_rules.h"
#include "game/units/spawn_type.h"

namespace Engine::Core {
class World;
}

namespace Game::Map {
struct VictoryConfig;
}

namespace Game::Systems {

class GlobalStatsRegistry;
class NationRegistry;
class OwnerRegistry;
class PlayerResourceRegistry;

struct CompetingTeam {
  int team_id = 0;
  int unteamed_owner = 0;

  auto operator<=>(const CompetingTeam&) const = default;
};

enum class EliminationOutcome {
  Playing,
  Victory,
  Defeat
};

struct TeamOutcome {
  CompetingTeam team;
  EliminationOutcome outcome = EliminationOutcome::Playing;
};

[[nodiscard]] auto
living_competing_teams(const Engine::Core::World& world,
                       const OwnerRegistry& owners) -> std::vector<CompetingTeam>;
[[nodiscard]] auto
team_elimination_outcomes(const Engine::Core::World& world,
                          const OwnerRegistry& owners) -> std::vector<TeamOutcome>;

class VictoryService {
public:
  struct Services {
    Game::Systems::GlobalStatsRegistry& stats;
    Game::Systems::OwnerRegistry& owners;
    Game::Systems::NationRegistry& nations;
    Game::Systems::PlayerResourceRegistry& economy;
  };

  explicit VictoryService(Services services);
  ~VictoryService();

  void configure(const Game::Map::VictoryConfig& config, int objective_owner);
  void configure(const VictoryRuleSet& rules, int objective_owner);
  void use_commander_assassination();
  void set_undead_zone_query(const UndeadZoneQuery* query) {
    m_undead_zone_query = query;
    mark_world_dirty();
  }

  void set_mission_wave_query(const MissionWaveQuery* query) {
    m_mission_wave_query = query;
    mark_world_dirty();
  }

  void set_convoy_query(const ConvoyQuery* query) {
    m_convoy_query = query;
    mark_world_dirty();
  }

  void set_evacuation_query(const EvacuationQuery* query) {
    m_evacuation_query = query;
    mark_world_dirty();
  }

  void reset();

  void set_spectator_mode(bool enabled);

  [[nodiscard]] auto is_spectator_mode() const -> bool { return m_spectator_mode; }

  void update(Engine::Core::World& world, float delta_time);

  [[nodiscard]] auto get_victory_state() const -> QString { return m_victory_state; }

  // In words, when the rule that ended the match has any.
  [[nodiscard]] auto get_outcome_reason() const -> QString { return m_outcome_reason; }

  [[nodiscard]] auto seconds_until_deadline() const -> float;

  // How many strongholds the dead have taken, against how many end the mission.
  // A limit of zero means the mission sets no such rule.
  struct OverrunStatus {
    int lost = 0;
    int limit = 0;
  };
  [[nodiscard]] auto overrun_status() const -> OverrunStatus;

  [[nodiscard]] auto is_game_over() const -> bool { return !m_victory_state.isEmpty(); }

  using VictoryCallback = std::function<void(const QString& state)>;
  void set_victory_callback(VictoryCallback callback) {
    m_victory_callback = std::move(callback);
  }

  using ObjectivesChangedCallback = std::function<void()>;
  void set_objectives_changed_callback(ObjectivesChangedCallback callback) {
    m_objectives_changed_callback = std::move(callback);
  }

  [[nodiscard]] auto objectives() const -> std::vector<ObjectiveStatus>;
  [[nodiscard]] auto optional_objectives() const -> std::vector<ObjectiveStatus>;

  [[nodiscard]] auto serialize_state() const -> QJsonObject;
  void restore_state(const QJsonObject& state);

private:
  struct WorldSummary {
    bool local_has_units = false;
    int local_commander_count = 0;
    int local_non_commander_troop_count = 0;
    int enemy_commander_count = 0;
    QHash<QString, int> enemy_structure_counts;
    QHash<QString, int> local_owned_structure_counts;
    QHash<QString, int> local_captured_structure_counts;
  };

  void on_unit_spawned(const Engine::Core::UnitSpawnedEvent& event);
  void on_unit_died(const Engine::Core::UnitDiedEvent& event);
  void on_barrack_captured(const Engine::Core::BarrackCapturedEvent& event);
  void mark_world_dirty();
  void reevaluate_world_state();
  void refresh_rule_metadata();
  void update_rule_arming(const WorldSummary& summary);
  void evaluate_polled_rules();
  void evaluate_world_state(Engine::Core::World& world);
  void evaluate_rules(const WorldSummary& summary);

  struct CountedProgress {
    int progress = 0;
    int required = 1;
  };
  [[nodiscard]] auto
  counted_progress(const VictoryRule& rule) const -> std::optional<CountedProgress>;
  void fill_progress_fingerprint(std::vector<int>& out) const;
  void append_progress_fingerprint(const std::vector<VictoryObjective>& rules,
                                   std::vector<int>& out) const;
  [[nodiscard]] auto
  statuses_for(const std::vector<VictoryObjective>& rules,
               const std::vector<bool>& complete) const -> std::vector<ObjectiveStatus>;
  void evaluate_spectator_state();
  void finalize_game(const QString& state, const QString& reason = {});

  [[nodiscard]] auto can_evaluate() const -> bool;
  void refresh_tracked_spawn_types();
  [[nodiscard]] auto summarize_world(Engine::Core::World& world) const -> WorldSummary;
  [[nodiscard]] auto check_victory_rule(const VictoryRule& rule,
                                        const WorldSummary& summary) const -> bool;
  [[nodiscard]] auto check_defeat_rule(const DefeatRule& rule,
                                       const WorldSummary& summary) const -> bool;

  VictoryRuleSet m_rule_set;
  VictoryRuleTraits m_traits;
  std::array<bool, Game::Units::k_spawn_type_count> m_tracked_enemy_spawn_types{};
  std::array<bool, Game::Units::k_spawn_type_count> m_tracked_local_spawn_types{};
  double m_elapsed_time = 0.0;
  float m_startup_delay = 0.0F;
  bool m_only_commander_defeat_armed = false;
  bool m_eliminate_commanders_armed = false;
  bool m_assassination = false;
  bool m_world_state_dirty = false;
  bool m_spectator_mode = false;
  bool m_shared_team_objectives = false;
  bool m_spectator_saw_rivals = false;
  float m_spectator_poll_timer = 0.0F;

  int m_objective_owner = 1;
  QString m_victory_state;
  QString m_outcome_reason;

  VictoryCallback m_victory_callback;
  ObjectivesChangedCallback m_objectives_changed_callback;
  std::vector<bool> m_objective_complete;
  std::vector<bool> m_optional_complete;
  std::vector<int> m_published_progress;
  std::vector<int> m_progress_scratch;

  Engine::Core::ScopedEventSubscription<Engine::Core::UnitSpawnedEvent>
      m_unit_spawned_subscription;
  Engine::Core::ScopedEventSubscription<Engine::Core::UnitDiedEvent>
      m_unit_died_subscription;
  Engine::Core::ScopedEventSubscription<Engine::Core::BarrackCapturedEvent>
      m_barrack_captured_subscription;

  WorldSummary m_last_world_summary;
  bool m_has_world_summary = false;

  Engine::Core::World* m_world_ptr = nullptr;
  const UndeadZoneQuery* m_undead_zone_query = nullptr;
  const MissionWaveQuery* m_mission_wave_query = nullptr;
  const ConvoyQuery* m_convoy_query = nullptr;
  const EvacuationQuery* m_evacuation_query = nullptr;

  Game::Systems::GlobalStatsRegistry& m_stats_registry;
  Game::Systems::OwnerRegistry& m_owner_registry;
  Game::Systems::NationRegistry& m_nations;
  Game::Systems::PlayerResourceRegistry& m_economy;
};

} // namespace Game::Systems
