#include "movement_system.h"

#include <QJsonObject>
#include <QVector3D>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "game/util/checkpoint_values.h"
#include "movement_orders_assignment.h"
#include "movement_system_gates.h"
#include "movement_system_motor.h"
#include "movement_system_mover.h"
#include "route_follow_system.h"
#include "systems/combat_system/structure_combat.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"

namespace Game::Systems {

namespace {

constexpr float k_escape_arrival_radius = 0.6F;

}

auto MovementSystem::capture_checkpoint() const -> QJsonObject {
  using Game::CheckpointValues::write;
  QJsonArray requests;
  for (const auto& request : m_path_requests.m_requests) {
    const auto it = m_path_requests.m_generations.find(request.entity_id);
    requests.append(write(request.entity_id,
                          request.target.x(),
                          request.target.y(),
                          request.target.z(),
                          request.navigation_revision,
                          request.order_sequence,
                          request.generation,
                          request.precise_arrival,
                          it != m_path_requests.m_generations.end() &&
                              it->second == request.generation));
  }
  return {{"state", write(m_obstruction_revision, m_duel_footwork.m_clock)},
          {"requests", requests}};
}

auto MovementSystem::restore_checkpoint(const QJsonObject& state) -> bool {
  using Game::CheckpointValues::read;
  if (!read(state.value("state"), m_obstruction_revision, m_duel_footwork.m_clock) ||
      !state.value("requests").isArray()) {
    return false;
  }
  const auto requests = state.value("requests").toArray();
  if (requests.size() > static_cast<qsizetype>(PathRequestQueue::k_max_pending)) {
    return false;
  }
  PathRequestQueue pending;
  for (const auto value : requests) {
    auto& request = pending.m_requests.emplace_back();
    float x = 0.0F;
    float y = 0.0F;
    float z = 0.0F;
    bool current = false;
    if (!read(value,
              request.entity_id,
              x,
              y,
              z,
              request.navigation_revision,
              request.order_sequence,
              request.generation,
              request.precise_arrival,
              current)) {
      return false;
    }
    if (current &&
        !pending.m_generations.emplace(request.entity_id, request.generation).second) {
      return false;
    }
    request.target = QVector3D(x, y, z);
  }
  m_path_requests = std::move(pending);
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
      });

  world->spatial_index().invalidate();
}

void MovementSystem::prepare_routes(Engine::Core::World& world) {
  if (auto* pathfinder = NavGrid::get_pathfinder()) {
    std::uint64_t const revision = pathfinder->obstruction_revision();
    if (revision != m_obstruction_revision) {
      m_obstruction_revision = revision;

      pathfinder->update_navigation_grid();
      repath_after_obstruction_release(world, *pathfinder);
    }
  }

  m_path_requests.process(world, &MovementSystem::apply_deferred_route);
}

void MovementSystem::repath_after_obstruction_release(Engine::Core::World& world,
                                                      const Pathfinding& pathfinder) {
  struct RepathCandidate {
    Engine::Core::EntityID entity_id{0};
    const Engine::Core::MovementComponent* movement{nullptr};
    float distance_to_release_sq{0.0F};
  };

  auto const release = pathfinder.last_obstruction_release();
  std::vector<RepathCandidate> candidates;
  for (auto [entity_id, movement, transform, unit] :
       world.view<const Engine::Core::MovementComponent,
                  const Engine::Core::TransformComponent,
                  const Engine::Core::UnitComponent>()) {
    if (unit.health <= 0 || !movement.get_has_target() ||
        !movement.get_order_fell_short() ||
        world.has<Engine::Core::PendingRemovalComponent>(entity_id)) {
      continue;
    }
    float const dx = transform.position.x - release.center.x();
    float const dz = transform.position.z - release.center.z();
    candidates.push_back(
        {.entity_id = entity_id,
         .movement = &movement,
         .distance_to_release_sq = release.located ? (dx * dx) + (dz * dz) : 0.0F});
  }

  // The nearest go first, the others get their turn in the next ticks.
  std::ranges::sort(candidates, {}, [](const RepathCandidate& candidate) {
    return std::pair{candidate.distance_to_release_sq, candidate.entity_id};
  });
  for (auto const& [entity_id, movement, distance_sq] : candidates) {
    m_path_requests.enqueue(entity_id,
                            QVector3D(movement->get_requested_goal_x(),
                                      0.0F,
                                      movement->get_requested_goal_z()),
                            movement->get_precise_arrival(),
                            pathfinder.navigation_revision(),
                            movement->get_order_sequence());
  }
}

void MovementSystem::apply_deferred_route(Engine::Core::World& world,
                                          Engine::Core::EntityID entity_id,
                                          const QVector3D& target,
                                          bool precise_arrival) {
  Assignment::retarget_unit(world, entity_id, target);
  if (auto* movement = world.try_get<Engine::Core::MovementComponent>(entity_id)) {
    movement->precise_arrival = precise_arrival;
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

  if (movement->get_escape_active()) {
    float const to_exit_x = movement->get_escape_x() - transform->position.x;
    float const to_exit_z = movement->get_escape_z() - transform->position.z;
    if ((to_exit_x * to_exit_x) + (to_exit_z * to_exit_z) <=
            k_escape_arrival_radius * k_escape_arrival_radius ||
        !movement->get_has_target()) {
      movement->end_escape();
    }
  }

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
  case MovementGate::MidBlow:
    Gates::stand_through_blow(mover);
    return;
  case MovementGate::BuilderBypass:
    Gates::step_builder_bypass(mover);
    return;
  case MovementGate::Dead:
  case MovementGate::OnWall:
  case MovementGate::OnRaft:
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
                                     RenderableComponent,
                                     PendingRemovalComponent>{},
                               Writes<MovementComponent,
                                      MovementFactsComponent,
                                      TransformComponent,
                                      AttackComponent,
                                      StaminaComponent,
                                      TerrainContextComponent,
                                      UnitTraversalLayoutStateComponent,
                                      FormationPresentationComponent,
                                      SoldierCasualtyAnimationComponent>{});
}

} // namespace Game::Systems
