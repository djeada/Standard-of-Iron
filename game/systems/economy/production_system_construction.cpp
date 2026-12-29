#include "production_system_construction.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <ranges>
#include <span>
#include <vector>

#include "build_site.h"
#include "construction_cost_catalog.h"
#include "core/ambient_session.h"
#include "core/component_core.h"
#include "core/component_gameplay.h"
#include "core/world.h"
#include "map/map_transformer.h"
#include "map/terrain_service.h"
#include "production_system_builder_task.h"
#include "production_system_wall.h"
#include "systems/navigation/wall_network_service.h"
#include "systems/player_feedback.h"
#include "systems/player_resource_registry.h"
#include "systems/spawn_flare.h"
#include "systems/squad_service.h"
#include "units/building_spawn_setup.h"
#include "units/factory.h"
#include "units/siege_operators.h"

namespace Game::Systems::ProductionTasks {

namespace {

constexpr float k_finished_site_nudge = 5.0F;

struct SitePose {
  QVector3D position;
  float rotation_y{0.0F};
  Engine::Core::Entity* wall_site_entity{nullptr};
};

auto initial_site_position(Engine::Core::World& world,
                           const Engine::Core::BuilderProductionComponent& builder,
                           const Engine::Core::TransformComponent& t) -> QVector3D {
  if (!builder.has_construction_site) {
    return {t.position.x, t.position.y, t.position.z};
  }
  float site_y = t.position.y;
  auto* terrain = Game::Session::services_for(world).terrain;
  if (terrain != nullptr && terrain->is_initialized()) {
    site_y = terrain->resolve_surface_world_y(
        builder.construction_site_x, builder.construction_site_z, 0.0F, site_y);
  }
  return {builder.construction_site_x, site_y, builder.construction_site_z};
}

void abandon_unfinished_structure(Engine::Core::World& world,
                                  Engine::Core::BuilderProductionComponent& builder) {
  builder.in_progress = false;
  builder.time_remaining = 0.0F;
  builder.has_construction_site = false;
  builder.at_construction_site = false;
  clear_builder_task_target(world, &builder, false);
}

auto resolve_wall_site_pose(Engine::Core::World& world,
                            Engine::Core::Entity& builder_entity,
                            Engine::Core::BuilderProductionComponent& builder,
                            SitePose& pose) -> bool {
  if (builder.construction_site_entity_id == 0) {
    return true;
  }
  if (skip_invalid_wall_site(&world, &builder_entity, &builder)) {
    return false;
  }
  pose.wall_site_entity = world.get_entity(builder.construction_site_entity_id);
  if (auto* site_transform =
          pose.wall_site_entity != nullptr
              ? pose.wall_site_entity->get_component<Engine::Core::TransformComponent>()
              : nullptr) {
    pose.position = QVector3D(site_transform->position.x,
                              site_transform->position.y,
                              site_transform->position.z);
    pose.rotation_y = site_transform->rotation.y;
  }
  return true;
}

auto settle_on_clear_site(Engine::Core::World& world,
                          Engine::Core::BuilderProductionComponent& builder,
                          const Engine::Core::UnitComponent& unit,
                          std::span<const Engine::Core::EntityID> crews,
                          bool fixed_position,
                          SitePose& pose) -> bool {
  const auto clear_site = find_clear_site(world,
                                          builder.product_type,
                                          pose.position,
                                          fixed_position ? 0.0F : k_finished_site_nudge,
                                          pose.rotation_y,
                                          crews);
  if (!clear_site.has_value()) {
    grant_resources_at(unit.owner_id,
                       pose.position.x(),
                       pose.position.y(),
                       pose.position.z(),
                       construction_cost_info(builder.product_type).resource_costs);
    abandon_unfinished_structure(world, builder);
    builder.report_fault(Engine::Core::BuilderTaskFault::Unreachable);
    return false;
  }
  pose.position = QVector3D(clear_site->x(), pose.position.y(), clear_site->z());
  return true;
}

void transfer_siege_operators(Engine::Core::World& world,
                              int owner_id,
                              int required,
                              std::span<const Engine::Core::EntityID> crews,
                              std::vector<Engine::Core::EntityID>& disbanding_crews) {
  for (const auto id : crews) {
    const int men = available_siege_builders(world, id, owner_id);
    const int transferring = std::min(men, required);
    if (transferring == 0) {
      continue;
    }
    if (transferring == men) {
      disbanding_crews.push_back(id);
    } else {
      SquadService::keep_survivors(world, id, men - transferring);
    }
    required -= transferring;
    if (required == 0) {
      break;
    }
  }
}

} // namespace

auto raise_structure(Engine::Core::World& world,
                     Engine::Core::Entity& builder_entity,
                     Engine::Core::BuilderProductionComponent& builder,
                     const Engine::Core::TransformComponent& transform,
                     const Engine::Core::UnitComponent& unit,
                     Engine::Core::MovementComponent* movement,
                     const FinishedSites& finishing_sites,
                     std::vector<Engine::Core::EntityID>& disbanding_crews)
    -> StructureOutcome {
  Game::Units::SpawnParams sp;
  SitePose pose{.position = initial_site_position(world, builder, transform),
                .rotation_y = builder.construction_site_rotation_y};
  if (!resolve_wall_site_pose(world, builder_entity, builder, pose)) {
    return StructureOutcome::Skipped;
  }
  sp.player_id = unit.owner_id;
  sp.ai_controlled =
      world.has<Engine::Core::AIControlledComponent>(builder_entity.get_id());
  sp.nation_id = unit.nation_id;
  sp.is_initial_spawn = false;
  sp.rotation_y = pose.rotation_y;

  const auto spawn_type = Game::Units::construction_spawn_type(builder.product_type);
  if (!spawn_type.has_value()) {
    abandon_unfinished_structure(world, builder);
    return StructureOutcome::Skipped;
  }
  sp.spawn_type = *spawn_type;
  const int required = Game::Units::siege_operator_count(*spawn_type);
  auto registry = Game::Map::MapTransformer::get_factory_registry();
  if (!registry && required == 0 && !pose.wall_site_entity) {
    return StructureOutcome::NotRaised;
  }
  const auto builder_id = builder_entity.get_id();
  const auto finished =
      std::ranges::find(finishing_sites, builder_id, &FinishedSite::lead);
  const std::array lead_crew{builder_id};
  using CrewView = std::span<const Engine::Core::EntityID>;
  const CrewView crews = finished != finishing_sites.end() ? CrewView{finished->crews}
                                                           : CrewView{lead_crew};
  const CrewView operators_from = finished != finishing_sites.end()
                                      ? CrewView{finished->operators_from}
                                      : CrewView{lead_crew};
  if (required > 0 &&
      available_siege_builders(world, operators_from, sp.player_id) < required) {
    grant_resources_at(sp.player_id,
                       pose.position.x(),
                       pose.position.y(),
                       pose.position.z(),
                       construction_cost_info(builder.product_type).resource_costs);
    abandon_unfinished_structure(world, builder);
    return StructureOutcome::Skipped;
  }

  const bool fixed_position = Game::Units::is_field_defence(sp.spawn_type) ||
                              (is_wall_network_product(builder.product_type) &&
                               pose.wall_site_entity == nullptr);
  if (pose.wall_site_entity == nullptr &&
      !settle_on_clear_site(world, builder, unit, crews, fixed_position, pose)) {
    return StructureOutcome::Skipped;
  }
  sp.position = pose.position;

  bool raised = false;
  if (auto completed =
          registry ? registry->create(sp.spawn_type, world, sp) : nullptr) {
    if (required > 0) {
      if (auto* engine_transform =
              world.try_get<Engine::Core::TransformComponent>(completed->id())) {
        engine_transform->rotation.y = sp.rotation_y;
      }
      transfer_siege_operators(
          world, sp.player_id, required, operators_from, disbanding_crews);
    }
    attach_spawn_flare(
        world, completed->id(), sp.spawn_type, Engine::Core::SpawnFlareStyle::Recruit);
    raised = true;
  } else if (required > 0) {
    grant_resources_at(sp.player_id,
                       sp.position.x(),
                       sp.position.y(),
                       sp.position.z(),
                       construction_cost_info(builder.product_type).resource_costs);
    abandon_unfinished_structure(world, builder);
    return StructureOutcome::Skipped;
  }

  if (pose.wall_site_entity != nullptr) {
    const auto* site = world.try_get<Engine::Core::WallConstructionSiteComponent>(
        builder.construction_site_entity_id);
    if (site && !site->replaced_walls.empty()) {
      if (raised) {
        for (const auto id : site->replaced_walls) {
          world.destroy_entity(id);
        }
      } else {
        grant_resources_at(unit.owner_id,
                           sp.position.x(),
                           sp.position.y(),
                           sp.position.z(),
                           site->paid);
      }
    }
    world.destroy_entity(builder.construction_site_entity_id);
    builder.construction_site_entity_id = 0;
    WallNetworkService::refresh_world(world);
  }
  if (builder.has_construction_site && movement != nullptr) {
    movement->stop();
  }
  return raised ? StructureOutcome::Raised : StructureOutcome::NotRaised;
}

} // namespace Game::Systems::ProductionTasks
