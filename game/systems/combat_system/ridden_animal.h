#pragma once

#include "../../core/commander_ride.h"
#include "damage_application.h"

namespace Engine::Core {
class Entity;
class World;
} // namespace Engine::Core

// What an animal under a rider does in a fight, and what it takes for him.
namespace Game::Systems::Combat {

// The men it meets at this pace go under it, one by one, as long as it has pace enough.
// No horse goes onto a levelled spear: it stops there, and its rider does not. Returns
// how many went under.
[[nodiscard]] auto run_down(Engine::Core::World& world,
                            Engine::Core::Entity& rider,
                            const Engine::Core::Mount& mount,
                            float pace) -> int;

// Has an elephant stamp for its rider. False while it still does.
auto begin_stamp(Engine::Core::World& world, Engine::Core::EntityID elephant) -> bool;

// Its feet come down on whoever stands before them.
void land_stamp(Engine::Core::World& world,
                Engine::Core::Entity& rider,
                const Engine::Core::Mount& elephant);

// Whether a blow meant for a rider finds what he sits on. Nobody reaches up into a
// howdah by hand, and into a saddle only with a spear or from a horse of his own. A
// missile strikes where it arrives.
[[nodiscard]] auto finds_the_animal(const Engine::Core::Mount& mount,
                                    const Engine::Core::Entity* attacker,
                                    const HitManner& manner) -> bool;

// The animal takes it. Returns how much it lost.
auto strike_animal(Engine::Core::World& world,
                   const Engine::Core::Entity& rider,
                   const Engine::Core::Mount& mount,
                   int damage,
                   Engine::Core::Entity* attacker,
                   const HitManner& manner) -> int;

} // namespace Game::Systems::Combat
