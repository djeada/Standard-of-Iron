#include "dismantle_system.h"

#include <algorithm>
#include <unordered_map>
#include <vector>

#include "../core/component_gameplay.h"
#include "../core/component_structures.h"
#include "../core/event_manager.h"
#include "../core/world.h"
#include "../units/spawn_type.h"
#include "builder_product_types.h"
#include "combat_system/damage_application.h"
#include "player_feedback.h"
#include "resource_types.h"
#include "systems/economy/construction_cost_catalog.h"
#include "systems/economy/production_system_approach.h"

namespace Game::Systems {

namespace {

auto is_working_on(const Engine::Core::BuilderProductionComponent& builder,
                   Engine::Core::EntityID structure_id) -> bool {
  return builder.structure_task_entity_id == structure_id &&
         builder.product_type == k_builder_product_dismantle && builder.in_progress;
}

void release_crew(Engine::Core::World* world, Engine::Core::EntityID structure_id) {
  for (auto [worker_id, builder] :
       world->view<Engine::Core::BuilderProductionComponent>()) {
    (void)worker_id;
    if (builder.structure_task_entity_id != structure_id ||
        builder.product_type != k_builder_product_dismantle) {
      continue;
    }
    auto* const builder_ptr = &builder;
    builder_ptr->in_progress = false;
    builder_ptr->time_remaining = 0.0F;
    builder_ptr->construction_complete = true;
    builder_ptr->has_construction_site = false;
    builder_ptr->at_construction_site = false;
    builder_ptr->structure_task_entity_id = 0;
  }
}

} // namespace

auto may_be_dismantled(const Engine::Core::Entity& structure) -> bool {
  const auto* unit = structure.get_component<Engine::Core::UnitComponent>();
  const auto* building = structure.get_component<Engine::Core::BuildingComponent>();
  return unit != nullptr && building != nullptr && !building->mission_stake &&
         dismantle_info(Game::Units::spawn_typeToString(unit->spawn_type)).allowed;
}

void DismantleSystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr) {
    return;
  }

  if (world->entities_with<Engine::Core::DismantleSiteComponent>().empty()) {
    return;
  }

  std::unordered_map<Engine::Core::EntityID, int> crew_by_structure;
  std::unordered_map<Engine::Core::EntityID, int> assigned_by_structure;
  for (auto [worker_id, builder, worker_unit] :
       world->view<Engine::Core::BuilderProductionComponent,
                   Engine::Core::UnitComponent>()) {
    if (worker_unit.health <= 0) {
      continue;
    }
    if (builder.structure_task_entity_id != 0 &&
        builder.product_type == k_builder_product_dismantle &&
        builder.has_construction_site) {
      assigned_by_structure[builder.structure_task_entity_id] += 1;
      if (is_working_on(builder, builder.structure_task_entity_id) &&
          builder.at_construction_site &&
          ProductionTasks::crew_at_posts(*world, worker_id, builder)) {
        crew_by_structure[builder.structure_task_entity_id] += 1;
      }
    }
  }

  std::vector<Engine::Core::EntityID> finished;
  std::vector<Engine::Core::EntityID> abandoned;
  for (auto [structure_id, site, unit] :
       world->view<Engine::Core::DismantleSiteComponent,
                   Engine::Core::UnitComponent>()) {
    if (unit.health <= 0) {
      continue;
    }

    const auto crew_it = crew_by_structure.find(structure_id);
    const int crew = crew_it != crew_by_structure.end() ? crew_it->second : 0;
    site.active_workers = crew;

    if (crew == 0) {
      if (!assigned_by_structure.contains(structure_id)) {
        abandoned.push_back(structure_id);
      }
      continue;
    }

    const auto rate = static_cast<float>(std::min(crew, k_max_crew));
    site.progress += (rate * delta_time) / std::max(site.duration, 0.01F);
    if (site.progress < 1.0F) {
      continue;
    }

    finished.push_back(structure_id);
  }

  for (const Engine::Core::EntityID structure_id : abandoned) {
    world->remove<Engine::Core::DismantleSiteComponent>(structure_id);
  }

  for (const Engine::Core::EntityID structure_id : finished) {
    auto* structure = world->get_entity(structure_id);
    const auto* unit = world->try_get<Engine::Core::UnitComponent>(structure_id);
    if (structure == nullptr || unit == nullptr) {
      continue;
    }
    const auto refund =
        dismantle_refund(Game::Units::spawn_typeToString(unit->spawn_type));
    grant_resources(unit->owner_id, structure_id, refund);
    release_crew(world, structure_id);
    Engine::Core::AudioCueEvent done = Engine::Core::AudioCueEvent::for_owner(
        unit->owner_id, "build.construction_complete");
    if (const auto* transform =
            world->try_get<Engine::Core::TransformComponent>(structure_id)) {
      done.at(transform->position.x, transform->position.y, transform->position.z);
    }
    Engine::Core::EventManager::instance().publish(done);

    Combat::apply_unit_damage(world, structure, unit->max_health);
    world->remove<Engine::Core::DismantleSiteComponent>(structure_id);

    world->remove<Engine::Core::DeathAnimationComponent>(structure_id);
    if (auto* renderable =
            world->try_get<Engine::Core::RenderableComponent>(structure_id)) {
      renderable->visible = false;
    }
    world->emplace<Engine::Core::PendingRemovalComponent>(structure_id);
  }
}

} // namespace Game::Systems
