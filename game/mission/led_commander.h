#pragma once

#include <QVector3D>

#include <optional>

#include "game/core/entity_id.h"

namespace Engine::Core {
class World;
} // namespace Engine::Core

namespace Game::Mission {

struct LedCommander {
  Engine::Core::EntityID id = 0;
  QVector3D feet;
};

// Errands require personal control. A haunting follows the living commander
// even while the player gives orders from above.
enum class CommanderView {
  InPerson,
  Either
};

[[nodiscard]] auto led_commander(Engine::Core::World& world,
                                 int owner_id,
                                 CommanderView view = CommanderView::InPerson)
    -> std::optional<LedCommander>;

} // namespace Game::Mission
