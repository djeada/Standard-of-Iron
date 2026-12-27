#pragma once

#include <string>
#include <string_view>

#include "core/component_economy.h"
#include "systems/resource_types.h"

namespace Engine::Core {
class World;
class Entity;
class BuilderProductionComponent;
} // namespace Engine::Core

namespace Game::Systems::ProductionTasks {

[[nodiscard]] auto is_wall_network_product(const std::string& product_type) -> bool;

void clear_builder_task_target(Engine::Core::World& world,
                               Engine::Core::BuilderProductionComponent* builder,
                               bool release_tree = true);

void load_onto_hauler(
    Engine::Core::Entity* worker,
    ResourceType resource_type,
    int amount,
    Engine::Core::CarriedFoodForm food_form = Engine::Core::CarriedFoodForm::Grain);

// Puts a crew on a job: what to make or gather and where, for as long as the catalogue
// says it takes.
void begin_job(Engine::Core::BuilderProductionComponent& builder,
               std::string_view product_type,
               float x,
               float z,
               float rotation_y = 0.0F);

[[nodiscard]] auto
is_raising_structure(const Engine::Core::BuilderProductionComponent& builder) -> bool;

void advance_queued_work_if_idle(Engine::Core::World& world,
                                 Engine::Core::Entity& worker,
                                 Engine::Core::BuilderProductionComponent& builder,
                                 float delta_time);

void complete_harvest_task(Engine::Core::World& world,
                           Engine::Core::Entity& worker,
                           Engine::Core::BuilderProductionComponent& builder);

} // namespace Game::Systems::ProductionTasks
