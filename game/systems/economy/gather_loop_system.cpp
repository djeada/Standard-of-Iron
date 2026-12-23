#include "gather_loop_system.h"

#include <QVector3D>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/ambient_session.h"
#include "core/component_economy.h"
#include "core/world.h"
#include "food_targets.h"
#include "map/terrain_service.h"
#include "map/visibility_service.h"
#include "systems/builder_product_types.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"
#include "systems/owner_registry.h"

namespace Game::Systems {
namespace {

constexpr int k_work_position_search_radius = 4;

auto harvest_product_for(Game::Map::WorldProp::Type type) -> std::string_view {
  if (Game::Map::is_tree_world_prop_type(type)) {
    return k_builder_product_cut_tree;
  }
  if (Game::Map::is_boulder_world_prop_type(type)) {
    return k_builder_product_collect_stone;
  }
  return k_builder_product_collect_iron_ore;
}

auto work_position_on(const Game::Map::TerrainService& terrain,
                      const Game::Map::WorldPropTarget& node) -> QVector3D {
  return {node.x, terrain.resolve_surface_world_y(node.x, node.z, 0.0F, 0.0F), node.z};
}

auto is_free_for_the_next_load(const Engine::Core::Entity& worker,
                               const Engine::Core::BuilderProductionComponent& builder)
    -> bool {
  if (builder.in_progress || builder.has_construction_site || builder.has_task_target ||
      builder.structure_task_entity_id != 0 ||
      !builder.queued_construction_site_ids.empty()) {
    return false;
  }
  if (const auto* carry = worker.get_component<Engine::Core::ResourceCarryComponent>();
      carry != nullptr && !carry->empty()) {
    return false;
  }
  if (worker.has_component<Engine::Core::AttackTargetComponent>()) {
    return false;
  }
  const auto* movement = worker.get_component<Engine::Core::MovementComponent>();
  return movement != nullptr && !movement->get_has_target();
}

struct Candidate {
  Game::Map::WorldPropTarget target;
  float distance_sq{0.0F};
  bool matches_priority{false};
  std::optional<FoodTarget> food;
};

// How often the search radius has to double before it takes this in. A worker brings
// what it is asked for, but does not cross the map for it past other work close by.
auto ring_at(float distance_sq) -> int {
  constexpr int k_last = 12;
  int ring = 0;
  float reach_sq =
      GatherLoopSystem::k_search_radius * GatherLoopSystem::k_search_radius;
  while (ring < k_last && distance_sq > reach_sq) {
    reach_sq *= 4.0F;
    ++ring;
  }
  return ring;
}

auto owner_of(const Engine::Core::Entity& worker) -> int {
  const auto* unit = worker.get_component<Engine::Core::UnitComponent>();
  return unit != nullptr ? unit->owner_id : 0;
}

auto node_is_hidden_by_fog(const Engine::Core::World& world,
                           const Engine::Core::Entity& worker,
                           float x,
                           float z) -> bool {
  const auto& services = Game::Session::services_for(world);
  const auto* unit = worker.get_component<Engine::Core::UnitComponent>();
  if (unit == nullptr || services.simulation_visibility == nullptr) {
    return false;
  }
  const auto& grids = *services.simulation_visibility;
  const auto* visibility = grids.grid_for(unit->owner_id);
  return visibility != nullptr && visibility->is_initialized() &&
         !visibility->is_explored_world(x, z);
}

struct NodeSearch {
  float from_x{0.0F};
  float from_z{0.0F};
  float radius{0.0F};

