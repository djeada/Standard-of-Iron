#pragma once

namespace Engine::Core {
class Entity;
class World;
} // namespace Engine::Core

namespace Game::Systems::Combat {

// Goes after a commander who fights in person to where no road leads: up on the stands,
// onto a roof, and down again when he jumps. True while he does. Then nobody else may
// tell his legs where to go.
[[nodiscard]] auto scrambles_after(Engine::Core::World& world,
                                   Engine::Core::Entity& hunter,
                                   const Engine::Core::Entity& quarry,
                                   float close_enough) -> bool;

} // namespace Game::Systems::Combat
