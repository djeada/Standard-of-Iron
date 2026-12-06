#include "owner_queries.h"

#include <algorithm>

#include "../core/ambient_session.h"
#include "../core/death_sequence.h"
#include "../core/world.h"
#include "troop_count_registry.h"

namespace Game::Systems {

auto troop_count_for(const Engine::Core::World& world, int owner_id) -> int {

  auto& counts = *Game::Session::services_for(world).troop_counts;
  counts.refresh_from_world(world);
  return counts.get_troop_count(owner_id);
}

auto authoritative_troop_count_for(const Engine::Core::World& world,
                                   int owner_id) -> int {
  auto& counts = *Game::Session::services_for(world).troop_counts;
  counts.rebuild_from_world(world);
  return counts.get_troop_count(owner_id);
}

auto squads_fielded_or_training(const Engine::Core::World& world,
                                int owner_id,
                                Game::Units::TroopType type) -> int {
  const auto spawn = Game::Units::spawn_typeFromTroopType(type);
  int squads = 0;
  for (auto [id, unit] : world.view<Engine::Core::UnitComponent>()) {
    if (unit.owner_id != owner_id || unit.health <= 0 ||
        world.has<Engine::Core::PendingRemovalComponent>(id) ||
        world.has<Engine::Core::DeathAnimationComponent>(id)) {
      continue;
    }
    if (unit.spawn_type == spawn) {
      ++squads;
      continue;
    }
    if (!Game::Units::is_building_spawn(unit.spawn_type)) {
      continue;
    }
    const auto* production = world.try_get<Engine::Core::ProductionComponent>(id);
    if (production == nullptr) {
      continue;
    }
    if (production->in_progress && production->product_type == type) {
      ++squads;
    }
    squads += static_cast<int>(std::count(production->production_queue.begin(),
                                          production->production_queue.end(),
                                          type));
  }
  return squads;
}

} // namespace Game::Systems
