#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "../core/component_gameplay.h"
#include "../core/entity.h"
#include "../formation/army_formation_types.h"
#include "../systems/alliance_board.h"
#include "../systems/economy/building_research.h"
#include "../systems/economy/marketplace_system.h"
#include "../systems/movement/order_service.h"
#include "../systems/navigation/wall_network_service.h"
#include "../systems/resource_types.h"
#include "../units/troop_type.h"

namespace Game::Command {

enum class Source : std::uint8_t {
  LocalPlayer,
  AI,
  Replay,
  Script,
  Network
};

struct Move {
  std::vector<Engine::Core::EntityID> units;

  // One for each troop, or a single one: then the whole company goes to that spot
  // and finds its places when it gets there.
  std::vector<QVector3D> targets;

  std::vector<float> facing_angles;
  Game::Systems::MoveOrderKind kind = Game::Systems::MoveOrderKind::PlayerMove;
  bool preserve_formation_mode = false;

  // Shift: each troop still marching walks there after its current walk and
  // earlier queued legs; an idle troop sets off at once.
  bool queue = false;

  [[nodiscard]] auto sends_a_company() const -> bool {
    return units.size() > 1U && targets.size() == 1U;
  }
  [[nodiscard]] auto target_of(std::size_t unit) const -> const QVector3D& {
    return targets.size() == 1U ? targets.front() : targets[unit];
  }
};

struct AttackTarget {
  std::vector<Engine::Core::EntityID> units;
  Engine::Core::EntityID target = Engine::Core::NULL_ENTITY;
  bool should_chase = true;
  bool sally = false;
};

struct Stop {
  std::vector<Engine::Core::EntityID> units;
};

struct SetHold {
  std::vector<Engine::Core::EntityID> units;
  bool active = true;
};

struct SetGuard {
  std::vector<Engine::Core::EntityID> units;
  bool active = true;
  QVector3D anchor;
  bool has_anchor = false;
};

struct SetRunMode {
  std::vector<Engine::Core::EntityID> units;
  bool active = true;
};

struct Patrol {
  std::vector<Engine::Core::EntityID> units;
  QVector3D first_waypoint;
  QVector3D second_waypoint;
};

struct SetRallyPoint {
  Engine::Core::EntityID building = Engine::Core::NULL_ENTITY;
  QVector3D position;
};

struct SetGateMode {
  std::vector<Engine::Core::EntityID> units;
  Engine::Core::GateComponent::ManualMode mode{
      Engine::Core::GateComponent::ManualMode::Automatic};
};

struct SetHomeReporting {
  std::vector<Engine::Core::EntityID> units;
  bool active = true;
};

struct Research {
  Engine::Core::EntityID philosopher = Engine::Core::NULL_ENTITY;
  Game::Systems::ResearchTopic topic = Game::Systems::ResearchTopic::Housing;
};

struct SetAutoGather {
  std::vector<Engine::Core::EntityID> units;
  bool active = true;

  std::string priority_product_type;
};

struct Produce {
  Engine::Core::EntityID building = Engine::Core::NULL_ENTITY;
  Game::Units::TroopType product = Game::Units::TroopType::Archer;

  int count = 1;

  bool toggle_repeat = false;
  bool cancel = false;

  std::optional<Game::Systems::NationID> band_nation;
};

enum class TradeDirection : std::uint8_t {
  Buy,
  Sell
};
struct Trade {
  Game::Systems::ResourceType resource = Game::Systems::ResourceType::Wood;
  TradeDirection direction = TradeDirection::Buy;
};

struct AllyTribute {
  int ally_owner = 0;
  Game::Systems::ResourceType resource = Game::Systems::ResourceType::Wood;
  int amount = 0;
  bool request = false;
};

struct AllyCall {
  Engine::Core::EntityID target = Engine::Core::NULL_ENTITY;
  Game::Systems::AllyCallKind kind = Game::Systems::AllyCallKind::Defend;
};

struct AllyAppealAnswer {
  std::uint32_t appeal_id = 0;
  bool accept = false;
};

struct AIAllyCall {
  Game::Systems::AllyCallKind kind = Game::Systems::AllyCallKind::Defend;
  Engine::Core::EntityID target = Engine::Core::NULL_ENTITY;
  int target_owner = 0;
  float target_x = 0.0F;
  float target_z = 0.0F;
};

struct AIAllyAppealReply {
  Game::Systems::AllyAppealReply reply;
  float goodwill_change = 0.0F;
  bool answers_player = false;
};

struct SetGarrisonLeash {
  float x = 0.0F;
  float z = 0.0F;
  float half_x = 0.0F;
  float half_z = 0.0F;
};

struct RollStones {
  std::vector<Engine::Core::EntityID> units;
};

struct CrossByRaft {
  std::vector<Engine::Core::EntityID> units;
};

enum class CommanderAbility : std::uint8_t {
  Aura,
  Rally,
  FlagRally
};
struct UseCommanderAbility {
  Engine::Core::EntityID commander = Engine::Core::NULL_ENTITY;
  CommanderAbility ability = CommanderAbility::Aura;
  QVector3D target;
};

struct SetFormationMode {
  std::vector<Engine::Core::EntityID> units;
  bool active = true;
};

struct DeployFormation {
  std::vector<Engine::Core::EntityID> units;
  QVector3D anchor;
  float facing = 0.0F;
  float frontage = 0.0F;
  float spacing = 1.0F;
  Game::Formation::ArmyFormationIntent intent =
      Game::Formation::ArmyFormationIntent::FactionDefault;
  Game::Formation::FormationDoctrineId doctrine;
  Game::Formation::ArmyFormationOptions options;
  Game::Systems::MoveOrderKind kind = Game::Systems::MoveOrderKind::FormationMove;

