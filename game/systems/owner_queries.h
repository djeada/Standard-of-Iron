#pragma once

#include "../units/troop_type.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems {

[[nodiscard]] auto troop_count_for(const Engine::Core::World& world,
                                   int owner_id) -> int;

[[nodiscard]] auto authoritative_troop_count_for(const Engine::Core::World& world,
                                                 int owner_id) -> int;

[[nodiscard]] auto squads_fielded_or_training(const Engine::Core::World& world,
                                              int owner_id,
                                              Game::Units::TroopType type) -> int;

} // namespace Game::Systems
