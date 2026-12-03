#pragma once

#include <cstdint>
#include <vector>

#include "../core/system.h"
#include "combat_system/combat_types.h"

namespace Engine::Core {
class Entity;
class World;
} // namespace Engine::Core

namespace Game::Systems {

class Pathfinding;

using Combat::Constants::k_forest_spot_distance;

class ForestCoverSystem : public Engine::Core::System {
public:
  void update(Engine::Core::World* world, float delta_time) override;

private:
  struct Covered {
    Engine::Core::Entity* entity = nullptr;
    std::uint32_t region = 0U;
  };

  static void spot(Engine::Core::World& world,
                   const Pathfinding& pathfinder,
                   const std::vector<Covered>& covered);
  static void lose_track_of_the_hidden(Engine::Core::World& world);
};

} // namespace Game::Systems