  // Shift: an army on the march goes on to this place from where it is bound.
  bool queue = false;
};

struct ReleaseFormation {
  std::vector<Engine::Core::EntityID> units;
};

struct StartConstruction {
  std::vector<Engine::Core::EntityID> units;
  std::string construction_type;
  QVector3D site;
  float rotation_y = 0.0F;

  bool queue = false;
};

struct PlaceWallPlan {
  std::vector<Engine::Core::EntityID> units;
  bool gate = false;
  int anchor_x = 0;
  int anchor_z = 0;
  int target_x = 0;
  int target_z = 0;
  float rotation_y = 0.0F;
  bool ladder = false;
  float pointer_x = 0.0F;
  float pointer_z = 0.0F;
  Game::Systems::WallCorner corner = Game::Systems::WallCorner::Straight;
  bool tower = false;
  std::vector<Engine::Core::EntityID> replaced_walls;
};

struct PlaceBuilding {
  std::string building_type;
  QVector3D position;
  float rotation_y = 0.0F;
};

struct DeliverCivilians {
  std::vector<Engine::Core::EntityID> units;
  Engine::Core::EntityID barracks = Engine::Core::NULL_ENTITY;
};

struct RepairStructure {
  std::vector<Engine::Core::EntityID> units;
  Engine::Core::EntityID structure = Engine::Core::NULL_ENTITY;
};

struct DivideSquads {
  std::vector<Engine::Core::EntityID> units;
};

struct MergeSquads {
  std::vector<Engine::Core::EntityID> units;
};

struct DismantleStructure {
  std::vector<Engine::Core::EntityID> units;
  Engine::Core::EntityID structure = Engine::Core::NULL_ENTITY;
};

struct StartHarvest {
  std::vector<Engine::Core::EntityID> units;
  std::string construction_type;
  Engine::Core::EntityID resource_target = Engine::Core::NULL_ENTITY;
  QVector3D site;
};

using Payload = std::variant<Move,
                             AttackTarget,
                             Stop,
                             SetHold,
                             SetGuard,
                             SetRunMode,
                             Patrol,
                             SetRallyPoint,
                             SetGateMode,
                             SetAutoGather,
                             Produce,
                             Trade,
                             UseCommanderAbility,
                             SetFormationMode,
                             DeployFormation,
                             ReleaseFormation,
                             StartConstruction,
                             StartHarvest,
                             DeliverCivilians,
                             RepairStructure,
                             DismantleStructure,
                             DivideSquads,
                             MergeSquads,
                             PlaceWallPlan,
                             PlaceBuilding,
                             AllyTribute,
                             AllyCall,
                             AllyAppealAnswer,
                             RollStones,
                             CrossByRaft,
                             Game::Systems::AllyTributeAnswer,
                             AIAllyCall,
                             Game::Systems::AllyCallAnswer,
                             Game::Systems::AllyAppeal,
                             AIAllyAppealReply,
                             SetGarrisonLeash,
                             SetHomeReporting,
                             Research>;

struct Command {
  Source source = Source::LocalPlayer;

  int owner_id = 0;

  std::uint64_t submitted_tick = 0;
  Payload payload;

  bool replayed = false;
};

[[nodiscard]] auto source_name(Source source) -> const char*;

[[nodiscard]] auto payload_name(const Payload& payload) -> const char*;

[[nodiscard]] auto
affected_units(const Payload& payload) -> const std::vector<Engine::Core::EntityID>*;

} // namespace Game::Command
