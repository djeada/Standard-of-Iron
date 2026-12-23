#pragma once

#include <QJsonObject>
#include <queue>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>

#include "../core/event_manager.h"
#include "../core/system.h"
#include "ai_system/ai_behavior_registry.h"
#include "ai_system/ai_command_filter.h"
#include "ai_system/ai_types.h"
#include "ai_system/ai_worker.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems {

class AllianceBoard;
class NationRegistry;
class OwnerRegistry;

class AISystem : public Engine::Core::System {
public:
  struct Services {
    OwnerRegistry& owners;
    NationRegistry& nations;
    bool authority = true;
  };

  explicit AISystem(Services services);
  ~AISystem() override;

  void update(Engine::Core::World* world, float delta_time) override;

  void reinitialize();
  void shutdown_workers();

  void wait_for_decisions();

  void prepare_initial_decisions(Engine::Core::World& world);

  [[nodiscard]] auto await_initial_decisions(std::chrono::milliseconds budget) -> bool;

  [[nodiscard]] auto initial_decisions_ready() const -> bool;

  void set_update_interval(float interval) { m_update_interval = interval; }
  [[nodiscard]] auto ai_player_count() const -> std::size_t {
    return m_ai_instances.size();
  }
  [[nodiscard]] auto ai_update_timer(std::size_t index) const -> float {
    return (index < m_ai_instances.size()) ? m_ai_instances[index].update_timer : 0.0F;
  }
  [[nodiscard]] auto completed_decision_count() const -> std::uint64_t {
    return m_completed_decision_count;
  }
  [[nodiscard]] auto snapshot_build_count() const -> std::uint64_t {
    return m_snapshot_build_count;
  }
  [[nodiscard]] auto applied_command_count() const -> std::uint64_t {
    return m_applied_command_count;
  }

  [[nodiscard]] auto refused_command_count() const -> std::uint64_t {
    return m_refused_command_count;
  }

  [[nodiscard]] auto decisions_over_wait_budget() const -> std::uint64_t {
    return m_decisions_over_wait_budget;
  }

  [[nodiscard]] auto longest_decision_wait_us() const -> std::uint64_t {
    return m_longest_decision_wait_us;
  }

  [[nodiscard]] auto decision_thread_count() const -> std::size_t;

  void set_decision_wait_budget(std::chrono::microseconds budget) {
    m_decision_wait_budget = budget;
  }

  void set_ai_profile(int player_id, const AI::AIPlayerProfile& profile);

  struct AIPlayerState {
    bool valid = false;
    AI::AIStrategy strategy = AI::AIStrategy::Balanced;
    AI::AIPosture posture = AI::AIPosture::Field;
    AI::AIState state = AI::AIState::Idle;
    float aggression_modifier = 0.0F;
    float defense_modifier = 0.0F;
    int proactive_attack_size = 0;
    int reactive_attack_size = 0;

    QString difficulty_level;
    float update_interval_multiplier = 1.0F;
    float production_rate_multiplier = 1.0F;
    float scouting_distance_multiplier = 1.0F;
  };

  [[nodiscard]] auto ai_player_state(int player_id) const -> AIPlayerState;

  [[nodiscard]] auto plan_for(int player_id) const -> const AI::AIContext*;

  [[nodiscard]] auto ally_goodwill(int ai_owner, int owner) const -> float;

  [[nodiscard]] auto serialize_state() const -> QJsonObject;
  void restore_state(const QJsonObject& state);

private:
  struct AIInstance {
    AI::AIContext context;

    std::unique_ptr<AI::AIBehaviorRegistry> behavior_registry;
    std::unique_ptr<AI::AIWorker> worker;
    float update_timer = 0.0F;

    bool job_pending = false;
    std::uint64_t job_due_update = 0;

    // Preserved across an in-flight worker job if set_ai_profile() is called
    // before the worker returns, preventing stale result overwrite.
    std::optional<AI::AIStrategyConfig> pending_strategy_config;

