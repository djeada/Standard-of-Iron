#pragma once

#include "../systems/nation_id.h"

namespace Engine::Core {
class TransformComponent;
class World;
} // namespace Engine::Core

namespace Game::Units {

// Leads the horses of a stable out into its yard, one to each of their places.
void put_out_horses(Engine::Core::World& world,
                    const Engine::Core::TransformComponent& stable,
                    Game::Systems::NationID nation);

} // namespace Game::Units
