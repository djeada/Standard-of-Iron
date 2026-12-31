#pragma once

#include <QVector3D>

#include "game/core/entity_id.h"

namespace Engine::Core {
class World;
}

namespace Game::Commander {

// The one rule for whether the commander can see, lock or reach a man: nothing
// solid between them -- no building, no rigid unit body (a wagon), no hill
// crest above the line from his eye to the man's chest. Lock-on, the strike
// scan and the rush all ask this, so none can act through what another cannot.
// Both points are where a man has his feet. Whoever stands on a building or on the
// stands of an arena is seen over its roofs and steps.
[[nodiscard]] auto has_clear_sight(const Engine::Core::World& world,
                                   const QVector3D& from,
                                   const QVector3D& to,
                                   Engine::Core::EntityID ignore = 0) -> bool;

} // namespace Game::Commander
