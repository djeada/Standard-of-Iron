#include "movement_orders_targets.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "body_profile.h"
#include "systems/navigation/walkability.h"

namespace Game::Systems::MovementTargeting {

namespace {

auto nearest_standable_world(const QVector3D& position,
                             Pathfinding::Passability passability,
                             float search_radius) -> std::optional<QVector3D> {
  BodyProfile profile;
  profile.passability = passability;
  return Walkability::nearest_standable(position, profile, search_radius);
}

} // namespace

auto passability_for(const Engine::Core::MovementComponent& movement)
    -> Pathfinding::Passability {
  return movement.get_can_enter_forest() ? Pathfinding::Passability::Light
                                         : Pathfinding::Passability::Heavy;
}

auto doors_of(const Engine::Core::Entity& entity) -> int {
  auto const* unit = entity.get_component<Engine::Core::UnitComponent>();
  bool const after_an_enemy =
      entity.has_component<Engine::Core::AttackTargetComponent>();
  return unit == nullptr || after_an_enemy ? 0 : unit->owner_id;
}

auto traveller_for(const Engine::Core::MovementComponent& movement,
                   int doors_of) -> Traveller {
  return {.passability = passability_for(movement),
          .clearance = movement.get_navigation_clearance(),
          .doors_of = doors_of};
}

auto resolve_flight_target(const QVector3D& target) -> QVector3D {
  auto const* grid = NavGrid::get_pathfinder();
  if (grid == nullptr || grid->grid_width() <= 0 || grid->grid_height() <= 0) {
    return target;
  }
  auto const first = grid->grid_to_world({0, 0});
  auto const last =
      grid->grid_to_world({grid->grid_width() - 1, grid->grid_height() - 1});
  return {std::clamp(target.x(), first.x(), last.x()),
          target.y(),
          std::clamp(target.z(), first.z(), last.z())};
}

auto is_direct_path_walkable(const QVector3D& from,
                             const QVector3D& to,
                             Pathfinding::Passability passability,
                             float clearance_radius) -> bool {
  auto* pathfinder = NavGrid::get_pathfinder();
  if (pathfinder != nullptr) {
    pathfinder->update_navigation_grid();
    return pathfinder->is_world_segment_walkable(
        from, to, passability, Pathfinding::routing_clearance(clearance_radius));
  }

  return NavGrid::is_world_position_walkable(to);
}

auto resolve_walkable_direct_target(const QVector3D& target,
                                    Pathfinding::Passability passability) -> QVector3D {
  constexpr float k_target_search_radius = 64.0F;
  return nearest_standable_world(target, passability, k_target_search_radius)
      .value_or(target);
}

auto resolve_walkable_target_toward(const QVector3D& target,
                                    const QVector3D& from,
                                    Pathfinding::Passability passability) -> QVector3D {
  BodyProfile profile;
  profile.passability = passability;
  if (Walkability::can_stand(target, profile)) {
    return target;
  }
  QVector3D const nearest = resolve_walkable_direct_target(target, passability);
  QVector3D toward = from - target;
  toward.setY(0.0F);
  float const span = toward.length();
  if (span <= 1.0e-3F) {
    return nearest;
  }
  toward /= span;
  constexpr float k_step = 0.25F;
  constexpr float k_side_slack = 1.5F;
  float const nearest_gap = (nearest - target).length();
  for (float travelled = k_step; travelled <= span; travelled += k_step) {
    QVector3D const probe = target + toward * travelled;
    if (!Walkability::can_stand(probe, profile)) {
      continue;
    }
    return travelled <= nearest_gap + k_side_slack ? probe : nearest;
  }
  return nearest;
}

} // namespace Game::Systems::MovementTargeting
