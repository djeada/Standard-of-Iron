#pragma once

#include "core/entity_id.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems::ProductionTasks {

void tick_completion_effects(Engine::Core::World& world, float delta_time);

void advance_unit_training(Engine::Core::World& world, float delta_time);

auto cancel_healer_training(Engine::Core::World& world,
                            Engine::Core::EntityID building) -> bool;

void reconcile_healer_limit(Engine::Core::World& world);

} // namespace Game::Systems::ProductionTasks
