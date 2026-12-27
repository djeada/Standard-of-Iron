#pragma once

#include <QVector3D>

#include <optional>

#include "app/orders/command_result.h"
#include "app/orders/order_issuer.h"

namespace Engine::Core {
class World;
}

namespace Game::Session {
class SelectionService;
}

namespace Game::Systems {
class PickingService;
}

namespace App::Controllers {

class PatrolCommands {
public:
  PatrolCommands(Engine::Core::World* world,
                 Game::Session::SelectionService* selection,
                 Game::Systems::PickingService* picking,
                 App::Orders::OrderIssuer& orders);

  auto on_patrol_click(const PointerTarget& target) -> CommandResult;

  // The first flag of a route that still waits for its second.
  [[nodiscard]] auto first_waypoint() const -> const std::optional<QVector3D>& {
    return m_first_waypoint;
  }
  void clear_first_waypoint() { m_first_waypoint.reset(); }

private:
  Engine::Core::World* m_world;
  Game::Session::SelectionService* m_selection;
  Game::Systems::PickingService* m_picking;
  App::Orders::OrderIssuer& m_orders;

  std::optional<QVector3D> m_first_waypoint;
};

} // namespace App::Controllers
