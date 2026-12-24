#pragma once

#include <QVector3D>

#include "core/component_combat.h"
#include "core/world.h"
#include "route_follow_system_frame.h"

namespace Game::Systems::RouteProgress {

void record_repath(Engine::Core::MovementProgressFacts& progress,
                   Engine::Core::MovementRepathReason reason);

void repath_to(FollowFrame& frame,
               const QVector3D& goal,
               Engine::Core::MovementRepathReason reason);

void settle_arrival(Engine::Core::Entity& entity,
                    Engine::Core::MovementComponent& movement,
                    Engine::Core::MovementFactsComponent& facts,
                    bool short_of_the_order);

// A road with more or less left of it than there was when the troop last went along it
// is another one. What was tried on the old one counts no longer.
void note_road(Engine::Core::MovementProgressFacts& progress,
               const Engine::Core::Route& route);

// What is left of the road this tick, and what that says of how it is getting on.
void note_progress(Engine::Core::MovementProgressFacts& progress,
                   float remaining,
                   float delta_time);

} // namespace Game::Systems::RouteProgress
