#pragma once

#include "army_formation_types.h"

namespace Engine::Core {
class World;
} // namespace Engine::Core

namespace Game::Formation::Cohesion {

// Reads off the troops how much of the shape is standing.
void measure(Engine::Core::World& world, ArmyFormation& formation);

[[nodiscard]] auto damage_taken_multiplier(const ArmyFormation& formation) -> float;

} // namespace Game::Formation::Cohesion
