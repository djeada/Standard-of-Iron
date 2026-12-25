#pragma once

#include <QVector3D>

#include "route_follow_system_frame.h"

namespace Game::Systems::ObjectiveStall {

// It is not on its own way any more, or gets on again elsewhere: what was tried counts
// no longer. An objective it gave up stays given up until it is sent out anew.
void forget(Engine::Core::MovementProgressFacts& progress);

void abandon(Engine::Core::Entity& entity,
             Engine::Core::MovementComponent& movement,
             Engine::Core::MovementFactsComponent& facts,
             const QVector3D& objective);

[[nodiscard]] auto track(FollowFrame& frame, float max_speed) -> bool;

} // namespace Game::Systems::ObjectiveStall
