#pragma once

#include <cstdint>

namespace Engine::Core {
class World;
class Entity;
enum class CommanderCombatIntentType : std::uint8_t;
} // namespace Engine::Core

namespace Game::Systems::Combat {

[[nodiscard]] auto
commander_link_still_swinging(Engine::Core::Entity* attacker) -> bool;

void begin_rts_melee_action(Engine::Core::World& world,
                            Engine::Core::Entity* attacker,
                            Engine::Core::Entity* target,
                            int damage);

void begin_rts_bow_action(Engine::Core::World& world,
                          Engine::Core::Entity* attacker,
                          Engine::Core::Entity* target,
                          int damage,
                          float duration);

// A blow of a champion in the arena, who says himself how he means to strike. His
// signature opens an exchange whenever it is ready.
void begin_duel_blow(Engine::Core::World& world,
                     Engine::Core::Entity& attacker,
                     Engine::Core::Entity& target,
                     Engine::Core::CommanderCombatIntentType intent,
                     bool outside_reach);

// A blow at nobody in the game: at the people on the stands. It runs its course and
// hurts no fighter.
void begin_blow_at_the_people(Engine::Core::World& world,
                              Engine::Core::Entity& attacker);

[[nodiscard]] auto resolve_melee_swing_cadence(Engine::Core::Entity* attacker,
                                               Engine::Core::Entity* target,
                                               float cooldown) -> float;

} // namespace Game::Systems::Combat
