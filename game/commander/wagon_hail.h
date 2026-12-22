#pragma once

#include <string_view>

namespace Engine::Core {
class Entity;
class World;
} // namespace Engine::Core

namespace Game::Commander {

// Whether a wagon of his is close enough for its driver to hear him.
[[nodiscard]] auto drivers_can_hear(Engine::Core::World& world,
                                    const Engine::Core::Entity& commander) -> bool;

// Calls "walk", "halt" or "hurry" to them. False when nobody hears or the word
// means nothing to a driver.
auto hail_wagons(Engine::Core::World& world,
                 Engine::Core::Entity& commander,
                 std::string_view pace) -> bool;

} // namespace Game::Commander
