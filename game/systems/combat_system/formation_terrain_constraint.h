#pragma once

#include <QVector3D>

#include "../hill_footing.h"
#include "../navigation/pathfinding.h"

namespace Game::Systems::Combat {

auto terrain_walkable_at(const Pathfinding& pathfinder, float x, float z) -> bool;

// Walkable terrain that is also on the company's hilltop, where it holds one.
auto soldier_may_stand(const Pathfinding& pathfinder,
                       const HillFooting& footing,
                       float x,
                       float z) -> bool;

void pull_onto_terrain(const Pathfinding& pathfinder,
                       float anchor_x,
                       float anchor_z,
                       QVector3D& destination,
                       const HillFooting& footing = {});

auto constrain_step_to_terrain(const Pathfinding& pathfinder,
                               float from_x,
                               float from_z,
                               float& step_x,
                               float& step_z,
                               const HillFooting& footing = {}) -> bool;

} // namespace Game::Systems::Combat
