#include "app/core/entity_cache.h"

#include <algorithm>

#include "game/core/event_manager.h"
#include "game/systems/owner_registry.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_config.h"

void EntityCache::apply_spawn(const Engine::Core::UnitSpawnedEvent& event,
                              int local_owner_id,
                              const Game::Systems::OwnerRegistry& owners) {
  add_unit(event.owner_id, event.spawn_type, local_owner_id, owners);
}

void EntityCache::apply_death(const Engine::Core::UnitDiedEvent& event,
                              int local_owner_id,
                              const Game::Systems::OwnerRegistry& owners) {
  apply_delta(event.owner_id, event.spawn_type, local_owner_id, owners, -1);
}

void EntityCache::add_unit(int owner_id,
                           Game::Units::SpawnType type,
                           int local_owner_id,
                           const Game::Systems::OwnerRegistry& owners) {
  apply_delta(owner_id, type, local_owner_id, owners, 1);
}

void EntityCache::apply_delta(int owner_id,
                              Game::Units::SpawnType type,
                              int local_owner_id,
                              const Game::Systems::OwnerRegistry& owners,
                              int delta) {
  const bool local = owner_id == local_owner_id;
  if (!local && !owners.is_ai(owner_id)) {
    return;
  }
  if (type == Game::Units::SpawnType::Barracks) {
    auto& count = local ? player_barracks_count : enemy_barracks_count;
    count = std::max(0, count + delta);
    return;
  }
  if (local) {
    const int cost = Game::Units::TroopConfig::instance().get_production_cost(type);
    player_troop_count = std::max(0, player_troop_count + delta * cost);
  }
}
