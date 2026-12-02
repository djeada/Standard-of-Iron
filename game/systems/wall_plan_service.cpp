#include "wall_plan_service.h"

#include <QCoreApplication>

#include <cmath>

#include "../core/ambient_session.h"
#include "../core/component_gameplay.h"
#include "../core/world.h"
#include "../map/terrain_service.h"
#include "../units/spawn_type.h"
#include "builder_product_types.h"
#include "nation_registry.h"
#include "player_feedback.h"
#include "player_resource_registry.h"
#include "resource_types.h"
#include "systems/economy/build_site.h"
#include "systems/economy/construction_cost_catalog.h"
#include "systems/economy/production_system_shared_site.h"
#include "systems/movement/order_service.h"
#include "systems/navigation/nav_grid.h"
#include "visuals/building_asset_key.h"

namespace Game::Systems {

namespace {

auto normalize_degrees(float angle) -> float {
  while (angle < 0.0F) {
    angle += 360.0F;
  }
  while (angle >= 360.0F) {
    angle -= 360.0F;
  }
  return angle;
}

auto is_vertical(float rotation_y) -> bool {
  const int quarter_turns =
      static_cast<int>(std::round(normalize_degrees(rotation_y) / 90.0F));
  return (quarter_turns % 2) != 0;
}

auto item_type(const WallPlanRequest& request) -> const char* {
  if (request.tower) {
    return "defense_tower";
  }
  if (request.ladder) {
    return "wall_ladder";
  }
  return request.gate ? "wall_gate" : "wall_segment";
}

auto plan_ladder(Engine::Core::World& world,
                 const WallPlanRequest& request) -> WallPlan {
  WallPlan plan;
  plan.wood_per_segment =
      construction_cost_info(item_type(request)).resource_costs.get(ResourceType::Wood);
  auto const placement = WallNetworkService::find_ladder_placement(
      world, request.owner_id, request.pointer.x(), request.pointer.z());
  PlannedWallSegment segment;
  segment.grid_x = request.target.x;
  segment.grid_z = request.target.z;
  segment.world_position = request.pointer;
  if (placement.valid) {
    segment.world_position = QVector3D(placement.x, request.pointer.y(), placement.z);
    segment.rotation_y = placement.rotation_y;
    auto& terrain = *Game::Session::services_for(world).terrain;
    if (terrain.is_initialized()) {
      segment.world_position =
          terrain.resolve_surface_world_position(placement.x, placement.z, 0.0F, 0.0F);
    }
    int const wood = Game::Session::services_for(world).economy->get(
        request.owner_id, ResourceType::Wood);
    if (wood < plan.wood_per_segment) {
      segment.fault = WallSegmentFault::NotEnoughWood;
    } else {
      segment.valid = true;
      plan.valid_count = 1;
    }
  } else {
    segment.fault = WallSegmentFault::Invalid;
    segment.failure_reason = placement.failure_reason;
  }
  plan.cost = construction_cost_info(item_type(request)).resource_costs;
  plan.net_cost = plan.cost;
  plan.segments.push_back(segment);
  return plan;
}

auto nation_of(const Engine::Core::World& world, int owner_id) -> NationID {
  auto& nations = *Game::Session::services_for(world).nations;
  if (const auto* nation = nations.get_nation_for_player(owner_id)) {
    return nation->id;
  }
  return nations.default_nation_id();
}

auto plan_socket(Engine::Core::World& world,
                 const WallPlanRequest& request,
                 std::span<const Engine::Core::EntityID> crew,
                 Engine::Core::EntityID site_id) -> WallPlan {
  using Network = WallNetworkService;
  WallPlan plan;
  auto& segment = plan.segments.emplace_back();
  segment.grid_x = request.target.x;
  segment.grid_z = request.target.z;
  segment.world_position = NavGrid::grid_to_world({segment.grid_x, segment.grid_z});
  const float x = segment.world_position.x();
  const float z = segment.world_position.z();
  Network::OwnerOccupancyMap connections;
  Network::build_connection_occupancy(world, connections);
  const auto& owned = connections[request.owner_id];
  segment.connection_mask =
      Network::compute_connection_mask(owned, segment.grid_x, segment.grid_z);
  const auto appearance = Network::resolve_gate_appearance(
      nation_of(world, request.owner_id), segment.connection_mask, request.rotation_y);
  segment.rotation_y = appearance.rotation_y;
  auto& terrain = *Game::Session::services_for(world).terrain;
  if (terrain.is_initialized()) {
    segment.world_position = terrain.resolve_surface_world_position(x, z, 0.0F, 0.0F);
  }

  const auto product = item_type(request);
  plan.cost = construction_cost_info(product).resource_costs;
  plan.net_cost = plan.cost;
  plan.wood_per_segment = plan.cost.get(ResourceType::Wood);
  segment.fault = WallSegmentFault::Occupied;
  if (!Network::replacement_walls(world,
                                  request.owner_id,
                                  request.target,
                                  request.gate,
                                  segment.rotation_y,
                                  site_id,
                                  plan.replaced)) {
    plan.replaced.clear();
    return plan;
  }
  if (!plan.replaced.empty() && !dismantle_info("wall_segment").allowed) {
    return plan;
  }
  const auto transverse =
      Engine::Core::GateComponent::spans_x_axis(segment.rotation_y)
          ? Network::k_connection_north | Network::k_connection_south
          : Network::k_connection_east | Network::k_connection_west;
  for (const auto id : plan.replaced) {
    const auto* wall = world.try_get<Engine::Core::WallSegmentComponent>(id);
    if (request.gate &&
        (Network::compute_connection_mask(owned, wall->grid_x, wall->grid_z) &
         transverse)) {
      return plan;
    }
  }
  const auto refund = dismantle_refund("wall_segment");
  for (const auto type : k_all_resource_types) {
    plan.credit.set(
        type,
        std::min(plan.cost.get(type),
                 refund.get(type) * static_cast<int>(plan.replaced.size())));
    plan.net_cost.add(type, -plan.credit.get(type));
  }
  segment.verdict = assess_fortification_ground(
      world, product, x, z, segment.rotation_y, plan.replaced, site_id);
  if (segment.verdict != GroundVerdict::Clear) {
    segment.fault = WallSegmentFault::Invalid;
    return plan;
  }
  if (troops_stand_on(
          world, product, x, z, segment.rotation_y, crew, !plan.replaced.empty())) {
    segment.fault = WallSegmentFault::Invalid;
    segment.failure_reason =
        QCoreApplication::translate("ProductionManager",
                                    "Troops are standing here. Move them first.")
            .toStdString();
    return plan;
  }
  if (!site_id && !Game::Session::services_for(world).economy->has_at_least(
                      request.owner_id, plan.net_cost)) {
    segment.fault = WallSegmentFault::NotEnoughWood;
    return plan;
  }
  segment.fault = WallSegmentFault::None;
  segment.valid = true;
  plan.valid_count = 1;
  return plan;
}

} // namespace

auto WallPlanService::plan(Engine::Core::World& world,
                           const WallPlanRequest& request,
                           std::span<const Engine::Core::EntityID> crew,
                           Engine::Core::EntityID existing_site) -> WallPlan {
  if (request.gate || request.tower) {
    return plan_socket(world, request, crew, existing_site);
  }
  if (request.ladder) {
    return plan_ladder(world, request);
  }
  WallPlan plan;
  plan.wood_per_segment =
      construction_cost_info(item_type(request)).resource_costs.get(ResourceType::Wood);

  const auto chain =
      WallNetworkService::build_chain(request.anchor, request.target, request.corner);

  WallNetworkService::OccupancySet occupancy;
  WallNetworkService::add_world_occupancy(world, occupancy, true);
  WallNetworkService::OwnerOccupancyMap connection_occupancy_by_owner;
  WallNetworkService::build_connection_occupancy(
      world, connection_occupancy_by_owner, true, true);

  int available_wood = Game::Session::services_for(world).economy->get(
      request.owner_id, ResourceType::Wood);

  for (const auto& grid_pos : chain) {
    const auto key = WallNetworkService::encode_key(grid_pos.x, grid_pos.z);
    PlannedWallSegment segment;
    segment.grid_x = grid_pos.x;
    segment.grid_z = grid_pos.z;
    segment.world_position = NavGrid::grid_to_world(Point{grid_pos.x, grid_pos.z});

    if (chain.size() > 1 &&
        connection_occupancy_by_owner[request.owner_id].contains(key)) {
      segment.existing_connection = true;
    } else if (occupancy.find(key) != occupancy.end()) {
      segment.fault = WallSegmentFault::Occupied;
    } else if (const auto validation =
                   WallNetworkService::validate_wall_segment_placement(
                       world, grid_pos, wall_ground_probe(world), true);
               !validation.valid) {
      segment.fault = WallSegmentFault::Invalid;
      segment.verdict = validation.verdict;
      segment.failure_reason = validation.failure_reason;
    } else if (available_wood < plan.wood_per_segment) {
      segment.fault = WallSegmentFault::NotEnoughWood;
    } else {
      segment.valid = true;
      ++plan.valid_count;
      available_wood -= plan.wood_per_segment;
      occupancy.insert(key);
    }
    if (!segment.existing_connection) {
      plan.cost.add(ResourceType::Wood, plan.wood_per_segment);
    }
    plan.segments.push_back(segment);
  }

  plan.net_cost = plan.cost;
  const auto nation_id = nation_of(world, request.owner_id);
  auto preview_occupancy = connection_occupancy_by_owner.contains(request.owner_id)
                               ? connection_occupancy_by_owner.at(request.owner_id)
                               : WallNetworkService::OccupancySet{};
  for (const auto& segment : plan.segments) {
    if (segment.valid) {
      preview_occupancy.insert(
          WallNetworkService::encode_key(segment.grid_x, segment.grid_z));
    }
  }

  auto& terrain = *Game::Session::services_for(world).terrain;
  for (auto& segment : plan.segments) {
    segment.connection_mask = WallNetworkService::compute_connection_mask(
        preview_occupancy, segment.grid_x, segment.grid_z);
    const auto appearance =
        WallNetworkService::resolve_appearance(nation_id, segment.connection_mask);
    segment.rotation_y = appearance.rotation_y;
    if (chain.size() == 1U && segment.connection_mask == 0U) {
      segment.rotation_y = is_vertical(request.rotation_y) ? 90.0F : 0.0F;
    }
    if (terrain.is_initialized()) {
      segment.world_position = terrain.resolve_surface_world_position(
          segment.world_position.x(), segment.world_position.z(), 0.0F, 0.0F);
    }
  }
  return plan;
}

auto WallPlanService::commit(Engine::Core::World& world,
                             const WallPlanRequest& request,
                             const WallPlan& preview,
                             const std::vector<Engine::Core::EntityID>& builders)
    -> std::vector<Engine::Core::EntityID> {
  std::vector<Engine::Core::EntityID> site_ids;
  if (!preview.buildable() || builders.empty()) {
    return site_ids;
  }
  for (const auto id : builders) {
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
    if (!unit || unit->health <= 0 || unit->owner_id != request.owner_id ||
        unit->spawn_type != Game::Units::SpawnType::Builder ||
        !world.has<Engine::Core::BuilderProductionComponent>(id)) {
      return {};
    }
  }
  const auto plan = WallPlanService::plan(world, request, builders);
  if (!plan.buildable() || plan.replaced != preview.replaced ||
      plan.net_cost.values != preview.net_cost.values) {
    return site_ids;
  }

  QVector3D plan_centroid;
  for (const auto& segment : plan.segments) {
    if (segment.valid) {
      plan_centroid += segment.world_position;
    }
  }
  plan_centroid /= static_cast<float>(plan.valid_count);
  const auto nation_id = nation_of(world, request.owner_id);
  const std::string product = item_type(request);
  const float build_time = construction_build_time(product);

  site_ids.reserve(plan.valid_count);
  for (const auto& segment : plan.segments) {
    if (!segment.valid) {
      continue;
    }
    auto* entity = world.create_entity();
    if (entity == nullptr) {
      continue;
    }
    auto* transform = entity->add_component<Engine::Core::TransformComponent>();
    auto* renderable = entity->add_component<Engine::Core::RenderableComponent>();
    if (request.ladder || !plan.replaced.empty()) {

      auto* site =
          world.emplace<Engine::Core::WallConstructionSiteComponent>(entity->get_id());
      if (transform == nullptr || renderable == nullptr || site == nullptr) {
        world.destroy_entity(entity->get_id());
        continue;
      }
      transform->position = {segment.world_position.x(),
                             segment.world_position.y(),
                             segment.world_position.z()};
      transform->rotation = {0.0F, segment.rotation_y, 0.0F};
      transform->scale = {1.0F, 1.0F, 1.0F};
      renderable->visible = false;
      renderable->renderer_id = Game::Visuals::building_asset_key(nation_id, product);
      site->owner_id = request.owner_id;
      site->nation_id = nation_id;
      site->build_time = build_time;
      site->progress = 0.0F;
      site->product_type = *Game::Units::spawn_typeFromString(product);
      site->replaced_walls = plan.replaced;
      site->paid = plan.net_cost;
      site_ids.push_back(entity->get_id());
      continue;
    }
    auto* wall = entity->add_component<Engine::Core::WallSegmentComponent>();
    auto* site = entity->add_component<Engine::Core::WallConstructionSiteComponent>();
    if (transform == nullptr || renderable == nullptr || wall == nullptr ||
        site == nullptr) {
      world.destroy_entity(entity->get_id());
      continue;
    }

    transform->position = {segment.world_position.x(),
                           segment.world_position.y(),
                           segment.world_position.z()};
    transform->rotation = {0.0F, segment.rotation_y, 0.0F};
    transform->scale = {1.0F, 1.0F, 1.0F};

    renderable->visible = false;
    renderable->renderer_id =
        (request.gate ? WallNetworkService::resolve_gate_appearance(
                            nation_id, segment.connection_mask, segment.rotation_y)
                      : WallNetworkService::resolve_appearance(nation_id,
                                                               segment.connection_mask))
            .renderer_id;

    wall->grid_x = segment.grid_x;
    wall->grid_z = segment.grid_z;
    wall->connection_mask = segment.connection_mask;

    site->owner_id = request.owner_id;
    site->nation_id = nation_id;
    site->build_time = build_time;
    site->progress = 0.0F;
    site->product_type = request.gate ? Game::Units::SpawnType::WallGate
                                      : Game::Units::SpawnType::WallSegment;

    site_ids.push_back(entity->get_id());
  }

  if (site_ids.size() != static_cast<std::size_t>(plan.valid_count)) {
    for (const auto id : site_ids) {
      world.destroy_entity(id);
    }
    return {};
  }
  spend_resources_at(request.owner_id,
                     plan_centroid.x(),
                     plan_centroid.y(),
                     plan_centroid.z(),
                     plan.net_cost);
  WallNetworkService::refresh_world(world);

  std::vector<std::vector<Engine::Core::EntityID>> assignments(builders.size());
  for (std::size_t i = 0; i < site_ids.size(); ++i) {
    assignments[i % assignments.size()].push_back(site_ids[i]);
  }

  for (std::size_t index = 0; index < builders.size(); ++index) {
    auto* entity = world.get_entity(builders[index]);
    auto* builder =
        entity != nullptr
            ? entity->get_component<Engine::Core::BuilderProductionComponent>()
            : nullptr;
    if (builder == nullptr || assignments[index].empty()) {
      continue;
    }
    if ((is_wall_builder_product(builder->product_type) ||
         builder->construction_site_entity_id != 0) &&
        (builder->has_construction_site ||
         !builder->queued_construction_site_ids.empty())) {
      builder->queued_construction_site_ids.insert(
          builder->queued_construction_site_ids.end(),
          assignments[index].begin(),
          assignments[index].end());
      continue;
    }
    static_cast<void>(ProductionTasks::refund_abandoned_site(world, builders[index]));
    ProductionTasks::refund_queued_sites(world, builders[index]);
    OrderService::clear_builder_task(world, entity);
    OrderService::clear_builder_gather_order(entity);
    builder->clear_auto_gather();
    builder->product_type = product;
    builder->build_time = build_time;
    builder->time_remaining = build_time;
    builder->construction_complete = false;
    builder->queued_construction_site_ids = assignments[index];
    builder->construction_site_entity_id =
        builder->queued_construction_site_ids.front();
    builder->queued_construction_site_ids.erase(
        builder->queued_construction_site_ids.begin());

    auto* site_entity = world.get_entity(builder->construction_site_entity_id);
    auto* site_transform =
        site_entity != nullptr
            ? site_entity->get_component<Engine::Core::TransformComponent>()
            : nullptr;
    if (site_transform == nullptr) {
      OrderService::clear_builder_task(world, entity);
      continue;
    }
    builder->has_construction_site = true;
    builder->construction_site_x = site_transform->position.x;
    builder->construction_site_z = site_transform->position.z;
    builder->construction_site_rotation_y = site_transform->rotation.y;
    if (auto* movement = entity->get_component<Engine::Core::MovementComponent>()) {
      movement->set_rest_position(builder->construction_site_x,
                                  builder->construction_site_z);
    }
  }
  return site_ids;
}

} // namespace Game::Systems
