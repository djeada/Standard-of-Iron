#include "movement_system.h"

#include <QJsonObject>
#include <QVector3D>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "game/core/component_structures.h"
#include "game/core/duellist.h"
#include "game/core/nav_profile.h"
#include "game/util/checkpoint_values.h"
#include "movement_orders_assignment.h"
#include "movement_system_gates.h"
#include "movement_system_motor.h"
#include "movement_system_mover.h"
#include "route_follow_system.h"
#include "route_follow_system_gate.h"
#include "systems/combat_system/structure_combat.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"
#include "util/planar_vector.h"

namespace Game::Systems {

auto MovementSystem::capture_checkpoint() const -> QJsonObject {
  using Game::CheckpointValues::write;
  QJsonArray waiting;
  for (auto const id : m_waiting_for_a_road) {
    waiting.append(write(id));
  }
  return {{"state", write(m_obstruction_revision, m_duel_footwork.m_clock)},
          {"waiting_for_a_road", waiting}};
}

auto MovementSystem::restore_checkpoint(const QJsonObject& state) -> bool {
  using Game::CheckpointValues::read;
  if (!read(state.value("state"), m_obstruction_revision, m_duel_footwork.m_clock) ||
      !state.value("waiting_for_a_road").isArray()) {
    return false;
  }
  m_waiting_for_a_road.clear();
  for (const auto value : state.value("waiting_for_a_road").toArray()) {
    if (!read(value, m_waiting_for_a_road.emplace_back())) {
      return false;
    }
  }
  return true;
}

void MovementSystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr) {
    return;
  }

  if (world->get_system<RouteFollowSystem>() == nullptr) {
    prepare_routes(*world);
  }
  m_duel_footwork.advance(delta_time);
  world->each<Engine::Core::MovementComponent>(
      [this, world, delta_time](Engine::Core::EntityID id,
                                Engine::Core::MovementComponent&) {
        move_unit(world->get_entity(id), world, delta_time);
        // Steering and the motor must see the same phase for the whole step.
        auto* undead = world->try_get<Engine::Core::UndeadComponent>(id);
        if (undead && undead->bridge_rush.remaining > 0.0F) {
          undead->bridge_rush.advance(delta_time);
        }
      });

  world->spatial_index().invalidate();
}

void MovementSystem::prepare_routes(Engine::Core::World& world) {
  if (auto* pathfinder = NavGrid::get_pathfinder()) {
    std::uint64_t const revision = pathfinder->obstruction_revision();
    if (revision != m_obstruction_revision) {
      m_obstruction_revision = revision;

      pathfinder->update_navigation_grid();
      look_again_after_a_release(world, *pathfinder);
    }
  }
  search_for_roads(world);
}

void MovementSystem::look_again_after_a_release(Engine::Core::World& world,
                                                const Pathfinding& pathfinder) {
  auto const release = pathfinder.last_obstruction_release();
  std::vector<std::pair<float, Engine::Core::EntityID>> held_up;
  for (auto [id, movement, transform, unit] :
       world.view<const Engine::Core::MovementComponent,
                  const Engine::Core::TransformComponent,
                  const Engine::Core::UnitComponent>()) {
    if (unit.health <= 0 || !movement.falls_short() ||
        world.has<Engine::Core::WallWalkerComponent>(id) ||
        world.has<Engine::Core::PendingRemovalComponent>(id)) {
      continue;
    }
    float const dx = transform.position.x - release.center.x();
    float const dz = transform.position.z - release.center.z();
    held_up.emplace_back(release.located ? (dx * dx) + (dz * dz) : 0.0F, id);
  }

  // The nearest go first.
  std::ranges::sort(held_up);
  for (auto const& [distance_sq, id] : held_up) {
    look_for_a_road_later(id);
  }
}

void MovementSystem::look_for_a_road_later(Engine::Core::EntityID entity_id) {
  if (std::ranges::find(m_waiting_for_a_road, entity_id) ==
      m_waiting_for_a_road.end()) {
    m_waiting_for_a_road.push_back(entity_id);
    Engine::Core::count_nav(Engine::Core::NavCounter::RequestsQueued);
  }
}

void MovementSystem::search_for_roads(Engine::Core::World& world) {
  std::size_t searches = 0;
  while (searches < k_searches_per_tick && !m_waiting_for_a_road.empty()) {
    auto const id = m_waiting_for_a_road.front();
    m_waiting_for_a_road.pop_front();
    auto* entity = world.get_entity(id);
    auto const* movement = world.try_get<Engine::Core::MovementComponent>(id);
    if (entity == nullptr || movement == nullptr || !movement->falls_short()) {
      continue;
    }
    Assignment::send(world, *entity, level(*movement->get_sent_to()));
    ++searches;
  }
}

void MovementSystem::move_unit(Engine::Core::Entity* entity,
                               Engine::Core::World* world,
                               float delta_time) {
  Engine::Core::EntityID const id = entity->get_id();
  auto* transform = world->try_get<Engine::Core::TransformComponent>(id);
  auto* movement = world->try_get<Engine::Core::MovementComponent>(id);
  auto* unit = world->try_get<Engine::Core::UnitComponent>(id);

  if ((transform == nullptr) || (movement == nullptr) || (unit == nullptr)) {
    return;
  }

  auto* facts =
      Engine::Core::get_or_add_component<Engine::Core::MovementFactsComponent>(entity);
  if (facts == nullptr) {
    return;
  }

  Mover mover{*world,
              *entity,
              *transform,
              *movement,
              *unit,
              *facts,
              delta_time,
              transform->position.x,
              transform->position.z};

  switch (classify_movement_gate(*entity)) {
  case MovementGate::InvalidGround:
    Motor::recover_ground(mover);
    return;
  case MovementGate::DirectControl:
    Gates::hold_direct_control(mover);
    return;
  case MovementGate::HoldMode:
    Gates::step_hold_mode(mover);
    return;
  case MovementGate::MeleeLock:
    Gates::step_melee_lock(mover, m_duel_footwork);
    return;
  case MovementGate::RushWindup:
    // Keep the road and the attack order for the first stride of the rush.
    movement->vx = 0.0F;
    movement->vz = 0.0F;
    return;
  case MovementGate::MidBlow:
    Gates::stand_through_blow(mover);
    return;
  case MovementGate::BuilderBypass:
    Gates::step_builder_bypass(mover);
    return;
  case MovementGate::Dead:
  case MovementGate::OnWall:
  case MovementGate::OnRaft:
  case MovementGate::InPortal:
    return;
  case MovementGate::RouteFollowing:
    Motor::drive(mover);
    return;
  }
}

auto MovementSystem::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;
  return SystemAccess::declare(Reads<UnitComponent,
                                     BuildingComponent,
                                     HitFeedbackComponent,
                                     CommanderComponent,
                                     RpgEngagementComponent,
                                     GuardModeComponent,
                                     HoldModeComponent,
                                     ElephantComponent,
                                     RpgCommanderActionComponent,
                                     BuilderProductionComponent,
                                     WallWalkerComponent,
                                     RaftRiderComponent,
                                     PortalArrivalComponent,
                                     DuellistComponent,
                                     RenderableComponent,
                                     PendingRemovalComponent>{},
                               Writes<MovementComponent,
                                      MovementFactsComponent,
                                      TransformComponent,
                                      AttackComponent,
                                      StaminaComponent,
                                      UndeadComponent,
                                      TerrainContextComponent,
                                      UnitTraversalLayoutStateComponent,
                                      FormationPresentationComponent,
                                      SoldierCasualtyAnimationComponent>{});
}

} // namespace Game::Systems
