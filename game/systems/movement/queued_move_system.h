#pragma once

#include <QVector3D>

#include <span>

#include "../../core/entity.h"
#include "../../core/system.h"

namespace Engine::Core {
class SystemContext;
class World;
} // namespace Engine::Core

namespace Game::Systems {

// Walks a troop through the legs the player queued with Shift: when it stands
// idle - arrived, not fighting, no interrupted walk to resume - it sets off for
// the next queued point.
class QueuedMoveSystem : public Engine::Core::System {
public:
  QueuedMoveSystem() = default;
  ~QueuedMoveSystem() override = default;

  void run(Engine::Core::SystemContext& context) override;

  [[nodiscard]] auto access() const -> Engine::Core::SystemAccess override;

  // True while the troop still has somewhere to go: a walk in progress or
  // queued legs. A Shift order joins the end of that march.
  [[nodiscard]] static auto is_marching(const Engine::Core::World& world,
                                        Engine::Core::EntityID id) -> bool;

  // Appends a leg (dropped beyond QueuedMovesComponent::k_max_legs).
  static void enqueue(Engine::Core::World& world,
                      Engine::Core::EntityID id,
                      const QVector3D& target,
                      bool attack_move = false);

  static void clear(Engine::Core::World& world,
                    std::span<const Engine::Core::EntityID> units);
};

} // namespace Game::Systems
