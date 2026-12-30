#pragma once

#include "../core/system.h"

namespace Engine::Core {
class Entity;
}

namespace Game::Systems {

// Whether its owner may have it taken down.
[[nodiscard]] auto may_be_dismantled(const Engine::Core::Entity& structure) -> bool;

class DismantleSystem : public Engine::Core::System {
public:
  static constexpr int k_max_crew = 3;

  DismantleSystem() = default;
  ~DismantleSystem() override = default;

  void update(Engine::Core::World* world, float delta_time) override;
};

} // namespace Game::Systems
