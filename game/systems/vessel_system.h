#pragma once

#include <QVector3D>

#include "game/core/entity_id.h"
#include "game/core/system.h"

namespace Engine::Core {
class World;
} // namespace Engine::Core

namespace Game::Systems {

namespace Sailing {

// Which way a boat heads and how fast it goes that way.
struct Course {
  float yaw{0.0F};
  float speed{0.0F};
};

// Takes a boat on its course for one tick, as far as the water, the bridges, the quays
// and the other hulls let it. Where it has no room to turn in, its men push it off
// towards `wish`. Returns the course it really kept.
auto make_way(Engine::Core::World& world,
              Engine::Core::EntityID boat,
              const Course& course,
              const QVector3D& wish,
              float dt) -> Course;

} // namespace Sailing

// A boat that nobody steers loses its way by and by, and its oars come to rest.
class VesselSystem : public Engine::Core::System {
public:
  void update(Engine::Core::World* world, float delta_time) override;
};

} // namespace Game::Systems
