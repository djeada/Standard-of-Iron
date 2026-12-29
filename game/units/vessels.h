#pragma once

#include "../systems/nation_id.h"

namespace Engine::Core {
class World;
} // namespace Engine::Core

namespace Game::Map {
struct Mooring;
} // namespace Game::Map

namespace Game::Units {

// Lays a vessel at its berth.
void put_out_vessel(Engine::Core::World& world,
                    const Game::Map::Mooring& mooring,
                    Game::Systems::NationID nation,
                    int owner_id);

} // namespace Game::Units
