#include "resource_delivery_system.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include "core/ambient_session.h"
#include "core/component_core.h"
#include "core/component_economy.h"
#include "core/event_manager.h"
#include "core/movement_facts.h"
#include "core/ownership_constants.h"
#include "core/world.h"
#include "systems/building_collision_registry.h"
#include "systems/movement/command_service.h"
#include "systems/navigation/nav_grid.h"
#include "systems/player_feedback.h"
#include "systems/player_resource_registry.h"
#include "systems/resource_stockpile.h"
#include "systems/resource_types.h"
#include "units/spawn_type.h"

namespace Game::Systems {
namespace {

constexpr float k_haul_repath_interval = 1.5F;
constexpr float k_stockpile_fill_smoothing = 3.0F;
constexpr const char* k_deposit_cue = "economy.income";
constexpr float k_delivery_number_height = 1.2F;
constexpr const char* k_gather_success_cue = "economy.gather_success";
constexpr std::uint32_t k_gather_success_one_in = 4U;

auto is_live_depot(Engine::Core::Entity* entity, int owner_id) -> bool {
  if (entity == nullptr) {
    return false;
  }
  if (entity->has_component<Engine::Core::PendingRemovalComponent>()) {
    return false;
  }
  const auto* unit = entity->get_component<Engine::Core::UnitComponent>();

  if (unit == nullptr || (unit->spawn_type != Game::Units::SpawnType::Barracks &&
                          unit->spawn_type != Game::Units::SpawnType::Castra &&
                          unit->spawn_type != Game::Units::SpawnType::MercenaryCamp)) {
    return false;
  }
  if (unit->owner_id != owner_id || unit->health <= 0) {
    return false;
  }
  return entity->get_component<Engine::Core::TransformComponent>() != nullptr;
}

auto find_nearest_depot(Engine::Core::World* world,
                        int owner_id,
                        float from_x,
                        float from_z) -> Engine::Core::Entity* {
  Engine::Core::Entity* nearest = nullptr;
  float nearest_dist_sq = std::numeric_limits<float>::max();

  for (auto [candidate, unit, transform] :
       world->entity_view<const Engine::Core::UnitComponent,
                          const Engine::Core::TransformComponent>()) {
    (void)unit;
    if (!is_live_depot(&candidate, owner_id)) {
      continue;
    }
    float const dx = transform.position.x - from_x;
    float const dz = transform.position.z - from_z;
    float const dist_sq = (dx * dx) + (dz * dz);
    if (dist_sq < nearest_dist_sq) {
      nearest_dist_sq = dist_sq;
      nearest = &candidate;
    }
  }

  return nearest;
}

auto mix_bits(std::uint32_t value) -> std::uint32_t {
  value ^= value >> 16U;
  value *= 0x7feb352dU;
  value ^= value >> 15U;
  value *= 0x846ca68bU;
  value ^= value >> 16U;
  return value;
}

auto drop_point_for(const Engine::Core::TransformComponent& depot) -> StockpilePoint {
  return stockpile_drop_point(depot.position.x, depot.position.z, depot.rotation.y);
}

void credit_load(int owner_id,
                 const Engine::Core::ResourceCarryComponent& carry,
                 Engine::Core::EntityID anchor) {
  for (ResourceType const type : k_all_resource_types) {
    int const amount = carry.amounts.get(type);
    if (amount > 0) {
      grant_harvested_resource(owner_id, anchor, type, amount);
    }
  }
}

void credit_load_at_yard(int owner_id,
                         const Engine::Core::ResourceCarryComponent& carry,
                         float x,
                         float y,
                         float z) {
  for (ResourceType const type : k_all_resource_types) {
    int const amount = carry.amounts.get(type);
    if (amount > 0) {
      grant_harvested_resource_at(
          owner_id, x, y + k_delivery_number_height, z, type, amount);
    }
  }
}

void approach_fill(float& current, float target, float delta_time) {
  float const step = std::clamp(k_stockpile_fill_smoothing * delta_time, 0.0F, 1.0F);
  current += (target - current) * step;
  if (std::fabs(target - current) < 0.001F) {
    current = target;
  }
}

void sync_stockpiles(Engine::Core::World* world, float delta_time) {
  auto const& services = Game::Session::services_for(*world);
  auto& resources = *services.economy;

  for (auto [entity_id, unit_ref] : world->view<const Engine::Core::UnitComponent>()) {
    const auto* unit = &unit_ref;
    if (unit->spawn_type != Game::Units::SpawnType::Barracks) {
      continue;
    }

    auto* stockpile = world->try_get<Engine::Core::StockpileComponent>(entity_id);
    if (stockpile == nullptr) {
      stockpile = world->emplace<Engine::Core::StockpileComponent>(entity_id);
      if (stockpile == nullptr) {
        continue;
      }
    }

    bool const owned = !Game::Core::is_neutral_owner(unit->owner_id);
    auto const target_for = [&](ResourceType type) {
      return owned ? stockpile_fill_ratio(resources.get(unit->owner_id, type), type)
                   : 0.0F;
    };
    float const wood_target = target_for(ResourceType::Wood);
    float const stone_target = target_for(ResourceType::Stone);
    float const iron_target = target_for(ResourceType::Iron);
    float const food_target = target_for(ResourceType::Food);

    approach_fill(stockpile->wood_fill, wood_target, delta_time);
    approach_fill(stockpile->stone_fill, stone_target, delta_time);
    approach_fill(stockpile->iron_fill, iron_target, delta_time);
    approach_fill(stockpile->food_fill, food_target, delta_time);

    if (services.building_collision != nullptr) {
      services.building_collision->show_stockpile(entity_id, *stockpile);
    }
    if (stockpile->deposit_flash > 0.0F) {
      stockpile->deposit_flash = std::max(0.0F, stockpile->deposit_flash - delta_time);
    }
  }
}

auto delivery_stand_position(const Engine::Core::TransformComponent& depot,
                             const StockpilePoint& drop,
                             const Engine::Core::TransformComponent& hauler)
    -> QVector3D {
  QVector3D const wanted(drop.x, hauler.position.y, drop.z);
  QVector3D stand = NavGrid::snap_to_walkable_ground(wanted);

  float const snap_dx = stand.x() - drop.x;
  float const snap_dz = stand.z() - drop.z;
  if (((snap_dx * snap_dx) + (snap_dz * snap_dz)) >
      (k_stockpile_depot_arrival_radius * k_stockpile_depot_arrival_radius)) {
    stand = NavGrid::snap_to_walkable_ground(
        QVector3D(depot.position.x, hauler.position.y, depot.position.z));
  }
  return stand;
}

// A load waits for whatever else its carriers were told to do: a job, a fight or a
// march to some other place.
auto is_hauling(const Engine::Core::Entity& hauler, const QVector3D& stand) -> bool {
  const auto* builder =
      hauler.get_component<Engine::Core::BuilderProductionComponent>();
  if (builder != nullptr &&
      (builder->in_progress || builder->has_construction_site ||
       builder->has_task_target || builder->structure_task_entity_id != 0 ||
       !builder->queued_construction_site_ids.empty())) {
    return false;
  }
  if (hauler.get_component<Engine::Core::AttackTargetComponent>() != nullptr) {
    return false;
  }
  const auto* movement = hauler.get_component<Engine::Core::MovementComponent>();
  if (movement == nullptr || !movement->is_under_way()) {
    return true;
  }
  const auto [goal_x, goal_z] = movement->get_destination();
  return std::hypot(goal_x - stand.x(), goal_z - stand.z()) <=
         k_stockpile_depot_arrival_radius;
}

auto haul_ended_short(Engine::Core::World* world,
                      const Engine::Core::Entity& hauler) -> bool {
  const auto* movement =
      world->try_get<Engine::Core::MovementComponent>(hauler.get_id());
  if (movement == nullptr || !movement->get_has_target()) {
    return true;
  }
  const auto* facts =
      world->try_get<Engine::Core::MovementFactsComponent>(hauler.get_id());
  return facts != nullptr &&
         (facts->progress.state == Engine::Core::MovementOrderState::LocallyBlocked ||
          facts->progress.state == Engine::Core::MovementOrderState::Unreachable);
}

} // namespace

void ResourceDeliverySystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr) {
    return;
  }

  sync_stockpiles(world, delta_time);

  std::vector<Engine::Core::EntityID> unloaded;

  for (auto [hauler_ref, carry_ref] :
       world->entity_view<Engine::Core::ResourceCarryComponent>()) {
    Engine::Core::Entity* hauler = &hauler_ref;
    auto* carry = &carry_ref;
    const Engine::Core::EntityID hauler_id = hauler->get_id();
    const auto* unit = world->try_get<Engine::Core::UnitComponent>(hauler_id);
    const auto* transform = world->try_get<Engine::Core::TransformComponent>(hauler_id);
    if (unit == nullptr || transform == nullptr || carry->empty()) {
      unloaded.push_back(hauler_id);
      continue;
    }

    auto* depot = world->get_entity(carry->depot_entity_id);
    if (!carry->has_depot || !is_live_depot(depot, unit->owner_id)) {
      depot = find_nearest_depot(
          world, unit->owner_id, transform->position.x, transform->position.z);
      if (depot == nullptr) {

        credit_load(unit->owner_id, *carry, hauler->get_id());
        unloaded.push_back(hauler->get_id());
        continue;
      }
      carry->depot_entity_id = depot->get_id();
      carry->has_depot = true;
      carry->haul_repath_cooldown = 0.0F;
    }

    const auto* depot_transform =
        world->try_get<Engine::Core::TransformComponent>(depot->get_id());
    auto const drop = drop_point_for(*depot_transform);
    carry->depot_x = drop.x;
    carry->depot_z = drop.z;

    QVector3D const stand = delivery_stand_position(*depot_transform, drop, *transform);

    float const dx = drop.x - transform->position.x;
    float const dz = drop.z - transform->position.z;
    float const dist_sq = (dx * dx) + (dz * dz);

    float const stand_dx = stand.x() - transform->position.x;
    float const stand_dz = stand.z() - transform->position.z;
    float const stand_dist_sq = (stand_dx * stand_dx) + (stand_dz * stand_dz);

    float const depot_dx = depot_transform->position.x - transform->position.x;
    float const depot_dz = depot_transform->position.z - transform->position.z;
    float const depot_dist_sq = (depot_dx * depot_dx) + (depot_dz * depot_dz);

    bool const hauling = is_hauling(*hauler, stand);
    carry->haul_seconds = hauling ? carry->haul_seconds + delta_time : 0.0F;
    bool const out_of_patience =
        carry->haul_seconds >= k_stockpile_haul_patience_seconds;

    bool const as_close_as_it_gets =
        haul_ended_short(world, *hauler) &&
        stand_dist_sq <=
            k_stockpile_depot_arrival_radius * k_stockpile_depot_arrival_radius;
    if (dist_sq <= k_stockpile_drop_radius * k_stockpile_drop_radius ||
        stand_dist_sq <= k_stockpile_drop_radius * k_stockpile_drop_radius ||
        as_close_as_it_gets ||
        (out_of_patience && depot_dist_sq <= k_stockpile_depot_arrival_radius *
                                                 k_stockpile_depot_arrival_radius)) {
      credit_load_at_yard(
          unit->owner_id, *carry, drop.x, depot_transform->position.y, drop.z);
      if (auto* stockpile =
              world->try_get<Engine::Core::StockpileComponent>(depot->get_id())) {
        stockpile->deposit_flash = k_stockpile_deposit_flash_seconds;
      }
      Engine::Core::EventManager::instance().publish(
          Engine::Core::AudioCueEvent::for_owner(unit->owner_id, k_deposit_cue));
      if (gather_success_due(m_deliveries++, static_cast<std::uint32_t>(hauler_id))) {
        Engine::Core::EventManager::instance().publish(
            Engine::Core::AudioCueEvent::for_owner(unit->owner_id,
                                                   k_gather_success_cue));
      }
      unloaded.push_back(hauler->get_id());
      continue;
    }

    if (carry->haul_seconds >= k_stockpile_haul_abandon_seconds) {

      credit_load(unit->owner_id, *carry, hauler->get_id());
      unloaded.push_back(hauler->get_id());
      continue;
    }

    carry->haul_repath_cooldown =
        std::max(0.0F, carry->haul_repath_cooldown - delta_time);
    if (carry->haul_repath_cooldown > 0.0F) {
      continue;
    }

    const auto* movement = world->try_get<Engine::Core::MovementComponent>(hauler_id);
    if (!hauling || movement == nullptr ||
        (movement->is_under_way() && !out_of_patience)) {
      continue;
    }

    CommandService::move_unit(
        *world, hauler->get_id(), stand, {.kind = MoveOrderKind::ScriptedMove});
    carry->haul_repath_cooldown = k_haul_repath_interval;
  }

  for (auto const id : unloaded) {
    if (auto* entity = world->get_entity(id)) {
      entity->remove_component<Engine::Core::ResourceCarryComponent>();
    }
  }
}

