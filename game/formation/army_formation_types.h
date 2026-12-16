#pragma once

#include <QString>
#include <QVector3D>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <optional>
#include <ranges>
#include <string>
#include <unordered_map>
#include <vector>

#include "formation_roles.h"

namespace Game::Formation {

using FormationGroupID = std::uint64_t;
using FormationDoctrineId = std::string;
using EntityID = std::uint64_t;

inline constexpr FormationGroupID k_invalid_group = 0U;
inline constexpr int k_invalid_slot = -1;

inline const FormationDoctrineId k_neutral_doctrine = "neutral";

enum class ArmyFormationIntent : std::uint8_t {
  FactionDefault,
  Line,
  Column,
  Defensive,
  Assault,
  Encirclement,
  SiegeEscort,
  TriplexAcies,
  ConvexCrescent,
  ElephantScreen
};

enum class BattleBand : std::uint8_t {
  None,
  Screen,
  Hastati,
  Principes,
  Triarii,
  CrescentCentre,
  CrescentWing,
  Elephants
};

enum class FlankPreference : std::uint8_t {
  Balanced,
  StrongLeft,
  StrongRight,
  Split
};

enum class RangedPlacement : std::uint8_t {
  Front,
  Rear,
  Skirmish,

  Automatic
};

enum class MixedDoctrinePolicy : std::uint8_t {
  CompositeByRole,
  SeparateContingents,
  CommanderDoctrine,
  MajorityDoctrine
};

enum class SlotStatus : std::uint8_t {
  Valid,
  Adjusted,
  Blocked
};

enum class FormationPhase : std::uint8_t {
  Reforming,
  Formed,
  Disrupted,
  Traversing
};

[[nodiscard]] auto intent_to_string(ArmyFormationIntent intent) -> const char*;
[[nodiscard]] auto intent_display_name(ArmyFormationIntent intent) -> QString;
[[nodiscard]] auto
try_parse_intent(const QString& value) -> std::optional<ArmyFormationIntent>;
[[nodiscard]] auto all_intents() -> std::vector<ArmyFormationIntent>;

[[nodiscard]] auto is_battle_order_intent(ArmyFormationIntent intent) -> bool;

[[nodiscard]] auto battle_band_to_string(BattleBand band) -> const char*;
[[nodiscard]] auto
try_parse_battle_band(const QString& value) -> std::optional<BattleBand>;

[[nodiscard]] auto flank_preference_to_string(FlankPreference pref) -> const char*;
[[nodiscard]] auto
try_parse_flank_preference(const QString& value) -> std::optional<FlankPreference>;

[[nodiscard]] auto ranged_placement_to_string(RangedPlacement placement) -> const char*;
[[nodiscard]] auto
try_parse_ranged_placement(const QString& value) -> std::optional<RangedPlacement>;

[[nodiscard]] auto mixed_policy_to_string(MixedDoctrinePolicy policy) -> const char*;
[[nodiscard]] auto
try_parse_mixed_policy(const QString& value) -> std::optional<MixedDoctrinePolicy>;

[[nodiscard]] auto phase_to_string(FormationPhase phase) -> const char*;
[[nodiscard]] auto phase_display_name(FormationPhase phase) -> QString;

struct FormationSlot {
  int id{k_invalid_slot};
  ArmyRole role{ArmyRole::Centre};

  QVector3D local_offset;
  QVector3D world_position;
  float local_facing{0.0F};
  float facing{0.0F};

  // Counted from the front by where the place lies in the shape.
  int rank{0};

  SlotStatus status{SlotStatus::Valid};
  EntityID occupant{0};

  // The ground its troop covers, and the files its men stand in to cover it.
  float half_width{0.5F};
  float half_depth{0.5F};
  bool heavy{false};
  int files{0};

  BattleBand band{BattleBand::None};
  float yield_depth{0.0F};

  [[nodiscard]] auto is_occupied() const noexcept -> bool { return occupant != 0U; }
  [[nodiscard]] auto is_placeable() const noexcept -> bool {
    return status != SlotStatus::Blocked;
  }
};

struct BattleManoeuvre {
  float centre_yield{0.0F};
  float wing_wheel{0.0F};
  bool wheel_ordered{false};
  bool yielding{false};
  float lane_shift{0.0F};
  bool lanes_opened{false};
};

struct ArmyFormationShape {
  float frontage{0.0F};
  float depth{0.0F};
  float spacing{1.0F};
  int reserve_rows{0};
};

struct ArmyFormationOptions {
  FlankPreference flank_preference{FlankPreference::Balanced};
  RangedPlacement ranged_placement{RangedPlacement::Automatic};
  MixedDoctrinePolicy mixed_policy{MixedDoctrinePolicy::MajorityDoctrine};

  float frontage_scale{1.0F};
  float depth_scale{1.0F};
  float spacing_scale{1.0F};
  int reserve_rows{-1};

  bool preserve_member_order{false};
  bool doctrine_locked{false};
};

// The shape stands at `anchor`, turned to `facing`; every slot's place in the
// world follows from those two. An empty route means it stands where it should.
struct ArmyFormation {
  FormationGroupID id{k_invalid_group};
  FormationDoctrineId doctrine{k_neutral_doctrine};
  ArmyFormationIntent intent{ArmyFormationIntent::FactionDefault};
  ArmyFormationOptions options;
  float requested_frontage{0.0F};
  float requested_spacing{1.0F};

  std::vector<EntityID> members;
  std::vector<FormationSlot> slot_list;
  float frontage{0.0F};
  float depth{0.0F};
  float spacing{1.0F};
  bool compressed{false};

  QVector3D anchor;
  float facing{0.0F};
  std::vector<QVector3D> route;
  float goal_facing{0.0F};
  BattleManoeuvre manoeuvre;

  // Measured from the troops every tick.
  FormationPhase phase{FormationPhase::Reforming};
  float cohesion{1.0F};

  [[nodiscard]] auto is_marching() const -> bool { return !route.empty(); }
  [[nodiscard]] auto goal() const -> QVector3D {
    return route.empty() ? anchor : route.back();
  }
  [[nodiscard]] auto is_formed() const -> bool {
    return phase == FormationPhase::Formed;
  }

  // A place left empty by a troop that fell or was called away.
  [[nodiscard]] auto has_vacancy() const -> bool {
    return std::ranges::any_of(slot_list, std::not_fn(&FormationSlot::is_occupied));
  }

  // Puts every slot where the anchor and the facing say it is.
  void seat();

  [[nodiscard]] auto find_slot(int slot_id) const -> const FormationSlot*;
  [[nodiscard]] auto find_slot_for(EntityID entity) const -> const FormationSlot*;
  [[nodiscard]] auto has_member(EntityID entity) const -> bool;
  [[nodiscard]] auto blocked_slot_count() const -> int;
};

} // namespace Game::Formation
