#include "map_session.h"

#include "../core/world.h"
#include "../map/map_definition.h"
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

void configure_map_systems(Engine::Core::World& world,
                           const Game::Map::MapDefinition& map_definition,
                           Game::Systems::VictoryService* victory_service) {
  if (auto* session = SessionContext::for_world(world)) {
    session->simulation_visibility().set_scouted_areas(map_definition.scouted_areas);
  }
  if (auto* undead_system = world.get_system<Game::Systems::UndeadAwakeningSystem>()) {
    undead_system->configure(map_definition);
    if (victory_service != nullptr) {
      victory_service->set_undead_zone_query(undead_system);
    }
  }
  if (auto* vein_system = world.get_system<Game::Systems::CursedGoldVeinSystem>()) {
    vein_system->configure(map_definition);
  }
  if (auto* rockfall_system = world.get_system<Game::Systems::RockfallSystem>()) {
    rockfall_system->configure(map_definition);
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
    wildlife_system->configure(map_definition);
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
