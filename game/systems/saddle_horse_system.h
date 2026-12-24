#pragma once

#include "game/core/system.h"

namespace Engine::Core {
class World;
} // namespace Engine::Core

namespace Game::Systems {

// A saddle horse that loses its rider runs on the way it faces, slows down by itself
// and pulls up before whoever and whatever stands in its way.
class SaddleHorseSystem : public Engine::Core::System {
public:
  void update(Engine::Core::World* world, float delta_time) override;
};

} // namespace Game::Systems
