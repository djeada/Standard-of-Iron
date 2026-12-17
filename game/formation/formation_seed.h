#pragma once

#include <vector>

#include "army_formation_planner.h"

namespace Game::Formation::planning {

// Every troop's line in the doctrine, which is its role, and its turn in the
// order the shape is filled: lines front to back, troops left to right within
// a line, the flanking riders out to either side. The offsets carry only that
// order; the silhouette draws the shape from it.
[[nodiscard]] auto seed_slots(const std::vector<ArmyFormationMember>& members,
                              const DoctrineIntentTemplate& tmpl,
                              const ArmyFormationOptions& options,
                              float facing) -> std::vector<FormationSlot>;

} // namespace Game::Formation::planning
