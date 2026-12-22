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

// The living commander the player leads in person, and where his feet are: a
// roof counts. Nothing while the army is led from above.
[[nodiscard]] auto led_commander(Engine::Core::World& world,
                                 int owner_id) -> std::optional<LedCommander>;

} // namespace Game::Mission
