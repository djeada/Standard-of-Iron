#pragma once

#include "game/core/entity_id.h"

namespace Engine::Core {
class Entity;
class World;
} // namespace Engine::Core

namespace Game::Commander {

[[nodiscard]] auto find_commander(Engine::Core::World& world,
                                  int owner) -> Engine::Core::Entity*;
// Both his feet are on it: he is in no jump, up on nothing and on no animal.
[[nodiscard]] auto stands_on_the_ground(const Engine::Core::World& world,
                                        Engine::Core::EntityID commander_id) -> bool;
void begin_control(Engine::Core::Entity& commander);
void end_control(Engine::Core::World* world, Engine::Core::EntityID commander_id);
void resume_control(Engine::Core::Entity& commander);

} // namespace Game::Commander
