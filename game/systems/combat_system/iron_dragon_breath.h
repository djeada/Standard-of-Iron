#pragma once

#include <vector>

#include "../movement/command_service.h"

namespace Engine::Core {
class Entity;
class RpgCommanderActionComponent;
class World;
} // namespace Engine::Core

namespace Game::Systems::Combat {

struct CombatQueryContext;

// Remaining time until the projectile leaves the jaws, in simulation seconds.
[[nodiscard]] auto dragon_warning_seconds(
    const Engine::Core::RpgCommanderActionComponent& action) -> float;

// Choose once, when a breath is ready. A named target always takes precedence.
[[nodiscard]] auto dragon_breath_target(const CombatQueryContext& query,
                                        Engine::Core::Entity& dragon,
                                        Engine::Core::Entity& current,
                                        float range) -> Engine::Core::Entity*;

void commit_dragon_breath(Engine::Core::World& world,
                          Engine::Core::Entity& dragon,
                          Engine::Core::Entity& target);

// While committed, the normal chase must not turn the dragon or stop its bank.
[[nodiscard]] auto
continue_dragon_pass(Engine::Core::World& world,
                     Engine::Core::Entity& dragon,
                     bool attack_ready,
                     std::vector<CommandService::MoveIntent>& intents) -> bool;

} // namespace Game::Systems::Combat
