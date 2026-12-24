#pragma once

namespace Engine::Core {
class World;
}

namespace Game::Systems {

// Computer players send idle archers up to the stretches of their walls that enemies
// come near to, and along them when the enemies move on.
void man_threatened_walls(Engine::Core::World& world);

} // namespace Game::Systems
