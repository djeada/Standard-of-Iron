#pragma once

#include "game/core/entity.h"

namespace Engine::Core {
class World;
}

namespace Game::Mission {

// Puts a unit in the commander's retinue: it guards the commander of its owner,
// so it walks where the commander walks and fights what comes near. An order
// given by the player releases it, as with any guard.
auto join_commander(Engine::Core::World& world,
                    Engine::Core::EntityID follower_id,
                    int owner_id) -> bool;

} // namespace Game::Mission