  std::string_view only_product{};
  bool include_food{false};
  bool skip_fogged{false};
};

void sort_shortlist(std::vector<Candidate>& candidates) {
  auto const closest_first = [](const Candidate& a, const Candidate& b) {
    if (int const ring_a = ring_at(a.distance_sq), ring_b = ring_at(b.distance_sq);
        ring_a != ring_b) {
      return ring_a < ring_b;
    }
    if (a.matches_priority != b.matches_priority) {
      return a.matches_priority;
    }
    if (a.distance_sq != b.distance_sq) {
      return a.distance_sq < b.distance_sq;
    }

    return a.target.id < b.target.id;
  };

  auto const shortlist =
      std::min(candidates.size(),
               static_cast<std::size_t>(GatherLoopSystem::k_auto_gather_attempts));
  std::partial_sort(candidates.begin(),
                    candidates.begin() + static_cast<std::ptrdiff_t>(shortlist),
                    candidates.end(),
                    closest_first);
  candidates.resize(shortlist);
}

auto rank_nearby_nodes(Engine::Core::World& world,
                       const Engine::Core::Entity& worker,
                       const Engine::Core::BuilderProductionComponent& builder,
                       const NodeSearch& search) -> std::vector<Candidate> {
  auto const& terrain = *Game::Session::services_for(world).terrain;
  std::string_view const priority = builder.auto_gather_priority;
  float const from_x = search.from_x;
  float const from_z = search.from_z;
  float const radius = search.radius;
  float const radius_sq = radius > 0.0F ? radius * radius : 0.0F;

  std::vector<Candidate> candidates;
  for (const auto& prop : terrain.world_props()) {
    if (!Game::Map::is_harvestable_world_prop_type(prop.type) ||
        terrain.is_world_prop_reserved(prop.id) || builder.skips_gather_node(prop.id)) {
      continue;
    }
    if (!search.only_product.empty() &&
        harvest_product_for(prop.type) != search.only_product) {
      continue;
    }

    auto const position = terrain.world_prop_world_position(prop);
    float const dx = position.x() - from_x;
    float const dz = position.z() - from_z;
    float const distance_sq = (dx * dx) + (dz * dz);
    if (radius_sq > 0.0F && distance_sq > radius_sq) {
      continue;
    }

    if (search.skip_fogged &&
        node_is_hidden_by_fog(world, worker, position.x(), position.z())) {
      continue;
    }

    candidates.push_back(Candidate{
        .target =
            {.id = prop.id, .type = prop.type, .x = position.x(), .z = position.z()},
        .distance_sq = distance_sq,
        .matches_priority =
            !priority.empty() && harvest_product_for(prop.type) == priority});
  }

  bool const food_priority = priority == k_builder_product_harvest_grain ||
                             priority == k_builder_product_slaughter_sheep;
  auto consider_food = [&](std::string_view product) {
    if (auto const food = find_food_target_near(
            world, product, owner_of(worker), from_x, from_z, radius, worker.get_id());
        food.has_value() && !node_is_hidden_by_fog(world, worker, food->x, food->z)) {
      float const dx = food->x - from_x;
      float const dz = food->z - from_z;
      candidates.push_back(
          Candidate{.target = {.id = 0,
                               .type = Game::Map::WorldProp::Type::PineTree,
                               .x = food->x,
                               .z = food->z},
                    .distance_sq = (dx * dx) + (dz * dz),
                    .matches_priority = food_priority,
                    .food = food});
    }
  };
  if (search.include_food) {
    consider_food(k_builder_product_harvest_grain);
    consider_food(k_builder_product_slaughter_sheep);
  }

  sort_shortlist(candidates);
  return candidates;
}

auto node_is_workable(const Game::Map::WorldPropTarget& node,
                      float worker_x,
                      float worker_z,
                      const Engine::Core::MovementComponent& movement) -> bool {

  Point const node_grid = NavGrid::world_to_grid(node.x, node.z);
  auto const standing_cell =
      NavGrid::find_nearest_walkable_grid(node_grid, k_work_position_search_radius);
  if (!standing_cell.has_value()) {
    return false;
  }

  auto* pathfinder = NavGrid::get_pathfinder();
  if (pathfinder == nullptr) {
    return true;
  }

  Point start = NavGrid::world_to_grid(worker_x, worker_z);
  if (start.x == standing_cell->x && start.y == standing_cell->y) {
    return true;
  }

  if (!pathfinder->is_walkable(start.x, start.y)) {
    // A crew standing on a blocked cell (a ramp edge, a doorway) still has to
    // walk from somewhere. Path from the nearest open cell; only when there
    // is none can the search not judge the node.
    auto const open_start =
        NavGrid::find_nearest_walkable_grid(start, k_work_position_search_radius);
    if (!open_start.has_value()) {
      return true;
    }
    start = *open_start;
    if (start.x == standing_cell->x && start.y == standing_cell->y) {
      return true;
    }
  }

  auto const passability = movement.get_can_enter_forest()
                               ? Pathfinding::Passability::Light
                               : Pathfinding::Passability::Heavy;
  auto const path = pathfinder->find_path(
      start, *standing_cell, passability, movement.get_navigation_clearance());
  if (path.empty()) {
    return false;
  }
  QVector3D const end = NavGrid::grid_to_world(path.back());
  float const reach = gather_bypass_reach(movement.get_navigation_clearance());
  float const dx = end.x() - node.x;
  float const dz = end.z() - node.z;
  return (dx * dx) + (dz * dz) <= reach * reach;
}

void assign_node(Engine::Core::BuilderProductionComponent& builder,
                 Engine::Core::MovementComponent& movement,
                 std::string_view product_type,
                 const Game::Map::WorldPropTarget& node,
                 const QVector3D& work_position) {
  builder.product_type = std::string(product_type);
  builder.time_remaining = builder.build_time;
  builder.has_construction_site = true;
  builder.construction_site_x = work_position.x();
  builder.construction_site_z = work_position.z();
  builder.construction_site_rotation_y = 0.0F;
  builder.at_construction_site = false;
  builder.in_progress = false;
  builder.construction_complete = false;
  builder.bypass_movement_active = false;
  builder.has_task_target = true;
  builder.task_target_id = node.id;
  builder.task_target_x = node.x;
  builder.task_target_z = node.z;
  builder.task_target_reserved = true;
  builder.clear_fault();

  movement.set_rest_position(work_position.x(), work_position.z());
}

struct Claim {
  bool claimed{false};
  // Nodes were in range even if none could be taken this time; their
  // unreachable ones are now skipped, so the next search looks further out.
  bool saw_candidates{false};
  float node_x{0.0F};
  float node_z{0.0F};
};

auto claim_from(Engine::Core::World& world,
                Engine::Core::Entity& worker,
                Engine::Core::BuilderProductionComponent& builder,
                Engine::Core::TransformComponent& transform,
                Engine::Core::MovementComponent& movement,
                const NodeSearch& search) -> Claim {
  auto& terrain = *Game::Session::services_for(world).terrain;
  auto const candidates = rank_nearby_nodes(world, worker, builder, search);
  Claim const nothing_taken{.saw_candidates = !candidates.empty()};

  for (const auto& candidate : candidates) {
    if (candidate.food.has_value()) {
      if (food_target_claimed(world, candidate.food->id, worker.get_id())) {
        continue;
      }
      QVector3D const work_position = food_work_position(
          world,
          worker.get_id(),
          QVector3D(transform.position.x, 0.0F, transform.position.z),
          *candidate.food);
      assign_food_task(builder, &movement, *candidate.food, work_position);
      return {
          .claimed = true, .node_x = candidate.food->x, .node_z = candidate.food->z};
    }

    if (!node_is_workable(
            candidate.target, transform.position.x, transform.position.z, movement)) {
      // Remembered, so the next search reaches past it to the nodes behind
      // instead of testing the same unreachable shortlist forever.
      builder.skip_gather_node(candidate.target.id,
                               k_unrouted_gather_node_skip_seconds);
      continue;
    }

    QVector3D const work_position = work_position_on(terrain, candidate.target);

    if (!terrain.reserve_world_prop(candidate.target.id)) {
      continue;
    }

    assign_node(builder,
                movement,
                harvest_product_for(candidate.target.type),
                candidate.target,
                work_position);
    return {
        .claimed = true, .node_x = candidate.target.x, .node_z = candidate.target.z};
  }

  return nothing_taken;
}

auto take_next_auto_gather_node(Engine::Core::World& world,
                                Engine::Core::Entity& worker,
                                Engine::Core::BuilderProductionComponent& builder,
                                Engine::Core::TransformComponent& transform,
                                Engine::Core::MovementComponent& movement) -> bool {
  NodeSearch const anywhere{.from_x = transform.position.x,
                            .from_z = transform.position.z,
                            .include_food = true,
                            .skip_fogged = true};
  return claim_from(world, worker, builder, transform, movement, anywhere).claimed;
}

// Keeps the order going while nodes remain; reports false only when none of
// the ordered kind are left anywhere near the anchor or the crew.
auto take_next_ordered_node(Engine::Core::World& world,
                            Engine::Core::Entity& worker,
                            Engine::Core::BuilderProductionComponent& builder,
                            Engine::Core::TransformComponent& transform,
                            Engine::Core::MovementComponent& movement) -> bool {
  NodeSearch search{.from_x = builder.gather_anchor_x,
                    .from_z = builder.gather_anchor_z,
                    .radius = GatherLoopSystem::k_search_radius,
                    .only_product = builder.gather_product_type};
  auto const near_anchor =
      claim_from(world, worker, builder, transform, movement, search);
  if (near_anchor.claimed) {
    return true;
  }

  search.from_x = transform.position.x;
  search.from_z = transform.position.z;
  search.radius = GatherLoopSystem::k_search_radius * 2.0F;
  auto const near_crew =
      claim_from(world, worker, builder, transform, movement, search);
  if (near_crew.claimed) {
    builder.gather_anchor_x = near_crew.node_x;
    builder.gather_anchor_z = near_crew.node_z;
    return true;
  }
  return near_anchor.saw_candidates || near_crew.saw_candidates;
}

} // namespace

void GatherLoopSystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr) {
    return;
  }

  m_think_cooldown -= delta_time;
  if (m_think_cooldown > 0.0F) {
    return;
  }
  m_think_cooldown = k_think_interval;

  for (auto* entity :
       world->collect_entities_with<Engine::Core::BuilderProductionComponent>()) {
    auto* builder =
        world->try_get<Engine::Core::BuilderProductionComponent>(entity->get_id());
    if (builder == nullptr) {
      continue;
    }
    if (!builder->skipped_gather_nodes.empty()) {
      builder->age_skipped_gather_nodes(k_think_interval);
    }
    if (!builder->has_gather_order && !builder->auto_gather) {
      continue;
    }

    auto const* unit = world->try_get<Engine::Core::UnitComponent>(entity->get_id());
    if (unit == nullptr || unit->health <= 0) {
      builder->clear_gather_order();
      builder->clear_auto_gather();
      continue;
    }

    if (builder->has_gather_order &&
        !is_gather_builder_product(builder->gather_product_type)) {
      builder->clear_gather_order();
      if (!builder->auto_gather) {
        continue;
      }
    }

    if (!is_free_for_the_next_load(*entity, *builder)) {
      continue;
    }

    auto* transform =
        world->try_get<Engine::Core::TransformComponent>(entity->get_id());
    auto* movement = world->try_get<Engine::Core::MovementComponent>(entity->get_id());
    if (transform == nullptr || movement == nullptr) {
      continue;
    }

    if (builder->auto_gather) {
      if (!take_next_auto_gather_node(
              *world, *entity, *builder, *transform, *movement)) {

        builder->report_fault(Engine::Core::BuilderTaskFault::TargetLost,
                              k_think_interval);
      }
      continue;
    }

    if (is_food_builder_product(builder->gather_product_type)) {
      auto const food = find_food_target_near(*world,
                                              builder->gather_product_type,
                                              unit->owner_id,
                                              builder->gather_anchor_x,
                                              builder->gather_anchor_z,
                                              k_search_radius,
                                              entity->get_id());
      if (food.has_value()) {
        QVector3D const work_position = food_work_position(
            *world,
            entity->get_id(),
            QVector3D(transform->position.x, 0.0F, transform->position.z),
            *food);
        assign_food_task(*builder, movement, *food, work_position);
        continue;
      }
      bool const crop_still_growing =
          builder->gather_product_type == k_builder_product_harvest_grain &&
          owner_has_farm_near(*world,
                              unit->owner_id,
                              builder->gather_anchor_x,
                              builder->gather_anchor_z,
                              k_search_radius);
      if (!crop_still_growing) {
        builder->clear_gather_order();
      }
      continue;
    }

    if (!take_next_ordered_node(*world, *entity, *builder, *transform, *movement)) {
      builder->clear_gather_order();
      builder->report_fault(Engine::Core::BuilderTaskFault::TargetLost);
    }
  }
}

auto GatherLoopSystem::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;
  return SystemAccess::declare(
      Reads<UnitComponent, TransformComponent, AttackTargetComponent>{},
      Writes<BuilderProductionComponent, MovementComponent, ResourceCarryComponent>{});
}

} // namespace Game::Systems