    struct LeashState {
      bool sent = false;
      float x = 0.0F;
      float z = 0.0F;
      float half_x = 0.0F;
      float half_z = 0.0F;
    };
    LeashState last_leash;

    std::unordered_map<Engine::Core::EntityID, float> unmerged_building_attacks;

    AI::KnownObjectives known_objectives;

    std::vector<AI::AllyPledge> pledges;
    float last_plea_at = -1.0e9F;

    struct InstanceAppeal {
      std::uint32_t appeal_id = 0;
      int to_owner = 0;
      Game::Systems::AllyAppealKind kind = Game::Systems::AllyAppealKind::Resources;
      Game::Systems::ResourceType resource = Game::Systems::ResourceType::Gold;
      float target_x = 0.0F;
      float target_z = 0.0F;
      float asked_at = 0.0F;
      bool accepted = false;
      float accepted_at = 0.0F;
    };
    std::vector<InstanceAppeal> appeals;
    float last_defend_appeal_at = -1.0e9F;
    float last_attack_appeal_at = -1.0e9F;
    float appealed_wave_committed_at = -1.0e9F;

    std::vector<int> marketplace_asked;
  };

  static constexpr std::uint64_t k_decision_latency_updates = 6;
  static constexpr std::chrono::microseconds k_default_decision_wait_budget{4000};
  std::uint64_t m_update_count = 0;

  const AllianceBoard* m_alliance = nullptr;
  std::uint32_t m_latest_appeal_id = 0;
  auto next_appeal_id(const AllianceBoard& board) -> std::uint32_t;

  std::unique_ptr<AI::AIWorkerPool> m_worker_pool;
  std::vector<AIInstance> m_ai_instances;

  AI::AICommandFilter m_command_filter;

  float m_total_game_time = 0.0F;
  float m_update_interval = 0.3F;
  std::uint64_t m_completed_decision_count{0};
  std::uint64_t m_snapshot_build_count{0};
  std::uint64_t m_applied_command_count{0};
  std::uint64_t m_refused_command_count{0};
  std::uint64_t m_decisions_over_wait_budget{0};
  std::uint64_t m_longest_decision_wait_us{0};
  std::chrono::microseconds m_decision_wait_budget{k_default_decision_wait_budget};

  Engine::Core::ScopedEventSubscription<Engine::Core::BuildingAttackedEvent>
      m_building_attacked_subscription;

  Services m_services;
  bool m_initial_decisions_prepared = false;
  std::atomic<bool> m_initial_decisions_ready{false};

  void initialize_ai_players();
  void sync_new_ai_owners();

  auto submit_decision_job(AIInstance& ai,
                           Engine::Core::World& world,
                           float delta_time) -> bool;

  static void populate_behavior_registry(AI::AIBehaviorRegistry& registry);

  void process_results(Engine::Core::World& world);
  void answer_ally_requests(Engine::Core::World& world);
  void answer_ally_calls(Engine::Core::World& world);
  static void remember_called_target(Engine::Core::World& world,
                                     AIInstance& ai,
                                     const AllyCallRequest& call);
  void plead_with_allies(Engine::Core::World& world);
  void notice_built_marketplaces(Engine::Core::World& world, AIInstance& ai) const;
  auto
  ask_for_marketplace(Engine::Core::World& world, AIInstance& ai, int human) -> bool;
  void withdraw_unpayable_pleas(Engine::Core::World& world);
  void appeal_for_military_aid(Engine::Core::World& world);
  void read_appeal_answers(Engine::Core::World& world);
  void follow_up_appeals(Engine::Core::World& world);
  float m_last_any_plea_at = -1.0e9F;

  static void merge_building_attacks(const AIInstance& ai, AI::AIContext& context);

  void on_building_attacked(const Engine::Core::BuildingAttackedEvent& event);
};

} // namespace Game::Systems
