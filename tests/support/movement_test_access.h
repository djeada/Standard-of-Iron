#pragma once

#include <initializer_list>
#include <utility>

#include "game/core/component_core.h"
#include "game/core/entity.h"

namespace Engine::Core {

struct MovementTestAccess {
  // On its road, from where it stands and straight there.
  static void walk_to(Entity& troop, float x, float z) {
    walk_round(troop, {{.x = x, .z = z}});
  }
  // The same round some corners.
  static void walk_round(Entity& troop, std::initializer_list<PlanarPoint> corners) {
    auto const* transform = troop.get_component<TransformComponent>();
    PlanarPoint const here =
        transform != nullptr
            ? PlanarPoint{.x = transform->position.x, .z = transform->position.z}
            : PlanarPoint{};
    Route road;
    road.lay(here, *corners.begin());
    for (auto const* corner = corners.begin() + 1; corner != corners.end(); ++corner) {
      road.go_on_to(*corner);
    }
    troop.get_component<MovementComponent>()->take_road(std::move(road));
  }
  static void set_vx(MovementComponent& m, float v) { m.vx = v; }
  static void set_vz(MovementComponent& m, float v) { m.vz = v; }
  static void set_declared_group_pace(MovementComponent& m, float v) {
    m.declared_group_pace = v;
  }
};

} // namespace Engine::Core

using Engine::Core::MovementTestAccess;
