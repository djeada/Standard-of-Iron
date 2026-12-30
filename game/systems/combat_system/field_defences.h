#pragma once

namespace Engine::Core {
class World;
}

namespace Game::Systems::Combat {

// How fast burning oil flies from its pot, in metres per second.
inline constexpr float k_thrown_oil_speed = 9.0F;

// Once a crew has left them, traps and oil pots go off by themselves at the first enemy
// who comes near enough.
void advance_field_defences(Engine::Core::World& world, float delta_time);

} // namespace Game::Systems::Combat
