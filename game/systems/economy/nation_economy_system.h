#pragma once

#include <QJsonObject>

#include <map>
#include <set>
#include <vector>

#include "building_research.h"
#include "core/entity_id.h"
#include "core/system.h"

namespace Engine::Core {
class World;
class UnitComponent;
} // namespace Engine::Core

namespace Game::Systems {

class NationEconomySystem : public Engine::Core::System {
public:
  static constexpr float k_payday_seconds = 60.0F;
  static constexpr float k_unpaid_morale_loss = 20.0F;

  static constexpr float k_home_ground_radius = 30.0F;

  static constexpr float k_rank_health_bonus = 0.15F;
  static constexpr float k_battle_over_seconds = 20.0F;

  void update(Engine::Core::World* world, float delta_time) override;

  // Take the initial set once, before the first capture. A field camp built
  // later, a shrine or a gold vein can never become a control point.
  void configure_checkpoints(const std::vector<Engine::Core::EntityID>& camps,
                             bool income,
                             bool domination);
  [[nodiscard]] auto has_checkpoints() const -> bool { return !m_checkpoints.empty(); }
  [[nodiscard]] auto is_checkpoint(Engine::Core::EntityID id) const -> bool {
    return m_checkpoints.contains(id);
  }
  [[nodiscard]] auto is_domination() const -> bool { return m_domination; }
  [[nodiscard]] auto domination_winner() const -> int {
    return m_hold_seconds >= k_domination_seconds ? m_holder : -1;
  }
  struct CheckpointStatus {
    int held = 0;
    int total = 0;
    bool enemy_controls_all = false;
    int seconds_held = 0;
  };
  [[nodiscard]] auto checkpoint_status(const Engine::Core::World& world,
                                       int local_owner) const -> CheckpointStatus;

  static constexpr double k_domination_seconds = 90.0;
  static constexpr double k_checkpoint_payday = 30.0;
  static constexpr int k_checkpoint_gold = 25;

  [[nodiscard]] auto phase() const -> Engine::Core::SystemPhase override {
    return Engine::Core::SystemPhase::Economy;
  }

  [[nodiscard]] auto elapsed_seconds() const -> float { return m_elapsed; }

  [[nodiscard]] auto seconds_to_next_levy(const Engine::Core::World& world,
                                          int owner_id) const -> float;

  [[nodiscard]] static auto upkeep_per_minute(const Engine::Core::World& world,
                                              int owner_id) -> int;
  [[nodiscard]] static auto trade_income_per_minute(const Engine::Core::World& world,
                                                    int owner_id) -> int;

  // Tolls taken at a town's gates, for every nation: a walled town pays its
  // way, so raising one is an investment rather than only an expense.
  static constexpr int k_gate_toll_per_minute = 6;
  static constexpr int k_gate_toll_max_gates = 4;
  [[nodiscard]] static auto gate_tolls_per_minute(const Engine::Core::World& world,
                                                  int owner_id) -> int;

  [[nodiscard]] auto serialize_state() const -> QJsonObject;
  void restore_state(const QJsonObject& state);

  [[nodiscard]] auto research() -> BuildingResearch& { return m_research; }
  [[nodiscard]] auto research() const -> const BuildingResearch& { return m_research; }

  static void pay_upkeep(Engine::Core::World& world, int owner_id);
  static void pay_trade_income(Engine::Core::World& world, int owner_id);
  static void pay_gate_tolls(Engine::Core::World& world, int owner_id);
  static auto call_levy(Engine::Core::World& world, int owner_id) -> int;

  static auto promote(Engine::Core::UnitComponent& unit, int rank) -> bool;

private:
  struct Checkpoint {
    int owner = -1;
    double income_seconds = 0.0;
  };
  std::map<Engine::Core::EntityID, Checkpoint> m_checkpoints;
  bool m_checkpoint_income = false;
  bool m_domination = false;
  double m_hold_seconds = 0.0;
  int m_holder = -1;
  void update_checkpoints(Engine::Core::World& world, float seconds);

  void refund_fallen_squads(Engine::Core::World& world);
  void heal_in_camps(Engine::Core::World& world, float seconds);
  void track_veterans(Engine::Core::World& world, float seconds);

  struct BattleWatch {
    bool fighting = false;
    float quiet = 0.0F;
    int last_health = 0;
  };
  std::map<Engine::Core::EntityID, BattleWatch> m_battles;

  BuildingResearch m_research;
  float m_elapsed{0.0F};
  std::set<Engine::Core::EntityID> m_refunded;
};

} // namespace Game::Systems
