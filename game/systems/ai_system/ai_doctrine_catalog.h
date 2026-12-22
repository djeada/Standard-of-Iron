#pragma once

#include <QString>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Game::Systems::AI {

enum class DoctrineTarget : std::uint8_t {
  Army,
  Barracks,
  Economy,
  Commander,
  Any,
};

enum class DoctrineArm : std::uint8_t {
  Infantry,
  Missile,
  Cavalry,
  Siege,
};

struct DoctrineRecruitment {

  float ranged_share = 0.5F;

  float cavalry_share = 0.0F;

  float siege_share = 0.0F;

  float mercenary_share = 0.0F;

  std::vector<std::string> preferred;
};

struct DoctrineWave {

  int size = 6;

  float regroup_seconds = 25.0F;

  float spent_fraction = 0.35F;

  // Optional courage and timing overrides. Zero means derive smoothly from
  // personality (aggression / defense) so every commander fights at its own
  // tempo without repeating defaults in JSON.
  float commit_ratio = 0.0F;
  float withdraw_ratio = 0.0F;
  float opening_grace_seconds = 0.0F;
  float assembly_patience_seconds = 0.0F;

  std::vector<DoctrineTarget> target_priority{DoctrineTarget::Army,
                                              DoctrineTarget::Barracks,
                                              DoctrineTarget::Economy,
                                              DoctrineTarget::Any};
};

struct DoctrineGarrison {

  int minimum_units = 2;

  float fraction = 0.25F;
};

enum class SettlementPacing : std::uint8_t {
  BalancedBastion,
  FortifyEarly,
  BarracksFirst,
  EconomyFirst,
  RaiderCamp,
  WarCamp,
};

[[nodiscard]] auto settlement_pacing_name(SettlementPacing pacing) -> const char*;

struct DoctrineSettlement {
  SettlementPacing pacing = SettlementPacing::BalancedBastion;
  int parallel_wall_crews = 2;
  int gold_reserve = 80;
  bool build_marketplace_early = true;
};

struct DoctrineExpansion {
  bool authored = false;
  bool enabled = false;
  int outpost_barracks = -1;
  bool capture_neutrals = true;
};

struct TownPlanStep {
  std::string building;
  float x = 0.0F;
  float z = 0.0F;

  float rotation = 0.0F;
};

enum class SettlementForm {

  OpenCamp,

  ClosedFort,

  RingTown,
};

[[nodiscard]] auto settlement_form_name(SettlementForm form) -> const char*;

enum class MusterSide {
  Inside,
  Outside
};

struct TownPlanOffset {
  float x = 0.0F;
  float z = 0.0F;
};

struct TownPlan {

  static constexpr float k_anchor_clearance = 9.0F;

  std::string id;
  std::string display_name;
  std::vector<TownPlanStep> steps;

  int silhouette_steps = 0;

  // Precomputed once on load so per-tick settlement frame updates are O(1).
  bool cache_valid = false;
  SettlementForm cached_form = SettlementForm::OpenCamp;
  float cached_front_line_z = -k_anchor_clearance;
  TownPlanOffset cached_inside_muster{};
  TownPlanOffset cached_outside_muster{};

  void finalize_cache();

  [[nodiscard]] auto is_silhouette_step(int slot) const -> bool {
    return slot >= 0 && slot < silhouette_steps;
  }

  [[nodiscard]] auto wall_step_count() const -> int;

  [[nodiscard]] auto step_count(std::string_view building) const -> int;

  [[nodiscard]] auto engine_step_count() const -> int;

  [[nodiscard]] auto tower_step_count() const -> int;

  [[nodiscard]] auto gate_step_count() const -> int;

  [[nodiscard]] auto form() const -> SettlementForm;

  [[nodiscard]] auto front_gate() const -> const TownPlanStep*;

  [[nodiscard]] auto front_line_z() const -> float;

  [[nodiscard]] auto muster_offset(MusterSide side) const -> TownPlanOffset;

  [[nodiscard]] static auto
  compass_coverage(const std::vector<TownPlanOffset>& steps) -> float;
};

struct AIDoctrine {
  std::string id;
  std::string strategy = "balanced";
  std::string posture = "field";
  float aggression = 0.5F;
  float defense = 0.5F;
  float harassment = 0.5F;
  std::string town_plan_id;
  const TownPlan* town_plan = nullptr;

  std::string formation;
  DoctrineRecruitment recruitment;
  DoctrineWave wave;
  DoctrineGarrison garrison;
  DoctrineSettlement settlement;
  DoctrineExpansion expansion;
};

auto load_default_ai_doctrine_catalog() -> bool;

void ensure_ai_doctrine_catalog_loaded();

auto load_ai_doctrine_catalog(const QString& doctrines_path,
                              const QString& town_plans_path) -> bool;

void reset_ai_doctrine_catalog();

[[nodiscard]] auto
authored_doctrine(std::string_view commander_id) -> const AIDoctrine*;

[[nodiscard]] auto authored_town_plan(std::string_view plan_id) -> const TownPlan*;

[[nodiscard]] auto ai_doctrine_catalog_loaded() -> bool;

} // namespace Game::Systems::AI
