#pragma once

#include <QString>

#include <cstdint>
#include <functional>
#include <string_view>
#include <utility>

#include "game/map/undead_shrine_placement.h"
#include "resource_types.h"
#include "undead_zone_runtime.h"

namespace Engine::Core {
class UnitComponent;
class World;
} // namespace Engine::Core

namespace Game::Map {
class TerrainService;
struct MapDefinition;
} // namespace Game::Map

namespace Game::Units {
class UnitFactoryRegistry;
}

namespace Game::Systems {

class GlobalStatsRegistry;
class NationRegistry;
class OwnerRegistry;

// A shrine stays a shrine whoever holds it: purified, it is a landmark and nobody's
// camp.
[[nodiscard]] auto is_sepulcher_shrine(const Engine::Core::UnitComponent& unit) -> bool;

// What a purified shrine gives up: each resource of the hoard lands within a
// quarter either side of its authored amount, in fives. The roll depends only on
// the match seed and the shrine's key, so a replay or a reload pays the same.
[[nodiscard]] auto roll_shrine_spoils(const ResourceAmounts& hoard,
                                      std::uint64_t match_seed,
                                      std::string_view shrine_key) -> ResourceAmounts;

// Pays the spoils out and returns them worded for the player, e.g.
// "95 Gold, 70 Food". Empty when there was nothing to pay.
[[nodiscard]] auto grant_shrine_spoils(int owner_id,
                                       Engine::Core::EntityID anchor,
                                       const ResourceAmounts& spoils) -> QString;

// One message for everyone addressed; the side that was paid also reads what it
// recovered.
void announce_shrine_purified(int audience_owner,
                              int paid_owner,
                              const QString& spoils,
                              bool destroyed);

class UndeadShrine {
public:
  UndeadShrine(Game::Map::TerrainService& terrain,
               OwnerRegistry& owners,
               NationRegistry& nations,
               GlobalStatsRegistry& stats,
               std::function<std::uint64_t()> match_seed = {});

  void register_zone_owner(const UndeadRuntimeZone& zone) const;
  void place(const Game::Map::MapDefinition& map_definition,
             UndeadRuntimeZone& zone,
             Game::Map::UndeadShrineExclusions& exclusions) const;

  void ensure_anchor_structure(Engine::Core::World& world,
                               UndeadRuntimeZone& zone,
                               Game::Units::UnitFactoryRegistry* factories,
                               bool enables_production = true) const;
  void sync_anchor_production(Engine::Core::World& world,
                              const UndeadRuntimeZone& zone,
                              bool enables_production) const;
  void refresh_anchor_structure(Engine::Core::World& world,
                                UndeadRuntimeZone& zone) const;
  void refresh_capture_lock(Engine::Core::World& world,
                            const UndeadRuntimeZone& zone) const;

  void break_garrison(Engine::Core::World& world,
                      UndeadRuntimeZone& zone,
                      bool captured) const;

private:
  // The side a broken shrine's spoils go to: its captor, else whoever woke it,
  // else the first human. Zero when there is nobody.
  [[nodiscard]] auto clear_beneficiary(Engine::Core::World& world,
                                       const UndeadRuntimeZone& zone,
                                       bool captured) const -> int;

  Game::Map::TerrainService& m_terrain;
  OwnerRegistry& m_owners;
  NationRegistry& m_nations;
  GlobalStatsRegistry& m_stats;
  std::function<std::uint64_t()> m_match_seed;
};

} // namespace Game::Systems
