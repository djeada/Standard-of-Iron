#pragma once

#include "game/core/system.h"

namespace Game::Commander {

// Takes fighters where no road leads: after their man up the stands of an arena, over a
// wall, across a roof. They walk by what is drawn there and climb by the same holds as
// a commander led in person.
class ScrambleSystem : public Engine::Core::System {
public:
  void update(Engine::Core::World* world, float delta_time) override;
};

} // namespace Game::Commander
