#pragma once

#include "../../core/system.h"
#include "../../util/planar_math.h"

namespace Engine::Core {
class Entity;
} // namespace Engine::Core

namespace Game::Systems {

// Leads the champions of the arena. Each one walks, circles, strikes, covers himself
// and leaps on his own judgement, by the rules the player's commander fights under.
class DuellistSystem : public Engine::Core::System {
public:
  void update(Engine::Core::World* world, float delta_time) override;
};

// Has him come in through the gate nearest to his mark and walk up to it. A commander
// is a champion from then on, and salutes there. Without a gate he starts where he
// stands.
void enter_the_arena(Engine::Core::World& world,
                     Engine::Core::Entity& fighter,
                     PlanarPoint mark);

} // namespace Game::Systems
