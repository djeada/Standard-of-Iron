#pragma once

#include "core/system.h"
#include "core/world.h"

namespace Game::Systems {

// Says of every troop that walks a road which way it wants to go this tick. The road is
// the troop's own, and so is what is known of how it is getting on.
class RouteFollowSystem : public Engine::Core::System {
public:
  void update(Engine::Core::World* world, float delta_time) override;

  [[nodiscard]] auto access() const -> Engine::Core::SystemAccess override;
};

} // namespace Game::Systems
