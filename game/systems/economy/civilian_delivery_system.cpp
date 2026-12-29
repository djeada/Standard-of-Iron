#include "civilian_delivery_system.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "core/component_economy.h"
#include "core/event_manager.h"
#include "core/gold_vein_query.h"
#include "core/world.h"
#include "nation_recruitment.h"
#include "recruitment_gate.h"
#include "systems/building_collision_registry.h"
#include "systems/movement/body_profile.h"
#include "systems/movement/command_service.h"
#include "systems/navigation/walkability.h"
#include "systems/player_feedback.h"
#include "units/spawn_type.h"
#include "units/troop_config.h"

namespace Game::Systems {
namespace {

auto barracks_delivery_clearance() -> float {
  float const unit_radius =
      std::max(Game::Units::TroopConfig::instance().get_selection_ring_size(
                   Game::Units::SpawnType::Civilian) *
                   0.5F,
               0.5F);
  return BuildingCollisionRegistry::get_grid_padding() + unit_radius + 0.75F;
}

constexpr float k_delivery_settle_radius = 9.0F;
constexpr float k_gate_step_in_radius = 1.1F;

auto is_at_barracks_gate(const Engine::Core::TransformComponent& civilian_transform,
                         const Engine::Core::TransformComponent& barracks_transform)
    -> bool {
  const QVector3D gate = barracks_gate(barracks_transform).position;
  const float dx = civilian_transform.position.x - gate.x();
  const float dz = civilian_transform.position.z - gate.z();
  return (dx * dx) + (dz * dz) <= k_gate_step_in_radius * k_gate_step_in_radius;
}

auto is_at_barracks_delivery_edge(
    const Engine::Core::TransformComponent& civilian_transform,
    const Engine::Core::TransformComponent& barracks_transform) -> bool {
  auto const size = BuildingCollisionRegistry::get_building_size("barracks");
  float const half_width = size.width * 0.5F;
  float const half_depth = size.depth * 0.5F;
  float const edge_dx = std::max(
      std::fabs(civilian_transform.position.x - barracks_transform.position.x) -
          half_width,
      0.0F);
  float const edge_dz = std::max(
      std::fabs(civilian_transform.position.z - barracks_transform.position.z) -
          half_depth,
      0.0F);

  return std::max(edge_dx, edge_dz) <= barracks_delivery_clearance();
}

auto friendly_camp(Engine::Core::World& world,
                   Engine::Core::EntityID id,
                   int owner) -> bool {
  const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
  return unit && unit->health > 0 && unit->owner_id == owner &&
         unit->spawn_type == Game::Units::SpawnType::Barracks &&
         world.has<Engine::Core::ProductionComponent>(id) &&
         world.has<Engine::Core::TransformComponent>(id) &&
         !is_gold_vein_anchor(world, id);
}

void route_wagon(Engine::Core::World& world,
                 Engine::Core::EntityID wagon,
                 Engine::Core::EntityID target) {
  const auto* transform = world.try_get<Engine::Core::TransformComponent>(target);
  CommandService::MoveOptions options;
  options.kind = MoveOrderKind::ScriptedMove;
  CommandService::move_unit(world, wagon, barracks_gate(*transform).position, options);
}

} // namespace

void CivilianDeliverySystem::dispatch_caravan(Engine::Core::World& world,
                                              int owner_id,
                                              Engine::Core::EntityID source,
                                              Engine::Core::EntityID target) {
  using namespace Engine::Core;
  if (source == target || !friendly_camp(world, source, owner_id) ||
      !friendly_camp(world, target, owner_id)) {
    return;
  }
  auto* depot = world.try_get<ProductionComponent>(source);
  const auto* destination = world.try_get<ProductionComponent>(target);
  int room = destination->manpower_limit() - destination->manpower_available;
  for (auto [id, delivery] : world.view<CivilianDeliveryComponent>()) {
    const auto* carrier = world.try_get<UnitComponent>(id);
    if (carrier && carrier->owner_id == owner_id &&
        delivery.target_barracks_id == target) {
      room -= delivery.reserve_cargo > 0 ? delivery.reserve_cargo
                                         : civilian_reserve_grant(world, owner_id);
    }
  }
  constexpr int cargo = k_civilian_delivery_reserve_grant;
  if (room < cargo || depot->manpower_available < cargo) {
    return;
  }
  const auto gate = barracks_gate(*world.try_get<TransformComponent>(source));
  const auto start = Walkability::nearest_standable(gate.position, BodyProfile{}, 6.0F);
  if (!start) {
    return;
  }
  const auto nation = world.try_get<UnitComponent>(source)->nation_id;
  spend_manpower(owner_id, source, *depot, cargo);
  const auto id = world.create_entity()->get_id();
  world.emplace<TransformComponent>(id, start->x(), start->y(), start->z());
  world.emplace<RenderableComponent>(id)->renderer_id = "supply_wagon";
  auto* wagon = world.emplace<UnitComponent>(id, 100, 100, 2.5F, 10.0F);
  wagon->owner_id = owner_id;
  wagon->nation_id = nation;
  wagon->spawn_type = Game::Units::SpawnType::SupplyWagon;
  world.emplace<MovementComponent>(id);
  auto* delivery = world.emplace<CivilianDeliveryComponent>(id);
  delivery->target_barracks_id = target;
  delivery->return_barracks_id = source;
  delivery->reserve_cargo = cargo;
  EventManager::instance().publish(
      UnitSpawnedEvent(id, owner_id, Game::Units::SpawnType::SupplyWagon, false));
  route_wagon(world, id, target);
}

void CivilianDeliverySystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr) {
    return;
  }

  std::vector<Engine::Core::EntityID> to_remove;
  std::vector<Engine::Core::EntityID> to_release;

  for (auto [civilian_id, delivery_ref] :
       world->view<Engine::Core::CivilianDeliveryComponent>()) {
    auto* delivery = &delivery_ref;
    const auto* civilian_unit =
        world->try_get<Engine::Core::UnitComponent>(civilian_id);
    const auto* civilian_transform =
        world->try_get<Engine::Core::TransformComponent>(civilian_id);

    if (civilian_unit &&
        civilian_unit->spawn_type == Game::Units::SpawnType::SupplyWagon &&
        delivery->reserve_cargo > 0) {
      if (civilian_unit->health <= 0 || !civilian_transform) {
        continue;
      }
      const int owner = civilian_unit->owner_id;
      const auto target = delivery->target_barracks_id;
      if (friendly_camp(*world, target, owner)) {
        auto* prod = world->try_get<Engine::Core::ProductionComponent>(target);
        const auto* camp = world->try_get<Engine::Core::TransformComponent>(target);
        const auto* move = world->try_get<Engine::Core::MovementComponent>(civilian_id);
        if (is_at_barracks_gate(*civilian_transform, *camp) ||
            is_at_barracks_delivery_edge(*civilian_transform, *camp)) {
          delivery->reserve_cargo -= grant_manpower(
              owner, target, *prod, delivery->reserve_cargo, prod->manpower_limit());
          if (delivery->reserve_cargo <= 0) {
            to_remove.push_back(civilian_id);
            continue;
          }
        } else {
          delivery->stalled_seconds = move && move->get_has_target()
                                          ? 0.0F
                                          : delivery->stalled_seconds + delta_time;
          if (delivery->stalled_seconds < 5.0F) {
            continue;
          }
        }
      }
      // Captured, full or unreachable. Only a physical return can refund cargo.
      const auto home = delivery->return_barracks_id;
      if (home != 0 && friendly_camp(*world, home, owner)) {
        delivery->target_barracks_id = home;
        delivery->return_barracks_id = 0;
        delivery->stalled_seconds = 0.0F;
        route_wagon(*world, civilian_id, home);
      } else {
        to_remove.push_back(civilian_id);
      }
      continue;
    }

    const auto* resident =
        world->try_get<Engine::Core::SettlementResidentComponent>(civilian_id);
    if ((resident != nullptr && resident->evacuating) || (civilian_unit == nullptr) ||
        (civilian_transform == nullptr) ||
        (civilian_unit->spawn_type != Game::Units::SpawnType::Civilian) ||
        (delivery->target_barracks_id == 0)) {
      to_release.push_back(civilian_id);
      continue;
    }

    const Engine::Core::EntityID barracks_id = delivery->target_barracks_id;
    const auto* barracks_unit =
        world->try_get<Engine::Core::UnitComponent>(barracks_id);
    const auto* barracks_transform =
        world->try_get<Engine::Core::TransformComponent>(barracks_id);
    auto* barracks_prod =
        world->try_get<Engine::Core::ProductionComponent>(barracks_id);

    if ((barracks_unit == nullptr) || (barracks_transform == nullptr) ||
        (barracks_prod == nullptr) || (barracks_unit->health <= 0) ||
        !Game::Units::is_recruitment_building(barracks_unit->spawn_type) ||
        (barracks_unit->owner_id != civilian_unit->owner_id)) {
      to_release.push_back(civilian_id);
      continue;
    }

    const auto* civilian_movement =
        world->try_get<Engine::Core::MovementComponent>(civilian_id);
    const bool walk_is_over =
        civilian_movement == nullptr || !civilian_movement->get_has_target();
    const float to_barracks_x =
        civilian_transform->position.x - barracks_transform->position.x;
    const float to_barracks_z =
        civilian_transform->position.z - barracks_transform->position.z;
    const bool settled_beside_it =
        walk_is_over &&
        ((to_barracks_x * to_barracks_x) + (to_barracks_z * to_barracks_z)) <=
            (k_delivery_settle_radius * k_delivery_settle_radius);

    const bool through_gate =
        barracks_unit->spawn_type == Game::Units::SpawnType::Barracks;
    const bool arrived =
        through_gate
            ? is_at_barracks_gate(*civilian_transform, *barracks_transform)
            : is_at_barracks_delivery_edge(*civilian_transform, *barracks_transform);
    if (!arrived && !settled_beside_it) {
      continue;
    }

    const int grant = civilian_reserve_grant(*world, barracks_unit->owner_id);
    if (barracks_prod->manpower_available + grant > barracks_prod->manpower_limit()) {
      to_release.push_back(civilian_id);
      continue;
    }

    grant_manpower(barracks_unit->owner_id,
                   barracks_id,
                   *barracks_prod,
                   grant,
                   barracks_prod->manpower_limit());
    to_remove.push_back(civilian_id);
  }

  for (auto const id : to_release) {
    world->remove<Engine::Core::CivilianDeliveryComponent>(id);
  }

  for (auto const id : to_remove) {
    world->destroy_entity(id);
  }
}

} // namespace Game::Systems
