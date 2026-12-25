#pragma once

#include <cstdint>

#include "../core/system.h"

namespace Game::Systems {

// Leads companies up on walls, along them and down again, as their orders want it. The
// order says where to, the way of the company how, and its men how far it has come.
class WallWalkSystem : public Engine::Core::System {
public:
  void update(Engine::Core::World* world, float delta_time) override;

private:
  static constexpr float k_garrison_check_seconds = 2.0F;
  float m_garrison_timer{0.0F};
  // The walks as they were when the ways over them were last looked over.
  std::uint64_t m_walks_seen{0};
};

} // namespace Game::Systems
