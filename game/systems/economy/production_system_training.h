#pragma once

#include "core/entity_id.h"
#include "units/troop_type.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems::ProductionTasks {

void tick_completion_effects(Engine::Core::World& world, float delta_time);

void advance_unit_training(Engine::Core::World& world, float delta_time);

auto cancel_temple_training(Engine::Core::World& world,
                            Engine::Core::EntityID building,
                            Game::Units::TroopType product) -> bool;

void reconcile_temple_limits(Engine::Core::World& world);

} // namespace Game::Systems::ProductionTasks
