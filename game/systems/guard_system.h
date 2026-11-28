#pragma once

#include <QVector3D>

#include <cstdint>
#include <unordered_map>

#include "../core/entity_id.h"
#include "../core/system.h"

namespace Engine::Core {
class SystemContext;
} // namespace Engine::Core

namespace Game::Systems {

class GuardSystem : public Engine::Core::System {
public:
  GuardSystem() = default;
  ~GuardSystem() override = default;

  void run(Engine::Core::SystemContext& context) override;

  [[nodiscard]] auto access() const -> Engine::Core::SystemAccess override;

private:
  auto guarded_velocity(Engine::Core::SystemContext& context,
                        Engine::Core::EntityID guarded) -> QVector3D;

  // How fast each guarded unit or wagon is travelling, smoothed over a few
  // ticks. Measured on the guarded body itself, not on the escort's post, which
  // swings sideways whenever a wagon turns. Transient: after a load it is
  // relearnt within a tick.
  struct GuardedMotion {
    QVector3D position;
    QVector3D velocity;
    std::uint64_t tick{0};
  };
  std::unordered_map<Engine::Core::EntityID, GuardedMotion> m_guarded;
  std::uint64_t m_tick{0};
};

} // namespace Game::Systems
