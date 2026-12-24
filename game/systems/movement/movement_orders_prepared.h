#pragma once

#include <QVector3D>

#include "command_service.h"
#include "core/component_combat.h"
#include "core/world.h"
#include "systems/navigation/route_corridor_planner.h"

namespace Game::Systems {

// A troop that is ready for a new order. One that cannot take it now has no parts.
struct PreparedMove {
  Engine::Core::Entity* entity{nullptr};
  Engine::Core::TransformComponent* transform{nullptr};
  Engine::Core::MovementComponent* movement{nullptr};
  Traveller traveller;

  [[nodiscard]] auto is_ready() const -> bool { return movement != nullptr; }
};

[[nodiscard]] auto
prepare_move(Engine::Core::World& world,
             Engine::Core::EntityID unit_id,
             const QVector3D& target,
             const CommandService::MoveOptions& options) -> PreparedMove;

} // namespace Game::Systems
