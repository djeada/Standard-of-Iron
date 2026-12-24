#include "company_arrival_system.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <tuple>
#include <vector>

#include "../../core/component_combat.h"
#include "../../core/component_core.h"
#include "../../core/component_gameplay.h"
#include "../../core/system_context.h"
#include "../../core/world.h"
#include "../../formation/army_formation_tuning.h"
#include "command_service.h"
#include "order_service.h"
#include "route_follow_system.h"

namespace Game::Systems {

namespace {

using Engine::Core::AttackTargetComponent;
using Engine::Core::EntityID;
using Engine::Core::MovementComponent;
using Engine::Core::PlayerOrderIntentComponent;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;
using Engine::Core::World;

constexpr float k_same_place_metres = 0.5F;

// Whose company, what it is to do, and where it was sent.
using Errand = std::tuple<int, MoveOrderKind, float, float>;

// Whoever is after an enemy joins the others later.
auto companies_on_the_way(Engine::Core::SystemContext& context)
    -> std::map<Errand, std::vector<EntityID>> {
  auto const& world = context.world();
  std::map<Errand, std::vector<EntityID>> companies;
  for (auto [id, order, movement, unit, transform] :
       context.view<const PlayerOrderIntentComponent,
                    const MovementComponent,
                    const UnitComponent,
                    const TransformComponent>()) {
    if (movement.get_has_target() && order.destination && order.destination->shared &&
        !world.has<AttackTargetComponent>(id)) {
      companies[{unit.owner_id,
                 move_kind_of(order),
                 order.destination->x,
                 order.destination->z}]
          .push_back(id);
    }
  }
  return companies;
}

auto somebody_is_near(World& world, const std::vector<EntityID>& company) -> bool {
  float const near = Game::Formation::Tuning::arrival_metres(company.size());
  return std::ranges::any_of(company, [&](EntityID troop) {
    auto const& position = world.try_get<TransformComponent>(troop)->position;
    return RouteFollowSystem::remaining_route_length(
               *world.try_get<MovementComponent>(troop), position.x, position.z) <=
           near;
  });
}

auto walks_there_already(World& world, const CommandService::GroupSlot& place) -> bool {
  auto const& movement = *world.try_get<MovementComponent>(place.member);
  return std::hypot(movement.get_goal_x() - place.position.x(),
                    movement.get_goal_y() - place.position.z()) <= k_same_place_metres;
}

void find_places(World& world,
                 const std::vector<EntityID>& company,
                 const QVector3D& spot,
                 MoveOrderKind kind) {
  auto const standing = CommandService::standing_after(kind);
  bool const dressed = standing == CommandService::Standing::BattleLine;
  std::vector<CommandService::MoveIntent> elsewhere;
  for (const auto& place :
       CommandService::plan_places(world, company, spot, standing).member_slots) {
    world.try_get<PlayerOrderIntentComponent>(place.member)->destination = {
        .x = place.position.x(), .z = place.position.z()};
    if (dressed || !walks_there_already(world, place)) {
      elsewhere.push_back(
          {.unit_id = place.member,
           .target = place.position,
           .facing_angle = dressed ? std::optional(place.facing_angle) : std::nullopt});
    }
  }
  CommandService::move_units(
      world,
      elsewhere,
      {.kind = kind, .prefer_own_routes = kind != MoveOrderKind::AttackMove});
}

} // namespace

void CompanyArrivalSystem::run(Engine::Core::SystemContext& context) {
  auto& world = context.world();
  for (const auto& [errand, company] : companies_on_the_way(context)) {
    if (somebody_is_near(world, company)) {
      auto const& [owner, kind, x, z] = errand;
      find_places(world, company, {x, 0.0F, z}, kind);
    }
  }
}

auto CompanyArrivalSystem::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;
  return SystemAccess::declare(
      Reads<UnitComponent, TransformComponent, AttackTargetComponent>{},
      Writes<PlayerOrderIntentComponent, MovementComponent, TransformComponent>{});
}

} // namespace Game::Systems
