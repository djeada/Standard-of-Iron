#include "production_system_wall.h"

#include <algorithm>
#include <array>
#include <utility>

#include "build_site.h"
#include "construction_cost_catalog.h"
#include "core/component_gameplay.h"
#include "core/world.h"
#include "production_system_builder_task.h"
#include "systems/builder_product_types.h"
#include "systems/navigation/walkability.h"
#include "systems/navigation/wall_network_service.h"
#include "systems/owner_queries.h"
#include "systems/player_feedback.h"
#include "systems/player_resource_registry.h"
#include "units/spawn_type.h"

namespace Game::Systems::ProductionTasks {

namespace {

auto assign_next_wall_site(Engine::Core::World* world,
                           Engine::Core::Entity* builder_entity,
                           Engine::Core::BuilderProductionComponent* builder) -> bool {
  if (world == nullptr || builder_entity == nullptr || builder == nullptr) {
    return false;
  }

  while (!builder->queued_construction_site_ids.empty()) {
    const auto site_id = builder->queued_construction_site_ids.front();
    builder->queued_construction_site_ids.erase(
        builder->queued_construction_site_ids.begin());
    auto* site_entity = world->get_entity(site_id);
    auto* site_transform =
        site_entity != nullptr
            ? world->try_get<Engine::Core::TransformComponent>(site_entity->get_id())
            : nullptr;
    auto* site = site_entity != nullptr
                     ? world->try_get<Engine::Core::WallConstructionSiteComponent>(
                           site_entity->get_id())
                     : nullptr;
    if (site_transform == nullptr || site == nullptr) {
      continue;
    }

    builder->construction_site_entity_id = site_id;
    builder->product_type = Game::Units::spawn_typeToString(site->product_type);
    builder->has_construction_site = true;
    builder->construction_site_x = site_transform->position.x;
    builder->construction_site_z = site_transform->position.z;
    builder->construction_site_rotation_y = site_transform->rotation.y;
    builder->at_construction_site = false;
    builder->in_progress = false;
    builder->build_time = site->build_time;
    builder->time_remaining = site->build_time;
    builder->construction_complete = false;
    builder->bypass_movement_active = false;

    if (auto* movement =
            world->try_get<Engine::Core::MovementComponent>(builder_entity->get_id())) {
      movement->set_rest_position(builder->construction_site_x,
                                  builder->construction_site_z);
    }
    return true;
  }

  builder->construction_site_entity_id = 0;
  builder->has_construction_site = false;
  builder->at_construction_site = false;
  builder->in_progress = false;
  builder->time_remaining = 0.0F;
  return false;
}

auto other_wall_crew(Engine::Core::World& world,
                     Engine::Core::EntityID leaving,
                     int owner_id) -> Engine::Core::BuilderProductionComponent* {
  Engine::Core::BuilderProductionComponent* best = nullptr;
  for (auto [entity_ref, other] :
       world.entity_view<Engine::Core::BuilderProductionComponent>()) {
    const auto id = entity_ref.get_id();
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
    if (id == leaving || unit == nullptr || unit->owner_id != owner_id ||
        unit->health <= 0 || world.has<Engine::Core::PendingRemovalComponent>(id) ||
        (!is_wall_builder_product(other.product_type) &&
         other.construction_site_entity_id == 0) ||
        (!other.has_construction_site && other.queued_construction_site_ids.empty())) {
      continue;
    }
    if (best == nullptr || other.queued_construction_site_ids.size() <
                               best->queued_construction_site_ids.size()) {
      best = &other;
    }
  }
  return best;
}

} // namespace

void release_wall_sites(Engine::Core::World& world, Engine::Core::EntityID crew) {
  auto* builder = world.try_get<Engine::Core::BuilderProductionComponent>(crew);
  if (builder == nullptr) {
    return;
  }
  auto sites = std::move(builder->queued_construction_site_ids);
  builder->queued_construction_site_ids.clear();
  if (builder->construction_site_entity_id != 0) {
    sites.insert(sites.begin(), builder->construction_site_entity_id);
    builder->construction_site_entity_id = 0;
  }
  std::erase_if(sites, [&world](auto id) {
    return !world.has<Engine::Core::WallConstructionSiteComponent>(id);
  });
  if (sites.empty()) {
    return;
  }

  const auto* unit = world.try_get<Engine::Core::UnitComponent>(crew);
  if (auto* heir = other_wall_crew(world, crew, unit != nullptr ? unit->owner_id : 0)) {
    heir->queued_construction_site_ids.insert(
        heir->queued_construction_site_ids.end(), sites.begin(), sites.end());
    return;
  }

  for (const auto site_id : sites) {
    const auto* site =
        world.try_get<Engine::Core::WallConstructionSiteComponent>(site_id);
    const auto* transform = world.try_get<Engine::Core::TransformComponent>(site_id);
    if (site != nullptr && transform != nullptr) {
      grant_resources_at(site->owner_id,
                         transform->position.x,
                         transform->position.y,
                         transform->position.z,
                         site->replaced_walls.empty()
                             ? construction_cost_info(
                                   Game::Units::spawn_typeToString(site->product_type))
                                   .resource_costs
                             : site->paid);
    }
    world.destroy_entity(site_id);
  }
  WallNetworkService::refresh_world(world);
}

auto skip_invalid_wall_site(Engine::Core::World* world,
                            Engine::Core::Entity* builder_entity,
                            Engine::Core::BuilderProductionComponent* builder) -> bool {
  if (world == nullptr || builder_entity == nullptr || builder == nullptr ||
      builder->construction_site_entity_id == 0) {
    return false;
  }

  auto* site_entity = world->get_entity(builder->construction_site_entity_id);
  auto* site = site_entity != nullptr
                   ? world->try_get<Engine::Core::WallConstructionSiteComponent>(
                         site_entity->get_id())
                   : nullptr;
  auto* transform =
      site_entity != nullptr
          ? world->try_get<Engine::Core::TransformComponent>(site_entity->get_id())
          : nullptr;
  auto* wall =
      site_entity != nullptr
          ? world->try_get<Engine::Core::WallSegmentComponent>(site_entity->get_id())
          : nullptr;
  if (site_entity == nullptr || site == nullptr || transform == nullptr) {
    return false;
  }

  if (!site->replaced_walls.empty()) {
    const auto target = WallNetworkService::snap_world_position(transform->position.x,
                                                                transform->position.z);
    const std::array crew{builder_entity->get_id()};
    const auto checked = assess_fortification_site(*world,
                                                   site->owner_id,
                                                   site->nation_id,
                                                   target,
                                                   site->product_type ==
                                                       Game::Units::SpawnType::WallGate,
                                                   transform->rotation.y,
                                                   crew,
                                                   site_entity->get_id());
    if (checked.valid() && checked.replaced == site->replaced_walls &&
        checked.appearance.rotation_y == transform->rotation.y) {
      return false;
    }
  } else if (site->product_type == Game::Units::SpawnType::WallLadder) {

    if (Game::Systems::WallNetworkService::find_ladder_placement(*world,
                                                                 site->owner_id,
                                                                 transform->position.x,
                                                                 transform->position.z,
                                                                 site_entity->get_id())
            .valid) {
      return false;
    }
  } else {
    Game::Systems::WallGridPosition const position =
        wall != nullptr ? Game::Systems::WallGridPosition{wall->grid_x, wall->grid_z}
                        : Game::Systems::WallNetworkService::snap_world_position(
                              transform->position.x, transform->position.z);
    const auto validation =
        Game::Systems::WallNetworkService::validate_wall_segment_placement(
            *world,
            position,
            Game::Systems::wall_ground_probe(*world),
            true,
            site_entity->get_id());
    if (validation.valid) {
      return false;
    }
  }

  const auto refund =
      site->replaced_walls.empty()
          ? construction_cost_info(Game::Units::spawn_typeToString(site->product_type))
                .resource_costs
          : site->paid;
  grant_resources_at(site->owner_id,
                     transform->position.x,
                     transform->position.y,
                     transform->position.z,
                     refund);
  world->destroy_entity(site_entity->get_id());
  builder->construction_site_entity_id = 0;
  builder->has_construction_site = false;
  builder->at_construction_site = false;
  builder->in_progress = false;
  builder->time_remaining = 0.0F;
  builder->construction_complete = false;
  builder->bypass_movement_active = false;
  clear_builder_task_target(*world, builder, false);
  builder->report_fault(Engine::Core::BuilderTaskFault::TargetLost);
  WallNetworkService::refresh_world(*world);
  assign_next_wall_site(world, builder_entity, builder);
  return true;
}

void drop_lost_wall_site(Engine::Core::World& world,
                         Engine::Core::BuilderProductionComponent& builder) {
  if (builder.construction_site_entity_id == 0 ||
      world.get_entity(builder.construction_site_entity_id) != nullptr) {
    return;
  }
  builder.construction_site_entity_id = 0;
  builder.has_construction_site = false;
  builder.at_construction_site = false;
  builder.in_progress = false;
  builder.time_remaining = 0.0F;
  builder.report_fault(Engine::Core::BuilderTaskFault::TargetLost);
}

void assign_queued_wall_site_if_idle(
    Engine::Core::World& world,
    Engine::Core::Entity& builder_entity,
    Engine::Core::BuilderProductionComponent& builder) {
  if (!builder.has_construction_site && !builder.in_progress &&
      !builder.queued_construction_site_ids.empty()) {
    assign_next_wall_site(&world, &builder_entity, &builder);
  }
}

void publish_wall_progress(Engine::Core::World& world,
                           const Engine::Core::BuilderProductionComponent& builder) {
  if (builder.construction_site_entity_id == 0) {
    return;
  }
  auto* site_entity = world.get_entity(builder.construction_site_entity_id);
  if (site_entity == nullptr) {
    return;
  }
  if (auto* site =
          site_entity->get_component<Engine::Core::WallConstructionSiteComponent>()) {
    const float duration = std::max(builder.build_time, 0.001F);
    site->progress = std::clamp(1.0F - builder.time_remaining / duration, 0.0F, 1.0F);
  }
}

} // namespace Game::Systems::ProductionTasks
