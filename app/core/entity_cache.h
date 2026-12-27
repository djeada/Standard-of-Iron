#pragma once

#include <cstdint>

namespace Game::Units {
enum class SpawnType : std::uint8_t;
}

namespace Engine::Core {
class UnitSpawnedEvent;
class UnitDiedEvent;
} // namespace Engine::Core

namespace Game::Systems {
class OwnerRegistry;
}

struct EntityCache {
  int player_troop_count = 0;
  int player_barracks_count = 0;
  int enemy_barracks_count = 0;

  [[nodiscard]] auto player_barracks_alive() const -> bool {
    return player_barracks_count > 0;
  }
  [[nodiscard]] auto enemy_barracks_alive() const -> bool {
    return enemy_barracks_count > 0;
  }

  // Rebuilding from a save and applying live spawns must cost the same.
  void add_unit(int owner_id,
                Game::Units::SpawnType type,
                int local_owner_id,
                const Game::Systems::OwnerRegistry& owners);
  void apply_spawn(const Engine::Core::UnitSpawnedEvent& event,
                   int local_owner_id,
                   const Game::Systems::OwnerRegistry& owners);
  void apply_death(const Engine::Core::UnitDiedEvent& event,
                   int local_owner_id,
                   const Game::Systems::OwnerRegistry& owners);

  void reset() { *this = {}; }

private:
  void apply_delta(int owner_id,
                   Game::Units::SpawnType type,
                   int local_owner_id,
                   const Game::Systems::OwnerRegistry& owners,
                   int delta);
};
