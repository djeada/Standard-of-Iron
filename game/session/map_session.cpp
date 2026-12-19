#include "map_session.h"

#include "../core/world.h"
#include "../map/map_definition.h"
#include "../map/terrain_service.h"
#include "../map/visibility_service.h"
#include "../systems/commander_loot_system.h"
#include "../systems/cursed_gold_vein_system.h"
#include "../systems/raft_system.h"
#include "../systems/rockfall_system.h"
#include "../systems/undead_awakening_system.h"
#include "../systems/victory_service.h"
#include "../wildlife/wildlife_system.h"
#include "session_context.h"

namespace Game::Session {

void configure_map_victory(const SessionContext& session,
                           Game::Systems::VictoryService& victory,
                           const Game::Map::VictoryConfig& config,
                           int local_owner,
                           bool spectator) {
  // configure() intentionally treats an empty map objective as elimination.
  if (session.rules().economy_only()) {
    victory.reset();
    return;
  }
  victory.configure(config, local_owner);
  victory.set_spectator_mode(spectator);
}

void configure_map_systems(Engine::Core::World& world,
                           const Game::Map::MapDefinition& map_definition,
                           Game::Systems::VictoryService* victory_service) {
  auto* session = SessionContext::for_world(world);
  const bool economy_only = session != nullptr && session->rules().economy_only();
  if (session != nullptr) {
    session->simulation_visibility().set_scouted_areas(map_definition.scouted_areas);
    if (economy_only) {
      session->terrain().set_supernatural_presence(0.0F);
    }
  }
  // Reconfigure even on restore, so a previous battle cannot leave hazards
  // behind. The cached map stays unchanged for the next match.
  static const Game::Map::MapDefinition empty{.hill_rockfall_caches = false};
  const auto& hazards = economy_only ? empty : map_definition;
  if (auto* undead_system = world.get_system<Game::Systems::UndeadAwakeningSystem>()) {
    undead_system->configure(hazards);
    if (victory_service != nullptr) {
      victory_service->set_undead_zone_query(undead_system);
    }
  }
  if (auto* vein_system = world.get_system<Game::Systems::CursedGoldVeinSystem>()) {
    if (economy_only) {
      vein_system->clear();
    } else {
      vein_system->configure(map_definition);
    }
  }
  if (auto* rockfall_system = world.get_system<Game::Systems::RockfallSystem>()) {
    rockfall_system->configure(hazards);
  }
  // A new map starts with empty packs and nothing on the ground, whatever the
  // last match left behind.
  if (auto* loot_system = world.get_system<Game::Systems::CommanderLootSystem>()) {
    loot_system->reset();
  }
  if (auto* raft_system = world.get_system<Game::Systems::RaftSystem>()) {
    raft_system->configure(map_definition);
  }
  if (auto* wildlife_system = world.get_system<Game::Wildlife::WildlifeSystem>()) {
    if (economy_only) {
      auto wildlife = map_definition.wildlife;
      wildlife.wolves = {};
      wildlife_system->configure(wildlife, map_definition.biome.seed);
    } else {
      wildlife_system->configure(map_definition);
    }
  }
}

auto restore_map_session(const MapSessionRestore& restore) -> SnapshotRestoreReport {
  if (restore.world != nullptr && restore.map != nullptr) {
    configure_map_systems(*restore.world, *restore.map, restore.victory_service);
  }
  if (restore.configure_victory_rules) {
    restore.configure_victory_rules();
  }
  return SessionSnapshot::restore(
      SnapshotScope{.world = restore.world, .map = restore.map}, restore.snapshot);
}

} // namespace Game::Session