void ResourceDeliverySystem::bank_load(Engine::Core::World& world,
                                       Engine::Core::EntityID hauler) {
  const auto* unit = world.try_get<Engine::Core::UnitComponent>(hauler);
  const auto* transform = world.try_get<Engine::Core::TransformComponent>(hauler);
  const auto* carry = world.try_get<Engine::Core::ResourceCarryComponent>(hauler);
  if (unit == nullptr || transform == nullptr || carry == nullptr) {
    return;
  }
  auto const& at = transform->position;
  credit_load_at_yard(unit->owner_id, *carry, at.x, at.y, at.z);
  world.remove<Engine::Core::ResourceCarryComponent>(hauler);
}

auto ResourceDeliverySystem::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;
  return SystemAccess::declare(Reads<UnitComponent,
                                     TransformComponent,
                                     AttackTargetComponent,
                                     MovementFactsComponent,
                                     PendingRemovalComponent>{},
                               Writes<ResourceCarryComponent,
                                      StockpileComponent,
                                      BuilderProductionComponent,
                                      MovementComponent>{});
}

auto ResourceDeliverySystem::gather_success_due(std::uint32_t delivery_index,
                                                std::uint32_t hauler_id) -> bool {
  return mix_bits(delivery_index ^ (hauler_id * 0x9e3779b9U)) %
             k_gather_success_one_in ==
         0U;
}

} // namespace Game::Systems
