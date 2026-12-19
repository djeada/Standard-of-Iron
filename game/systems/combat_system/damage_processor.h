#pragma once

#include "damage_application.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems::Combat {

[[nodiscard]] auto melee_damage_against(const Engine::Core::Entity& target,
                                        int damage) -> int;

void deal_damage(Engine::Core::World* world,
                 Engine::Core::Entity* target,
                 int damage,
                 Engine::Core::EntityID attacker_id = 0,
                 const HitManner& manner = {});

} // namespace Game::Systems::Combat
