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

// Makes a champion of this commander. He waits behind the gate nearest to his mark,
// comes in through it and walks up to the mark to salute. Without a gate he starts
// where he stands.
void enter_the_arena(Engine::Core::World& world,
                     Engine::Core::Entity& champion,
                     PlanarPoint mark);

} // namespace Game::Systems
