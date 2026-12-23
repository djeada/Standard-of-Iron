#pragma once

#include "../core/system.h"

namespace Engine::Core {
class SystemContext;
} // namespace Engine::Core

namespace Game::Systems {

// A troop walking where the player sent it can still be dragged into a fight: an
// enemy in striking reach, or a melee lock it cannot refuse. Once that fight is
// over it carries on to where it was sent instead of standing where the fight left
// it. A walk that ended by itself has done with its order.
class OrderResumeSystem : public Engine::Core::System {
public:
  OrderResumeSystem() = default;
  ~OrderResumeSystem() override = default;

  void run(Engine::Core::SystemContext& context) override;

  [[nodiscard]] auto access() const -> Engine::Core::SystemAccess override;

  static constexpr float k_resume_distance = 3.0F;
};

} // namespace Game::Systems
