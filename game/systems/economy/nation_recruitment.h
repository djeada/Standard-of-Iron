#pragma once

#include <array>
#include <optional>
#include <string_view>

#include "core/entity_id.h"
#include "core/match_rules.h"
#include "systems/nation_id.h"
#include "systems/resource_types.h"
#include "units/spawn_type.h"
#include "units/troop_type.h"

namespace Engine::Core {
class World;
class Entity;
} // namespace Engine::Core

namespace Game::Systems {

struct Nation;
struct TroopType;
struct MercenaryBand;

struct RecruitQuote {
  bool offered = false;
  Game::Units::SpawnType building = Game::Units::SpawnType::Barracks;
  int manpower = 0;
  ResourceAmounts resources{};
  float build_time = 0.0F;
  int individuals = 1;

  NationID troop_nation = NationID::RomanRepublic;
  const MercenaryBand* band = nullptr;
  int max_squads = 0;
  std::optional<Game::Units::SpawnType> requires_building;
};

[[nodiscard]] auto owner_nation(const Engine::Core::World& world,
                                int owner_id) -> const Nation*;

[[nodiscard]] auto production_nation_id(const Engine::Core::World& world,
                                        int owner_id) -> NationID;

// Snapshots and live orders differ only in how they establish building ownership.
[[nodiscard]] auto recruit_resource_costs(const Nation& nation,
                                          const TroopType& troop,
                                          bool has_fabrica) -> ResourceAmounts;

// Shared by the build palette and the resource/cost overview.
inline constexpr std::array k_buildable_items = {
    Game::Units::SpawnType::Home,
    Game::Units::SpawnType::Farm,
    Game::Units::SpawnType::Barracks,
    Game::Units::SpawnType::DefenseTower,
    Game::Units::SpawnType::Marketplace,
    Game::Units::SpawnType::Temple,
    Game::Units::SpawnType::WallSegment,
    Game::Units::SpawnType::WallGate,
    Game::Units::SpawnType::WallLadder,
    Game::Units::SpawnType::Catapult,
    Game::Units::SpawnType::Ballista,
    Game::Units::SpawnType::Ram,
    Game::Units::SpawnType::SiegeTower,
    Game::Units::SpawnType::MercenaryCamp,
    Game::Units::SpawnType::ElephantStables,
    Game::Units::SpawnType::Fabrica,
    Game::Units::SpawnType::Castra,
    Game::Units::SpawnType::Barricade,
    Game::Units::SpawnType::BurningOil,
    Game::Units::SpawnType::SnareTrap,
    Game::Units::SpawnType::Spikes,
    Game::Units::SpawnType::IncendiaryBarrel};

[[nodiscard]] auto nation_may_build(const Nation* nation,
                                    Game::Session::MatchRules rules,
                                    Game::Units::SpawnType type,
                                    const Engine::Core::World* world = nullptr) -> bool;

[[nodiscard]] auto nation_may_build(const Engine::Core::World& world,
                                    int owner_id,
                                    std::string_view item_type) -> bool;

[[nodiscard]] auto civilian_reserve_grant(const Engine::Core::World& world,
                                          int owner_id) -> int;

[[nodiscard]] auto
resolve_band(const Nation& nation,
             Game::Units::TroopType unit_type,
             std::optional<NationID> band_nation) -> const MercenaryBand*;

[[nodiscard]] auto
quote_recruit(const Engine::Core::World& world,
              int owner_id,
              Game::Units::TroopType unit_type,
              std::optional<NationID> band_nation = std::nullopt) -> RecruitQuote;

[[nodiscard]] auto owner_has_standing(const Engine::Core::World& world,
                                      int owner_id,
                                      Game::Units::SpawnType type) -> bool;

enum class NationRecruitRefusal {
  None,
  NotInRoster,
  WrongBuilding,
  NeedsBuilding,
  TypeLimitReached
};

[[nodiscard]] auto nation_recruit_ruling(const Engine::Core::World& world,
                                         const Engine::Core::Entity& building,
                                         Game::Units::TroopType unit_type,
                                         std::optional<NationID> band_nation,
                                         int planned = 0) -> NationRecruitRefusal;

} // namespace Game::Systems
